// SPDX-License-Identifier: GPL-2.0-or-later
// Frame generation test app for an Android device (build.py): what the server cannot answer. It runs the game's host client and
// helper programs against a small Vulkan parent, first on a downloaded Turnip driver, then on the phone's own, writes
// <external files>/fgprobe.txt and closes. Nothing of the game is used. About three minutes; needs a network connection.
// Optional files beside the result, pushed before the start: gpu_driver.zip (an adrenotools driver package to use instead of
// downloading one), Lossless.dll (adds LSFG to the timing).
// The parent half also builds on a PC, linked with libpsprecomp_core, to check it and the sync-fd path against the server's GPU
// before a device is used: probe MAKO_HELPER MODEL_DIR.
#include "psp_fg.h"
#include "psp_fg_host.h"
#include "psp_fg_install.h"
#include "psp_gpu_driver.h"
#include "vk/vkgl.h"
#include "../../runtime/src/vk/psp_vk_loader.h"
#ifdef __ANDROID__
#include <SDL.h>
#include <SDL_main.h>
#include <SDL_system.h>
#include <jni.h>
#endif
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {
FILE* g_out;
void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void say(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt); std::vfprintf(g_out, fmt, a); va_end(a);
    std::fputc('\n', g_out);
    std::fflush(g_out);
}
double now_ms(clockid_t c = CLOCK_MONOTONIC) { timespec t{}; clock_gettime(c, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
bool signalled(int fd, int ms) { if (fd < 0) return true; pollfd p{fd, POLLIN, 0}; return poll(&p, 1, ms) > 0; }

// What vkgl_share.cpp is to the host client in the game.
int g_release_fd = -1, g_ready_fd = -1;
uint64_t g_released = 0;
}  // namespace
namespace vkgl {
bool active() { return false; }
bool sync_fd() { return true; }
void take_release(int* fd, uint64_t* value) { *fd = g_release_fd; *value = g_released; g_release_fd = -1; }
void host_batch(int fd, uint64_t) { if (g_ready_fd >= 0) close(g_ready_fd); g_ready_fd = fd; }
}  // namespace vkgl

namespace {
#define FUNCS(X) X(vkCreateDevice) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceProperties2) \
    X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceExternalSemaphoreProperties) X(vkGetPhysicalDeviceImageFormatProperties2) \
    X(vkGetDeviceQueue) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) \
    X(vkBindImageMemory) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkMapMemory) \
    X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkResetCommandBuffer) X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdClearColorImage) X(vkCmdCopyImageToBuffer) X(vkQueueSubmit) X(vkQueueWaitIdle) \
    X(vkDeviceWaitIdle) X(vkDestroyDevice) X(vkDestroyInstance) X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkGetMemoryFdKHR) \
    X(vkGetSemaphoreFdKHR) X(vkImportSemaphoreFdKHR)
#define DECL(n) PFN_##n n;
FUNCS(DECL)

struct Picture { VkImage image; VkDeviceMemory memory; };

struct Parent {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t family = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkSemaphore release = VK_NULL_HANDLE, ready = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory buffer_memory = VK_NULL_HANDLE;
    uint8_t* mapped = nullptr;
    Picture src[2]{}, out[3]{};
    FgGpu gpu{};

    uint32_t memory_type(uint32_t bits, VkMemoryPropertyFlags want) {
        VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(phys, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
        return 0;
    }

    bool open(PFN_vkGetInstanceProcAddr gipa) {
        auto create = reinterpret_cast<PFN_vkCreateInstance>(gipa(VK_NULL_HANDLE, "vkCreateInstance"));
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        if (!create || create(&ci, nullptr, &instance) != VK_SUCCESS) { say("  vkCreateInstance FAILED"); return false; }
#define LOAD(n) n = reinterpret_cast<PFN_##n>(gipa(instance, #n));
        FUNCS(LOAD)
        uint32_t n = 1;
        vkEnumeratePhysicalDevices(instance, &n, &phys);
        if (!phys) { say("  no GPU"); return false; }
        VkPhysicalDeviceDriverProperties drv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES, &drv};
        VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &id};
        vkGetPhysicalDeviceProperties2(phys, &p2);
        std::memcpy(gpu.driver_uuid, id.driverUUID, 16); std::memcpy(gpu.device_uuid, id.deviceUUID, 16);
        say("  GPU %s, Vulkan %u.%u.%u, driver %s %s", p2.properties.deviceName, VK_VERSION_MAJOR(p2.properties.apiVersion),
            VK_VERSION_MINOR(p2.properties.apiVersion), VK_VERSION_PATCH(p2.properties.apiVersion), drv.driverName, drv.driverInfo);
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f12};
        vkGetPhysicalDeviceFeatures2(phys, &f2);
        say("  features: timeline %u, memory model %u, float16 %u, robust %u, storage extended %u, write without format %u", f12.timelineSemaphore,
            f12.vulkanMemoryModel, f12.shaderFloat16, f2.features.robustBufferAccess, f2.features.shaderStorageImageExtendedFormats,
            f2.features.shaderStorageImageWriteWithoutFormat);
        for (const auto type : {VK_SEMAPHORE_TYPE_BINARY, VK_SEMAPHORE_TYPE_TIMELINE})
            for (const auto handle : {VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT, VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT}) {
                VkSemaphoreTypeCreateInfo ti{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
                ti.semaphoreType = type;
                VkPhysicalDeviceExternalSemaphoreInfo si{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO, &ti};
                si.handleType = handle;
                VkExternalSemaphoreProperties sp{VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
                vkGetPhysicalDeviceExternalSemaphoreProperties(phys, &si, &sp);
                say("  semaphore %s %s: features 0x%x", type == VK_SEMAPHORE_TYPE_BINARY ? "binary" : "timeline",
                    handle == VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT ? "sync fd" : "opaque fd", sp.externalSemaphoreFeatures);
            }
        uint32_t nq = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, nullptr);
        std::vector<VkQueueFamilyProperties> q(nq);
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, q.data());
        while (family + 1 < nq && !(q[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) family++;
        const float prio = 1;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex = family; qi.queueCount = 1; qi.pQueuePriorities = &prio;
        const char* ext[] = {"VK_KHR_external_memory_fd", "VK_KHR_external_semaphore_fd"};
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi; di.enabledExtensionCount = 2; di.ppEnabledExtensionNames = ext;
        const VkResult r = vkCreateDevice(phys, &di, nullptr, &dev);
        if (r != VK_SUCCESS) { say("  vkCreateDevice with external memory and semaphore fds FAILED (%d)", r); return false; }
        vkGetDeviceQueue(dev, family, 0, &queue);
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pi.queueFamilyIndex = family;
        vkCreateCommandPool(dev, &pi, nullptr, &pool);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool; ai.commandBufferCount = 1;
        vkAllocateCommandBuffers(dev, &ai, &cmd);
        VkExportSemaphoreCreateInfo ex{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
        ex.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
        VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ex};
        const bool ok = vkCreateSemaphore(dev, &sc, nullptr, &release) == VK_SUCCESS;
        sc.pNext = nullptr;
        return ok && vkCreateSemaphore(dev, &sc, nullptr, &ready) == VK_SUCCESS;
    }

    bool picture(int w, int h, Picture* p) {
        VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
        ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &ext};
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_R8G8B8A8_UNORM; ii.extent = {(uint32_t)w, (uint32_t)h, 1};
        ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (vkCreateImage(dev, &ii, nullptr, &p->image) != VK_SUCCESS) return false;
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, p->image, &mr);
        VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
        ded.image = p->image;
        VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &ded};
        exp.handleTypes = ext.handleTypes;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &exp};
        ai.allocationSize = mr.size; ai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        const VkResult r = vkAllocateMemory(dev, &ai, nullptr, &p->memory);
        if (r != VK_SUCCESS) { say("  exportable image memory FAILED (%d)", r); return false; }
        return vkBindImageMemory(dev, p->image, p->memory, 0) == VK_SUCCESS;
    }

    bool pictures(int w, int h) {
        for (Picture& p : src) if (!picture(w, h, &p)) return false;
        for (Picture& p : out) if (!picture(w, h, &p)) return false;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = VkDeviceSize(w) * h * 4; bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        vkCreateBuffer(dev, &bi, nullptr, &buffer);
        VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, buffer, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkAllocateMemory(dev, &ai, nullptr, &buffer_memory);
        vkBindBufferMemory(dev, buffer, buffer_memory, 0);
        return vkMapMemory(dev, buffer_memory, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void**>(&mapped)) == VK_SUCCESS;
    }
    void drop_pictures() {
        vkDeviceWaitIdle(dev);
        for (Picture* p : {&src[0], &src[1], &out[0], &out[1], &out[2]}) { vkDestroyImage(dev, p->image, nullptr); vkFreeMemory(dev, p->memory, nullptr); *p = {}; }
        vkDestroyBuffer(dev, buffer, nullptr); vkFreeMemory(dev, buffer_memory, nullptr);
    }
    int fd_of(const Picture& p) {
        VkMemoryGetFdInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
        gi.memory = p.memory; gi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
        int fd = -1;
        return vkGetMemoryFdKHR(dev, &gi, &fd) == VK_SUCCESS ? fd : -1;
    }

    void begin() {
        vkQueueWaitIdle(queue);
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cmd, &bi);
    }
    void barrier(VkImage image, VkImageLayout from, uint32_t a, uint32_t b) {
        VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        m.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; m.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        m.oldLayout = from; m.newLayout = VK_IMAGE_LAYOUT_GENERAL; m.srcQueueFamilyIndex = a; m.dstQueueFamilyIndex = b;
        m.image = image; m.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
    }
    void submit(VkSemaphore wait, VkSemaphore signal) {
        vkEndCommandBuffer(cmd);
        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        if (wait) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &wait; si.pWaitDstStageMask = &stage; }
        if (signal) { si.signalSemaphoreCount = 1; si.pSignalSemaphores = &signal; }
        si.commandBufferCount = 1; si.pCommandBuffers = &cmd;
        vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
    }
    // One real frame: source `i` gets a flat colour and is given to the helper, with the sync fd of that work.
    bool feed(int i, float r, float b) {
        begin();
        barrier(src[i].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED);
        const VkClearColorValue c{{r, 0.4f, b, 1}};
        const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, src[i].image, VK_IMAGE_LAYOUT_GENERAL, &c, 1, &all);
        barrier(src[i].image, VK_IMAGE_LAYOUT_GENERAL, family, VK_QUEUE_FAMILY_EXTERNAL);
        submit(VK_NULL_HANDLE, release);
        VkSemaphoreGetFdInfoKHR gi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
        gi.semaphore = release; gi.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
        if (vkGetSemaphoreFdKHR(dev, &gi, &g_release_fd) != VK_SUCCESS) return false;
        g_released++;
        return true;
    }
    // The first output's middle pixel, after the helper's sync fd. Flat (0.2, .4, 0.6) and (0.6, .4, 0.2) blend to about 102.
    void read_back(int w, int h) {
        VkImportSemaphoreFdInfoKHR im{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR};
        im.semaphore = ready; im.flags = VK_SEMAPHORE_IMPORT_TEMPORARY_BIT; im.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
        im.fd = g_ready_fd;
        const VkResult r = vkImportSemaphoreFdKHR(dev, &im);
        if (r != VK_SUCCESS) { say("  import of the helper's sync fd FAILED (%d)", r); return; }
        g_ready_fd = -1;
        begin();
        barrier(out[0].image, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_EXTERNAL, family);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
        vkCmdCopyImageToBuffer(cmd, out[0].image, VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &c);
        submit(ready, VK_NULL_HANDLE);
        vkQueueWaitIdle(queue);
        const uint8_t* px = mapped + (size_t(h / 2) * w + w / 2) * 4;
        say("  generated picture, middle pixel %u %u %u (expected about 102 102 102)", px[0], px[1], px[2]);
    }
    bool open_context(FgHost& host, int w, int h, int n_out, FgTune tune) {
        FgHandle s[2] = {fd_of(src[0]), fd_of(src[1])}, o[3];
        for (int i = 0; i < n_out; i++) o[i] = fd_of(out[i]);
        std::string err;
        const double t0 = now_ms();
        if (!host.open(w, h, s, o, n_out, ::open("/dev/null", O_RDONLY | O_CLOEXEC), &err, tune)) { say("  open %dx%d FAILED: %s", w, h, err.c_str()); return false; }
        say("  context %dx%d, %d out, flow %.2f opened in %.0f ms", w, h, n_out, tune.flow, now_ms() - t0);
        return true;
    }
    /// One batch of n generated pictures: ms from the request to the helper's sync fd signalling, -1 = failed.
    double batch(FgHost& host, unsigned& count, int n) {
        const int i = int(count % 2);
        if (!feed(i, i ? 0.6f : 0.2f, i ? 0.2f : 0.6f) || !signalled(g_release_fd, 1000)) return -1;
        float t[3];
        for (int k = 0; k < n; k++) t[k] = float(k + 1) / float(n + 1);
        const double t0 = now_ms();
        if (!host.schedule(t, count ? n : 0, 1.f / 60, 2000)) return -1;
        if (!signalled(g_ready_fd, 2000)) return -1;
        count++;
        return now_ms() - t0;
    }
};

void timing(Parent& p, FgHost& host, bool lsfg) {
    const int sizes[][2] = {{960, 544}, {1440, 816}, {1920, 1080}};
    const char* names[] = {"Quality", "Balanced", "Performance"};
    for (const auto& s : sizes) {
        if (!p.pictures(s[0], s[1])) { say("  pictures %dx%d FAILED", s[0], s[1]); return; }
        for (int q = 0; q < 3; q++)
            for (const int n : {1, 3}) {
                if (n == 3 && q != 1) continue;
                if (!p.open_context(host, s[0], s[1], n, fg_tune(lsfg, FgQuality(q), s[1]))) return;
                unsigned count = 0;
                std::vector<double> ms;
                for (int i = 0; i < 40; i++) {
                    const double m = p.batch(host, count, n);
                    if (m < 0) { say("  batch %d FAILED (host lost: %d)", i, host.lost()); return; }
                    if (i == 5 && s[0] == 960 && q == 1 && n == 1) p.read_back(s[0], s[1]);
                    else if (g_ready_fd >= 0) { close(g_ready_fd); g_ready_fd = -1; }
                    if (i >= 8) ms.push_back(m);
                    usleep(15000);   // about the game's pace
                }
                std::sort(ms.begin(), ms.end());
                say("RESULT %s %dx%d %s %dx: %.2f ms a batch (median; worst %.2f) = %.2f ms per generated picture", lsfg ? "LSFG" : "MAKO", s[0], s[1], names[q],
                    n + 1, ms[ms.size() / 2], ms.back(), ms[ms.size() / 2] / n);
                host.close_context();
            }
        p.drop_pictures();
    }
}

void to_back() {
#ifdef __ANDROID__
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    jclass c = env->GetObjectClass(activity);
    env->CallBooleanMethod(activity, env->GetMethodID(c, "moveTaskToBack", "(Z)Z"), JNI_TRUE);
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
#endif
}

// The app goes to the background for 30 s with a helper and a context open: does it live, answer, and can it be started again?
void background(Parent& p, FgHost& host, const std::string& program, const std::string& model) {
    say("-- background");
    if (!p.pictures(960, 544) || !p.open_context(host, 960, 544, 1, fg_tune(false, FgQuality::Balanced, 544))) return;
    unsigned count = 0;
    const double start = now_ms(CLOCK_BOOTTIME);
    double last = start, gap = 0;
    int ok = 0, failed = 0;
    for (int i = 0; now_ms(CLOCK_BOOTTIME) - start < 35000 && !host.lost(); i++) {
        if (i == 5) { say("  moving to the background now"); to_back(); }
        const double m = p.batch(host, count, 1), t = now_ms(CLOCK_BOOTTIME);
        gap = std::max(gap, t - last); last = t;
        m < 0 ? failed++ : ok++;
        if (g_ready_fd >= 0) { close(g_ready_fd); g_ready_fd = -1; }
        if (i % 5 == 0 || m < 0) say("  t %.0f s: batch %.2f ms", (t - start) / 1000, m);
        sleep(1);
    }
    say("RESULT background: %d batches answered, %d failed, longest gap %.1f s (1 s is normal), helper %s", ok, failed, gap / 1000, host.lost() ? "DIED" : "alive");
    std::string err;
    host.stop();
    const double t0 = now_ms();
    if (!host.start(program, model, p.gpu, &err)) { say("RESULT restart in the background FAILED: %s", err.c_str()); return; }
    say("RESULT restart in the background: helper up again in %.0f ms", now_ms() - t0);
    count = 0;
    if (p.open_context(host, 960, 544, 1, fg_tune(false, FgQuality::Balanced, 544))) say("  first batch after it: %.2f ms", p.batch(host, count, 1));
    host.stop();
    p.drop_pictures();
}

void pass(PFN_vkGetInstanceProcAddr gipa, const std::string& program, const std::string& model, const std::string& lsfg_program,
          const std::string& dll, bool have_model) {
    Parent p;
    if (!gipa || !p.open(gipa)) return;
    std::string err;
    FgHost host;
    for (const bool lsfg : {false, true}) {
        const std::string prog = lsfg ? lsfg_program : program, arg = lsfg ? dll : model;
        if (prog.empty()) continue;
        const double t0 = now_ms();
        if (!host.start(prog, arg, p.gpu, &err)) { say("RESULT %s helper start FAILED: %s", lsfg ? "LSFG" : "MAKO", err.c_str()); continue; }
        say("RESULT %s helper: started from the app's library folder, sees the game's GPU, %.0f ms", lsfg ? "LSFG" : "MAKO", now_ms() - t0);
        if (lsfg ? access(dll.c_str(), R_OK) == 0 : have_model) timing(p, host, lsfg);
        else say("  no %s: not timed", lsfg ? "Lossless.dll" : "model");
        host.stop();
    }
}

// Last, because Android may freeze an app that is in the background.
void background_pass(PFN_vkGetInstanceProcAddr gipa, const std::string& program, const std::string& model) {
    Parent p;
    FgHost host;
    std::string err;
    if (!gipa || !p.open(gipa)) return;
    if (host.start(program, model, p.gpu, &err)) background(p, host, program, model);
    else say("RESULT background: helper start FAILED: %s", err.c_str());
}

#ifdef __ANDROID__
bool wait_status(int seconds) {
    for (int i = 0; i < seconds * 10; i++) {
        const psp_gpu::Status s = psp_gpu::status();
        if (s.state == psp_gpu::Status::Done) return true;
        if (s.state == psp_gpu::Status::Error) { say("  %s", s.text.c_str()); return false; }
        usleep(100000);
    }
    return false;
}

// A Turnip driver: files/gpu_driver.zip when it was pushed, else the newest from the list the game offers.
bool get_driver(const std::string& files) {
    std::ifstream f(files + "/gpu_driver.zip", std::ios::binary);
    std::string err;
    if (f) {
        const std::vector<uint8_t> zip((std::istreambuf_iterator<char>(f)), {});
        if (!psp_gpu::install_bundled(zip, &err)) { say("  gpu_driver.zip: %s", err.c_str()); return false; }
    } else {
        psp_gpu::refresh();
        for (int i = 0; i < 300 && !psp_gpu::catalog_loaded(); i++) usleep(100000);
        std::vector<psp_gpu::Remote> list = psp_gpu::catalog();
        psp_gpu::curate(&list, psp_gpu::gpu_generation());
        if (list.empty()) { say("  no driver list (%s)", psp_gpu::status().text.c_str()); return false; }
        say("  downloading %s", list.front().name.c_str());
        psp_gpu::install(list.front());
        sleep(1);
        if (!wait_status(120)) return false;
    }
    const auto all = psp_gpu::installed();
    if (all.empty()) return false;
    say("  driver %s %s (%s)", all.back().name.c_str(), all.back().version.c_str(), all.back().library.c_str());
    setenv("PSPRECOMP_GPU_DRIVER", all.back().id.c_str(), 1);
    psp_gpu::clear_crash(all.back().id);
    return true;
}
#endif
}  // namespace

#ifdef __ANDROID__
int main(int, char**) {
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window* window = SDL_CreateWindow("fg probe", 0, 0, 640, 360, SDL_WINDOW_FULLSCREEN);
    SDL_DisableScreenSaver();
    const std::string files = SDL_AndroidGetExternalStoragePath(), inner = SDL_AndroidGetInternalStoragePath();
    g_out = std::fopen((files + "/fgprobe.txt").c_str(), "w");
    if (!g_out) return 1;
    dup2(fileno(g_out), 1); dup2(fileno(g_out), 2);   // the helpers inherit them: their messages land in the result file
    setenv("PSPRECOMP_FG_DATA", inner.c_str(), 1);
    setenv("PSPRECOMP_GPU_DRIVER_DIR", (inner + "/gpu_drivers").c_str(), 1);
    say("frame generation probe, Android API %d", SDL_GetAndroidSDKVersion());

    std::atomic<int> pct{0};
    std::string err;
    const bool have_model = psp_fg_installed() || psp_fg_install(&pct, &err);
    say("RESULT model download: %s", have_model ? "ok (hashes checked)" : err.c_str());

    std::string program, model;
    psp_fg_engine(&program, &model);
    const std::string lsfg = psp_fg_lsfg_program(), dll = files + "/Lossless.dll";
    say("== Turnip (adrenotools)");
    PFN_vkGetInstanceProcAddr turnip = nullptr;
    std::string turnip_env;
    if (get_driver(files)) {
        std::string why;
        void* gpa = psp_gpu::open_vulkan(&why);
        if (gpa) {
            psp_gpu::note_started();
            turnip = reinterpret_cast<PFN_vkGetInstanceProcAddr>(gpa);
            if (const char* e = std::getenv("PSPRECOMP_FG_VK_DRIVER")) turnip_env = e;
            pass(turnip, program, model, lsfg, dll, have_model);
        }
        else say("RESULT open through adrenotools FAILED: %s", why.c_str());
    }
    say("== the phone's own driver");
    unsetenv("PSPRECOMP_FG_VK_DRIVER");
    if (void* lib = dlopen("libvulkan.so", RTLD_NOW)) pass(reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr")), program, model, lsfg, dll, have_model);
    if (turnip && have_model) {
        say("== Turnip again, in the background");
        setenv("PSPRECOMP_FG_VK_DRIVER", turnip_env.c_str(), 1);
        background_pass(turnip, program, model);
    }
    say("DONE");
    std::fclose(g_out);
    SDL_DestroyWindow(window);
    SDL_Quit();
    _exit(0);
}
#else
int main(int argc, char** argv) {
    g_out = stdout;
    if (argc != 3) { say("usage: probe MAKO_HELPER MODEL_DIR"); return 2; }
    void* lib = dlopen("libvulkan.so.1", RTLD_NOW);
    if (lib) pass(reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr")), argv[1], argv[2], "", "", true);
    if (lib) background_pass(reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr")), argv[1], argv[2]);
    return 0;
}
#endif
