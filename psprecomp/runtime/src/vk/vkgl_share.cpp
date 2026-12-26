// Images and the timeline semaphore that the frame generation host imports (vkgl.h). Linux: opaque fds, Windows: opaque NT
// handles. The host is another process on the same GPU, so ownership goes to and from VK_QUEUE_FAMILY_EXTERNAL.
#include "vkgl.h"

#ifdef PSPRECOMP_HAVE_FG
#include "vkgl_internal.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>   // here only: its macros (near, far) break the GE code
#include <vulkan/vulkan_win32.h>
#else
#include <unistd.h>
#endif
#include <cstdio>
#include <cstring>

namespace vkgl {
namespace {

// ---- Platform: the kind of handle the host gets, exporting it, closing ours -------------------------------------------------
#ifdef _WIN32
constexpr auto kMemoryHandle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
constexpr auto kSemaphoreHandle = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
bool export_memory(VkDevice dev, VkDeviceMemory memory, FgHandle* out) {
    VkMemoryGetWin32HandleInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR};
    gi.memory = memory; gi.handleType = kMemoryHandle;
    HANDLE h = nullptr;
    const auto get = reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(vkGetDeviceProcAddr(dev, "vkGetMemoryWin32HandleKHR"));
    if (!get || get(dev, &gi, &h) != VK_SUCCESS) return false;
    *out = reinterpret_cast<FgHandle>(h);
    return true;
}
bool export_semaphore(VkDevice dev, VkSemaphore semaphore, FgHandle* out) {
    VkSemaphoreGetWin32HandleInfoKHR gi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR};
    gi.semaphore = semaphore; gi.handleType = kSemaphoreHandle;
    HANDLE h = nullptr;
    const auto get = reinterpret_cast<PFN_vkGetSemaphoreWin32HandleKHR>(vkGetDeviceProcAddr(dev, "vkGetSemaphoreWin32HandleKHR"));
    if (!get || get(dev, &gi, &h) != VK_SUCCESS) return false;
    *out = reinterpret_cast<FgHandle>(h);
    return true;
}
void close_exported(FgHandle h) { if (h != -1) CloseHandle(reinterpret_cast<HANDLE>(h)); }
#else
constexpr auto kMemoryHandle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
constexpr auto kSemaphoreHandle = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
bool export_memory(VkDevice dev, VkDeviceMemory memory, FgHandle* out) {
    VkMemoryGetFdInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
    gi.memory = memory; gi.handleType = kMemoryHandle;
    int fd = -1;
    if (vkGetMemoryFdKHR(dev, &gi, &fd) != VK_SUCCESS) return false;
    *out = fd;
    return true;
}
bool export_semaphore(VkDevice dev, VkSemaphore semaphore, FgHandle* out) {
    VkSemaphoreGetFdInfoKHR gi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
    gi.semaphore = semaphore; gi.handleType = kSemaphoreHandle;
    int fd = -1;
    if (vkGetSemaphoreFdKHR(dev, &gi, &fd) != VK_SUCCESS) return false;
    *out = fd;
    return true;
}
void close_exported(FgHandle h) { if (h >= 0) close((int)h); }
#endif

VkSemaphore g_timeline = VK_NULL_HANDLE;

// A submission with no commands: a wait or signal here orders against everything submitted before and after it.
void submit_timeline(const uint64_t* wait, const uint64_t* signal) {
    VkTimelineSemaphoreSubmitInfo tl{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.pNext = &tl;
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    if (wait) {
        si.waitSemaphoreCount = tl.waitSemaphoreValueCount = 1;
        si.pWaitSemaphores = &g_timeline; si.pWaitDstStageMask = &stage; tl.pWaitSemaphoreValues = wait;
    }
    if (signal) {
        si.signalSemaphoreCount = tl.signalSemaphoreValueCount = 1;
        si.pSignalSemaphores = &g_timeline; tl.pSignalSemaphoreValues = signal;
    }
    VkResult r;
    {
        std::lock_guard<std::mutex> lk(core_context().queue_mutex());   // the presenter thread submits too
        r = vkQueueSubmit(core_context().queue(), 1, &si, VK_NULL_HANDLE);
    }
    if (r != VK_SUCCESS) std::fprintf(stderr, "[VKGL] timeline submit failed (VkResult %d)\n", (int)r);
}

}  // namespace

bool fg_supported(std::string* why) {
    const char* reason = !G ? "Frame generation needs the Vulkan renderer." : !core_context().has_fg() ? "This graphics driver cannot do frame generation. Update the graphics driver." : nullptr;
    if (reason && why) *why = reason;
    return !reason;
}

bool fg_gpu(FgGpu* out) {
    if (!G || !out) return false;
    VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
    VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p.pNext = &id;
    vkGetPhysicalDeviceProperties2(core_context().physical(), &p);
    std::memcpy(out->driver_uuid, id.driverUUID, 16);
    std::memcpy(out->device_uuid, id.deviceUUID, 16);
    return true;
}

bool create_shared_image(int w, int h, SharedImage* out) {
    if (!fg_supported(nullptr) || !out || w <= 0 || h <= 0) return false;
    VkDevice dev = core_context().device();
    Img im;
    im.fmt = VK_FORMAT_R8G8B8A8_UNORM; im.w = w; im.h = h; im.valid_levels = 1; im.gen = core_new_gen();
    VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    ext.handleTypes = kMemoryHandle;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.pNext = &ext;
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = im.fmt; ii.extent = {(uint32_t)w, (uint32_t)h, 1};
    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(dev, &ii, nullptr, &im.image) != VK_SUCCESS) return false;
    auto fail = [&](const char* what) {
        std::fprintf(stderr, "[VKGL] shared image %dx%d: %s failed\n", w, h, what);
        if (im.view) vkDestroyImageView(dev, im.view, nullptr);
        vkDestroyImage(dev, im.image, nullptr);
        if (im.own) vkFreeMemory(dev, im.own, nullptr);
        return false;
    };
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, im.image, &mr);
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(core_context().physical(), &mp);
    uint32_t type = 0;
    while (type < mp.memoryTypeCount && !((mr.memoryTypeBits & (1u << type)) && (mp.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) type++;
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.image = im.image;
    VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
    exp.pNext = &ded; exp.handleTypes = kMemoryHandle;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &exp; ai.allocationSize = mr.size; ai.memoryTypeIndex = type;
    if (type == mp.memoryTypeCount || vkAllocateMemory(dev, &ai, nullptr, &im.own) != VK_SUCCESS) return fail("allocation");
    if (vkBindImageMemory(dev, im.image, im.own, 0) != VK_SUCCESS) return fail("bind");
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = im.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = im.fmt; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(dev, &vi, nullptr, &im.view) != VK_SUCCESS) return fail("view");
    im.att_view = im.view;
    FgHandle handle = -1;
    if (!export_memory(dev, im.own, &handle)) return fail("handle export");
    im.cell = new ImgCell();
    const GLuint id = obj_gen_tex();
    Tex* t = get_tex(id);
    t->img = im; t->ifmt = GL_RGBA8;
    t->sp.min = t->sp.mag = GL_LINEAR; t->sp.wrap_s = t->sp.wrap_t = GL_CLAMP_TO_EDGE;
    core_image_barrier(t->img, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED);
    flush();
    out->tex = id; out->handle = handle;
    return true;
}

void close_handle(FgHandle h) { close_exported(h); }

void destroy_shared_image(SharedImage* s) {
    if (!s) return;
    close_exported(s->handle);
    if (s->tex && G) del_tex(s->tex);
    *s = SharedImage{};
}

bool create_timeline(FgHandle* h) {
    if (!fg_supported(nullptr) || !h) return false;
    destroy_timeline();
    VkDevice dev = core_context().device();
    VkExportSemaphoreCreateInfo exp{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
    exp.handleTypes = kSemaphoreHandle;
    VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.pNext = &exp; type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    ci.pNext = &type;
    if (vkCreateSemaphore(dev, &ci, nullptr, &g_timeline) != VK_SUCCESS) return false;
    if (!export_semaphore(dev, g_timeline, h)) { destroy_timeline(); return false; }
    return true;
}

void destroy_timeline() {
    if (!g_timeline || !G) return;
    finish();   // our own signals are done; no submission waits for a value that was not reached already
    vkDestroySemaphore(core_context().device(), g_timeline, nullptr);
    g_timeline = VK_NULL_HANDLE;
}

bool timeline_reached(uint64_t v, uint32_t ms) {
    if (!G || !g_timeline) return false;
    VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
    wi.semaphoreCount = 1; wi.pSemaphores = &g_timeline; wi.pValues = &v;
    return vkWaitSemaphoresKHR(core_context().device(), &wi, ms * 1000000ull) == VK_SUCCESS;
}

void discard_contents(unsigned tex) {
    if (Tex* t = G ? get_tex(tex) : nullptr) t->img.cell->layout = VK_IMAGE_LAYOUT_UNDEFINED;
}

bool release_to_host(unsigned tex, uint64_t signal) {
    Tex* t = G ? get_tex(tex) : nullptr;
    if (!t || !g_timeline) return true;
    if (timeline_reached(signal, 0)) return false;   // only we signal this value: the host has signalled past ours
    core_image_barrier(t->img, VK_IMAGE_LAYOUT_GENERAL, core_context().queue_family(), VK_QUEUE_FAMILY_EXTERNAL);
    flush();
    submit_timeline(nullptr, &signal);
    return true;
}

void return_to_host(unsigned tex) {   // goes out with the next release_to_host, whose signal the host waits for
    if (Tex* t = G ? get_tex(tex) : nullptr) core_image_barrier(t->img, VK_IMAGE_LAYOUT_GENERAL, core_context().queue_family(), VK_QUEUE_FAMILY_EXTERNAL);
}

bool acquire_from_host(unsigned tex, uint64_t wait) {
    Tex* t = G ? get_tex(tex) : nullptr;
    if (!t || !timeline_reached(wait, 0)) return false;
    flush();
    submit_timeline(&wait, nullptr);   // cannot block; it carries the host's writes over to this queue
    core_image_barrier(t->img, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_EXTERNAL, core_context().queue_family());
    return true;
}

}  // namespace vkgl

#else  // no frame generation on this platform

namespace vkgl {
bool fg_supported(std::string* why) { if (why) *why = "Frame generation is not available on this platform."; return false; }
bool fg_gpu(FgGpu*) { return false; }
bool create_shared_image(int, int, SharedImage*) { return false; }
void destroy_shared_image(SharedImage*) {}
bool create_timeline(FgHandle*) { return false; }
void destroy_timeline() {}
bool timeline_reached(uint64_t, uint32_t) { return false; }
void discard_contents(unsigned) {}
void return_to_host(unsigned) {}
void close_handle(FgHandle) {}
bool release_to_host(unsigned, uint64_t) { return true; }
bool acquire_from_host(unsigned, uint64_t) { return false; }
}  // namespace vkgl

#endif
