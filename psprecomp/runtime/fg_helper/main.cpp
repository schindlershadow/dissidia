// SPDX-License-Identifier: GPL-2.0-or-later
// psprecomp-fg-lsfg <Lossless.dll> / psprecomp-fg-mako <model folder>: a frame generation host of our own that speaks the
// messages of psp_fg_protocol.h, so the game's client (psp_fg_host.cpp) treats it like mako-fg-host. The game signals the
// timeline to v after writing a source (A, B, A, ...), we signal v+n after writing its n outputs; the next input is v+n+1.
// Every GPU wait here is on a value the game signals. PSPRECOMP_FG_TIMING=1 prints each batch's GPU time when its context closes.
#include "engine.h"
#include "psp_fg_protocol.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

// ---- Platform: the sockets and the handles (Windows comes with its pipe and NT handles) --------------------------------------
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

constexpr int kMaxFds = 4 + kFgMaxTimes;
constexpr VkExternalMemoryHandleTypeFlagBits kMemoryHandle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
const char* const kDeviceExtensions[] = {"VK_KHR_external_memory_fd", "VK_KHR_external_semaphore_fd"};

/// The game waits for the process it started to exit: we go on in a second one.
void detach() {
    setenv("DISABLE_LSFGVK", "1", 1);   // the lsfg-vk layer must not generate on top of us
    const pid_t pid = fork();
    if (pid) _exit(pid < 0 ? 1 : 0);
}

/// Waits for a request on either socket (ctx may be -1). Returns the one that has something.
int wait_socket(int ctrl, int ctx) {
    pollfd p[2] = {{ctrl, POLLIN, 0}, {ctx, POLLIN, 0}};
    while (poll(p, 2, -1) < 0) {}
    return p[0].revents ? ctrl : ctx;
}

/// One request and the descriptors that came with it (ours to close). False: the other side is gone.
bool receive(int fd, FgRequest& q, std::vector<int>& fds, bool& whole) {
    iovec io{&q, sizeof q};
    alignas(cmsghdr) char cbuf[CMSG_SPACE(kMaxFds * sizeof(int))];
    msghdr m{};
    m.msg_iov = &io; m.msg_iovlen = 1; m.msg_control = cbuf; m.msg_controllen = sizeof cbuf;
    const ssize_t n = recvmsg(fd, &m, MSG_CMSG_CLOEXEC);
    if (n <= 0) return false;
    fds.clear();
    for (cmsghdr* c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c))
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
            fds.resize((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
            std::memcpy(fds.data(), CMSG_DATA(c), fds.size() * sizeof(int));
        }
    whole = n == (ssize_t)sizeof q && !(m.msg_flags & (MSG_TRUNC | MSG_CTRUNC));
    return true;
}

/// Whether the client's socket is closed: then nothing of ours matters any more.
bool hung_up(int fd) {
    pollfd p{fd, POLLRDHUP, 0};
    return poll(&p, 1, 0) > 0;
}

void send_reply(int fd, const FgReply& r, size_t text) { send(fd, &r, kFgReplyMin + text, MSG_NOSIGNAL); }
void close_handle(int fd) { if (fd >= 0) close(fd); }

/// Imports `fd` as the memory of `image`. The descriptor is Vulkan's on success.
bool import_memory(VkDevice dev, VkImage image, VkDeviceSize size, uint32_t type, int fd, VkDeviceMemory* out) {
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.image = image;
    VkImportMemoryFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
    imp.pNext = &ded; imp.handleType = kMemoryHandle; imp.fd = fd;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &imp; ai.allocationSize = size; ai.memoryTypeIndex = type;
    return vkAllocateMemory(dev, &ai, nullptr, out) == VK_SUCCESS;
}

bool import_semaphore(VkDevice dev, VkSemaphore s, int fd) {
    VkImportSemaphoreFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR};
    imp.semaphore = s; imp.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT; imp.fd = fd;
    return vkImportSemaphoreFdKHR(dev, &imp) == VK_SUCCESS;
}

// ---- Vulkan -----------------------------------------------------------------------------------------------------------------
constexpr int kBatches = 3;
constexpr uint64_t kBatchTimeoutNs = 2000000000ull;
constexpr int kCtrl = 3;   // the client's socket
constexpr VkImageSubresourceRange kColor{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS) throw std::runtime_error(std::string(what) + " failed (VkResult " + std::to_string(r) + ")");
}

struct Gpu {
    VkInstance instance = VK_NULL_HANDLE;
    std::vector<VkPhysicalDevice> physical;
    int index = -1;
    FgEngineGpu gpu{};
    float timestamp_ns = 0;

    void open_instance() {
        check(volkInitialize(), "loading Vulkan");
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "psprecomp frame generation"; app.apiVersion = VK_API_VERSION_1_2;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        check(vkCreateInstance(&ci, nullptr, &instance), "vkCreateInstance");
        volkLoadInstance(instance);
        uint32_t n = 0;
        check(vkEnumeratePhysicalDevices(instance, &n, nullptr), "listing the GPUs");
        physical.resize(n);
        check(vkEnumeratePhysicalDevices(instance, &n, physical.data()), "listing the GPUs");
    }

    uint32_t devices(FgDevice (&out)[kFgMaxDevices]) const {
        uint32_t count = 0;
        for (size_t i = 0; i < physical.size() && count < kFgMaxDevices; i++) {
            VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
            VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &id};
            vkGetPhysicalDeviceProperties2(physical[i], &p);
            // shortcut: Vulkan 1.2 only (LSFG4-VK also runs on 1.1 with three extensions); add them if a 1.1 device matters.
            if (p.properties.apiVersion < VK_API_VERSION_1_2) continue;
            FgDevice& d = out[count++];
            d = {};
            d.index = (int32_t)i; d.vendor = p.properties.vendorID; d.id = p.properties.deviceID;
            std::snprintf(d.name, sizeof d.name, "%s", p.properties.deviceName);
            std::memcpy(d.driver_uuid, id.driverUUID, 16);
            std::memcpy(d.device_uuid, id.deviceUUID, 16);
        }
        return count;
    }

    void open_device(int i) {
        if (gpu.device) { if (i != index) throw std::runtime_error("the device cannot change"); return; }
        if (i < 0 || (size_t)i >= physical.size()) throw std::runtime_error("no such device");
        const VkPhysicalDevice p = physical[i];
        VkPhysicalDeviceVulkan12Features have12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 have{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &have12};
        vkGetPhysicalDeviceFeatures2(p, &have);
        // What either engine needs, as far as the device has it (the engine says what is missing).
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        f12.timelineSemaphore = have12.timelineSemaphore;
        f12.vulkanMemoryModel = have12.vulkanMemoryModel;
        f12.shaderFloat16 = have12.shaderFloat16;
        VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f12};
        f.features.robustBufferAccess = have.features.robustBufferAccess;
        f.features.shaderStorageImageExtendedFormats = have.features.shaderStorageImageExtendedFormats;
        f.features.shaderStorageImageWriteWithoutFormat = have.features.shaderStorageImageWriteWithoutFormat;

        uint32_t n = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(p, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(p, &n, families.data());
        uint32_t family = 0;
        while (family < n && !(families[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) family++;
        if (family == n) throw std::runtime_error("no compute queue");
        const float priority = 1;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = family; q.queueCount = 1; q.pQueuePriorities = &priority;
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f};
        ci.queueCreateInfoCount = 1; ci.pQueueCreateInfos = &q;
        ci.enabledExtensionCount = std::size(kDeviceExtensions); ci.ppEnabledExtensionNames = kDeviceExtensions;
        VkDevice dev = VK_NULL_HANDLE;
        check(vkCreateDevice(p, &ci, nullptr, &dev), "vkCreateDevice");
        volkLoadDevice(dev);
        gpu = {p, dev, VK_NULL_HANDLE, family, f12.shaderFloat16 == VK_TRUE};
        vkGetDeviceQueue(dev, family, 0, &gpu.queue);
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(p, &props);
        timestamp_ns = families[family].timestampValidBits ? props.limits.timestampPeriod : 0;
        index = i;
    }
};

/// One Open: the imported images and timeline, the engine, and the batches in flight.
struct Context {
    struct Image { VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
    struct Batch { VkCommandBuffer cmd = VK_NULL_HANDLE; VkFence fence = VK_NULL_HANDLE; bool pending = false; int n = 0; };
    const Gpu& g;
    std::vector<Image> images;   // source A, source B, outputs
    VkSemaphore timeline = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkQueryPool queries = VK_NULL_HANDLE;
    std::vector<std::pair<int, double>> times;   // {outputs, GPU ms}: printed at the end, a Schedule must not wait for a log
    Batch batches[kBatches];
    std::unique_ptr<FgEngineImpl> engine;
    uint64_t next = 1, count = 0;   // the value the game signals for the next input; batches so far

    explicit Context(const Gpu& gpu) : g(gpu) {}

    ~Context() {
        const VkDevice dev = g.gpu.device;
        // A batch whose input was never signalled never ends, and nothing of it can be destroyed: leave (at once when the client
        // is closing altogether, else after a second).
        for (int i = 0; i < kBatches; i++) {
            Batch& b = batches[(count + i) % kBatches];
            for (int ms = 0; !wait(b, 10000000); ms += 10)
                if (ms >= 1000 || hung_up(kCtrl)) _exit(0);
        }
        for (const auto& [n, ms] : times) std::printf("[FG] batch n=%d gpu %.3f ms\n", n, ms);
        std::fflush(stdout);
        engine.reset();
        for (Batch& b : batches) if (b.fence) vkDestroyFence(dev, b.fence, nullptr);
        if (queries) vkDestroyQueryPool(dev, queries, nullptr);
        if (pool) vkDestroyCommandPool(dev, pool, nullptr);
        if (timeline) vkDestroySemaphore(dev, timeline, nullptr);
        for (Image& i : images) {
            if (i.view) vkDestroyImageView(dev, i.view, nullptr);
            if (i.image) vkDestroyImage(dev, i.image, nullptr);
            if (i.memory) vkFreeMemory(dev, i.memory, nullptr);
        }
    }

    bool wait(Batch& b, uint64_t ns) {
        if (!b.pending) return true;
        if (vkWaitForFences(g.gpu.device, 1, &b.fence, VK_TRUE, ns) != VK_SUCCESS) return false;
        b.pending = false;
        if (queries) {
            const uint32_t first = uint32_t(&b - batches) * 2;
            uint64_t t[2];
            if (vkGetQueryPoolResults(g.gpu.device, queries, first, 2, sizeof t, t, sizeof t[0], VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
                times.emplace_back(b.n, double(t[1] - t[0]) * g.timestamp_ns * 1e-6);
        }
        return true;
    }

    /// Imports an image the game created (vkgl_share.cpp: the create info has to be the same). Takes `fd`.
    void add_image(uint32_t w, uint32_t h, int& fd) {
        const VkDevice dev = g.gpu.device;
        images.emplace_back();
        Image& im = images.back();
        VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
        ext.handleTypes = kMemoryHandle;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &ext};
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_R8G8B8A8_UNORM; ii.extent = {w, h, 1};
        ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        check(vkCreateImage(dev, &ii, nullptr, &im.image), "shared image");
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, im.image, &mr);
        VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(g.gpu.physical, &mp);
        uint32_t type = 0;
        while (type < mp.memoryTypeCount && !((mr.memoryTypeBits & (1u << type)) && (mp.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) type++;
        if (type == mp.memoryTypeCount || !import_memory(dev, im.image, mr.size, type, fd, &im.memory)) throw std::runtime_error("cannot import a shared image");
        fd = -1;
        check(vkBindImageMemory(dev, im.image, im.memory, 0), "binding a shared image");
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = im.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = ii.format; vi.subresourceRange = kColor;
        check(vkCreateImageView(dev, &vi, nullptr, &im.view), "image view");
    }

    /// fds: context socket (the caller's), source A, source B, timeline, outputs. What is imported is set to -1.
    void open(const FgRequest& q, std::vector<int>& fds, const char* arg) {
        const VkDevice dev = g.gpu.device;
        if (!q.count || q.count > uint32_t(kFgMaxTimes) || fds.size() != 4 + q.count || q.encoding != 0 || !q.width || !q.height ||
            q.width > 16384 || q.height > 16384)
            throw std::runtime_error("bad open request");
        for (size_t i = 1; i < fds.size(); i++)
            if (i != 3) add_image(q.width, q.height, fds[i]);
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
        type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
        check(vkCreateSemaphore(dev, &sci, nullptr, &timeline), "timeline semaphore");
        if (!import_semaphore(dev, timeline, fds[3])) throw std::runtime_error("cannot import the timeline semaphore");
        fds[3] = -1;
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pi.queueFamilyIndex = g.gpu.family;
        check(vkCreateCommandPool(dev, &pi, nullptr, &pool), "command pool");
        for (Batch& b : batches) {
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = pool; ai.commandBufferCount = 1;
            check(vkAllocateCommandBuffers(dev, &ai, &b.cmd), "command buffer");
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            check(vkCreateFence(dev, &fi, nullptr, &b.fence), "fence");
        }
        if (std::getenv("PSPRECOMP_FG_TIMING") && g.timestamp_ns > 0) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = 2 * kBatches;
            check(vkCreateQueryPool(dev, &qi, nullptr, &queries), "query pool");
        }
        std::vector<FgFrame> frames;
        for (const Image& i : images) frames.push_back({i.image, i.view});
        engine = fg_engine_create(arg, g.gpu, q.width, q.height, q.flow, q.half != 0, frames.data(), std::span(frames).subspan(2));
    }

    static VkImageMemoryBarrier barrier(VkImage image, VkImageLayout from, uint32_t src, uint32_t dst) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.oldLayout = from; b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.srcQueueFamilyIndex = src; b.dstQueueFamilyIndex = dst;
        b.image = image; b.subresourceRange = kColor;
        return b;
    }
    static void barriers(VkCommandBuffer cmd, const std::vector<VkImageMemoryBarrier>& b) {
        if (!b.empty())
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
                                 uint32_t(b.size()), b.data());
    }

    void schedule(const FgRequest& q) {
        const int n = q.count <= images.size() - 2 ? int(q.count) : -1;
        float last = -1;
        for (int i = 0; i < n; i++) {
            if (!(q.times[i] >= 0 && q.times[i] <= 1 && q.times[i] > last)) throw std::runtime_error("the times must rise from 0 to 1");
            last = q.times[i];
        }
        if (n < 0) throw std::runtime_error("more frames than output images");
        const int slot = int(count % kBatches);
        Batch& b = batches[slot];
        if (!wait(b, kBatchTimeoutNs)) throw std::runtime_error("an earlier batch did not finish");
        const int input = int(count % 2);
        const bool first = count == 0;
        const uint32_t ours = g.gpu.family, game = VK_QUEUE_FAMILY_EXTERNAL;

        check(vkResetCommandBuffer(b.cmd, 0), "vkResetCommandBuffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(b.cmd, &begin), "vkBeginCommandBuffer");
        // The game gave the new source away; the outputs are written from scratch.
        std::vector<VkImageMemoryBarrier> take{barrier(images[input].image, VK_IMAGE_LAYOUT_GENERAL, game, ours)};
        for (int i = 0; i < n; i++)
            take.push_back(barrier(images[2 + i].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED));
        barriers(b.cmd, take);
        if (queries) {
            vkCmdResetQueryPool(b.cmd, queries, 2 * slot, 2);
            vkCmdWriteTimestamp(b.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries, 2 * slot);
        }
        engine->record(b.cmd, input, first, q.times, n);
        if (queries) vkCmdWriteTimestamp(b.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries, 2 * slot + 1);
        // Back to the game: the outputs, and the source before this one, which it writes next.
        std::vector<VkImageMemoryBarrier> give;
        for (int i = 0; i < n; i++) give.push_back(barrier(images[2 + i].image, VK_IMAGE_LAYOUT_GENERAL, ours, game));
        if (!first) give.push_back(barrier(images[1 - input].image, VK_IMAGE_LAYOUT_GENERAL, ours, game));
        barriers(b.cmd, give);
        check(vkEndCommandBuffer(b.cmd), "vkEndCommandBuffer");

        const uint64_t wait_value = next, signal_value = next + n;
        VkTimelineSemaphoreSubmitInfo tl{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        tl.waitSemaphoreValueCount = 1; tl.pWaitSemaphoreValues = &wait_value;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO, &tl};
        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        si.waitSemaphoreCount = 1; si.pWaitSemaphores = &timeline; si.pWaitDstStageMask = &stage;
        si.commandBufferCount = 1; si.pCommandBuffers = &b.cmd;
        if (n) {   // one signal of the last value: all n outputs are ready together
            tl.signalSemaphoreValueCount = 1; tl.pSignalSemaphoreValues = &signal_value;
            si.signalSemaphoreCount = 1; si.pSignalSemaphores = &timeline;
        }
        check(vkResetFences(g.gpu.device, 1, &b.fence), "vkResetFences");
        check(vkQueueSubmit(g.gpu.queue, 1, &si, b.fence), "vkQueueSubmit");
        b.pending = true; b.n = n;
        next += n + 1;
        count++;
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s <%s>\n", argv[0], "Lossless.dll or model folder"); return 2; }
    std::setvbuf(stdout, nullptr, _IOLBF, 0);   // we leave with _exit: what the layers print must be out already
    detach();
    Gpu gpu;
    std::unique_ptr<Context> context;
    int ctx = -1;
    static FgReply reply;
    std::vector<int> fds;
    // Leaving is always _exit: a submitted batch may wait for a value that will never come.
    for (;;) {
        const int fd = wait_socket(kCtrl, ctx);
        FgRequest q{};
        bool whole = false;
        if (!receive(fd, q, fds, whole)) {
            if (fd == kCtrl) _exit(0);
            context.reset();
            close_handle(ctx);
            ctx = -1;
            continue;
        }
        reply = {};
        size_t text = 0;
        int to = fd;
        try {
            if (!whole) throw std::runtime_error("bad request");
            if (q.op == kFgHello) {
                reply.first = kFgProtocol; reply.second = sizeof(FgRequest);
            } else if (q.op == kFgDevices) {
                if (!gpu.instance) gpu.open_instance();
                reply.first = gpu.devices(reinterpret_cast<FgDevice(&)[kFgMaxDevices]>(reply.text));
                text = reply.first * sizeof(FgDevice);
            } else if (q.op == kFgOpen && fd == kCtrl && !fds.empty()) {
                context.reset();
                close_handle(ctx);
                ctx = to = fds[0];
                fds[0] = -1;
                if (!gpu.instance) gpu.open_instance();
                gpu.open_device(q.device);
                context = std::make_unique<Context>(gpu);
                context->open(q, fds, argv[1]);
            } else if (q.op == kFgSchedule && fd == ctx && context) {
                context->schedule(q);
            } else throw std::runtime_error("unknown request");
        } catch (const std::exception& e) {
            if (q.op == kFgOpen) context.reset();
            reply.failed = 1;
            std::snprintf(reply.text, sizeof reply.text, "%s", e.what());
            text = std::strlen(reply.text) + 1;
            std::fprintf(stderr, "[FG] %s\n", e.what());
        }
        send_reply(to, reply, text);
        for (int f : fds) close_handle(f);
        fds.clear();
    }
}
