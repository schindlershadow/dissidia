// Presenter thread (vkgl::present_timed): shows the queued images at their due times, so the render thread never sleeps
// for a frame to become due. The thread owns its command pool, command buffers, fences and semaphores. It touches Vulkan
// only between PresentQueue::next() and done(); the render thread rebuilds the swapchain only after PresentQueue::drop().
// The queue (vkSubmit / present / wait idle) is shared with the render thread under Context::queue_mutex().
#include "vkgl.h"
#include "vkgl_internal.h"
#include "psp_present_sync.h"
#include "../../include/psp_perfline.h"
#include <cstdio>
#include <cstdlib>

namespace vkgl {

// Test switch PSPRECOMP_FG_ACQUIRE_FENCE=1: this thread waits for the swapchain image on the CPU, and the copy is submitted without
// a semaphore wait, so that a wait for the screen never sits in the queue the game renders on.
static bool acquire_on_cpu() {
    static const bool on = [] { const char* e = std::getenv("PSPRECOMP_FG_ACQUIRE_FENCE"); return e && e[0] == '1'; }();
    return on;
}

bool Presenter::start(pspvk::Context& ctx) {
    ctx_ = &ctx;
    VkDevice dev = ctx.device();
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pi.queueFamilyIndex = ctx.queue_family();
    if (vkCreateCommandPool(dev, &pi, nullptr, &pool_) != VK_SUCCESS) return false;
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool_; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = PresentQueue::kSlots;
    if (vkAllocateCommandBuffers(dev, &ai, cb_) != VK_SUCCESS) return false;
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (int i = 0; i < PresentQueue::kSlots; i++)
        if (vkCreateFence(dev, &fi, nullptr, &fence_[i]) != VK_SUCCESS || vkCreateSemaphore(dev, &si, nullptr, &acquire_[i]) != VK_SUCCESS ||
            vkCreateFence(dev, &fi, nullptr, &image_[i]) != VK_SUCCESS) return false;
    thread_ = std::thread([this] { run(); });
    return true;
}

Presenter::~Presenter() {
    queue.stop();
    if (thread_.joinable()) thread_.join();
    if (!ctx_) return;
    VkDevice dev = ctx_->device();
    ctx_->wait_idle();
    for (auto s : present_) vkDestroySemaphore(dev, s, nullptr);
    for (int i = 0; i < PresentQueue::kSlots; i++) {
        if (fence_[i]) vkDestroyFence(dev, fence_[i], nullptr);
        if (image_[i]) vkDestroyFence(dev, image_[i], nullptr);
        if (acquire_[i]) vkDestroySemaphore(dev, acquire_[i], nullptr);
    }
    if (pool_) vkDestroyCommandPool(dev, pool_, nullptr);
}

void Presenter::run() {
    PresentItem it;
    while (queue.next(&it)) {
        bool shown = false;
        if (!show(it, &shown)) {
            std::fprintf(stderr, "[VKGL] presenter thread stopped (device lost or a failed submit): frames are presented directly again\n");
            queue.fail();
            return;
        }
        queue.done(it.slot, shown);
    }
}

// false: the thread cannot go on. A frame past next() is shown even if it has become late here (slot fence, acquire);
// only drop() / stop() end the acquire wait, and drop() waits until this function and done() are through.
bool Presenter::show(const PresentItem& it, bool* shown) {
    pspvk::Context& c = *ctx_;
    VkDevice dev = c.device();
    const int s = it.slot;
    if (vkWaitForFences(dev, 1, &fence_[s], VK_TRUE, 5ull * 1000 * 1000 * 1000) != VK_SUCCESS) return false;   // the last blit of this slot
    c.set_hdr_metadata(it.hdr_peak, it.hdr_paper);
    const VkSwapchainKHR sc = c.swapchain().handle;
    uint32_t idx = 0;
    VkResult r = VK_TIMEOUT;
    VkFence image = VK_NULL_HANDLE;
    if (acquire_on_cpu()) {   // signalled already: its slot's last copy waited for that image, or this thread did
        if (vkWaitForFences(dev, 1, &image_[s], VK_TRUE, 5ull * 1000 * 1000 * 1000) != VK_SUCCESS) return false;
        vkResetFences(dev, 1, &image_[s]);
        image = image_[s];
    }
    // Never wait without end: PresentQueue::drop() waits for this thread.
    while ((r == VK_TIMEOUT || r == VK_NOT_READY) && !queue.dropped()) r = vkAcquireNextImageKHR(dev, sc, 50ull * 1000 * 1000, acquire_[s], image, &idx);
    if (image && r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {   // nothing was acquired: the fence stays unsignalled, make a signalled one
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkDestroyFence(dev, image_[s], nullptr);
        if (vkCreateFence(dev, &fi, nullptr, &image_[s]) != VK_SUCCESS) return false;
    }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) return true;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { stale = true; return true; }   // the render thread rebuilds
    if (r == VK_ERROR_SURFACE_LOST_KHR) { stale = true; return true; }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { std::fprintf(stderr, "[VKGL] acquire failed (%d)\n", (int)r); return false; }
    while (present_.size() < c.swapchain().images.size()) {
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore sm;
        if (vkCreateSemaphore(dev, &si, nullptr, &sm) != VK_SUCCESS) return false;
        present_.push_back(sm);
    }
    // Only this thread waits here. drop() / discard() are not held up: the wait then goes into the queue, as without the switch.
    bool waited = false;
    if (image) {
        psp_perfline::RtScope pf_image(psp_perfline::RT_PACQUIRE);
        for (int ms = 0; ms < 1000 && !waited && !queue.dropped(); ms += 2) {
            const VkResult w = vkWaitForFences(dev, 1, &image_[s], VK_TRUE, 2ull * 1000 * 1000);
            if (w != VK_SUCCESS && w != VK_TIMEOUT) return false;
            waited = w == VK_SUCCESS;
        }
    }
    VkCommandBuffer cb = cb_[s];
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
    blit_to_swapchain(cb, (VkImage)it.image, it.w, it.h, c.swapchain().images[idx], c.swapchain().extent);
    vkEndCommandBuffer(cb);
    vkResetFences(dev, 1, &fence_[s]);
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = waited ? 0 : 1; si.pWaitSemaphores = &acquire_[s]; si.pWaitDstStageMask = &stage;
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    si.signalSemaphoreCount = 1; si.pSignalSemaphores = &present_[idx];
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &present_[idx];
    pi.swapchainCount = 1; pi.pSwapchains = &sc; pi.pImageIndices = &idx;
    VkResult pr;
    {
        std::lock_guard<std::mutex> lk(c.queue_mutex());
        psp_perfline::RtScope pf_hold(psp_perfline::RT_PHOLD);
        if (vkQueueSubmit(c.queue(), 1, &si, fence_[s]) != VK_SUCCESS) return false;
        pr = vkQueuePresentKHR(c.queue(), &pi);
    }
    if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_ERROR_SURFACE_LOST_KHR) stale = true;
    else if (pr == VK_ERROR_DEVICE_LOST) return false;
    else if (pr != VK_SUCCESS && pr != VK_SUBOPTIMAL_KHR) std::fprintf(stderr, "[VKGL] present failed (%d)\n", (int)pr);
    if (waited) {   // nothing waited for this semaphore and it is signalled: a new one for the next acquire
        VkSemaphoreCreateInfo si2{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkDestroySemaphore(dev, acquire_[s], nullptr);
        if (vkCreateSemaphore(dev, &si2, nullptr, &acquire_[s]) != VK_SUCCESS) return false;
    }
    psp_perfline::count_present();
    psp_present_after_swap(it.real);   // [PRESENT_STATS] times what reaches the screen
    *shown = true;
    return true;
}

}  // namespace vkgl
