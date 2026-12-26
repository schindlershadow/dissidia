// GL-on-Vulkan layer core: frames in flight, command recording, barriers, render passes, pipelines, descriptors, draws.
#include "psp_spike.h"
#include "psp_env_hot.h"
#include "vkgl.h"
#include "vkgl_internal.h"
#include "vkgl_memfit.h"
#include "vkgl_record.h"
#ifdef PSPRECOMP_OPENXR
#include "psp_xr.h"
#include "psp_vr.h"
#endif
#include "../../include/psp_perfline.h"
#include "../../include/psp_post.h"
#include "psp_vk_rt.h"
#include "../../include/psp_rt.h"
#include <SDL.h>
#include <SDL_vulkan.h>
#include <algorithm>
#include <array>
#include <thread>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include <atomic>
#include <unordered_set>
#include <unordered_map>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <functional>
#include <mutex>

namespace vkgl {

using namespace pspvk;

// ------------------------------------------------------------------------------------------------------------------
// Globals
// ------------------------------------------------------------------------------------------------------------------

struct Frame {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer main = VK_NULL_HANDLE, upload = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> cbs;    // every command buffer allocated from `pool`; handed out again after each pool reset (never allocate per submission: they are not freed by a reset)
    size_t cb_next = 0;
    bool main_open = false, upload_open = false;
    VkFence fence = VK_NULL_HANDLE;
    bool fence_pending = false;
    VkSemaphore acquire_sem = VK_NULL_HANDLE;
    Buffer ubo, stage, idx;
    size_t ubo_off = 0, stage_off = 0, idx_off = 0;
    VkDescriptorSet set0 = VK_NULL_HANDLE;
    VkQueryPool pp = VK_NULL_HANDLE;     // PSPRECOMP_VK_PASSPROF: boundary stamps between render passes / other work
    std::vector<std::string> pp_labels;  // label of the segment that starts at each stamp
    VkQueryPool ts = VK_NULL_HANDLE;     // one timestamp pair per submission (kTsPairs)
    int ts_pairs = 0;                    // pairs written this frame
    bool ts_open = false;                // the current main command buffer has its begin stamp
    std::vector<VkDescriptorPool> pools;
    size_t pool_idx = 0;
    std::unordered_map<uint64_t, VkDescriptorSet> tex_sets;
    std::vector<std::function<void()>> deferred;
    int ab = -1;                         // PSPRECOMP_VK_AB: the state it was drawn in, -1 = not counted
    uint64_t end_serial = 0;             // last submission serial of the frame (valid once its fence is pending)
};

struct Globals {
    Context ctx;
    SDL_Window* window = nullptr;
    int vsync = 0;
    VkDevice dev = VK_NULL_HANDLE;
    VmaAllocator vma = nullptr;
    Frame frames[kFrames];
    std::vector<VkSemaphore> render_sems;   // one per swapchain image (a semaphore may still be in use by the presentation engine)
    int cur = 0;
    uint64_t serial = 1;                 // current submission serial
    uint64_t frame_epoch = 1;            // bumped at every frame_begin (swap)
    uint64_t completed_serial = 0;       // every submission up to this serial has finished on the GPU
    uint64_t next_gen = 1;
    // object tables
    std::vector<std::unique_ptr<Tex>> tex;
    std::vector<std::unique_ptr<Buffer>> buf;
    std::vector<std::unique_ptr<Fbo>> fbo;
    std::vector<std::unique_ptr<Rbo>> rbo;
    std::vector<std::unique_ptr<Vao>> vao;
    std::vector<std::unique_ptr<Sampler>> smp;
    std::vector<std::unique_ptr<Shader>> shd;
    std::vector<std::unique_ptr<Program>> prg;
    GLState st;
    // default framebuffer (FBO 0) = an offscreen image in GL orientation, flipped into the swapchain on swap
    Img fb0_color, fb0_depth;
    Fbo fb0;
    int fb0_w = 0, fb0_h = 0;
    // pipeline objects
    VkDescriptorSetLayout set0_layout = VK_NULL_HANDLE, set1_layout = VK_NULL_HANDLE;
    VkPipelineLayout pipe_layout = VK_NULL_HANDLE;
    VkDescriptorPool set0_pool = VK_NULL_HANDLE;
    VkPipelineCache pipe_cache = VK_NULL_HANDLE;
    std::unordered_map<PipeKey, VkPipeline, PipeKeyHash> pipelines;
    std::unordered_map<uint64_t, VkRenderPass> render_passes;
    // Pipeline warm-up (see "Pipeline cache" below): which formats a render pass has, the pipelines built ahead of play, and the list of pipelines the game has asked for
    std::unordered_map<VkRenderPass, std::array<VkFormat, 3>> rp_fmt;
    std::unordered_set<VkRenderPass> rate_passes;   // those with a shading rate image
    std::unordered_map<PipeKey, VkPipeline, PipeKeyHash> pre_pipes;
    std::unordered_set<std::string> rec_seen;
    std::vector<std::string> rec_new;
    std::vector<std::string> rec_loaded; // the records of earlier runs, one of each (pipe_cache_init)
    bool cache_loaded = false;           // the driver accepted a saved pipeline cache: the warm-up runs beside the game
    std::atomic<bool> cache_dirty{false}; // the warm-up built pipelines: save the cache even if play asks for nothing new
    std::thread warm_thread;             // background warm-up; pre_pipes is shared with it under pre_mutex
    std::mutex pre_mutex;
    std::atomic<bool> warm_stop{false};
    std::string pipe_tag;                // hex of the device's pipelineCacheUUID: names the pipeline cache and record files
    bool pipe_rec_on = true;
    std::unordered_map<uint64_t, VkSampler> samplers;
    VkFormat depth_fmt = VK_FORMAT_D32_SFLOAT_S8_UINT;
    Img dummy;                           // 1x1 white
    Img snap;                            // scratch copy of a render target a draw samples from (feedback)
    uint64_t feedback_draws = 0;
    uint64_t clears_folded = 0, passes = 0;   // glClear turned into a load op / render passes begun
    uint64_t joined_strips = 0, joined_draws = 0;   // join_segments
    uint64_t conflict_copies = 0, conflict_bytes = 0;   // buffer stores copied because a write overlapped unfinished reads
    double gpu_ms_sum = 0; uint64_t gpu_ms_n = 0;
    double dr_gpu_sum = 0; uint64_t dr_gpu_n = 0;                       // dynamic resolution's (core_take_gpu_ms)
    double ov_gpu_sum = 0; uint64_t ov_gpu_n = 0;                       // the overlay's own GPU-time window (core_take_perf)
    std::unordered_map<std::string, std::pair<double, uint64_t>> ov_pp;  // pass label -> (ms, count) for the overlay
    std::atomic<bool> want_prof{false};                                    // overlay on: record the per-pass profile
    bool passprof = false, passprof_env = false;
    std::unordered_map<std::string, std::pair<double, uint64_t>> pp_acc;   // label -> (ms, count) since the last stats line
    double t_submit = 0, t_draw = 0, t_wait = 0, t_upload = 0;   // CPU seconds spent in each since the last stats line
    uint64_t n_submit = 0;
    float ts_period = 1.0f;
    bool no_present = false;
    VkRenderPass xr_pass = VK_NULL_HANDLE; VkPipeline xr_pipe = VK_NULL_HANDLE;   // headset: draws a picture the right way up into the OpenXR image
    std::unordered_map<VkImage, std::pair<VkImageView, VkFramebuffer>> xr_targets[3];   // by psp_xr::Layer: its OpenXR images
    unsigned xr_hud_parts = 0;
    bool xr_panel = false;            // something was drawn on the panel (framebuffer 0) since the last present
    GLuint xr_scene = 0, xr_hud = 0;  // set_xr_scene, set_xr_hud
    bool xr_hud_keep = false;            // keep_xr_hud
    GLuint xr_mirror = 0, xr_hud_last = 0; unsigned xr_parts_last = 0;   // set_xr_mirror; the HUD of the last swap
    std::chrono::steady_clock::time_point xr_mirror_t{};
    int xr_mirror_slow = 0;           // mirror_present: pictures in a row that took too long
    float fov_at[2] = {};                // foveation: full sharpness up to the first, one colour per 2x2 pixels up to the second (tangent of the angle from the lens' middle), then per 4x4; 0 = off
    Img rate_map;                        // its shading rate image, for targets of rate_w x rate_h
    int rate_w = 0, rate_h = 0;
    bool fov_env = false, full_rate = false;   // PSPRECOMP_XR_FOVEATION is set; set_full_rate
    PFN_vkCreateRenderPass2KHR create_rp2 = nullptr;
    int ab_every = 0, ab = 1, ab_n = 0; std::string ab_what;  // PSPRECOMP_VK_AB
    double ab_gpu[2] = {}, ab_work[2] = {}; uint64_t ab_ng[2] = {}, ab_nw[2] = {};
    bool multi_draw = false;             // VK_EXT_multi_draw enabled
    PFN_vkCmdDrawMultiEXT cmd_draw_multi = nullptr;
    Buffer dummy_vb;                     // (0,0,0,1) for disabled attributes
    uint32_t ubo_align = 256;
    // current recording state
    bool pass_active = false;
    GLuint pass_fbo = 0;
    int pass_ncolor = 1;
    bool pass_has_depth = false;
    VkRenderPass pass_rp = VK_NULL_HANDLE;
    int pass_w = 0, pass_h = 0;
    VkPipeline bound_pipe = VK_NULL_HANDLE;
    int cache_vp[4] = {-1, -1, -1, -1}, cache_sc[4] = {-1, -1, -1, -1};
    double cache_dr[2] = {-1, -1};
    float cache_bc[4] = {-1, -1, -1, -1};
    int cache_st[3] = {-1, -1, -1};
    VkBuffer cache_vb[kMaxAttribs] = {};
    bool idx_bound = false;
    uint32_t cache_ubo_off = ~0u;
    VkDescriptorSet cache_set1 = VK_NULL_HANDLE;
    uint64_t draws = 0;
    int draws_since_submit = 0;
    PipeKey last_key; VkPipeline last_pipe = VK_NULL_HANDLE; bool last_key_valid = false;
    bool warned_feedback = false, warned_mask = false;
    bool validation = false;
    // ray-queried shadows (PSPRECOMP_VK_RT=1): one acceleration structure + descriptor set 2 per frame in flight
    bool rt_on = false;
    RtAccel rt[kFrames];
    VkDescriptorSetLayout set2_layout = VK_NULL_HANDLE;
    VkDescriptorPool set2_pool = VK_NULL_HANDLE;
    VkDescriptorSet rt_set[kFrames] = {};
    VkAccelerationStructureKHR rt_set_tlas[kFrames] = {};
    VkBuffer rt_set_cols[kFrames] = {}, rt_set_fx_cols[kFrames] = {};
    uint32_t rt_set_gen[kFrames] = {};   // RtAccel::generation() the descriptors were written for (a freed handle can come back with the same value)
    bool rt_ready[kFrames] = {};
};
static constexpr int kTsPairs = 64;
static bool g_narrow_sync = false;   // PSPRECOMP_VK_SYNC=narrow: barriers/dependencies limited to the stages the renderer really uses
#ifdef __ANDROID__
static int kSubmitEvery = 1 << 30;   // tiled GPUs: one render pass per target and frame; submit at the sync points only
#else
static int kSubmitEvery = 400;
#endif   // PSPRECOMP_VK_SUBMIT_EVERY (draws); 0 = only at swap/sync points
Globals* G = nullptr;
static Globals& g() { return *G; }
GLState& st() { return G->st; }

static void vkcheck(VkResult r, const char* what) {
    if (r != VK_SUCCESS) std::fprintf(stderr, "[VKGL] %s failed (VkResult %d)\n", what, (int)r);
}

bool PipeKey::operator==(const PipeKey& o) const { return std::memcmp(this, &o, sizeof(PipeKey)) == 0; }
size_t PipeKeyHash::operator()(const PipeKey& k) const {
    static_assert(sizeof(PipeKey) % 8 == 0, "PipeKey is hashed in 8-byte words");
    const uint64_t* p = (const uint64_t*)&k;
    uint64_t h = 0x9E3779B97F4A7C15ull;
    for (size_t i = 0; i < sizeof(PipeKey) / 8; i++) { h ^= p[i] + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); h *= 0xFF51AFD7ED558CCDull; }
    return (size_t)(h ^ (h >> 32));
}

// ------------------------------------------------------------------------------------------------------------------
// Frames, command buffers, deferred destruction
// ------------------------------------------------------------------------------------------------------------------

static Frame& fr() { return G->frames[G->cur]; }
// The draws of a pass are recorded by a helper thread (vkgl_record.h): the driver's part of a draw was a seventh of the render thread's time on the
// Quest 3. Anything else that needs a command buffer (main_cb, upload_cb, main_now) first has the draws before it finished.
// PSPRECOMP_VK_HELPER=0/1: off / on (default: on Android, where cores are slow and drivers do this work in the caller's thread).
static Recorder* rec() {
    static Recorder* const r = [] {
        const char* e = ENV_HOT("PSPRECOMP_VK_HELPER");
#ifdef __ANDROID__
        const bool on = !e || e[0] != '0';
#else
        const bool on = e && e[0] && e[0] != '0';
#endif
        if (!on) return static_cast<Recorder*>(nullptr);
        return new Recorder(true);   // (never freed: idle once the last frame is submitted)
    }();
    return r;
}
static void rec_drain() { if (Recorder* r = rec()) r->drain(); }
template <class F> static void cmd(F f, const void* extra = nullptr, size_t n = 0) { if (Recorder* r = rec()) r->put(f, extra, n); else f(extra); }
static VkCommandBuffer main_now() { rec_drain(); return fr().main; }
static constexpr int kPpMax = 256;
// Per-pass GPU profile: a stamp outside render passes whenever the kind of work changes; the time up to the next stamp is
// charged to `label`. Only with PSPRECOMP_VK_PASSPROF=1.
static void pp_mark(VkCommandBuffer cb, const std::string& label) {
    Frame& f = fr();
    if (!f.pp || !g().passprof || (int)f.pp_labels.size() >= kPpMax) return;
    if (!f.pp_labels.empty() && f.pp_labels.back() == label && label == "other") return;
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, f.pp, (uint32_t)f.pp_labels.size());
    f.pp_labels.push_back(label);
}
// CPU timers for the [VKGL] line. Off unless asked for (PSPRECOMP_VK_CPU_TIMES=1, the pass profiler or the performance overlay):
// one per draw was two clock reads x ~3,400 draws a frame, 20% of the RP6 render thread (simpleperf: __kernel_clock_gettime).
static const bool g_cpu_times_env = ENV_HOT("PSPRECOMP_VK_CPU_TIMES") != nullptr;
struct Tmr {
    double* acc; std::chrono::steady_clock::time_point t0;
    explicit Tmr(double* a) : acc(g_cpu_times_env || g().passprof ? a : nullptr) { if (acc) t0 = std::chrono::steady_clock::now(); }
    ~Tmr() { if (acc) *acc += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
};

static void defer(std::function<void()> f) { fr().deferred.push_back(std::move(f)); }

static VkCommandBuffer new_cb(Frame& f) {
    VkCommandBuffer cb;
    if (f.cb_next < f.cbs.size()) cb = f.cbs[f.cb_next++];
    else {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = f.pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
        vkAllocateCommandBuffers(g().dev, &ai, &cb);
        f.cbs.push_back(cb); f.cb_next = f.cbs.size();
    }
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
    return cb;
}
static bool g_untimed = false;   // the next main command buffer gets no GPU time stamps
static VkCommandBuffer main_cb() {
    rec_drain();
    Frame& f = fr();
    if (!f.main_open) {
        f.main = new_cb(f);
        f.main_open = true;
        if (f.pp && g().passprof && f.pp_labels.empty()) { vkCmdResetQueryPool(f.main, f.pp, 0, kPpMax); pp_mark(f.main, "other"); }
        if (f.ts && f.ts_pairs < kTsPairs && !g_untimed) {
            vkCmdResetQueryPool(f.main, f.ts, (uint32_t)f.ts_pairs * 2, 2);
            vkCmdWriteTimestamp(f.main, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, f.ts, (uint32_t)f.ts_pairs * 2);
            f.ts_open = true;
        }
    }
    return f.main;
}
static VkCommandBuffer upload_cb() { rec_drain(); /* (one command pool) */ Frame& f = fr(); if (!f.upload_open) { f.upload = new_cb(f); f.upload_open = true; } return f.upload; }

static void destroy_buffer_now(Buffer& b) {
    if (b.buf) vmaDestroyBuffer(g().vma, b.buf, b.alloc);
    b = Buffer{};
}
// Dynamic resolution (core_keep_images): getting memory for a large render target can take the driver over 10 ms, a visible hitch
// at every scale switch. So while it is on, the memory of deleted render targets is kept and new ones of any size are placed in
// it. Only targets the GPU is done with get here. Oldest first; over the limit they go.
static bool g_keep_images = false;
static std::vector<VmaAllocation> g_kept;
static constexpr VkDeviceSize kKeepBytes = VkDeviceSize(1024) << 20;
static VkDeviceSize alloc_size(VmaAllocation a) { VmaAllocationInfo i{}; vmaGetAllocationInfo(g().vma, a, &i); return i.size; }
static void free_img(Img& im);
static void destroy_img_now(Img& im) {
    if (g_keep_images && im.shared_mem && im.alloc) {
        g_kept.push_back(im.alloc);
        im.alloc = nullptr;   // free_img leaves the memory alone
        VkDeviceSize sum = 0;
        for (VmaAllocation k : g_kept) sum += alloc_size(k);
        while (sum > kKeepBytes) { sum -= alloc_size(g_kept.front()); vmaFreeMemory(g().vma, g_kept.front()); g_kept.erase(g_kept.begin()); }
    }
    free_img(im);
}
void core_keep_images(bool on) {
    g_keep_images = on;
    if (!on) { for (VmaAllocation k : g_kept) vmaFreeMemory(g().vma, k); g_kept.clear(); }
}
// A render target in the smallest kept memory that fits (a tiny one does not take a huge block), else in new memory with a quarter to spare (one 0.1x step up needs up to
// 21 % more). False: nothing made, the caller takes the normal way.
static bool create_shared_img(const VkImageCreateInfo& ii, Img& n) {
    if (vkCreateImage(g().dev, &ii, nullptr, &n.image) != VK_SUCCESS) { n.image = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements rq{};
    vkGetImageMemoryRequirements(g().dev, n.image, &rq);
    std::vector<VkglKept> kept;
    for (VmaAllocation k : g_kept) {
        VmaAllocationInfo a{};
        vmaGetAllocationInfo(g().vma, k, &a);
        kept.push_back({a.size, a.offset, a.memoryType});
    }
    const int best = vkgl_best_fit(kept, rq.size, rq.alignment, rq.memoryTypeBits);
    if (best >= 0) { n.alloc = g_kept[size_t(best)]; g_kept.erase(g_kept.begin() + best); }
    else {
        rq.size += rq.size / 4;
        VmaAllocationCreateInfo ai{}; ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
        if (vmaAllocateMemory(g().vma, &rq, &ai, &n.alloc, nullptr) != VK_SUCCESS) n.alloc = nullptr;
    }
    if (n.alloc && vmaBindImageMemory(g().vma, n.alloc, n.image) == VK_SUCCESS) { n.shared_mem = true; return true; }
    vmaDestroyImage(g().vma, n.image, n.alloc);
    n = Img{};
    return false;
}
static void free_img(Img& im) {
    if (im.att_view && im.att_view != im.view) vkDestroyImageView(g().dev, im.att_view, nullptr);
    if (im.view) vkDestroyImageView(g().dev, im.view, nullptr);
    if (im.image) vmaDestroyImage(g().vma, im.image, im.alloc);
    im = Img{};
}
static void defer_destroy(Img im) { if (im.valid()) defer([im]() mutable { destroy_img_now(im); }); }
static void defer_destroy(Buffer b) { if (b.buf) defer([b]() mutable { destroy_buffer_now(b); }); }
// Large stores the GPU is done with, for the next glBufferData of that size (the vertex ring's wrap): new memory for one can take the driver milliseconds.
static std::vector<Buffer> g_spare_bufs;
constexpr size_t kSpareBytes = size_t(1) << 20, kSpareBufs = 4;
static void defer_spare(Buffer b) {
    if (b.size < kSpareBytes) { defer_destroy(b); return; }
    defer([b]() mutable {
        if (g_spare_bufs.size() >= kSpareBufs) { destroy_buffer_now(g_spare_bufs.front()); g_spare_bufs.erase(g_spare_bufs.begin()); }
        Buffer n; n.buf = b.buf; n.alloc = b.alloc; n.map = b.map; n.size = b.size;
        g_spare_bufs.push_back(n);
    });
}
static bool take_spare(Buffer& b, size_t size) {
    for (size_t i = 0; i < g_spare_bufs.size(); i++) if (g_spare_bufs[i].size == size) { b = g_spare_bufs[i]; g_spare_bufs.erase(g_spare_bufs.begin() + long(i)); return true; }
    return false;
}

// The memory types for what the CPU writes each frame. On a graphics card without resizable BAR the CPU reaches only a window of 256 MB of its memory, shared by all programs:
// once that is full, writes there crawl (a list took 60-300 ms instead of 3). Plain memory then. 0 = any type. PSPRECOMP_VK_SMALLBAR_OLD=1: the window, as before.
static uint32_t write_types() {
    static VkPhysicalDevice seen = VK_NULL_HANDLE; static uint32_t bits = 0;
    const VkPhysicalDevice dev = g().ctx.physical();
    if (dev != seen) {
        seen = dev;
        VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(dev, &p);
        VkPhysicalDeviceMemoryProperties m; vkGetPhysicalDeviceMemoryProperties(dev, &m);
        uint32_t plain = 0; VkDeviceSize window = 0;
        for (uint32_t i = 0; i < m.memoryTypeCount; i++) {
            const VkMemoryPropertyFlags f = m.memoryTypes[i].propertyFlags;
            if (!(f & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) continue;
            if (f & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) window = std::max(window, m.memoryHeaps[m.memoryTypes[i].heapIndex].size);
            else plain |= 1u << i;
        }
        const bool small = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && window && window <= (VkDeviceSize(256) << 20) && plain && !ENV_HOT("PSPRECOMP_VK_SMALLBAR_OLD");
        if (window) std::fprintf(stderr, "[VK] the CPU reaches %llu MB of the card's memory: vertices and uploads in %s\n", (unsigned long long)(window >> 20), small ? "plain memory" : "that");
        bits = small ? plain : 0u;
    }
    return bits;
}

static bool alloc_buffer(Buffer& b, size_t size, VkBufferUsageFlags usage, bool cpu_read = false) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size ? size : 16; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = cpu_read ? VMA_MEMORY_USAGE_GPU_TO_CPU : VMA_MEMORY_USAGE_CPU_TO_GPU;
    if (!cpu_read) ai.memoryTypeBits = write_types();
    ai.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(g().vma, &bi, &ai, &b.buf, &b.alloc, &info) != VK_SUCCESS) { b = Buffer{}; return false; }
    b.map = info.pMappedData; b.size = bi.size;
    return true;
}

static void frame_begin(int i) {
    Frame& f = g().frames[i];
    g().frame_epoch++;
    if (f.fence_pending) {
        Tmr tw(&g().t_wait);
        psp_perfline::RtScope pf_fence(psp_perfline::RT_FENCE);
        vkWaitForFences(g().dev, 1, &f.fence, VK_TRUE, UINT64_MAX);
        vkResetFences(g().dev, 1, &f.fence);
        if (f.end_serial > g().completed_serial) g().completed_serial = f.end_serial;
        f.fence_pending = false;
    }
    if (f.ts && f.ts_pairs > 0) {
        uint64_t t[kTsPairs * 2];
        if (vkGetQueryPoolResults(g().dev, f.ts, 0, (uint32_t)f.ts_pairs * 2, sizeof t, t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            double ns = 0;
            for (int i = 0; i < f.ts_pairs; i++) if (t[i * 2 + 1] >= t[i * 2]) ns += (double)(t[i * 2 + 1] - t[i * 2]);
            g().gpu_ms_sum += ns * g().ts_period * 1e-6;
            g().gpu_ms_n++;
            g().ov_gpu_sum += ns * g().ts_period * 1e-6;
            g().ov_gpu_n++;
            g().dr_gpu_sum += ns * g().ts_period * 1e-6;
            g().dr_gpu_n++;
            if (f.ab >= 0) { g().ab_gpu[f.ab] += ns * g().ts_period * 1e-6; g().ab_ng[f.ab]++; }
        }
    }
    if (f.pp && f.pp_labels.size() > 1) {
        uint64_t t[kPpMax];
        const uint32_t n = (uint32_t)f.pp_labels.size();
        if (vkGetQueryPoolResults(g().dev, f.pp, 0, n, sizeof(uint64_t) * n, t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            for (uint32_t i = 0; i + 1 < n; i++) if (t[i + 1] >= t[i]) {
                const double ms = (double)(t[i + 1] - t[i]) * g().ts_period * 1e-6;
                auto& a = g().pp_acc[f.pp_labels[i]]; a.first += ms; a.second++;
                auto& o = g().ov_pp[f.pp_labels[i]]; o.first += ms; o.second++;
            }
    }
    f.pp_labels.clear();
    g().passprof = g().passprof_env || g().want_prof.load(std::memory_order_relaxed);
    if (!g().passprof) g().ov_pp.clear();
    f.ts_pairs = 0; f.ts_open = false;
    vkResetCommandPool(g().dev, f.pool, 0);
    f.cb_next = 0;
    f.main_open = f.upload_open = false;
    for (auto& d : f.deferred) d();
    f.deferred.clear();
    for (auto p : f.pools) vkResetDescriptorPool(g().dev, p, 0);
    f.pool_idx = 0;
    f.tex_sets.clear();
    f.ubo_off = f.stage_off = f.idx_off = 0;
}

// Submit everything recorded so far. wait: block until the GPU is done with it.
static void submit_now(VkSemaphore wait_sem, VkPipelineStageFlags wait_stage, VkSemaphore signal, VkFence fence_in, bool wait);
static const char* g_end_reason = "?";
static void end_pass();

static void submit_now(VkSemaphore wait_sem, VkPipelineStageFlags wait_stage, VkSemaphore signal, VkFence fence_in, bool wait) {
    g_end_reason = "submit"; end_pass(); rec_drain();
    if (fr().main_open && g().passprof) pp_mark(fr().main, "other");
    Tmr tm(&g().t_submit); g().n_submit++;
    psp_perfline::RtScope pf_submit(psp_perfline::RT_SUBMIT);
    Frame& f = fr();
    VkCommandBuffer cbs[2]; uint32_t n = 0;
    if (f.upload_open) { vkEndCommandBuffer(f.upload); cbs[n++] = f.upload; f.upload_open = false; }
    if (f.main_open) {
        if (f.ts_open) { vkCmdWriteTimestamp(f.main, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, f.ts, (uint32_t)f.ts_pairs * 2 + 1); f.ts_pairs++; f.ts_open = false; }
        vkEndCommandBuffer(f.main); cbs[n++] = f.main; f.main_open = false;
    }
    VkFence fence = fence_in;
    VkFence temp = VK_NULL_HANDLE;
    if (wait && !fence) { VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; vkCreateFence(g().dev, &fi, nullptr, &temp); fence = temp; }
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = n; si.pCommandBuffers = cbs;
    if (wait_sem) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &wait_sem; si.pWaitDstStageMask = &wait_stage; }
    if (signal) { si.signalSemaphoreCount = 1; si.pSignalSemaphores = &signal; }
    if (n || wait_sem || signal || fence) vkcheck(vkQueueSubmit(g().ctx.queue(), 1, &si, fence), "vkQueueSubmit");
    g().serial++;
    g().bound_pipe = VK_NULL_HANDLE;
    g().draws_since_submit = 0;
    if (temp) { vkWaitForFences(g().dev, 1, &temp, VK_TRUE, UINT64_MAX); vkDestroyFence(g().dev, temp, nullptr); }
}

void flush() { submit_now(VK_NULL_HANDLE, 0, VK_NULL_HANDLE, VK_NULL_HANDLE, false); }
void finish() { mirror_run(); submit_now(VK_NULL_HANDLE, 0, VK_NULL_HANDLE, VK_NULL_HANDLE, true); g().completed_serial = g().serial - 1; }

// ------------------------------------------------------------------------------------------------------------------
// Formats
// ------------------------------------------------------------------------------------------------------------------

bool fmt_for_internal(GLenum ifmt, FmtInfo* o) {
    switch (ifmt) {
    case GL_RGBA8: case GL_RGBA: case GL_RGB8: case GL_RGB: *o = {VK_FORMAT_R8G8B8A8_UNORM, 4, false}; return true;
    case GL_R8: case GL_RED: *o = {VK_FORMAT_R8_UNORM, 1, false}; return true;
    case GL_RG8: case GL_RG: *o = {VK_FORMAT_R8G8_UNORM, 2, false}; return true;
    case GL_RGBA16F: *o = {VK_FORMAT_R16G16B16A16_SFLOAT, 8, false}; return true;
    case GL_R11F_G11F_B10F: *o = {VK_FORMAT_B10G11R11_UFLOAT_PACK32, 4, false}; return true;
    case GL_RGBA32F: *o = {VK_FORMAT_R32G32B32A32_SFLOAT, 16, false}; return true;
    case GL_R16F: *o = {VK_FORMAT_R16_SFLOAT, 2, false}; return true;
    case GL_RG16F: *o = {VK_FORMAT_R16G16_SFLOAT, 4, false}; return true;
    case GL_R32F: *o = {VK_FORMAT_R32_SFLOAT, 4, false}; return true;
    case GL_DEPTH24_STENCIL8: case GL_DEPTH_STENCIL: *o = {g().depth_fmt, 4, true}; return true;
    default: return false;
    }
}

static int src_bpp(GLenum fmt, GLenum type) {
    int comps = fmt == GL_RGBA || fmt == GL_BGRA ? 4 : fmt == GL_RGB ? 3 : fmt == GL_RG ? 2 : 1;
    switch (type) {
    case GL_UNSIGNED_BYTE: return comps;
    case GL_UNSIGNED_SHORT: case GL_HALF_FLOAT: return comps * 2;
    case GL_FLOAT: return comps * 4;
    case GL_UNSIGNED_INT_8_8_8_8_REV: return 4;
    default: return comps;
    }
}

// ------------------------------------------------------------------------------------------------------------------
// Barriers and images
// ------------------------------------------------------------------------------------------------------------------

static void barrier(VkCommandBuffer cb, Img& im, VkImageLayout nl) {
    if (im.layout == nl) return;
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = im.layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : (VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = im.layout; b.newLayout = nl;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im.image;
    b.subresourceRange = {im.aspect, 0, (uint32_t)im.levels, 0, 1};
    VkPipelineStageFlags ss = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, ds = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    if (g_narrow_sync) {
        ss = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        ds = ss;
        b.srcAccessMask = im.layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : (VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    }
    vkCmdPipelineBarrier(cb, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    im.layout = nl;
}

static bool create_img(Img& im, VkFormat fmt, int w, int h, int levels, VkImageUsageFlags usage, VkImageAspectFlags aspect, bool target = false) {
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt; ii.extent = {(uint32_t)w, (uint32_t)h, 1};
    ii.mipLevels = (uint32_t)levels; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage; ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo ai{}; ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    Img n;
    // AMD's Windows driver prefers a memory block of its own for every image that can be a render target (all of ours can),
    // and VMA follows it: 4047 blocks in a match, at the driver's limit of 4096, and new textures failed (white). Small
    // images share blocks; the big ones (screen-size targets) keep what the driver prefers.
    static const bool own_old = std::getenv("PSPRECOMP_VK_OWNBLOCK_OLD") != nullptr;
    static const bool test_own = std::getenv("PSPRECOMP_VK_TEST_OWNBLOCK") != nullptr;   // test aid: as if this driver preferred it too
    if (!(target && g_keep_images && create_shared_img(ii, n))) {
        VkResult r = vkCreateImage(g().dev, &ii, nullptr, &n.image);
        if (r == VK_SUCCESS) {
            VkMemoryRequirements mr; vkGetImageMemoryRequirements(g().dev, n.image, &mr);
            if (!own_old && mr.size < (16u << 20)) r = vmaAllocateMemory(g().vma, &mr, &ai, &n.alloc, nullptr);
            else { if (test_own) ai.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT; r = vmaAllocateMemoryForImage(g().vma, n.image, &ai, &n.alloc, nullptr); }
            if (r == VK_SUCCESS) r = vmaBindImageMemory(g().vma, n.alloc, n.image);
            if (r != VK_SUCCESS) vmaDestroyImage(g().vma, n.image, n.alloc);
        }
        if (r != VK_SUCCESS) { std::fprintf(stderr, "[VKGL] image %dx%d fmt %d failed (%d)\n", w, h, (int)fmt, (int)r); return false; }
    }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = n.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    const bool ds = (aspect & VK_IMAGE_ASPECT_DEPTH_BIT) != 0;
    vi.subresourceRange = {ds ? VK_IMAGE_ASPECT_DEPTH_BIT : aspect, 0, (uint32_t)levels, 0, 1};   // sampling view: depth only for D/S images
    if (vkCreateImageView(g().dev, &vi, nullptr, &n.view) != VK_SUCCESS) { vmaDestroyImage(g().vma, n.image, n.alloc); return false; }
    n.att_view = n.view;
    if (levels > 1 || ds) {
        vi.subresourceRange = {aspect, 0, 1, 0, 1};
        if (vkCreateImageView(g().dev, &vi, nullptr, &n.att_view) != VK_SUCCESS) n.att_view = n.view;
    }
    n.fmt = fmt; n.w = w; n.h = h; n.levels = levels; n.aspect = aspect; n.gen = g().next_gen++;
    im = n;
    return true;
}

static int mip_count(int w, int h) { int n = 1; while ((w | h) > 1) { w = std::max(1, w >> 1); h = std::max(1, h >> 1); n++; } return n; }

// ------------------------------------------------------------------------------------------------------------------
// Object tables
// ------------------------------------------------------------------------------------------------------------------

template <class T> static GLuint gen_obj(std::vector<std::unique_ptr<T>>& v) {
    if (v.empty()) v.emplace_back(nullptr);
    v.emplace_back(new T());
    return (GLuint)v.size() - 1;
}
template <class T> static T* get_obj(std::vector<std::unique_ptr<T>>& v, GLuint id) { return id > 0 && id < v.size() ? v[id].get() : nullptr; }

GLuint obj_gen_tex() { return gen_obj(g().tex); }
static std::unordered_map<void*, size_t> g_site_made;   // textures made per caller since the last [VKMEM] line (the churn)
void obj_tex_site(GLuint id, void* site) { if (Tex* t = get_obj(g().tex, id)) t->site = site; g_site_made[site]++; }
GLuint obj_gen_buf() { return gen_obj(g().buf); }
GLuint obj_gen_fbo() { return gen_obj(g().fbo); }
GLuint obj_gen_rbo() { return gen_obj(g().rbo); }
GLuint obj_gen_vao() { return gen_obj(g().vao); }
GLuint obj_gen_sampler() { return gen_obj(g().smp); }
GLuint obj_gen_shader(GLenum type) { GLuint id = gen_obj(g().shd); g().shd[id]->type = type; return id; }
GLuint obj_gen_program() { return gen_obj(g().prg); }
Tex* get_tex(GLuint i) { return get_obj(g().tex, i); }
Buffer* get_buf(GLuint i) { return get_obj(g().buf, i); }
Fbo* get_fbo(GLuint i) { return get_obj(g().fbo, i); }
Rbo* get_rbo(GLuint i) { return get_obj(g().rbo, i); }
Vao* get_vao(GLuint i) { return get_obj(g().vao, i); }
Sampler* get_sampler(GLuint i) { return get_obj(g().smp, i); }
Shader* get_shader(GLuint i) { return get_obj(g().shd, i); }
Program* get_prog(GLuint i) { return get_obj(g().prg, i); }

void del_tex(GLuint id) { if (Tex* t = get_tex(id)) { defer_destroy(t->img); g().tex[id].reset(); } }
void del_buf(GLuint id) { if (Buffer* b = get_buf(id)) { defer_destroy(*b); g().buf[id].reset(); } }
void del_rbo(GLuint id) { if (Rbo* r = get_rbo(id)) { defer_destroy(r->img); g().rbo[id].reset(); } }
void del_fbo(GLuint id) {
    if (Fbo* f = get_fbo(id)) {
        if (f->fb) { VkFramebuffer fb = f->fb; defer([fb]() { vkDestroyFramebuffer(G->dev, fb, nullptr); }); }
        if (f->fb_nd) { VkFramebuffer fb = f->fb_nd; defer([fb]() { vkDestroyFramebuffer(G->dev, fb, nullptr); }); }
        g().fbo[id].reset();
    }
}
void del_vao(GLuint id) { if (get_vao(id)) g().vao[id].reset(); }
void del_sampler(GLuint id) { if (get_sampler(id)) g().smp[id].reset(); }
void del_shader(GLuint id) { if (get_shader(id)) g().shd[id].reset(); }
void del_prog(GLuint id) {
    if (Program* p = get_prog(id)) {
        VkShaderModule vs = p->vs, fs = p->fs, sh = p->fs_shared;
        defer([vs, fs, sh]() { if (sh) vkDestroyShaderModule(G->dev, sh, nullptr); if (vs) vkDestroyShaderModule(G->dev, vs, nullptr); if (fs) vkDestroyShaderModule(G->dev, fs, nullptr); });
        g().prg[id].reset();
    }
}

// ------------------------------------------------------------------------------------------------------------------
// Buffers
// ------------------------------------------------------------------------------------------------------------------

static const VkBufferUsageFlags kBufUsage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

// glBufferData: always a fresh store (that is also GL's orphaning); the old one lives until the GPU is done with it.
void buf_data(GLuint id, size_t size, const void* data) {
    Buffer* b = get_buf(id);
    if (!b) return;
    Buffer old = *b;
    Buffer nb;
    if (!take_spare(nb, size) && !alloc_buffer(nb, size, kBufUsage)) { std::fprintf(stderr, "[VKGL] buffer %zu bytes failed\n", size); return; }
    if (data) std::memcpy(nb.map, data, size);
    *b = nb;
    defer_spare(old);
}
// Make [off, off+len) of the store safe to write: if recorded-but-unfinished draws read an overlapping range, move the buffer
// to a fresh copy (the old store lives on until the GPU is done with it).
static uint64_t g_mirror_epoch = 1;   // counts the runs of noted draws (mirror_run)
static bool buf_busy(const Buffer& b) { return b.read_serial > g().completed_serial; }
static void note_read(Buffer& b, size_t lo, size_t hi) {   // the draw being recorded reads [lo, hi)
    if (!buf_busy(b) || b.read_hi <= b.read_lo) { b.read_lo = lo; b.read_hi = hi; }
    else { b.read_lo = std::min(b.read_lo, lo); b.read_hi = std::max(b.read_hi, hi); }
    b.read_serial = g().serial;
}
static void make_writable(Buffer& b, size_t off, size_t len) {
    const bool noted = b.mirror_epoch == g_mirror_epoch && off < b.note_hi && off + len > b.note_lo;
    if (noted || (b.read_hi > b.read_lo && buf_busy(b) && off < b.read_hi && off + len > b.read_lo)) {
        Buffer nb;
        if (!alloc_buffer(nb, b.size, kBufUsage)) return;
        g().conflict_copies++; g().conflict_bytes += b.size;
        std::memcpy(nb.map, b.map, b.size);
        defer_destroy(b);
        b = nb;
    } else if (!buf_busy(b)) {
        b.read_lo = b.read_hi = 0;
    }
}
void buf_subdata(GLuint id, size_t off, size_t size, const void* data) {
    Buffer* b = get_buf(id);
    if (!b || !b->map || off + size > b->size) return;
    make_writable(*b, off, size);
    std::memcpy((char*)b->map + off, data, size);
}
void* buf_map(GLuint id, size_t off, size_t len) {
    Buffer* b = get_buf(id);
    if (!b || !b->map) return nullptr;
    make_writable(*b, off, len ? len : b->size - off);
    return (char*)b->map + off;
}

// ------------------------------------------------------------------------------------------------------------------
// Textures
// ------------------------------------------------------------------------------------------------------------------

static const VkImageUsageFlags kTexUsage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

// A staging allocation: either from the frame ring or a one-off buffer freed when the frame retires.
static void* stage_alloc(size_t n, VkBuffer* buf, size_t* off) {
    Frame& f = fr();
    constexpr size_t kRing = 64u << 20;
    if (!f.stage.buf) alloc_buffer(f.stage, kRing, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    size_t a = (f.stage_off + 15) & ~size_t(15);
    if (f.stage.buf && a + n <= f.stage.size) { *buf = f.stage.buf; *off = a; f.stage_off = a + n; return (char*)f.stage.map + a; }
    Buffer one;
    if (!alloc_buffer(one, n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) return nullptr;
    *buf = one.buf; *off = 0;
    void* p = one.map;
    defer_destroy(one);
    return p;
}

static void convert_rows(uint8_t* dst, int dst_bpp, const uint8_t* src, GLenum fmt, GLenum type, int w, int h, int row_len, int align) {
    const int sbpp = src_bpp(fmt, type);
    const size_t stride = (((size_t)(row_len ? row_len : w) * sbpp + align - 1) / align) * align;
    for (int y = 0; y < h; y++) {
        const uint8_t* s = src + y * stride;
        uint8_t* d = dst + (size_t)y * w * dst_bpp;
        if (fmt == GL_BGRA && type == GL_UNSIGNED_BYTE && dst_bpp == 4) {
            for (int x = 0; x < w; x++) { d[x*4+0] = s[x*4+2]; d[x*4+1] = s[x*4+1]; d[x*4+2] = s[x*4+0]; d[x*4+3] = s[x*4+3]; }
        } else if (fmt == GL_RGB && type == GL_UNSIGNED_BYTE && dst_bpp == 4) {
            for (int x = 0; x < w; x++) { d[x*4+0] = s[x*3+0]; d[x*4+1] = s[x*3+1]; d[x*4+2] = s[x*3+2]; d[x*4+3] = 255; }
        } else if (sbpp == dst_bpp) {
            std::memcpy(d, s, (size_t)w * dst_bpp);
        } else {
            std::memset(d, 0, (size_t)w * dst_bpp);
        }
    }
}

// Record a region upload into `cb` (the image must be in TRANSFER_DST).
static void copy_region(VkCommandBuffer cb, Img& im, int level, int x, int y, int w, int h, VkBuffer sb, size_t so) {
    VkBufferImageCopy rg{};
    rg.bufferOffset = so; rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)level, 0, 1};
    rg.imageOffset = {x, y, 0}; rg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(cb, sb, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
}

static void upload_region(Tex& t, int level, int x, int y, int w, int h, GLenum fmt, GLenum type, const void* data) {
    Tmr tup(&G->t_upload);
    Img& im = t.img;
    FmtInfo fi{}; fmt_for_internal(t.ifmt, &fi);
    const size_t bytes = (size_t)w * h * fi.bpp;
    VkBuffer sb; size_t so;
    uint8_t* p = (uint8_t*)stage_alloc(bytes, &sb, &so);
    if (!p) return;
    convert_rows(p, fi.bpp, (const uint8_t*)data, fmt, type, w, h, st().unpack_row, st().unpack_align);
    // Not used by the commands recorded so far -> the upload can run before them (no render pass break).
    const bool early = im.used_serial != g().serial;
    if (!early) { g_end_reason = "tex-upload"; end_pass(); }
    VkCommandBuffer cb = early ? upload_cb() : main_cb();
    barrier(cb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    copy_region(cb, im, level, x, y, w, h, sb, so);
    barrier(cb, im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!early) im.used_serial = g().serial;
    if (level + 1 > im.valid_levels) im.valid_levels = level + 1;
}

void tex_image(GLuint id, int level, GLenum ifmt, int w, int h, GLenum fmt, GLenum type, const void* data) {
    Tex* t = get_tex(id);
    if (!t) return;
    FmtInfo fi{};
    if (!fmt_for_internal(ifmt, &fi)) { std::fprintf(stderr, "[VKGL] unsupported texture format 0x%x\n", ifmt); return; }
    if (level == 0) {
        if (!t->img.valid() || t->img.w != w || t->img.h != h || t->img.fmt != fi.vk) {
            defer_destroy(t->img);
            t->img = Img{};
            const bool ok = fi.depth
                ? create_img(t->img, fi.vk, w, h, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, !data)
                : create_img(t->img, fi.vk, w, h, mip_count(w, h), kTexUsage, VK_IMAGE_ASPECT_COLOR_BIT, !data);
            if (!ok) return;
        }
        t->ifmt = ifmt;
        if (!data) { t->img.valid_levels = std::max(t->img.valid_levels, 1); return; }   // storage only (render targets, scratch)
        t->img.valid_levels = 0;
    } else if (!t->img.valid()) return;
    if (data) upload_region(*t, level, 0, 0, std::max(1, w), std::max(1, h), fmt, type, data);
}

// ---- ASTC blocks (texture packs, issue #145) ----
// The image gets the full mip chain's levels like tex_image; valid_levels counts the levels uploaded (in order), so the sampler never
// reads a missing one. No colour-attachment usage: compressed formats cannot be render targets (nor are these ever drawn into).
VkFormat astc_vk_format(GLenum ifmt) {
    // GL_COMPRESSED_RGBA_ASTC_4x4_KHR 0x93B0 .. 12x12 0x93BD and VK_FORMAT_ASTC_4x4_UNORM_BLOCK .. 12x12 list the block sizes in the
    // same order; Vulkan interleaves an SRGB format after each UNORM one.
    if (ifmt < 0x93B0u || ifmt > 0x93BDu) return VK_FORMAT_UNDEFINED;
    return (VkFormat)((int)VK_FORMAT_ASTC_4x4_UNORM_BLOCK + 2 * (int)(ifmt - 0x93B0u));
}

bool astc_supported(GLenum ifmt) {
    const VkFormat f = astc_vk_format(ifmt);
    if (f == VK_FORMAT_UNDEFINED || !g().ctx.has_astc_ldr()) return false;
    static int cache[14] = {};   // 0 not asked, 1 yes, 2 no
    int& c = cache[ifmt - 0x93B0u];
    if (!c) {
        VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(g().ctx.physical(), f, &fp);
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        c = (fp.optimalTilingFeatures & need) == need ? 1 : 2;
    }
    return c == 1;
}

void tex_compressed_image(GLuint id, int level, GLenum ifmt, int w, int h, size_t size, const void* data) {
    Tex* t = get_tex(id);
    if (!t || !data || w <= 0 || h <= 0) return;
    const VkFormat vf = astc_vk_format(ifmt);
    if (vf == VK_FORMAT_UNDEFINED || !astc_supported(ifmt)) { std::fprintf(stderr, "[VKGL] unsupported compressed texture format 0x%x\n", ifmt); return; }
    if (level == 0) {
        if (!t->img.valid() || t->img.w != w || t->img.h != h || t->img.fmt != vf) {
            defer_destroy(t->img);
            t->img = Img{};
            if (!create_img(t->img, vf, w, h, mip_count(w, h), VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return;
        }
        t->ifmt = ifmt;
        t->img.valid_levels = 0;
    } else if (!t->img.valid() || t->img.fmt != vf || level >= t->img.levels || level != t->img.valid_levels) return;   // levels in order only
    Tmr tup(&G->t_upload);
    Img& im = t->img;
    VkBuffer sb; size_t so;
    uint8_t* p = (uint8_t*)stage_alloc(size, &sb, &so);   // (16-byte aligned: one ASTC block)
    if (!p) return;
    std::memcpy(p, data, size);
    const bool early = im.used_serial != g().serial;
    if (!early) { g_end_reason = "tex-upload"; end_pass(); }
    VkCommandBuffer cb = early ? upload_cb() : main_cb();
    barrier(cb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    copy_region(cb, im, level, 0, 0, w, h, sb, so);   // (an extent that is not a whole number of blocks is fine at the image edge)
    barrier(cb, im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!early) im.used_serial = g().serial;
    im.valid_levels = level + 1;
}

void tex_subimage(GLuint id, int level, int x, int y, int w, int h, GLenum fmt, GLenum type, const void* data) {
    Tex* t = get_tex(id);
    if (!t || !t->img.valid() || !data) return;
    upload_region(*t, level, x, y, w, h, fmt, type, data);
}

void tex_genmips(GLuint id) {
    Tex* t = get_tex(id);
    if (!t || !t->img.valid() || t->img.levels < 2) return;
    Img& im = t->img;
    g_end_reason = "genmips"; end_pass();
    VkCommandBuffer cb = main_cb();
    im.used_serial = g().serial;
    // level 0 -> TRANSFER_SRC, the rest -> TRANSFER_DST; blit down the chain; finish all levels in SHADER_READ.
    barrier(cb, im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);   // whole image (levels > 0 are undefined; fine, they are overwritten)
    int w = im.w, h = im.h;
    for (int l = 1; l < im.levels; l++) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = 0; b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = im.image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)l, 1, 0, 1};
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        const int nw = std::max(1, w >> 1), nh = std::max(1, h >> 1);
        VkImageBlit bl{};
        bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)(l - 1), 0, 1}; bl.srcOffsets[1] = {w, h, 1};
        bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)l, 0, 1}; bl.dstOffsets[1] = {nw, nh, 1};
        vkCmdBlitImage(cb, im.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        w = nw; h = nh;
    }
    barrier(cb, im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    im.valid_levels = im.levels;
}

void rbo_storage(GLuint id, GLenum ifmt, int w, int h) {
    Rbo* r = get_rbo(id);
    if (!r) return;
    FmtInfo fi{};
    if (!fmt_for_internal(ifmt, &fi)) { std::fprintf(stderr, "[VKGL] unsupported renderbuffer format 0x%x\n", ifmt); return; }
    defer_destroy(r->img);
    r->img = Img{};
    r->ifmt = ifmt;
    if (fi.depth) create_img(r->img, fi.vk, w, h, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, true);
    else create_img(r->img, fi.vk, w, h, 1, kTexUsage, VK_IMAGE_ASPECT_COLOR_BIT, true);
}

// ------------------------------------------------------------------------------------------------------------------
// Render passes and framebuffers
// ------------------------------------------------------------------------------------------------------------------

static VkRenderPass get_rp(VkFormat color, VkFormat color1, VkFormat depth, unsigned clear = 0, bool rate = false) {
    // clear: 1 colour, 2 depth, 4 stencil are cleared by the pass's load op (compatible with the plain LOAD variant: pipelines use that one)
    uint64_t key = 1469598103934665603ull;
    for (uint64_t v : {(uint64_t)color, (uint64_t)color1, (uint64_t)depth, (uint64_t)clear | (rate ? 256u : 0u)}) { key ^= v + 0x9E3779B97F4A7C15ull; key *= 1099511628211ull; }
    auto it = g().render_passes.find(key);
    if (it != g().render_passes.end()) return it->second;
    VkAttachmentDescription at[3]{};
    VkAttachmentReference cr[2]{}, dr{};
    uint32_t n = 0, ncol = 0;
    auto color_att = [&](VkFormat f) {
        at[n].format = f; at[n].samples = VK_SAMPLE_COUNT_1_BIT;
        at[n].loadOp = (clear & 1) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; at[n].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at[n].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at[n].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[n].initialLayout = at[n].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        cr[ncol++] = {n, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        n++;
    };
    if (color) color_att(color);
    if (color1) color_att(color1);
    if (depth) {
        at[n].format = depth; at[n].samples = VK_SAMPLE_COUNT_1_BIT;
        at[n].loadOp = (clear & 2) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; at[n].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at[n].stencilLoadOp = (clear & 4) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; at[n].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
        at[n].initialLayout = at[n].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        dr = {n, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        n++;
    }
    VkSubpassDescription sp{};
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sp.colorAttachmentCount = ncol; sp.pColorAttachments = ncol ? cr : nullptr;
    sp.pDepthStencilAttachment = depth ? &dr : nullptr;
    VkSubpassDependency dep[2]{};
    const VkPipelineStageFlags stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    const VkAccessFlags acc = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dep[0].srcSubpass = VK_SUBPASS_EXTERNAL; dep[0].dstSubpass = 0;
    dep[0].srcStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; dep[0].dstStageMask = stages;
    dep[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; dep[0].dstAccessMask = acc;
    if (g_narrow_sync) { dep[0].srcStageMask = stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT; dep[0].srcAccessMask = acc | VK_ACCESS_TRANSFER_WRITE_BIT; }
    dep[1].srcSubpass = 0; dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dep[1].srcStageMask = stages; dep[1].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    dep[1].srcAccessMask = acc; dep[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    if (g_narrow_sync) { dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | stages; dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | acc; }
    VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    ri.attachmentCount = n; ri.pAttachments = at; ri.subpassCount = 1; ri.pSubpasses = &sp;
    ri.dependencyCount = 2; ri.pDependencies = dep;
    VkRenderPass rp = VK_NULL_HANDLE;
    if (rate) {   // the same pass in the newer form, which can take a shading rate image as its last attachment
        VkAttachmentDescription2 a2[4]{}; VkAttachmentReference2 r2[4]{}; VkSubpassDependency2 d2[2]{};
        for (uint32_t i = 0; i < n; i++) a2[i] = {VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, nullptr, 0, at[i].format, at[i].samples, at[i].loadOp, at[i].storeOp, at[i].stencilLoadOp, at[i].stencilStoreOp, at[i].initialLayout, at[i].finalLayout};
        constexpr VkImageLayout lay = VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
        a2[n] = {VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, nullptr, 0, VK_FORMAT_R8_UINT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, lay, lay};
        for (uint32_t i = 0; i < ncol; i++) r2[i] = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, cr[i].attachment, cr[i].layout, VK_IMAGE_ASPECT_COLOR_BIT};
        r2[2] = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, dr.attachment, dr.layout, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT};
        r2[3] = {VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, n, lay, VK_IMAGE_ASPECT_COLOR_BIT};
        VkFragmentShadingRateAttachmentInfoKHR sr{VK_STRUCTURE_TYPE_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR, nullptr, &r2[3], g().ctx.rate_texel()};
        VkSubpassDescription2 s2{VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2, &sr};
        s2.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; s2.colorAttachmentCount = ncol; s2.pColorAttachments = r2; s2.pDepthStencilAttachment = depth ? &r2[2] : nullptr;
        for (int i = 0; i < 2; i++) d2[i] = {VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2, nullptr, dep[i].srcSubpass, dep[i].dstSubpass, dep[i].srcStageMask, dep[i].dstStageMask, dep[i].srcAccessMask, dep[i].dstAccessMask, 0, 0};
        VkRenderPassCreateInfo2 i2{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2};
        i2.attachmentCount = n + 1; i2.pAttachments = a2; i2.subpassCount = 1; i2.pSubpasses = &s2; i2.dependencyCount = 2; i2.pDependencies = d2;
        vkcheck(g().create_rp2(g().dev, &i2, nullptr, &rp), "vkCreateRenderPass2KHR");
        g().rate_passes.insert(rp);
    } else vkcheck(vkCreateRenderPass(g().dev, &ri, nullptr, &rp), "vkCreateRenderPass");
    g().render_passes[key] = rp;
    g().rp_fmt[rp] = {color, color1, depth};
    return rp;
}

struct Target {
    Img* color = nullptr;
    Img* color1 = nullptr;      // second colour attachment, only when two draw buffers are enabled
    Img* depth = nullptr;
    Fbo* fbo = nullptr;
    int w = 0, h = 0;
    bool eyes = false;          // a headset's picture for both eyes (foveation)
};

static Target resolve(GLuint fbo_id) {
    Target t;
    if (fbo_id == 0) {
        t.color = &g().fb0_color; t.depth = g().fb0_depth.valid() ? &g().fb0_depth : nullptr; t.fbo = &g().fb0;
    } else {
        Fbo* f = get_fbo(fbo_id);
        if (!f) return t;
        t.fbo = f;
        if (f->color_tex) { if (Tex* x = get_tex(f->color_tex)) { t.color = &x->img; t.eyes = x->eyes; } }
        else if (f->color_rb) { if (Rbo* r = get_rbo(f->color_rb)) t.color = &r->img; }
        if (f->ndraw >= 2 && f->color_tex1) { if (Tex* x = get_tex(f->color_tex1)) t.color1 = &x->img; }
        if (f->depth_tex) { if (Tex* x = get_tex(f->depth_tex)) t.depth = &x->img; }
        else if (f->depth_rb) { if (Rbo* r = get_rbo(f->depth_rb)) t.depth = &r->img; }
    }
    if (t.color && !t.color->valid()) t.color = nullptr;
    if (t.color1 && !t.color1->valid()) t.color1 = nullptr;
    if (t.depth && !t.depth->valid()) t.depth = nullptr;
    if (t.color) { t.w = t.color->w; t.h = t.color->h; }
    else if (t.depth) { t.w = t.depth->w; t.h = t.depth->h; }   // depth-only framebuffer (blit target)
    return t;
}

bool fbo_complete(GLuint id) { Target t = resolve(id); return t.color != nullptr || t.depth != nullptr; }
void set_draw_buffers(GLsizei n) { if (Fbo* f = get_fbo(st().draw_fbo)) f->ndraw = n >= 2 ? 2 : 1; }

static void end_pass() {
    if (!g().pass_active) return;
    vkCmdEndRenderPass(main_now());
    g().pass_active = false;
    if (g().passprof) pp_mark(fr().main, "other");
}

struct ClearReq { unsigned flags; float color[4]; float depth; uint32_t stencil; };

// A pass on this target that can take draws needing (want_depth) / not needing depth: a pass that has the depth attachment serves both.
static bool pass_matches(GLuint fbo_id, const Target& t, bool want_depth) {
    Globals& gl = g();
    if (!gl.pass_active || gl.pass_fbo != fbo_id) return false;
    if (want_depth && t.depth && !gl.pass_has_depth) return false;
    const uint64_t cg = t.color->gen, c1g = t.color1 ? t.color1->gen : 0;
    if (gl.pass_has_depth) return t.fbo->built_color == cg && t.fbo->built_color1 == c1g && t.fbo->built_depth == (t.depth ? t.depth->gen : 0);
    return t.fbo->bnd_color == cg && t.fbo->bnd_color1 == c1g;
}

// Headset foveation: the shading rate image for a picture with both eyes side by side (row 0 = the bottom), or null. Written once per picture size.
static const Img* rate_image(const Target& t) {
    Globals& gl = g();
    const psp_vr::Eyes& e = psp_vr::eyes_shown();
    if (gl.fov_at[0] <= 0 || !t.eyes || !e.valid || e.window || e.layers || !ab_on("rate")) return nullptr;
    if (gl.rate_map.valid() && gl.rate_w == t.w && gl.rate_h == t.h) return &gl.rate_map;
    if (gl.rate_map.valid()) { defer_destroy(gl.rate_map); gl.rate_map = Img{}; }
    const int tw = (int)gl.ctx.rate_texel().width, th = (int)gl.ctx.rate_texel().height, w = (t.w + tw - 1) / tw, h = (t.h + th - 1) / th;
    std::vector<uint8_t> px((size_t)w * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const float u = (x + 0.5f) * 2 * tw / t.w, v = (y + 0.5f) * th / t.h;
        const int i = u < 1 ? 0 : 1;
        const float* f = e.eye[i].fov;
        const float tx = std::tan(f[0]) + (u - i) * (std::tan(f[1]) - std::tan(f[0])), ty = std::tan(f[3]) + v * (std::tan(f[2]) - std::tan(f[3]));
        const float r = std::sqrt(tx * tx + ty * ty);
        px[(size_t)y * w + x] = r < gl.fov_at[0] ? 0 : r < gl.fov_at[1] ? 5 : 10;   // log2 width << 2 | log2 height
    }
    Img im;
    if (!create_img(im, VK_FORMAT_R8_UINT, w, h, 1, VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) { gl.fov_at[0] = 0; return nullptr; }
    VkBuffer sb; size_t so;
    void* p = stage_alloc(px.size(), &sb, &so);
    if (!p) { destroy_img_now(im); gl.fov_at[0] = 0; return nullptr; }
    std::memcpy(p, px.data(), px.size());
    VkCommandBuffer cb = main_cb();
    barrier(cb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy rg{};
    rg.bufferOffset = so; rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; rg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyBufferToImage(cb, sb, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
    barrier(cb, im, VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR);
    gl.rate_map = im; gl.rate_w = t.w; gl.rate_h = t.h;
    std::fprintf(stderr, "[VKGL] foveation: rate image %dx%d for %dx%d, full to %.2f, 2x2 to %.2f\n", w, h, t.w, t.h, gl.fov_at[0], gl.fov_at[1]);
    return &gl.rate_map;
}

static bool begin_pass(GLuint fbo_id, const Target& t, const ClearReq* clr = nullptr, bool want_depth = true) {
    Globals& gl = g();
    if (pass_matches(fbo_id, t, want_depth)) return true;
    if (gl.pass_active) g_end_reason = gl.pass_fbo != fbo_id ? "fbo-switch" : "needs-depth/attach";
    end_pass();
    const bool use_depth = want_depth && t.depth;
    const Img* rate = rate_image(t);
    const uint64_t rg = rate ? rate->gen : 0;
    VkCommandBuffer cb = main_cb();
    barrier(cb, *t.color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (t.color1) barrier(cb, *t.color1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (use_depth) barrier(cb, *t.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    t.color->used_serial = gl.serial;
    if (t.color1) t.color1->used_serial = gl.serial;
    if (use_depth) t.depth->used_serial = gl.serial;
    Fbo& f = *t.fbo;
    const uint64_t cg = t.color->gen, c1g = t.color1 ? t.color1->gen : 0, dg = t.depth ? t.depth->gen : 0;
    VkFramebuffer fb;
    VkRenderPass rp;
    VkImageView views[4]; uint32_t nv = 0;
    views[nv++] = t.color->att_view;
    if (t.color1) views[nv++] = t.color1->att_view;
    const VkFormat f0 = t.color->fmt, f1 = t.color1 ? t.color1->fmt : VK_FORMAT_UNDEFINED;
    if (use_depth) {
        views[nv++] = t.depth->att_view;
        if (!f.fb || f.built_color != cg || f.built_color1 != c1g || f.built_depth != dg || f.built_rate != rg) {
            if (f.fb) { VkFramebuffer old = f.fb; defer([old]() { vkDestroyFramebuffer(G->dev, old, nullptr); }); }
            f.rp = get_rp(f0, f1, t.depth->fmt, 0, rate);
            if (rate) views[nv++] = rate->view;
            VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass = f.rp; fi.attachmentCount = nv; fi.pAttachments = views; fi.width = t.w; fi.height = t.h; fi.layers = 1;
            vkcheck(vkCreateFramebuffer(gl.dev, &fi, nullptr, &f.fb), "vkCreateFramebuffer");
            f.built_color = cg; f.built_color1 = c1g; f.built_depth = dg; f.built_rate = rg; f.w = t.w; f.h = t.h;
        }
        fb = f.fb; rp = f.rp;
    } else {
        if (!f.fb_nd || f.bnd_color != cg || f.bnd_color1 != c1g || f.bnd_rate != rg) {
            if (f.fb_nd) { VkFramebuffer old = f.fb_nd; defer([old]() { vkDestroyFramebuffer(G->dev, old, nullptr); }); }
            f.rp_nd = get_rp(f0, f1, VK_FORMAT_UNDEFINED, 0, rate);
            if (rate) views[nv++] = rate->view;
            VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass = f.rp_nd; fi.attachmentCount = nv; fi.pAttachments = views; fi.width = t.w; fi.height = t.h; fi.layers = 1;
            vkcheck(vkCreateFramebuffer(gl.dev, &fi, nullptr, &f.fb_nd), "vkCreateFramebuffer");
            f.bnd_color = cg; f.bnd_color1 = c1g; f.bnd_rate = rg; f.w = t.w; f.h = t.h;
        }
        fb = f.fb_nd; rp = f.rp_nd;
    }
    VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    bi.renderPass = rp; bi.framebuffer = fb; bi.renderArea = {{0, 0}, {(uint32_t)t.w, (uint32_t)t.h}};
    VkClearValue cvs[3]{};
    unsigned clear_flags = 0;
    if (clr && clr->flags) {   // the first thing on this target is a glClear: make it the load op (no read of the old contents)
        clear_flags = clr->flags & (use_depth ? 7u : 1u);
        bi.renderPass = get_rp(f0, f1, use_depth ? t.depth->fmt : VK_FORMAT_UNDEFINED, clear_flags, rate);
        uint32_t na = 1;
        for (int i = 0; i < 4; i++) cvs[0].color.float32[i] = clr->color[i];
        if (t.color1) { cvs[1] = cvs[0]; na = 2; }
        if (use_depth) { cvs[na].depthStencil = {clr->depth, clr->stencil}; na++; }
        bi.clearValueCount = na; bi.pClearValues = cvs;
    }
    if (gl.passprof) { char lb[96]; std::snprintf(lb, sizeof lb, "pass fbo%u %dx%d%s%s%s <-%s", fbo_id, t.w, t.h, t.color1 ? " mrt" : "", use_depth ? " d" : "", clear_flags ? " clr" : "", g_end_reason); pp_mark(cb, lb); g_end_reason = "?"; }
    vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
    gl.passes++;
    gl.pass_active = true; gl.pass_fbo = fbo_id; gl.pass_rp = rp; gl.pass_w = t.w; gl.pass_h = t.h; gl.pass_ncolor = t.color1 ? 2 : 1; gl.pass_has_depth = use_depth;
    gl.bound_pipe = VK_NULL_HANDLE;
    for (int& v : gl.cache_vp) v = -1;
    gl.cache_dr[0] = gl.cache_dr[1] = -1; gl.cache_bc[0] = -1;
    gl.cache_st[0] = gl.cache_st[1] = gl.cache_st[2] = -1;
    for (auto& b : gl.cache_vb) b = VK_NULL_HANDLE;
    gl.idx_bound = false;
    gl.cache_ubo_off = ~0u; gl.cache_set1 = VK_NULL_HANDLE;
    return true;
}

// ------------------------------------------------------------------------------------------------------------------
// Samplers, pipelines, descriptors
// ------------------------------------------------------------------------------------------------------------------

static VkSamplerAddressMode wrap_mode(GLenum w) {
    switch (w) {
    case GL_CLAMP_TO_EDGE: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    case GL_MIRRORED_REPEAT: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case GL_CLAMP_TO_BORDER: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    default: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    }
}

static VkSampler vk_sampler(const SamplerParams& sp, int valid_levels) {
    const bool mips = sp.min == GL_NEAREST_MIPMAP_NEAREST || sp.min == GL_LINEAR_MIPMAP_NEAREST || sp.min == GL_NEAREST_MIPMAP_LINEAR || sp.min == GL_LINEAR_MIPMAP_LINEAR;
    const float max_lod = mips ? (float)std::max(0, std::min(sp.max_level, valid_levels - 1)) : 0.f;
    const float min_lod = mips ? (float)std::min(sp.base_level, (int)max_lod) : 0.f;
    uint64_t key = 1469598103934665603ull;
    auto mix = [&](uint64_t v) { key ^= v; key *= 1099511628211ull; };
    uint32_t bias; std::memcpy(&bias, &sp.lod_bias, 4);
    mix(sp.min); mix(sp.mag); mix(sp.wrap_s); mix(sp.wrap_t); mix(bias); mix((uint64_t)(max_lod * 8)); mix((uint64_t)(min_lod * 8));
    auto it = g().samplers.find(key);
    if (it != g().samplers.end()) return it->second;
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = sp.mag == GL_NEAREST ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.minFilter = (sp.min == GL_NEAREST || sp.min == GL_NEAREST_MIPMAP_NEAREST || sp.min == GL_NEAREST_MIPMAP_LINEAR) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.mipmapMode = (sp.min == GL_NEAREST_MIPMAP_LINEAR || sp.min == GL_LINEAR_MIPMAP_LINEAR) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = wrap_mode(sp.wrap_s); si.addressModeV = wrap_mode(sp.wrap_t); si.addressModeW = si.addressModeU;
    si.mipLodBias = sp.lod_bias; si.minLod = min_lod; si.maxLod = max_lod;
    si.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    VkSampler s; vkcheck(vkCreateSampler(g().dev, &si, nullptr, &s), "vkCreateSampler");
    g().samplers[key] = s;
    return s;
}

static VkBlendFactor bfactor(GLenum f) {
    switch (f) {
    case GL_ZERO: return VK_BLEND_FACTOR_ZERO;
    case GL_ONE: return VK_BLEND_FACTOR_ONE;
    case GL_SRC_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
    case GL_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case GL_DST_COLOR: return VK_BLEND_FACTOR_DST_COLOR;
    case GL_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case GL_SRC_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
    case GL_ONE_MINUS_SRC_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case GL_DST_ALPHA: return VK_BLEND_FACTOR_DST_ALPHA;
    case GL_ONE_MINUS_DST_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case GL_CONSTANT_COLOR: return VK_BLEND_FACTOR_CONSTANT_COLOR;
    case GL_ONE_MINUS_CONSTANT_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
    case GL_CONSTANT_ALPHA: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
    case GL_ONE_MINUS_CONSTANT_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
    case GL_SRC_ALPHA_SATURATE: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    default: return VK_BLEND_FACTOR_ONE;
    }
}
static VkBlendOp bop(GLenum e) {
    switch (e) {
    case GL_FUNC_SUBTRACT: return VK_BLEND_OP_SUBTRACT;
    case GL_FUNC_REVERSE_SUBTRACT: return VK_BLEND_OP_REVERSE_SUBTRACT;
    case GL_MIN: return VK_BLEND_OP_MIN;
    case GL_MAX: return VK_BLEND_OP_MAX;
    default: return VK_BLEND_OP_ADD;
    }
}
static VkCompareOp cop(GLenum f) {
    switch (f) {
    case GL_NEVER: return VK_COMPARE_OP_NEVER;
    case GL_LESS: return VK_COMPARE_OP_LESS;
    case GL_EQUAL: return VK_COMPARE_OP_EQUAL;
    case GL_LEQUAL: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case GL_GREATER: return VK_COMPARE_OP_GREATER;
    case GL_NOTEQUAL: return VK_COMPARE_OP_NOT_EQUAL;
    case GL_GEQUAL: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    default: return VK_COMPARE_OP_ALWAYS;
    }
}
static VkStencilOp sop(GLenum o) {
    switch (o) {
    case GL_ZERO: return VK_STENCIL_OP_ZERO;
    case GL_REPLACE: return VK_STENCIL_OP_REPLACE;
    case GL_INCR: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case GL_DECR: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case GL_INVERT: return VK_STENCIL_OP_INVERT;
    case GL_INCR_WRAP: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case GL_DECR_WRAP: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    default: return VK_STENCIL_OP_KEEP;
    }
}

static VkFormat attr_format(int size, GLenum type, bool norm) {
    static const VkFormat f32[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT};
    static const VkFormat u8n[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
    static const VkFormat u8s[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R8_USCALED, VK_FORMAT_R8G8_USCALED, VK_FORMAT_R8G8B8_USCALED, VK_FORMAT_R8G8B8A8_USCALED};
    static const VkFormat s8n[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R8_SNORM, VK_FORMAT_R8G8_SNORM, VK_FORMAT_R8G8B8_SNORM, VK_FORMAT_R8G8B8A8_SNORM};
    static const VkFormat s8s[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R8_SSCALED, VK_FORMAT_R8G8_SSCALED, VK_FORMAT_R8G8B8_SSCALED, VK_FORMAT_R8G8B8A8_SSCALED};
    static const VkFormat u16n[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R16_UNORM, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16B16_UNORM, VK_FORMAT_R16G16B16A16_UNORM};
    static const VkFormat u16s[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R16_USCALED, VK_FORMAT_R16G16_USCALED, VK_FORMAT_R16G16B16_USCALED, VK_FORMAT_R16G16B16A16_USCALED};
    static const VkFormat s16n[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R16_SNORM, VK_FORMAT_R16G16_SNORM, VK_FORMAT_R16G16B16_SNORM, VK_FORMAT_R16G16B16A16_SNORM};
    static const VkFormat s16s[5] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R16_SSCALED, VK_FORMAT_R16G16_SSCALED, VK_FORMAT_R16G16B16_SSCALED, VK_FORMAT_R16G16B16A16_SSCALED};
    if (size < 1 || size > 4) size = 4;
    switch (type) {
    case GL_FLOAT: return f32[size];
    case GL_UNSIGNED_BYTE: return norm ? u8n[size] : u8s[size];
    case GL_BYTE: return norm ? s8n[size] : s8s[size];
    case GL_UNSIGNED_SHORT: return norm ? u16n[size] : u16s[size];
    case GL_SHORT: return norm ? s16n[size] : s16s[size];
    default: return f32[size];
    }
}
static uint32_t attr_bytes(int size, GLenum type) {
    switch (type) { case GL_UNSIGNED_BYTE: case GL_BYTE: return size; case GL_UNSIGNED_SHORT: case GL_SHORT: return size * 2; default: return size * 4; }
}

// State that the pipeline ignores (create_pipeline) is zeroed, so that draws which differ only in it share one pipeline.
static void canonical_key(PipeKey& k) {
    if (!(k.flags & 32)) k.flags &= ~(1 | 2 | 4);      // no depth attachment
    if (!(k.flags & 1)) { k.flags &= ~2; k.depth_func = 0; }   // depth writes need the test
    if (!(k.flags & 4)) k.stencil_func = k.sfail = k.zfail = k.zpass = 0;
    if (!(k.flags & 16)) k.cull = 0;
    if (!(k.flags & 8)) k.bsrc_rgb = k.bdst_rgb = k.bsrc_a = k.bdst_a = k.beq_rgb = k.beq_a = 0;
}

static VkPipeline create_pipeline(const PipeKey& k, VkShaderModule vsm, VkShaderModule fsm) {
    VkPipelineShaderStageCreateInfo ss[2]{};
    ss[0].sType = ss[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ss[0].stage = VK_SHADER_STAGE_VERTEX_BIT; ss[0].module = vsm; ss[0].pName = "main";
    ss[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; ss[1].module = fsm; ss[1].pName = "main";

    VkVertexInputBindingDescription vb[kMaxAttribs]{};
    VkVertexInputAttributeDescription va[kMaxAttribs]{};
    for (int i = 0; i < k.nbind; i++) { vb[i].binding = i; vb[i].stride = k.strides[i]; vb[i].inputRate = VK_VERTEX_INPUT_RATE_VERTEX; }
    for (int i = 0; i < k.nattr; i++) { va[i].location = k.attr[i][0]; va[i].binding = k.attr[i][1]; va[i].format = (VkFormat)k.attr[i][2]; va[i].offset = k.attr[i][3]; }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = k.nbind; vi.pVertexBindingDescriptions = vb;
    vi.vertexAttributeDescriptionCount = k.nattr; vi.pVertexAttributeDescriptions = va;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = (VkPrimitiveTopology)k.topology;
    ia.primitiveRestartEnable = k.topology == VK_PRIMITIVE_TOPOLOGY_LINE_STRIP || k.topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP || k.topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;   // join_segments
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.lineWidth = 1.0f;
    rs.cullMode = (k.flags & 16) ? (k.cull == 0 ? VK_CULL_MODE_BACK_BIT : k.cull == 1 ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_FRONT_AND_BACK) : VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_CLOCKWISE;     // GL's CCW, seen through the Vulkan (y down) window convention
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    const bool has_depth = k.flags & 32;
    ds.depthTestEnable = has_depth && (k.flags & 1); ds.depthWriteEnable = has_depth && (k.flags & 2);
    ds.depthCompareOp = (VkCompareOp)k.depth_func;
    ds.stencilTestEnable = has_depth && (k.flags & 4);
    ds.front.compareOp = ds.back.compareOp = (VkCompareOp)k.stencil_func;
    ds.front.failOp = ds.back.failOp = (VkStencilOp)k.sfail;
    ds.front.depthFailOp = ds.back.depthFailOp = (VkStencilOp)k.zfail;
    ds.front.passOp = ds.back.passOp = (VkStencilOp)k.zpass;
    VkPipelineColorBlendAttachmentState cba{};
    cba.blendEnable = (k.flags & 8) != 0;
    cba.srcColorBlendFactor = (VkBlendFactor)k.bsrc_rgb; cba.dstColorBlendFactor = (VkBlendFactor)k.bdst_rgb;
    cba.srcAlphaBlendFactor = (VkBlendFactor)k.bsrc_a; cba.dstAlphaBlendFactor = (VkBlendFactor)k.bdst_a;
    cba.colorBlendOp = (VkBlendOp)k.beq_rgb; cba.alphaBlendOp = (VkBlendOp)k.beq_a;
    cba.colorWriteMask = k.cmask;
    VkPipelineColorBlendAttachmentState cbas[2] = {cba, cba};
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = k.ncolor; cb.pAttachments = cbas;
    static const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS,
        VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = sizeof dyn / sizeof dyn[0]; dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.stageCount = 2; pi.pStages = ss; pi.pVertexInputState = &vi; pi.pInputAssemblyState = &ia; pi.pViewportState = &vp;
    pi.pRasterizationState = &rs; pi.pMultisampleState = &ms; pi.pDepthStencilState = has_depth ? &ds : nullptr;
    pi.pColorBlendState = &cb; pi.pDynamicState = &dy; pi.layout = g().pipe_layout;
    pi.renderPass = (VkRenderPass)(uintptr_t)k.rp; pi.subpass = 0;
    VkPipelineFragmentShadingRateStateCreateInfoKHR sr{VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR, nullptr, {1, 1},
        {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR, k.flags & 64 ? VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR : VK_FRAGMENT_SHADING_RATE_COMBINER_OP_REPLACE_KHR}};   // KEEP: 1x1, REPLACE: the rate image decides
    if (g().rate_passes.count(pi.renderPass)) pi.pNext = &sr;
    VkPipeline pipe = VK_NULL_HANDLE;
    vkcheck(vkCreateGraphicsPipelines(g().dev, g().pipe_cache, 1, &pi, nullptr, &pipe), "vkCreateGraphicsPipelines");
    return pipe;
}

// ------------------------------------------------------------------------------------------------------------------
// Pipeline cache + warm-up. A pipeline is the driver's own shader compile and happens the first time a draw needs a
// state / program / render pass combination: mid-fight that is a hitch. Two things take it out of play:
//  - the VkPipelineCache is kept in <vk cache>/pipecache_<device uuid>.bin (the driver checks the header itself), so a pipeline made in an
//    earlier run costs a lookup, not a compile;
// - every pipeline the game asks for is also written to <vk cache>/pipelines_<device uuid>.rec (program = the two
//   SPIR-V cache keys, render pass = its formats, the rest of the key). At start-up warm_pipelines() builds them all
//   behind the progress screen, so the first draw that wants one finds it in pre_pipes.
// ------------------------------------------------------------------------------------------------------------------
namespace {
struct PipeRec { uint64_t vs_h, fs_h; uint32_t fmt[3]; uint32_t pad; PipeKey k; };
constexpr char kRecMagic[4] = {'P', 'R', 'E', 'C'};
constexpr uint32_t kRecVersion = 1;

uint64_t prog_id(uint64_t vs_h, uint64_t fs_h) { return vs_h * 0x9E3779B97F4A7C15ull ^ (fs_h + 0x7F4A7C15ull + (vs_h << 6) + (vs_h >> 2)); }
std::string pipe_file(const char* stem, const char* ext) {
    const std::string dir = pspvk::cache_directory();
    return dir.empty() || g().pipe_tag.empty() ? std::string() : dir + "/" + stem + "_" + g().pipe_tag + ext;
}
void mkdir_p(const std::string& d) {
#ifdef _WIN32
    _mkdir(d.c_str());
#else
    mkdir(d.c_str(), 0755);
#endif
}
void write_rec_header(FILE* fp) {
    uint32_t h[3] = {kRecVersion, uint32_t(sizeof(PipeRec)), 0};
    std::fwrite(kRecMagic, 1, 4, fp); std::fwrite(h, 4, 3, fp);
}
}  // namespace

// Reads the record file into rec_loaded / rec_seen, one of each pipeline. A file with repeats or unused state (older builds) is rewritten.
static void pipe_records_load() {
    Globals& gl = *G;
    const std::string rf = pipe_file("pipelines", ".rec");
    if (rf.empty()) return;
    size_t read = 0;
    bool changed = false;
    if (FILE* fp = std::fopen(rf.c_str(), "rb")) {
        char m[4]; uint32_t h[3];
        if (std::fread(m, 1, 4, fp) == 4 && std::fread(h, 4, 3, fp) == 3 && !std::memcmp(m, kRecMagic, 4) && h[0] == kRecVersion && h[1] == sizeof(PipeRec)) {
            PipeRec r;
            while (std::fread(&r, sizeof r, 1, fp) == 1) {
                read++;
                const PipeKey was = r.k;
                canonical_key(r.k);
                if (!(was == r.k)) changed = true;
                std::string b(reinterpret_cast<const char*>(&r), sizeof r);
                if (gl.rec_seen.insert(b).second) gl.rec_loaded.push_back(std::move(b));
            }
        } else changed = true;   // another layout: start the file again
        std::fclose(fp);
    }
    if (!changed && read == gl.rec_loaded.size()) return;
    const std::string tmp = rf + ".tmp";
    if (FILE* fp = std::fopen(tmp.c_str(), "wb")) {
        write_rec_header(fp);
        bool ok = true;
        for (auto& b : gl.rec_loaded) ok = ok && std::fwrite(b.data(), 1, b.size(), fp) == b.size();
        ok = std::fclose(fp) == 0 && ok;
        if (ok) { std::remove(rf.c_str()); std::rename(tmp.c_str(), rf.c_str()); } else std::remove(tmp.c_str());
    }
    std::fprintf(stderr, "[VKGL] pipeline list tidied: %zu records -> %zu\n", read, gl.rec_loaded.size());
}

static void pipe_cache_init(bool rt_forced_off) {
    Globals& gl = *G;
    const auto& uuid = gl.ctx.props().pipelineCacheUUID;
    char hex[40]; for (int i = 0; i < VK_UUID_SIZE; i++) std::snprintf(hex + i * 2, 3, "%02x", uuid[i]);
    gl.pipe_tag = hex;
    if (rt_forced_off) gl.pipe_tag += "_nort";   // its own files: the other list has ray query programs, which crash a device made without the extension
    const char* e = ENV_HOT("PSPRECOMP_PIPE_CACHE");
    gl.pipe_rec_on = !(e && e[0] == '0');
    std::vector<char> blob;
    if (gl.pipe_rec_on) {
        const std::string f = pipe_file("pipecache", ".bin");
        if (!f.empty()) if (FILE* fp = std::fopen(f.c_str(), "rb")) {
            std::fseek(fp, 0, SEEK_END); const long n = std::ftell(fp); std::fseek(fp, 0, SEEK_SET);
            if (n > 32 && n < (256l << 20)) { blob.resize(size_t(n)); if (std::fread(blob.data(), 1, size_t(n), fp) != size_t(n)) blob.clear(); }
            std::fclose(fp);
        }
    }
    VkPipelineCacheCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    pc.initialDataSize = blob.size(); pc.pInitialData = blob.empty() ? nullptr : blob.data();
    VkResult r = vkCreatePipelineCache(gl.dev, &pc, nullptr, &gl.pipe_cache);
    if (r != VK_SUCCESS && !blob.empty()) { pc.initialDataSize = 0; pc.pInitialData = nullptr; r = vkCreatePipelineCache(gl.dev, &pc, nullptr, &gl.pipe_cache); }   // a cache the driver refuses: start empty
    vkcheck(r, "pipeline cache");
    gl.cache_loaded = pc.initialDataSize != 0;
    if (gl.pipe_rec_on) pipe_records_load();
    std::fprintf(stderr, "[VKGL] pipeline cache: %zu bytes loaded (%s)\n", blob.size(), gl.pipe_tag.c_str());
}

// Writes the new records and the pipeline cache (whenever something new was recorded). Called now and then, and at shutdown.
static void pipe_cache_flush() {
    Globals& gl = *G;
    if (!gl.pipe_rec_on) return;
    const bool warmed = gl.cache_dirty.exchange(false);
    if (gl.rec_new.empty() && !warmed) return;
    const std::string rf = pipe_file("pipelines", ".rec");
    if (!rf.empty() && !gl.rec_new.empty()) {
        mkdir_p(pspvk::cache_directory());
        FILE* fp = std::fopen(rf.c_str(), "ab");
        if (fp) {
            if (std::ftell(fp) == 0) write_rec_header(fp);
            for (auto& r : gl.rec_new) std::fwrite(r.data(), 1, r.size(), fp);
            std::fclose(fp);
        }
    }
    gl.rec_new.clear();
    const std::string cf = pipe_file("pipecache", ".bin");
    size_t n = 0;
    if (!cf.empty() && vkGetPipelineCacheData(gl.dev, gl.pipe_cache, &n, nullptr) == VK_SUCCESS && n > 32) {
        std::vector<char> d(n);
        if (vkGetPipelineCacheData(gl.dev, gl.pipe_cache, &n, d.data()) == VK_SUCCESS) {
            const std::string tmp = cf + ".tmp";
            if (FILE* fp = std::fopen(tmp.c_str(), "wb")) {
                const bool ok = std::fwrite(d.data(), 1, n, fp) == n;
                std::fclose(fp);
                if (ok) { std::remove(cf.c_str()); std::rename(tmp.c_str(), cf.c_str()); } else std::remove(tmp.c_str());
            }
        }
    }
}

static VkPipeline make_pipeline(const PipeKey& k, Program& p) {
    Globals& gl = *G;
    {   // built ahead of play?
        PipeKey w = k; w.prog = prog_id(p.vs_h, p.fs_h);
        std::lock_guard<std::mutex> lk(gl.pre_mutex);
        auto it = gl.pre_pipes.find(w);
        if (it != gl.pre_pipes.end()) { VkPipeline r = it->second; gl.pre_pipes.erase(it); return r; }
    }
    psp_spike::Scope pf_spk_(psp_spike::P_PIPE);
    const auto t0 = std::chrono::steady_clock::now();
    // One depth for a block of pixels would fight with the sharp draws over it (dark stripes): there the depth is left to the chip, pixel by pixel.
    VkPipeline pipe = create_pipeline(k, p.vs, p.fs_shared && !(k.flags & 64) && gl.rate_passes.count((VkRenderPass)(uintptr_t)k.rp) ? p.fs_shared : p.fs);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    {
        if (ms > 4.0) {   // a driver compile in the middle of play: a hitch the player sees
            std::fprintf(stderr, "[VKGL] pipeline compiled during play: %.1f ms (program %016llx/%016llx)\n", ms, (unsigned long long)p.vs_h, (unsigned long long)p.fs_h);
            pspvk::note_compile_miss();
        }
        auto f = gl.rp_fmt.find((VkRenderPass)(uintptr_t)k.rp);
        if (gl.pipe_rec_on && f != gl.rp_fmt.end() && p.vs_h && p.fs_h) {
            PipeRec r; std::memset(&r, 0, sizeof r);
            r.vs_h = p.vs_h; r.fs_h = p.fs_h;
            for (int i = 0; i < 3; i++) r.fmt[i] = (uint32_t)f->second[size_t(i)];
            r.k = k; r.k.prog = 0; r.k.rp = 0;
            std::string b(reinterpret_cast<const char*>(&r), sizeof r);
            if (gl.rec_seen.insert(b).second) gl.rec_new.push_back(std::move(b));
        }
    }
    return pipe;
}

// Build every recorded pipeline ahead of play. With a saved driver cache this only starts a background thread and
// returns. Without one it builds them here, calling `progress(done, total)` on this thread between batches. Returns how
// many were built or are being built.
size_t core_warm_pipelines(void (*progress)(int, int)) {
    if (!G || !G->pipe_rec_on || G->rec_loaded.empty() || G->warm_thread.joinable()) return 0;
    Globals& gl = *G;
    std::unordered_map<uint64_t, VkShaderModule> mods[2];   // by SPIR-V cache key
    auto module = [&](int st, uint64_t h) -> VkShaderModule {
        auto it = mods[st].find(h);
        if (it != mods[st].end()) return it->second;
        VkShaderModule m = VK_NULL_HANDLE;
        std::vector<uint32_t> spv;
        if (pspvk::load_cached_spirv(st ? Stage::Fragment : Stage::Vertex, h, &spv)) {
            VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            mi.codeSize = spv.size() * 4; mi.pCode = spv.data();
            if (vkCreateShaderModule(gl.dev, &mi, nullptr, &m) != VK_SUCCESS) m = VK_NULL_HANDLE;
        }
        mods[st][h] = m;
        return m;
    };
    struct Job { PipeKey k; VkShaderModule vs, fs; };
    std::vector<Job> jobs;
    for (auto& b : gl.rec_loaded) {
        PipeRec r;
        std::memcpy(&r, b.data(), sizeof r);
        VkShaderModule vs = module(0, r.vs_h), fs = module(1, r.fs_h);
        if (!vs || !fs) continue;
        Job j{r.k, vs, fs};
        j.k.rp = (uint64_t)(uintptr_t)get_rp((VkFormat)r.fmt[0], (VkFormat)r.fmt[1], (VkFormat)r.fmt[2]);
        j.k.prog = prog_id(r.vs_h, r.fs_h);
        jobs.push_back(j);
    }
    std::vector<VkShaderModule> owned;
    for (auto& m : mods) for (auto& kv : m) if (kv.second) owned.push_back(kv.second);
    const size_t total = jobs.size();
    const bool background = gl.cache_loaded;
    auto build = [total, background](std::vector<Job> jobs, std::vector<VkShaderModule> owned, void (*progress)(int, int)) {
        Globals& gl = *G;
        const auto t0 = std::chrono::steady_clock::now();
        const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
        const size_t nthreads = std::min<size_t>(background ? 2 : 4, hw);   // beside the game: leave it cores
        size_t done = 0;
        while (done < jobs.size() && !gl.warm_stop.load()) {
            const size_t end = std::min(jobs.size(), done + 24);
            std::atomic<size_t> next{done};
            std::vector<std::thread> pool;
            for (size_t t = 0; t < nthreads; t++)
                pool.emplace_back([&] {
                    for (;;) {
                        const size_t i = next.fetch_add(1);
                        if (i >= end || gl.warm_stop.load()) break;
                        const VkPipeline out = create_pipeline(jobs[i].k, jobs[i].vs, jobs[i].fs);
                        if (!out) continue;
                        std::lock_guard<std::mutex> lk(gl.pre_mutex);
                        if (!gl.pre_pipes.emplace(jobs[i].k, out).second) vkDestroyPipeline(gl.dev, out, nullptr);
                    }
                });
            for (auto& th : pool) th.join();
            done = end;
            if (progress) progress(int(done), int(total));
        }
        for (auto m : owned) vkDestroyShaderModule(gl.dev, m, nullptr);   // a pipeline keeps no reference to its modules
        if (done) gl.cache_dirty.store(true);
        std::fprintf(stderr, "[VKGL] pipeline warm-up%s: %zu of %zu recorded pipelines built in %.0f ms\n", background ? " (background)" : "", done,
                     gl.rec_loaded.size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    };
    if (background) gl.warm_thread = std::thread(build, std::move(jobs), std::move(owned), nullptr);
    else build(std::move(jobs), std::move(owned), progress);
    return total;
}

static void pipe_warm_stop() {
    Globals& gl = *G;
    gl.warm_stop.store(true);
    if (gl.warm_thread.joinable()) gl.warm_thread.join();
}

static VkDescriptorSet alloc_set1(VkDescriptorSetLayout layout) {
    Frame& f = fr();
    for (;;) {
        if (f.pool_idx < f.pools.size()) {
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = f.pools[f.pool_idx]; ai.descriptorSetCount = 1; ai.pSetLayouts = &layout;
            VkDescriptorSet s;
            if (vkAllocateDescriptorSets(g().dev, &ai, &s) == VK_SUCCESS) return s;
            f.pool_idx++;
            continue;
        }
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096 * kMaxSamplerBindings};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets = 4096; pi.poolSizeCount = 1; pi.pPoolSizes = &ps;
        VkDescriptorPool np; vkcheck(vkCreateDescriptorPool(g().dev, &pi, nullptr, &np), "vkCreateDescriptorPool");
        f.pools.push_back(np);
    }
}

// ------------------------------------------------------------------------------------------------------------------
// Programs
// ------------------------------------------------------------------------------------------------------------------

bool link_program(Program& p) {
    psp_spike::Scope pf_spk_link_(psp_spike::P_PIPE);
    p.linked = false;
    std::string vs, fs;
    for (GLuint sid : p.shaders) {
        Shader* s = get_shader(sid);
        if (!s) continue;
        (s->type == GL_VERTEX_SHADER ? vs : fs) = strip_glsl_version(s->src);
    }
    if (vs.empty() || fs.empty()) { p.log = "missing shader stage"; return false; }
    std::string err;
    ConvertedProgram conv;
    if (!convert_glsl_to_vulkan("", vs, fs, &conv, &err)) { p.log = err; return false; }
    std::vector<uint32_t> vspv, fspv;
    if (!compile_cached(Stage::Vertex, conv.vertex, &vspv, &err)) { p.log = "vertex: " + err; return false; }
    if (!compile_cached(Stage::Fragment, conv.fragment, &fspv, &err)) { p.log = "fragment: " + err; return false; }
    if (conv.ubo_size > kUboRange) { p.log = "uniform block too large"; return false; }
    if (conv.samplers.size() > (size_t)kMaxSamplerBindings) { p.log = "too many samplers"; return false; }
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    VkShaderModule nv, nf;
    mi.codeSize = vspv.size() * 4; mi.pCode = vspv.data(); if (vkCreateShaderModule(g().dev, &mi, nullptr, &nv) != VK_SUCCESS) { p.log = "vkCreateShaderModule"; return false; }
    mi.codeSize = fspv.size() * 4; mi.pCode = fspv.data(); if (vkCreateShaderModule(g().dev, &mi, nullptr, &nf) != VK_SUCCESS) { vkDestroyShaderModule(g().dev, nv, nullptr); p.log = "vkCreateShaderModule"; return false; }
    VkShaderModule nsh = VK_NULL_HANDLE;
    static const std::string own_depth = "gl_FragDepth = gl_FragCoord.z;";
    if (const size_t at = conv.fragment.find(own_depth); at != std::string::npos && g().create_rp2) {
        std::string src = conv.fragment; src.erase(at, own_depth.size());
        std::vector<uint32_t> spv;
        if (compile_cached(Stage::Fragment, src, &spv, &err)) { mi.codeSize = spv.size() * 4; mi.pCode = spv.data(); if (vkCreateShaderModule(g().dev, &mi, nullptr, &nsh) != VK_SUCCESS) nsh = VK_NULL_HANDLE; }
    }
    VkShaderModule ov = p.vs, of = p.fs, os = p.fs_shared;
    if (ov || of) defer([ov, of, os]() { if (os) vkDestroyShaderModule(G->dev, os, nullptr); if (ov) vkDestroyShaderModule(G->dev, ov, nullptr); if (of) vkDestroyShaderModule(G->dev, of, nullptr); });
    p.vs = nv; p.fs = nf; p.fs_shared = nsh;
    p.uid = g().next_gen++;
    p.vs_h = pspvk::cache_hash(Stage::Vertex, conv.vertex); p.fs_h = pspvk::cache_hash(Stage::Fragment, conv.fragment);
    p.conv = std::move(conv);
    p.shadow.assign(p.conv.ubo_size ? p.conv.ubo_size : 16, 0);
    p.dirty = true;
    p.psize_idx = -1;
    for (size_t i = 0; i < p.conv.uniforms.size(); i++) if (p.conv.uniforms[i].name == "u_psize") p.psize_idx = (int)i;
    p.linked = true;
    return true;
}

// ------------------------------------------------------------------------------------------------------------------
// Draw
// ------------------------------------------------------------------------------------------------------------------

static bool is_attachment_of(const Img* im, const Target& t) { return im == t.color || im == t.color1 || im == t.depth; }

// A draw samples the colour image it renders into (the GE's in-place glow/blur passes). The hardware reads the pre-draw
// contents; Vulkan forbids a feedback loop, so copy the target to a scratch image and sample that.
static Img* snapshot_of(Img& src) {
    Img& sn = g().snap;
    if (!sn.valid() || sn.w != src.w || sn.h != src.h || sn.fmt != src.fmt) {
        defer_destroy(sn);
        sn = Img{};
        create_img(sn, src.fmt, src.w, src.h, 1, kTexUsage, VK_IMAGE_ASPECT_COLOR_BIT, true);
    }
    g_end_reason = "feedback"; end_pass();
    VkCommandBuffer cb = main_cb();
    barrier(cb, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    barrier(cb, sn, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy rg{};
    rg.srcSubresource = rg.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    rg.extent = {(uint32_t)src.w, (uint32_t)src.h, 1};
    vkCmdCopyImage(cb, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sn.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
    barrier(cb, sn, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    sn.valid_levels = 1;
    sn.used_serial = src.used_serial = g().serial;
    g().feedback_draws++;
    return &sn;
}

static uint32_t g_instances = 1;
void set_instances(int n) { g_instances = uint32_t(n); }
bool can_instance() { return G && G->ctx.has_clip_distance(); }
// ---- noted draws (mirror_to, vkgl.h) ----
struct MirrorDraw {
    VkPipeline pipe; float vp[4]; float dr[2]; float bc[4]; uint32_t st_cmask, st_ref;
    uint32_t ubo_off; VkDescriptorSet set1;
    GLuint tex[kMaxSamplerBindings]; uint64_t tex_gen[kMaxSamplerBindings]; int ntex;   // to bring back to the sampled layout; 0 = not a GL texture
    GLuint vb_gl[kMaxAttribs]; VkBuffer vb[kMaxAttribs]; int nb;
    uint32_t first_seg, nseg;
};
struct Mirror {
    bool on = false, clear = false, depth = true;
    GLuint fbo = 0; GLenum src = 0, dst = 0; int times = 1;
    std::vector<MirrorDraw> draws;
    std::vector<VkMultiDrawInfoEXT> segs;
};
static Mirror g_mirror;
void mirror_begin(GLuint fbo, GLenum src, GLenum dst, bool clear, int times, bool depth) {
    Mirror& m = g_mirror;
    if (m.fbo != fbo) { mirror_run(); m.fbo = fbo; }
    if (clear) { m.draws.clear(); m.segs.clear(); m.clear = true; }
    m.src = src; m.dst = dst; m.times = times; m.depth = depth; m.on = true;
}
void mirror_end() { g_mirror.on = false; }
uint64_t mirror_epoch() { return g_mirror_epoch; }
void mirror_forget(GLuint fbo) {
    Mirror& m = g_mirror;
    if (m.fbo != fbo) return;
    m.draws.clear(); m.segs.clear(); m.clear = false;
    g_mirror_epoch++;
}
void mirror_run() {
    Mirror& m = g_mirror;
    m.on = false;
    if (m.draws.empty() && !m.clear) return;
    const Target t = resolve(m.fbo);
    if (t.color) {
        bool ended = false;
        for (MirrorDraw& d : m.draws) for (int b = 0; b < d.ntex; b++) {   // a texture drawn into or uploaded since
            Tex* x = d.tex[b] ? get_tex(d.tex[b]) : nullptr;
            if (!x || x->img.gen != d.tex_gen[b]) continue;
            if (x->img.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
                if (!ended) { g_end_reason = "mirror"; end_pass(); ended = true; }
                barrier(main_cb(), x->img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
            x->img.used_serial = g().serial;
        }
        ClearReq c{}; c.flags = 1;
        begin_pass(m.fbo, t, m.clear ? &c : nullptr, true);
        VkCommandBuffer cb = main_now();
        const VkRect2D sc{{0, 0}, {(uint32_t)t.w, (uint32_t)t.h}};
        vkCmdSetScissor(cb, 0, 1, &sc);
        vkCmdSetStencilWriteMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, 0);
        const MirrorDraw* p = nullptr;   // the previous draw: only what changed is set again
        for (const MirrorDraw& d : m.draws) {
            if (!p || p->pipe != d.pipe) vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, d.pipe);
            if (!p || std::memcmp(p->vp, d.vp, sizeof d.vp) != 0 || std::memcmp(p->dr, d.dr, sizeof d.dr) != 0) {
                const VkViewport v{d.vp[0], d.vp[1], d.vp[2], d.vp[3], d.dr[0], d.dr[1]};
                vkCmdSetViewport(cb, 0, 1, &v);
            }
            if (!p || std::memcmp(p->bc, d.bc, sizeof d.bc) != 0) vkCmdSetBlendConstants(cb, d.bc);
            if (!p || p->st_cmask != d.st_cmask) vkCmdSetStencilCompareMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, d.st_cmask);
            if (!p || p->st_ref != d.st_ref) vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_AND_BACK, d.st_ref);
            if (!p || p->ubo_off != d.ubo_off) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g().pipe_layout, 0, 1, &fr().set0, 1, &d.ubo_off);
            if (!p || p->set1 != d.set1) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, g().pipe_layout, 1, 1, &d.set1, 0, nullptr);
            if (d.nb && (!p || p->nb < d.nb || std::memcmp(p->vb, d.vb, sizeof(VkBuffer) * d.nb) != 0)) {
                const VkDeviceSize zero[kMaxAttribs] = {};
                vkCmdBindVertexBuffers(cb, 0, d.nb, d.vb, zero);
            }
            for (int i = 0; i < d.nb; i++) if (Buffer* bf = get_buf(d.vb_gl[i])) if (bf->buf == d.vb[i] && bf->mirror_epoch == g_mirror_epoch) note_read(*bf, bf->note_lo, bf->note_hi);
            if (g().multi_draw && d.nseg > 1) {
                for (uint32_t i = 0; i < d.nseg; i += 256) g().cmd_draw_multi(cb, std::min(256u, d.nseg - i), &m.segs[d.first_seg + i], 1, 0, sizeof(VkMultiDrawInfoEXT));
            } else for (uint32_t i = 0; i < d.nseg; i++) vkCmdDraw(cb, m.segs[d.first_seg + i].vertexCount, 1, m.segs[d.first_seg + i].firstVertex, 0);
            p = &d;
        }
        g().draws += m.segs.size();
        // begin_pass's state cache does not know what was set here
        g_end_reason = "mirror"; end_pass();
    }
    m.draws.clear(); m.segs.clear(); m.clear = false;
    g_mirror_epoch++;
}

void draw_arrays(GLenum mode, GLint first, GLsizei count) { draw_multi(mode, &first, &count, 1); }

// The many short strips of one GE draw as one indexed draw (0xFFFF starts the next strip): a tile-based chip goes through every draw of the
// list again for each tile, whatever its size. False = not possible, draw them one by one. PSPRECOMP_VK_JOIN=0: never;
// =alt (test): on and off in turn, 40 pictures each, so one run can compare both (sp_vk_join).
static bool join_segments(VkCommandBuffer cb, bool strips, const GLint* firsts, const GLsizei* counts, GLsizei n, GLint lo, GLint hi) {
    static const char mode = [] { const char* e = ENV_HOT("PSPRECOMP_VK_JOIN"); return e ? e[0] : '1'; }();
    if (mode == '0' || hi - lo > 0xFFFF || !ab_on("join")) return false;
    if (mode == 'a') {
        static int was = -1;
        const int on = int(g().frame_epoch / 40 & 1);
        if (on != was) { was = on; std::fprintf(stderr, "[VKGL] join test: %s\n", on ? "joined" : "one by one"); }
        if (!on) return false;
    }
    Frame& f = fr();
    size_t need = 0;
    for (GLsizei i = 0; i < n; i++) need += size_t(std::max(0, counts[i])) + 1;
    if (!f.idx.map || f.idx_off + need > f.idx.size / 2) return false;
    uint16_t* const base = static_cast<uint16_t*>(f.idx.map) + f.idx_off; uint16_t* o = base;
    for (GLsizei i = 0; i < n; i++) {
        if (counts[i] <= 0) continue;
        if (strips && o != base) *o++ = 0xFFFF;
        const uint32_t a = uint32_t(firsts[i] - lo);
        for (GLsizei j = 0; j < counts[i]; j++) *o++ = uint16_t(a + uint32_t(j));
    }
    const uint32_t cnt = uint32_t(o - base), at = uint32_t(f.idx_off), inst = g_instances;
    if (!cnt) return true;
    f.idx_off += cnt;
    if (!g().idx_bound) { cmd([cb, b = f.idx.buf](const void*) { vkCmdBindIndexBuffer(cb, b, 0, VK_INDEX_TYPE_UINT16); }); g().idx_bound = true; }
    cmd([cb, cnt, inst, at, lo](const void*) { vkCmdDrawIndexed(cb, cnt, inst, at, lo, 0); });
    g().joined_draws++; g().joined_strips += uint64_t(n);
    return true;
}

void draw_multi(GLenum mode, const GLint* firsts, const GLsizei* counts, GLsizei ndraws, const IndexRange* ix) {
    Tmr tdraw(&G->t_draw);
    GLState& s = st();
    if (s.discard || ndraws <= 0) return;
    Program* p = get_prog(s.program);
    static const bool trace = ENV_HOT("PSPRECOMP_VK_TRACE") != nullptr;
    if (trace) std::fprintf(stderr, "[VKTRACE] draw prog=%u linked=%d fbo=%u n=%d first=%d count=%d vp=%d,%d,%d,%d blend=%d depth=%d\n", s.program, p ? p->linked : -1, s.draw_fbo, ndraws, firsts[0], counts[0], s.vp[0], s.vp[1], s.vp[2], s.vp[3], s.blend, s.depth_test);
    if (trace && p && p->linked && p->conv.samplers.empty()) {
        Vao* tv = get_vao(s.vao);
        for (int loc = 0; tv && loc < 2; loc++) {
            const Attrib& a = tv->a[loc];
            Buffer* bf = get_buf(a.buffer);
            std::fprintf(stderr, "[VKTRACE]  attr %d en=%d size=%d type=0x%x stride=%d off=%zu buf=%u store=%p map=%p inputs=0x%x\n", loc, a.enabled, a.size, a.type, a.stride, a.offset, a.buffer, bf ? (void*)bf->buf : nullptr, bf ? bf->map : nullptr, p->conv.vertex_inputs);
            if (bf && bf->map && loc == 0) { const float* f = (const float*)((char*)bf->map + a.offset); std::fprintf(stderr, "[VKTRACE]  first floats %g %g | %g %g\n", f[0], f[1], f[6], f[7]); }
        }
        float res[2] = {0, 0};
        if (const pspvk::UniformMember* u = p->conv.find("u_res")) std::memcpy(res, &p->shadow[u->offset], 8);
        std::fprintf(stderr, "[VKTRACE]  u_res %g %g\n", res[0], res[1]);
    }
    if (!p || !p->linked) return;
    Target t = resolve(s.draw_fbo);
    if (!t.color) return;

    uint32_t topo;
    switch (mode) {
    case GL_POINTS: topo = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
    case GL_LINES: topo = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
    case GL_LINE_STRIP: topo = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
    case GL_TRIANGLE_STRIP: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
    case GL_TRIANGLE_FAN: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN; break;
    case GL_TRIANGLES: topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
    default: return;
    }

    // 1. sampled images: resolve and make sure each is in SHADER_READ_ONLY (outside a render pass).
    const size_t nsamp = p->conv.samplers.size();
    Img* simg[kMaxSamplerBindings] = {};
    VkSampler ssmp[kMaxSamplerBindings] = {};
    bool need_barrier = false;
    for (size_t b = 0; b < nsamp; b++) {
        const int unit = p->unit[b];
        Tex* tx = get_tex(s.unit_tex[unit]);
        Img* im = tx && tx->img.valid() && tx->img.valid_levels > 0 ? &tx->img : nullptr;
        if (im && is_attachment_of(im, t)) {
            if (im == t.depth || im == t.color1) im = nullptr;   // sampling the depth buffer / second target while drawing: not used by the runtime
            else {
                // reuse the snapshot if an earlier binding of this draw already took one
                Img* prev = nullptr;
                for (size_t q = 0; q < b; q++) if (simg[q] == &g().snap) prev = simg[q];
                im = prev ? prev : snapshot_of(*im);
            }
        }
        SamplerParams def;
        const SamplerParams* sp = &def;
        if (Sampler* so = get_sampler(s.unit_sampler[unit])) sp = &so->sp; else if (tx) sp = &tx->sp;
        if (!im) { im = &g().dummy; }
        simg[b] = im;
        ssmp[b] = vk_sampler(*sp, im->valid_levels);
        if (im->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) need_barrier = true;
    }
    if (need_barrier) {
        g_end_reason = "sample-barrier"; end_pass();
        VkCommandBuffer cb = main_cb();
        for (size_t b = 0; b < nsamp; b++) barrier(cb, *simg[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    for (size_t b = 0; b < nsamp; b++) simg[b]->used_serial = g().serial;

    // 2. render pass
    // Depth is only needed by draws that test it or the stencil (GL: depth writes need the test). Other passes get no depth attachment.
    begin_pass(s.draw_fbo, t, nullptr, s.depth_test || s.stencil);
    const VkCommandBuffer cb = fr().main;   // from here on only through cmd()

    // 3. pipeline
    PipeKey k;
    std::memset(&k, 0, sizeof k);
    k.prog = p->uid;
    k.rp = (uint64_t)(uintptr_t)g().pass_rp;
    k.ncolor = (uint8_t)g().pass_ncolor;
    k.topology = topo;
    const bool has_depth = g().pass_has_depth;
    k.flags = (s.depth_test ? 1 : 0) | (s.depth_mask ? 2 : 0) | (s.stencil ? 4 : 0) | (s.blend ? 8 : 0) | (s.cull ? 16 : 0) | (has_depth ? 32 : 0) | (g().full_rate && g().rate_passes.count(g().pass_rp) ? 64 : 0);
    k.cmask = s.color_mask;
    k.depth_func = (uint8_t)cop(s.depth_func);
    k.stencil_func = (uint8_t)cop(s.stencil_func); k.sfail = (uint8_t)sop(s.sfail); k.zfail = (uint8_t)sop(s.zfail); k.zpass = (uint8_t)sop(s.zpass);
    k.cull = s.cull_mode == GL_BACK ? 0 : s.cull_mode == GL_FRONT ? 1 : 2;
    k.bsrc_rgb = (uint8_t)bfactor(s.bl.src_rgb); k.bdst_rgb = (uint8_t)bfactor(s.bl.dst_rgb);
    k.bsrc_a = (uint8_t)bfactor(s.bl.src_a); k.bdst_a = (uint8_t)bfactor(s.bl.dst_a);
#ifdef PSPRECOMP_OPENXR
    if (s.draw_fbo == 0) g().xr_panel = true;
    if (s.draw_fbo == 0 && s.blend && s.bl.src_rgb == GL_SRC_ALPHA && psp_xr::active()) {   // the panel lies over the scene: its alpha must say how much of the scene it covers
        k.bsrc_a = (uint8_t)bfactor(GL_ONE); k.bdst_a = (uint8_t)bfactor(s.bl.dst_rgb == GL_ONE ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    }
#endif
    k.beq_rgb = (uint8_t)bop(s.bl.eq_rgb); k.beq_a = (uint8_t)bop(s.bl.eq_a);
    Vao* vao = get_vao(s.vao);
    VkBuffer vbufs[kMaxAttribs];
    GLuint vbuf_gl[kMaxAttribs] = {};
    int nb = 0;
    uint32_t nattr = 0;
    for (int loc = 0; loc < kMaxAttribs; loc++) {
        if (!(p->conv.vertex_inputs & (1u << loc))) continue;   // not consumed by the shader
        const Attrib* a = vao ? &vao->a[loc] : nullptr;
        Buffer* bf = a && a->enabled ? get_buf(a->buffer) : nullptr;
        int binding = -1;
        uint32_t fmt, stride, off;
        if (bf && bf->buf) {
            fmt = attr_format(a->size, a->type, a->normalized);
            stride = a->stride ? (uint32_t)a->stride : attr_bytes(a->size, a->type);
            off = (uint32_t)a->offset;
            for (int i = 0; i < nb; i++) if (vbuf_gl[i] == a->buffer && k.strides[i] == stride) { binding = i; break; }
            if (binding < 0) { binding = nb++; vbuf_gl[binding] = a->buffer; vbufs[binding] = bf->buf; k.strides[binding] = stride; }
        } else {
            fmt = VK_FORMAT_R32G32B32A32_SFLOAT; off = 0;
            for (int i = 0; i < nb; i++) if (vbuf_gl[i] == ~0u && k.strides[i] == 0) { binding = i; break; }
            if (binding < 0) { binding = nb++; vbuf_gl[binding] = ~0u; vbufs[binding] = g().dummy_vb.buf; k.strides[binding] = 0; }
        }
        k.attr[nattr][0] = loc; k.attr[nattr][1] = binding; k.attr[nattr][2] = fmt; k.attr[nattr][3] = off; nattr++;
    }
    k.nattr = (uint8_t)nattr; k.nbind = (uint8_t)nb;
    canonical_key(k);
    VkPipeline pipe;
    if (g().last_key_valid && std::memcmp(&k, &g().last_key, sizeof k) == 0) pipe = g().last_pipe;   // same state as the previous draw
    else {
        auto it = g().pipelines.find(k);
        if (it == g().pipelines.end()) { pipe = make_pipeline(k, *p); g().pipelines.emplace(k, pipe); } else pipe = it->second;
        g().last_key = k; g().last_pipe = pipe; g().last_key_valid = pipe != VK_NULL_HANDLE;
    }
    if (!pipe) return;
    if (g().bound_pipe != pipe) { cmd([cb, pipe](const void*) { vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); }); g().bound_pipe = pipe; }

    // 4. dynamic state
    const int vp[4] = {s.vp[0], s.vp[1], s.vp[2], s.vp[3]};
    int cut[4] = {0, 0, t.w, t.h};   // glScissor (GL orientation, as the picture is stored)
    if (s.scissor) for (int i = 0; i < 2; i++) { const int most = cut[2 + i], a = std::clamp(s.sc_rect[i], 0, most); cut[2 + i] = std::clamp(s.sc_rect[i] + s.sc_rect[2 + i], a, most) - a; cut[i] = a; }
    if (std::memcmp(cut, g().cache_sc, sizeof cut) != 0 || std::memcmp(vp, g().cache_vp, sizeof vp) != 0 || g().cache_dr[0] != s.depth_range[0] || g().cache_dr[1] != s.depth_range[1]) {
        VkViewport v{(float)vp[0], (float)vp[1], (float)vp[2], (float)vp[3], (float)std::clamp(s.depth_range[0], 0.0, 1.0), (float)std::clamp(s.depth_range[1], 0.0, 1.0)};
        const VkRect2D sc{{cut[0], cut[1]}, {(uint32_t)cut[2], (uint32_t)cut[3]}};
        cmd([cb, v, sc](const void*) { vkCmdSetViewport(cb, 0, 1, &v); vkCmdSetScissor(cb, 0, 1, &sc); });
        std::memcpy(g().cache_sc, cut, sizeof cut); std::memcpy(g().cache_vp, vp, sizeof vp); g().cache_dr[0] = s.depth_range[0]; g().cache_dr[1] = s.depth_range[1];
    }
    if (std::memcmp(g().cache_bc, s.blend_color, sizeof s.blend_color) != 0) { cmd([cb](const void* bc) { vkCmdSetBlendConstants(cb, static_cast<const float*>(bc)); }, s.blend_color, sizeof s.blend_color); std::memcpy(g().cache_bc, s.blend_color, sizeof s.blend_color); }
    if (g().cache_st[0] != (int)s.stencil_cmask || g().cache_st[1] != (int)s.stencil_wmask || g().cache_st[2] != s.stencil_ref) {
        const uint32_t cm = s.stencil_cmask & 0xFF, wm = s.stencil_wmask & 0xFF, ref = (uint32_t)s.stencil_ref & 0xFF;
        cmd([cb, cm, wm, ref](const void*) {
            vkCmdSetStencilCompareMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, cm);
            vkCmdSetStencilWriteMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, wm);
            vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_AND_BACK, ref);
        });
        g().cache_st[0] = (int)s.stencil_cmask; g().cache_st[1] = (int)s.stencil_wmask; g().cache_st[2] = s.stencil_ref;
    }

    // 5. uniforms (dynamic UBO) and samplers (descriptor set 1)
    if (p->psize_idx >= 0 && s.point_size_set) {
        const UniformMember& u = p->conv.uniforms[p->psize_idx];
        float cur; std::memcpy(&cur, &p->shadow[u.offset], 4);
        if (cur != s.point_size) { std::memcpy(&p->shadow[u.offset], &s.point_size, 4); p->dirty = true; }
    }
    Frame& f = fr();
    if (p->dirty || p->upload_epoch != g().frame_epoch) {
        p->upload_epoch = g().frame_epoch;
        const size_t sz = (p->shadow.size() + g().ubo_align - 1) & ~size_t(g().ubo_align - 1);
        if (f.ubo_off + sz > f.ubo.size) f.ubo_off = 0;   // exhausted (sized for >10k uniform updates a frame); wraps over finished data
        std::memcpy((char*)f.ubo.map + f.ubo_off, p->shadow.data(), p->shadow.size());
        p->last_offset = (uint32_t)f.ubo_off;
        f.ubo_off += sz;
        p->dirty = false;
    }
    VkDescriptorSet set1 = VK_NULL_HANDLE;
    if (nsamp) {
        uint64_t key = 1469598103934665603ull ^ nsamp;
        for (size_t b = 0; b < nsamp; b++) { key = (key ^ (uint64_t)(uintptr_t)simg[b]->view) * 1099511628211ull; key = (key ^ (uint64_t)(uintptr_t)ssmp[b]) * 1099511628211ull; }
        auto si = f.tex_sets.find(key);
        if (si != f.tex_sets.end()) set1 = si->second;
        else {
            set1 = alloc_set1(g().set1_layout);
            VkDescriptorImageInfo ii[kMaxSamplerBindings]; VkWriteDescriptorSet w[kMaxSamplerBindings];
            // Bindings the program does not use still get a valid descriptor (the layout has all of them).
            for (int b = 0; b < kMaxSamplerBindings; b++) {
                const size_t bb = (size_t)b < nsamp ? (size_t)b : 0;
                ii[b] = {ssmp[bb], simg[bb]->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                w[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w[b].dstSet = set1; w[b].dstBinding = b; w[b].descriptorCount = 1;
                w[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[b].pImageInfo = &ii[b];
            }
            vkUpdateDescriptorSets(g().dev, kMaxSamplerBindings, w, 0, nullptr);
            f.tex_sets[key] = set1;
        }
    } else {
        // Programs without samplers still use the shared pipeline layout; bind the dummy set once per frame.
        uint64_t key = 0x5a5a;
        auto si = f.tex_sets.find(key);
        if (si != f.tex_sets.end()) set1 = si->second;
        else {
            set1 = alloc_set1(g().set1_layout);
            VkDescriptorImageInfo ii{vk_sampler(SamplerParams(), 1), g().dummy.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w[kMaxSamplerBindings];
            for (int b = 0; b < kMaxSamplerBindings; b++) {
                w[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w[b].dstSet = set1; w[b].dstBinding = b; w[b].descriptorCount = 1;
                w[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[b].pImageInfo = &ii;
            }
            vkUpdateDescriptorSets(g().dev, kMaxSamplerBindings, w, 0, nullptr);
            f.tex_sets[key] = set1;
        }
    }
    const VkPipelineLayout lay = g().pipe_layout;
    if (g().cache_ubo_off != p->last_offset) {
        cmd([cb, lay, set0 = f.set0, off = p->last_offset](const void*) { vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lay, 0, 1, &set0, 1, &off); });
        g().cache_ubo_off = p->last_offset;
    }
    if (g().cache_set1 != set1) {
        cmd([cb, lay, set1](const void*) { vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lay, 1, 1, &set1, 0, nullptr); });
        g().cache_set1 = set1;
    }

    if (p->conv.uses_rt) {
        // ray-query programs need this frame's acceleration structure; without one the draw is skipped (the scene was not built)
        if (!g().rt_on || !g().rt_ready[g().cur]) return;
        cmd([cb, lay, set2 = g().rt_set[g().cur]](const void*) { vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lay, 2, 1, &set2, 0, nullptr); });
    }

    // 6. vertex buffers + draw
    GLint lo = firsts[0], hi = firsts[0] + counts[0];
    {
        for (GLsizei i = 1; i < ndraws; i++) { lo = std::min(lo, firsts[i]); hi = std::max(hi, firsts[i] + counts[i]); }
        for (int loc = 0; loc < kMaxAttribs; loc++) {
            const Attrib* a = vao ? &vao->a[loc] : nullptr;
            if (!a || !a->enabled || !(p->conv.vertex_inputs & (1u << loc))) continue;
            Buffer* bf = get_buf(a->buffer);
            if (!bf) continue;
            const size_t stride = a->stride ? (size_t)a->stride : attr_bytes(a->size, a->type);
            const size_t r0 = a->offset + (size_t)lo * stride, r1 = a->offset + (size_t)(hi - 1) * stride + attr_bytes(a->size, a->type);   // end of the last vertex's attribute, not past it
            note_read(*bf, r0, r1);
            if (g_mirror.on) {
                const bool more = bf->mirror_epoch == g_mirror_epoch;
                bf->note_lo = more ? std::min(bf->note_lo, r0) : r0; bf->note_hi = more ? std::max(bf->note_hi, r1) : r1;
                bf->mirror_epoch = g_mirror_epoch;
            }
        }
    }
    bool vb_changed = false;
    for (int i = 0; i < nb; i++) if (g().cache_vb[i] != vbufs[i]) vb_changed = true;
    if (vb_changed && nb) {
        cmd([cb, nb](const void* vb) { const VkDeviceSize zero[kMaxAttribs] = {}; vkCmdBindVertexBuffers(cb, 0, nb, static_cast<const VkBuffer*>(vb), zero); }, vbufs, sizeof(VkBuffer) * nb);
        for (int i = 0; i < nb; i++) g().cache_vb[i] = vbufs[i];
    }
    psp_spike::count_draws((unsigned)ndraws);
    const uint32_t inst = g_instances;
    const auto one = [&](GLint c, GLint at) { cmd([cb, inst, c, at](const void*) { vkCmdDraw(cb, (uint32_t)c, inst, (uint32_t)at, 0); }); };
    if (ix) {
        Buffer* eb = vao ? get_buf(vao->element) : nullptr;
        if (!eb || !eb->buf || (ix->first + ix->count) * 4 > eb->size) return;
        note_read(*eb, ix->first * 4, (ix->first + ix->count) * 4);
        cmd([cb, inst, b = eb->buf, n = ix->count, at = (uint32_t)ix->first](const void*) { vkCmdBindIndexBuffer(cb, b, 0, VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(cb, n, inst, at, 0, 0); });
        g().idx_bound = false;   // (join_segments' own)
    } else if (ndraws == 1) {
        if (counts[0] > 0) one(counts[0], firsts[0]);
    } else if (join_segments(cb, topo == VK_PRIMITIVE_TOPOLOGY_LINE_STRIP || topo == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP || topo == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN, firsts, counts, ndraws, lo, hi)) {
    } else if (g().multi_draw) {
        VkMultiDrawInfoEXT mi[256];
        for (GLsizei base = 0; base < ndraws; base += 256) {
            const uint32_t n = (uint32_t)std::min<GLsizei>(256, ndraws - base);
            for (uint32_t i = 0; i < n; i++) mi[i] = {(uint32_t)firsts[base + i], (uint32_t)counts[base + i]};
            cmd([cb, inst, n, draw = g().cmd_draw_multi](const void* m) { draw(cb, n, static_cast<const VkMultiDrawInfoEXT*>(m), inst, 0, sizeof(VkMultiDrawInfoEXT)); }, mi, n * sizeof mi[0]);
        }
    } else {
        for (GLsizei i = 0; i < ndraws; i++) if (counts[i] > 0) one(counts[i], firsts[i]);
    }
    g().draws += (uint64_t)ndraws;
    if (g_mirror.on && !p->conv.uses_rt && !ix) {   // (indexed draws add no light: the caller sees to it)
      // note the draw for the highlight layer
        const Target mt = resolve(g_mirror.fbo);
        if (mt.color && mt.depth) {
            PipeKey mk = k;
            mk.rp = (uint64_t)(uintptr_t)get_rp(mt.color->fmt, VK_FORMAT_UNDEFINED, mt.depth->fmt);
            mk.ncolor = 1; mk.cmask = 15;
            mk.flags = (uint8_t)((k.flags & ~(g_mirror.depth ? 2 : 3)) | 8 | 32);
            // the draw's own depth may be in the buffer by now: a strict test would reject it against itself
            if (mk.depth_func == VK_COMPARE_OP_LESS) mk.depth_func = VK_COMPARE_OP_LESS_OR_EQUAL;
            if (mk.depth_func == VK_COMPARE_OP_GREATER) mk.depth_func = VK_COMPARE_OP_GREATER_OR_EQUAL;
            mk.sfail = mk.zfail = mk.zpass = VK_STENCIL_OP_KEEP;
            mk.bsrc_rgb = mk.bsrc_a = (uint8_t)bfactor(g_mirror.src); mk.bdst_rgb = mk.bdst_a = (uint8_t)bfactor(g_mirror.dst);
            mk.beq_rgb = mk.beq_a = VK_BLEND_OP_ADD;
            canonical_key(mk);
            auto it = g().pipelines.find(mk);
            if (it == g().pipelines.end()) it = g().pipelines.emplace(mk, make_pipeline(mk, *p)).first;
            if (it->second) {
                MirrorDraw d{};
                d.pipe = it->second;
                for (int i = 0; i < 4; i++) { d.vp[i] = (float)vp[i]; d.bc[i] = s.blend_color[i]; }
                d.dr[0] = (float)std::clamp(s.depth_range[0], 0.0, 1.0); d.dr[1] = (float)std::clamp(s.depth_range[1], 0.0, 1.0);
                d.st_cmask = s.stencil_cmask & 0xFF; d.st_ref = (uint32_t)s.stencil_ref & 0xFF;
                d.ubo_off = p->last_offset; d.set1 = set1;
                d.ntex = (int)nsamp;
                for (size_t b = 0; b < nsamp; b++) {
                    Tex* tx = get_tex(s.unit_tex[p->unit[b]]);
                    if (tx && simg[b] == &tx->img) { d.tex[b] = s.unit_tex[p->unit[b]]; d.tex_gen[b] = tx->img.gen; }
                }
                d.nb = nb;
                for (int i = 0; i < nb; i++) { d.vb[i] = vbufs[i]; d.vb_gl[i] = vbuf_gl[i] == ~0u ? 0 : vbuf_gl[i]; }
                d.first_seg = (uint32_t)g_mirror.segs.size();
                for (int n = 0; n < g_mirror.times; n++)
                    for (GLsizei i = 0; i < ndraws; i++) if (counts[i] > 0) g_mirror.segs.push_back(VkMultiDrawInfoEXT{(uint32_t)firsts[i], (uint32_t)counts[i]});
                d.nseg = (uint32_t)g_mirror.segs.size() - d.first_seg;
                g_mirror.draws.push_back(d);
            }
        }
    }
    // Let the GPU start on what is recorded while the CPU keeps recording (GL drivers stream like this; a frame submitted
    // only at the end would run the CPU and the GPU one after the other).
    if (++g().draws_since_submit >= kSubmitEvery) { g().draws_since_submit = 0; flush(); }
}

void clear(GLbitfield mask) {
    GLState& s = st();
    Target t = resolve(s.draw_fbo);
    if (!t.color) return;
    if (s.color_mask != 15 && (mask & GL_COLOR_BUFFER_BIT) && !g().warned_mask) { g().warned_mask = true; std::fprintf(stderr, "[VKGL] glClear with a partial colour mask is cleared in full\n"); }
    const bool clr_depth = (mask & (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT)) != 0;
    if ((mask & GL_DEPTH_BUFFER_BIT) && !g_mirror.draws.empty() && t.depth && resolve(g_mirror.fbo).depth == t.depth) mirror_run();   // they are tested against this depth
    // A scissored clear (the flash bars along the screen edge) covers only the rectangle: no load-op folding, a clear inside a pass.
    VkClearRect cr{{{0, 0}, {(uint32_t)t.w, (uint32_t)t.h}}, 0, 1};
    bool partial = false;
    if (s.scissor && s.sc_rect[2] > 0 && s.sc_rect[3] > 0) {
        const int x0 = std::clamp(s.sc_rect[0], 0, t.w), y0 = std::clamp(s.sc_rect[1], 0, t.h);
        const int x1 = std::clamp(s.sc_rect[0] + s.sc_rect[2], 0, t.w), y1 = std::clamp(s.sc_rect[1] + s.sc_rect[3], 0, t.h);
        if (x1 <= x0 || y1 <= y0) return;
        if (x0 > 0 || y0 > 0 || x1 < t.w || y1 < t.h) { cr.rect = {{x0, y0}, {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)}}; partial = true; }
    }
    if (partial && !pass_matches(s.draw_fbo, t, clr_depth)) begin_pass(s.draw_fbo, t, nullptr, clr_depth);
    if (!partial && !pass_matches(s.draw_fbo, t, clr_depth)) {
        // Starting a pass on this target: fold the clear into the load op. Aspects not cleared keep LOAD.
        ClearReq c{};
        c.flags = ((mask & GL_COLOR_BUFFER_BIT) ? 1u : 0u) | ((mask & GL_DEPTH_BUFFER_BIT) ? 2u : 0u) | ((mask & GL_STENCIL_BUFFER_BIT) ? 4u : 0u);
        for (int i = 0; i < 4; i++) c.color[i] = s.clear_color[i];
        c.depth = (float)s.clear_depth; c.stencil = (uint32_t)s.clear_stencil & 0xFF;
        begin_pass(s.draw_fbo, t, &c, clr_depth);
        g().clears_folded++;
        return;
    }
    VkClearAttachment ca[3]; uint32_t n = 0;
    if (mask & GL_COLOR_BUFFER_BIT) {
        ca[n] = {}; ca[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; ca[n].colorAttachment = 0;
        for (int i = 0; i < 4; i++) ca[n].clearValue.color.float32[i] = s.clear_color[i];
        n++;
        if (t.color1) { ca[n] = ca[n - 1]; ca[n].colorAttachment = 1; n++; }
    }
    if (t.depth && g().pass_has_depth && (mask & (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT))) {
        ca[n] = {};
        if (mask & GL_DEPTH_BUFFER_BIT) ca[n].aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
        if (mask & GL_STENCIL_BUFFER_BIT) ca[n].aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
        ca[n].clearValue.depthStencil = {(float)s.clear_depth, (uint32_t)s.clear_stencil & 0xFF};
        n++;
    }
    if (!n) return;
    vkCmdClearAttachments(main_now(), n, ca, 1, &cr);
}

void blit(int sx0, int sy0, int sx1, int sy1, int dx0, int dy0, int dx1, int dy1, GLbitfield mask, GLenum filter) {
    GLState& s = st();
    Target src = resolve(s.read_fbo), dst = resolve(s.draw_fbo);
    if ((mask & GL_COLOR_BUFFER_BIT) && (!src.color || !dst.color)) return;
    if (!(mask & GL_COLOR_BUFFER_BIT) && (!src.depth || !dst.depth)) return;
    g_end_reason = "blit"; end_pass();
    VkCommandBuffer cb = main_cb();
    Img* simg = (mask & GL_COLOR_BUFFER_BIT) ? src.color : src.depth;
    Img* dimg = (mask & GL_COLOR_BUFFER_BIT) ? dst.color : dst.depth;
    if (!simg || !dimg) return;
#ifdef PSPRECOMP_OPENXR
    if (s.draw_fbo == 0) g().xr_panel = true;   // our settings and the save dialogs, once they stand still, are a copy and not a draw
#endif
    if (simg == dimg && sx0 == dx0 && sy0 == dy0 && sx1 == dx1 && sy1 == dy1) return;   // a copy onto itself
    if (simg == dimg) { std::fprintf(stderr, "[VKGL] blit within one image is not supported (read fbo %u, draw fbo %u, mask 0x%x, src %d,%d-%d,%d dst %d,%d-%d,%d)\n", s.read_fbo, s.draw_fbo, mask, sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1); return; }
    if (g().passprof) { char lb[64]; std::snprintf(lb, sizeof lb, "blit %s %dx%d -> %dx%d", mask & GL_COLOR_BUFFER_BIT ? "colour" : "depth", sx1 - sx0, sy1 - sy0, dx1 - dx0, dy1 - dy0); pp_mark(cb, lb); }
    auto do_blit = [&](Img* si, Img* di, VkImageAspectFlags asp, VkFilter flt) {
        barrier(cb, *si, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        barrier(cb, *di, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        si->used_serial = di->used_serial = g().serial;
        VkImageBlit b{};
        b.srcSubresource = {asp, 0, 0, 1}; b.dstSubresource = {asp, 0, 0, 1};
        b.srcOffsets[0] = {sx0, sy0, 0}; b.srcOffsets[1] = {sx1, sy1, 1};
        b.dstOffsets[0] = {dx0, dy0, 0}; b.dstOffsets[1] = {dx1, dy1, 1};
        vkCmdBlitImage(cb, si->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, di->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, flt);
    };
    if (mask & GL_COLOR_BUFFER_BIT) do_blit(src.color, dst.color, VK_IMAGE_ASPECT_COLOR_BIT, filter == GL_LINEAR ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    if ((mask & (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT)) && src.depth && dst.depth && src.depth != dst.depth) {
        const VkImageAspectFlags asp = VK_IMAGE_ASPECT_DEPTH_BIT | ((mask & GL_STENCIL_BUFFER_BIT) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
        if (sx1 - sx0 == dx1 - dx0 && sy1 - sy0 == dy1 - dy0 && sx1 > sx0 && sy1 > sy0) {   // same size: a copy (the depth format may not support blits)
            barrier(cb, *src.depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            barrier(cb, *dst.depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            src.depth->used_serial = dst.depth->used_serial = g().serial;
            VkImageCopy rg{};
            rg.srcSubresource = {asp, 0, 0, 1}; rg.dstSubresource = {asp, 0, 0, 1};
            rg.srcOffset = {sx0, sy0, 0}; rg.dstOffset = {dx0, dy0, 0}; rg.extent = {(uint32_t)(sx1 - sx0), (uint32_t)(sy1 - sy0), 1};
            vkCmdCopyImage(cb, src.depth->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst.depth->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
        } else do_blit(src.depth, dst.depth, asp, VK_FILTER_NEAREST);
    }
    if (g().passprof) pp_mark(cb, "other");
}

// IEEE half -> float (the fp16 HDR framebuffer is read back as 8-bit screenshots: clamped to 0..1).
static float half_to_float(uint16_t h) {
    const uint32_t e = (h >> 10) & 31, m = h & 1023;
    float v = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? (m ? 0.f : 65504.f) : std::ldexp((float)(m | 1024), (int)e - 25);
    return (h & 0x8000) ? -v : v;
}

bool read_pixels(int x, int y, int w, int h, GLenum fmt, GLenum type, void* out) {
    Target src = resolve(st().read_fbo);
    if (!src.color || w <= 0 || h <= 0) return false;
    g_end_reason = "readpix"; end_pass();
    VkCommandBuffer cb = main_cb();
    barrier(cb, *src.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    src.color->used_serial = g().serial;
    Buffer rb;
    const bool f16 = src.color->fmt == VK_FORMAT_R16G16B16A16_SFLOAT;
    const size_t bytes = (size_t)w * h * (f16 ? 8 : 4);
    if (!alloc_buffer(rb, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true)) return false;
    VkBufferImageCopy rg{};
    rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; rg.imageOffset = {x, y, 0}; rg.imageExtent = {(uint32_t)w, (uint32_t)h, 1};
    vkCmdCopyImageToBuffer(cb, src.color->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &rg);
    finish();
    vmaInvalidateAllocation(g().vma, rb.alloc, 0, VK_WHOLE_SIZE);
    const uint8_t* p = (const uint8_t*)rb.map;
    uint8_t* o = (uint8_t*)out;
    const size_t npx = (size_t)w * h;
    if (src.color->fmt == VK_FORMAT_B10G11R11_UFLOAT_PACK32 && type == GL_FLOAT) {   // 11/11/10-bit floats: halves without the sign and low mantissa bits
        const uint32_t* hp = (const uint32_t*)rb.map;
        float* of = (float*)out;
        for (size_t i = 0; i < npx; i++) {
            of[i * 4] = half_to_float((uint16_t)((hp[i] & 0x7FF) << 4)); of[i * 4 + 1] = half_to_float((uint16_t)(((hp[i] >> 11) & 0x7FF) << 4));
            of[i * 4 + 2] = half_to_float((uint16_t)((hp[i] >> 22) << 5)); of[i * 4 + 3] = 1.f;
        }
        destroy_buffer_now(rb);
        return true;
    }
    if (f16 && type == GL_FLOAT) {   // raw values (highlight layer statistics): fp16 -> float, not clamped
        const uint16_t* hp = (const uint16_t*)rb.map;
        float* of = (float*)out;
        for (size_t i = 0; i < npx * 4; i++) of[i] = half_to_float(hp[i]);
        destroy_buffer_now(rb);
        return true;
    }
    if (f16) {
        const uint16_t* hp = (const uint16_t*)rb.map;
        const bool bgra = fmt == GL_BGRA;
        for (size_t i = 0; i < npx; i++)
            for (int c = 0; c < 4; c++) {
                float v = half_to_float(hp[i * 4 + c]);
                v = v < 0.f ? 0.f : v > 1.f ? 1.f : v;
                o[i * 4 + (bgra && c < 3 ? 2 - c : c)] = (uint8_t)(v * 255.f + 0.5f);
            }
    } else if (fmt == GL_BGRA) for (size_t i = 0; i < npx; i++) { o[i*4+0] = p[i*4+2]; o[i*4+1] = p[i*4+1]; o[i*4+2] = p[i*4+0]; o[i*4+3] = p[i*4+3]; }
    else std::memcpy(o, p, bytes);
    destroy_buffer_now(rb);
    (void)type;
    return true;
}

// ------------------------------------------------------------------------------------------------------------------
// Init / present
// ------------------------------------------------------------------------------------------------------------------

static bool create_fb0(int w, int h) {
    if (g().fb0_color.valid()) {
        defer_destroy(g().fb0_color); defer_destroy(g().fb0_depth);
        g().fb0_color = Img{}; g().fb0_depth = Img{};
        if (g().fb0.fb) { VkFramebuffer old = g().fb0.fb; defer([old]() { vkDestroyFramebuffer(G->dev, old, nullptr); }); g().fb0.fb = VK_NULL_HANDLE; }
        if (g().fb0.fb_nd) { VkFramebuffer old = g().fb0.fb_nd; defer([old]() { vkDestroyFramebuffer(G->dev, old, nullptr); }); g().fb0.fb_nd = VK_NULL_HANDLE; }
    }
    // An HDR swapchain needs a float default framebuffer: the final pass (psp_post.cpp) writes scRGB nits / 80, or the PQ-encoded signal, into it.
    const VkFormat fb0_fmt = g().ctx.swapchain().hdr ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM;
    if (!create_img(g().fb0_color, fb0_fmt, w, h, 1, kTexUsage, VK_IMAGE_ASPECT_COLOR_BIT)) return false;
    create_img(g().fb0_depth, g().depth_fmt, w, h, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
    g().fb0_color.valid_levels = 1;
    g().fb0_w = w; g().fb0_h = h;
    // start black
    VkCommandBuffer cb = upload_cb();
    barrier(cb, g().fb0_color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue cv{}; VkImageSubresourceRange rg{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, g().fb0_color.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &rg);
    barrier(cb, g().fb0_color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    return true;
}

bool core_init(SDL_Window* w, int vsync, std::string* err) {
    G = new Globals();
    Globals& gl = *G;
    gl.window = w; gl.vsync = vsync;
    ContextOptions o;
    o.window = w;
    o.validation = ENV_HOT("PSPRECOMP_VK_VALIDATION") != nullptr;
    // Always ask for ray query when the GPU has it (needs a 1.2 instance); the settings rows / PSPRECOMP_VK_RT, _REFL decide whether it is used.
    o.want_ray_query = !ENV_HOT("PSPRECOMP_VK_NO_RT");
    gl.validation = o.validation;
    if (const char* d = ENV_HOT("PSPRECOMP_VK_DEVICE")) { if (*d >= '0' && *d <= '9') o.device_index = std::atoi(d); else o.device_name = d; }
#ifdef PSPRECOMP_OPENXR
    if (psp_vr::headset_wanted()) {
        std::string xerr;
        if (psp_xr::start(&xerr)) {
            o.xr = true; o.want_ray_query = false;
#ifdef __ANDROID__
            o.window = nullptr;   // (nobody sees it)
#endif
        }
        else psp_vr::no_headset(xerr.c_str());
    }
#endif
    const auto again = [&](const std::string& why) { psp_vr::no_headset(why.c_str()); err->clear(); return core_init(w, vsync, err); };   // the headset does not work with this device: once more without it
    if (!gl.ctx.init(o, err)) {
#ifdef PSPRECOMP_OPENXR
        psp_xr::stop();
#endif
        delete G; G = nullptr;
        return o.xr && again(*err);
    }
    gl.dev = gl.ctx.device();
    gl.vma = (VmaAllocator)gl.ctx.allocator();
    int dw = 0, dh = 0;
    SDL_Vulkan_GetDrawableSize(w, &dw, &dh);
    if (const char* he = ENV_HOT("PSPRECOMP_HDR"); he && he[0]) gl.ctx.set_hdr_wanted(he[0] != '0');
    else gl.ctx.set_hdr_auto();
#ifdef PSPRECOMP_OPENXR
    if (o.xr) gl.ctx.set_hdr_wanted(false);
    if (o.xr && !psp_xr::create_session(gl.ctx.instance(), gl.ctx.physical(), gl.dev, gl.ctx.queue_family(), err)) { core_shutdown(); return again(*err); }
    if (o.xr) {
        std::string e; if (gl.ctx.surface() && !gl.ctx.create_swapchain(dw, dh, 0, &e)) std::fprintf(stderr, "[XR] no picture on the monitor: %s\n", e.c_str());
        psp_xr::panel_size(&dw, &dh);
    } else
#endif
    if (!gl.ctx.create_swapchain(dw, dh, vsync, err)) { core_shutdown(); return false; }
    gl.ts_period = gl.ctx.props().limits.timestampPeriod;
    gl.passprof_env = ENV_HOT("PSPRECOMP_VK_PASSPROF") != nullptr;
    gl.passprof = gl.passprof_env;
    { const char* sy = ENV_HOT("PSPRECOMP_VK_SYNC"); g_narrow_sync = sy && !std::strcmp(sy, "narrow"); }
    if (gl.ctx.has_multi_draw() && !ENV_HOT("PSPRECOMP_VK_NO_MULTIDRAW")) {
        gl.cmd_draw_multi = (PFN_vkCmdDrawMultiEXT)vkGetDeviceProcAddr(gl.dev, "vkCmdDrawMultiEXT");
        gl.multi_draw = gl.cmd_draw_multi != nullptr;
    }
    if (gl.ctx.rate_texel().width) gl.create_rp2 = (PFN_vkCreateRenderPass2KHR)vkGetDeviceProcAddr(gl.dev, "vkCreateRenderPass2KHR");
    if (const char* e = ENV_HOT("PSPRECOMP_XR_FOVEATION"); e && gl.create_rp2) { gl.fov_env = true; if (std::sscanf(e, "%f,%f", &gl.fov_at[0], &gl.fov_at[1]) != 2) gl.fov_at[0] = 0; }
    std::fprintf(stderr, "[VKGL] multi-draw: %s\n", gl.multi_draw ? "VK_EXT_multi_draw" : "loop of vkCmdDraw");
    if (const char* e = ENV_HOT("PSPRECOMP_VK_AB")) { gl.ab_every = std::max(0, std::atoi(e)); if (const char* c = std::strchr(e, ',')) gl.ab_what = c + 1; }
    gl.no_present = ENV_HOT("PSPRECOMP_VK_NO_PRESENT") != nullptr;
    if (const char* e = ENV_HOT("PSPRECOMP_VK_SUBMIT_EVERY")) kSubmitEvery = std::atoi(e) > 0 ? std::atoi(e) : 1 << 30;
    gl.ubo_align = (uint32_t)std::max<VkDeviceSize>(256, gl.ctx.props().limits.minUniformBufferOffsetAlignment);

    // depth/stencil format
    VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(gl.ctx.physical(), VK_FORMAT_D24_UNORM_S8_UINT, &fp);
    if ((fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) && (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) gl.depth_fmt = VK_FORMAT_D24_UNORM_S8_UINT;   // depth "blits" are same-size copies (no blit feature needed)

    std::fprintf(stderr, "[VKGL] depth/stencil format %s, sync mode %s, driver %u, vendor 0x%x\n", gl.depth_fmt == VK_FORMAT_D24_UNORM_S8_UINT ? "D24S8" : "D32S8", g_narrow_sync ? "narrow" : "full", gl.ctx.props().driverVersion, gl.ctx.props().vendorID);

    // layouts
    VkDescriptorSetLayoutBinding b0{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo l0{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; l0.bindingCount = 1; l0.pBindings = &b0;
    vkcheck(vkCreateDescriptorSetLayout(gl.dev, &l0, nullptr, &gl.set0_layout), "set0 layout");
    VkDescriptorSetLayoutBinding b1[kMaxSamplerBindings];
    for (int i = 0; i < kMaxSamplerBindings; i++) b1[i] = {(uint32_t)i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo l1{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; l1.bindingCount = kMaxSamplerBindings; l1.pBindings = b1;
    vkcheck(vkCreateDescriptorSetLayout(gl.dev, &l1, nullptr, &gl.set1_layout), "set1 layout");
    VkDescriptorSetLayout sl[3] = {gl.set0_layout, gl.set1_layout, VK_NULL_HANDLE};
    gl.rt_on = gl.ctx.has_ray_query();
    if (gl.rt_on) {
        VkDescriptorSetLayoutBinding b2[3] = {{0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                              {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},    // per-triangle colours (reflections)
                                              {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};   // the same for the effects layer
        VkDescriptorSetLayoutCreateInfo l2{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; l2.bindingCount = 3; l2.pBindings = b2;
        vkcheck(vkCreateDescriptorSetLayout(gl.dev, &l2, nullptr, &gl.set2_layout), "set2 layout");
        sl[2] = gl.set2_layout;
        VkDescriptorPoolSize ps2[2] = {{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, kFrames}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * kFrames}};
        VkDescriptorPoolCreateInfo dp2{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dp2.maxSets = kFrames; dp2.poolSizeCount = 2; dp2.pPoolSizes = ps2;
        vkcheck(vkCreateDescriptorPool(gl.dev, &dp2, nullptr, &gl.set2_pool), "set2 pool");
        for (int i = 0; i < kFrames; i++) {
            VkDescriptorSetAllocateInfo a2{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; a2.descriptorPool = gl.set2_pool; a2.descriptorSetCount = 1; a2.pSetLayouts = &gl.set2_layout;
            vkAllocateDescriptorSets(gl.dev, &a2, &gl.rt_set[i]);
            if (!gl.rt[i].init(gl.ctx)) gl.rt_on = false;
        }
        std::fprintf(stderr, "[VKGL] ray query: %s\n", gl.rt_on ? "available (settings: Ray-Traced Shadows)" : "init failed");
    } else if (o.want_ray_query) std::fprintf(stderr, "[VKGL] ray query requested but not available on this device\n");
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pl.setLayoutCount = gl.set2_layout ? 3 : 2; pl.pSetLayouts = sl;
    vkcheck(vkCreatePipelineLayout(gl.dev, &pl, nullptr, &gl.pipe_layout), "pipeline layout");
    VkDescriptorPoolSize ps0{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kFrames};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; dp.maxSets = kFrames; dp.poolSizeCount = 1; dp.pPoolSizes = &ps0;
    vkcheck(vkCreateDescriptorPool(gl.dev, &dp, nullptr, &gl.set0_pool), "set0 pool");
    pipe_cache_init(!o.want_ray_query);

    // frames
    for (int i = 0; i < kFrames; i++) {
        Frame& f = gl.frames[i];
        VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; ci.queueFamilyIndex = gl.ctx.queue_family();
        vkcheck(vkCreateCommandPool(gl.dev, &ci, nullptr, &f.pool), "command pool");
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; vkCreateFence(gl.dev, &fi, nullptr, &f.fence);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(gl.dev, &si, nullptr, &f.acquire_sem);
        alloc_buffer(f.ubo, 32u << 20, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        alloc_buffer(f.idx, 4u << 20, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (gl.ctx.props().limits.timestampComputeAndGraphics) {   // always: the performance overlay switches the pass profile on at run time
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = kPpMax;
            vkCreateQueryPool(gl.dev, &qi, nullptr, &f.pp);
        }
        if (gl.ctx.props().limits.timestampComputeAndGraphics) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = kTsPairs * 2;
            vkCreateQueryPool(gl.dev, &qi, nullptr, &f.ts);
        }
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = gl.set0_pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &gl.set0_layout;
        vkAllocateDescriptorSets(gl.dev, &ai, &f.set0);
        VkDescriptorBufferInfo bi{f.ubo.buf, 0, kUboRange};
        VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wr.dstSet = f.set0; wr.dstBinding = 0; wr.descriptorCount = 1; wr.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; wr.pBufferInfo = &bi;
        vkUpdateDescriptorSets(gl.dev, 1, &wr, 0, nullptr);
    }
    gl.cur = 0;

    // dummy resources
    create_img(gl.dummy, VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, kTexUsage, VK_IMAGE_ASPECT_COLOR_BIT);
    {
        VkBuffer sb; size_t so;
        uint8_t* p = (uint8_t*)stage_alloc(4, &sb, &so);
        std::memset(p, 255, 4);
        VkCommandBuffer cb = upload_cb();
        barrier(cb, gl.dummy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        copy_region(cb, gl.dummy, 0, 0, 0, 1, 1, sb, so);
        barrier(cb, gl.dummy, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        gl.dummy.valid_levels = 1;
    }
    alloc_buffer(gl.dummy_vb, 16, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    { const float v[4] = {0, 0, 0, 1}; std::memcpy(gl.dummy_vb.map, v, 16); }

    if (!create_fb0(std::max(dw, 1), std::max(dh, 1))) { if (err) *err = "default framebuffer image"; core_shutdown(); return false; }
    return true;
}

bool rt_set_scene(const float* xyz, uint32_t tri_count, const uint32_t* tri_cols, const float* fx_xyz, uint32_t fx_tri_count, const uint32_t* fx_cols,
                 const float* st_xyz, uint32_t st_count, const uint32_t* st_cols, uint64_t st_version) {
    Globals& gl = g();
    const int i = gl.cur;
    gl.rt_ready[i] = false;
    if (!gl.rt_on || (!tri_count && !st_count)) return false;
    static const bool dbg = ENV_HOT("PSPRECOMP_RT_DEBUG") != nullptr;
    if (dbg) std::fprintf(stderr, "[RT] set_scene %u tris\n", tri_count);
    end_pass();
    VkCommandBuffer cb = main_cb();
    // earlier draws of this frame may still read the structure being rebuilt (a second scene in one frame)
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR; mb.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, 0, 1, &mb, 0, nullptr, 0, nullptr);
    std::string err;
    if (dbg) std::fprintf(stderr, "[RT] record_build\n");
    if (gl.passprof) pp_mark(cb, "rt acceleration structure build");   // PSPRECOMP_VK_PASSPROF: its own line, not "other"
    if (!gl.rt[i].record_build(cb, xyz, tri_count, tri_cols, fx_xyz, fx_tri_count, fx_cols, st_xyz, st_count, st_cols, st_version, &err)) { std::fprintf(stderr, "[VKGL] RT scene build failed: %s\n", err.c_str()); return false; }
    if (gl.passprof) pp_mark(cb, "other");
    const bool realloc = gl.rt_set_gen[i] != gl.rt[i].generation();
    gl.rt_set_gen[i] = gl.rt[i].generation();
    if (realloc || gl.rt_set_tlas[i] != gl.rt[i].tlas()) {   // only after a (re)allocation: the structure is rebuilt in place otherwise
        VkWriteDescriptorSetAccelerationStructureKHR wa{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
        VkAccelerationStructureKHR t = gl.rt[i].tlas();
        wa.accelerationStructureCount = 1; wa.pAccelerationStructures = &t;
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.pNext = &wa; w.dstSet = gl.rt_set[i]; w.dstBinding = 0; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        vkUpdateDescriptorSets(gl.dev, 1, &w, 0, nullptr);
        gl.rt_set_tlas[i] = t;
    }
    if (realloc || gl.rt_set_cols[i] != gl.rt[i].cols_buffer()) {
        VkDescriptorBufferInfo bi{gl.rt[i].cols_buffer(), 0, gl.rt[i].cols_size()};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = gl.rt_set[i]; w.dstBinding = 1; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(gl.dev, 1, &w, 0, nullptr);
        gl.rt_set_cols[i] = gl.rt[i].cols_buffer();
    }
    if (realloc || gl.rt_set_fx_cols[i] != gl.rt[i].fx_cols_buffer()) {
        VkDescriptorBufferInfo bi{gl.rt[i].fx_cols_buffer(), 0, gl.rt[i].fx_cols_size()};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = gl.rt_set[i]; w.dstBinding = 2; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(gl.dev, 1, &w, 0, nullptr);
        gl.rt_set_fx_cols[i] = gl.rt[i].fx_cols_buffer();
    }
    if (dbg) std::fprintf(stderr, "[RT] scene ready\n");
    gl.rt_ready[i] = true;
    return true;
}
bool rt_available() { return G && G->rt_on; }
int rt_default_level() {
    static const int level = [] {
        DeviceInfo d; core_device_info(&d);
        const VkPhysicalDeviceType t = G->ctx.props().deviceType;
        const int l = psp_rt_level_for(t == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? PspGpuKind::discrete : t == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? PspGpuKind::integrated : PspGpuKind::other, d.name.c_str(), d.vram_total_gb);
        std::fprintf(stderr, "[VKGL] ray tracing level for this GPU: %d (used where the settings have none)\n", l);
        return l;
    }();
    return level;
}
const char* rt_unavailable_reason() {
    static std::string why;
    if (!G) return "";
    if (G->rt_on) return "";
    char name[256]; std::snprintf(name, sizeof name, "%s", G->ctx.device_name().c_str());
    if (ENV_HOT("PSPRECOMP_VK_NO_RT")) why = "Turned off by PSPRECOMP_VK_NO_RT for this run.";
#ifdef __ANDROID__
    else if (!pspvk::using_custom_driver())
        why = std::string("This phone's driver (") + name + ") has no ray query (VK_KHR_ray_query). On an Adreno 740 or newer, a Turnip driver under GPU Driver may add it (restart after choosing one).";
#endif
    else
        why = std::string("This GPU (") + name + ") has no hardware ray query support (VK_KHR_ray_query). It needs a GeForce RTX or Radeon RX 6000 series or newer, or an Adreno 740 or newer with a Turnip driver on Android.";
    return why.c_str();
}

#ifdef PSPRECOMP_OPENXR
static void drop_xr_targets(int l) {   // the device must be idle
    for (auto& t : g().xr_targets[l]) { vkDestroyFramebuffer(g().dev, t.second.second, nullptr); vkDestroyImageView(g().dev, t.second.first, nullptr); }
    g().xr_targets[l].clear();
}
#endif

void core_shutdown() {
    if (!G) return;
    Globals& gl = *G;
    hdr_display_stop();
    pipe_warm_stop();   // before anything it builds with goes away
    rec_drain();        // the helper may still record into this frame's command buffers
    if (gl.dev) vkDeviceWaitIdle(gl.dev);
#ifdef PSPRECOMP_OPENXR
    for (int l = 0; l < psp_xr::LAYERS; l++) drop_xr_targets(l);
    if (gl.xr_pipe) vkDestroyPipeline(gl.dev, gl.xr_pipe, nullptr);
    if (gl.xr_pass) vkDestroyRenderPass(gl.dev, gl.xr_pass, nullptr);
    psp_xr::end_session();   // (before the device it draws with)
#endif
    core_keep_images(false);
    for (auto& r : gl.rt) r.destroy();
    if (gl.set2_pool) vkDestroyDescriptorPool(gl.dev, gl.set2_pool, nullptr);
    if (gl.set2_layout) vkDestroyDescriptorSetLayout(gl.dev, gl.set2_layout, nullptr);
    for (auto& f : gl.frames) {
        for (auto& d : f.deferred) d();
        f.deferred.clear();
        for (auto p : f.pools) vkDestroyDescriptorPool(gl.dev, p, nullptr);
        destroy_buffer_now(f.ubo); destroy_buffer_now(f.idx); destroy_buffer_now(f.stage);
        if (f.ts) vkDestroyQueryPool(gl.dev, f.ts, nullptr);
        if (f.pp) vkDestroyQueryPool(gl.dev, f.pp, nullptr);
        if (f.pool) vkDestroyCommandPool(gl.dev, f.pool, nullptr);
        if (f.fence) vkDestroyFence(gl.dev, f.fence, nullptr);
        if (f.acquire_sem) vkDestroySemaphore(gl.dev, f.acquire_sem, nullptr);
    }
    for (Buffer& b : g_spare_bufs) destroy_buffer_now(b);
    g_spare_bufs.clear();
    // objects the game left behind
    for (auto& t : gl.tex) if (t) destroy_img_now(t->img);
    for (auto& r : gl.rbo) if (r) destroy_img_now(r->img);
    for (auto& b : gl.buf) if (b) destroy_buffer_now(*b);
    for (auto& f : gl.fbo) if (f) { if (f->fb) vkDestroyFramebuffer(gl.dev, f->fb, nullptr); if (f->fb_nd) vkDestroyFramebuffer(gl.dev, f->fb_nd, nullptr); }
    for (auto& p : gl.prg) if (p) { if (p->vs) vkDestroyShaderModule(gl.dev, p->vs, nullptr); if (p->fs) vkDestroyShaderModule(gl.dev, p->fs, nullptr); if (p->fs_shared) vkDestroyShaderModule(gl.dev, p->fs_shared, nullptr); }
    for (auto& kv : gl.pipelines) vkDestroyPipeline(gl.dev, kv.second, nullptr);
    for (auto& kv : gl.render_passes) vkDestroyRenderPass(gl.dev, kv.second, nullptr);
    for (auto& kv : gl.samplers) vkDestroySampler(gl.dev, kv.second, nullptr);
    destroy_img_now(gl.fb0_color); destroy_img_now(gl.fb0_depth); destroy_img_now(gl.dummy); destroy_img_now(gl.snap); destroy_img_now(gl.rate_map);
    if (gl.fb0.fb) vkDestroyFramebuffer(gl.dev, gl.fb0.fb, nullptr);
    if (gl.fb0.fb_nd) vkDestroyFramebuffer(gl.dev, gl.fb0.fb_nd, nullptr);
    destroy_buffer_now(gl.dummy_vb);
    pipe_cache_flush();
    for (auto& kv : gl.pre_pipes) vkDestroyPipeline(gl.dev, kv.second, nullptr);
    if (gl.pipe_cache) vkDestroyPipelineCache(gl.dev, gl.pipe_cache, nullptr);
    if (gl.pipe_layout) vkDestroyPipelineLayout(gl.dev, gl.pipe_layout, nullptr);
    if (gl.set0_pool) vkDestroyDescriptorPool(gl.dev, gl.set0_pool, nullptr);
    if (gl.set0_layout) vkDestroyDescriptorSetLayout(gl.dev, gl.set0_layout, nullptr);
    if (gl.set1_layout) vkDestroyDescriptorSetLayout(gl.dev, gl.set1_layout, nullptr);
    for (auto sm : gl.render_sems) vkDestroySemaphore(gl.dev, sm, nullptr);
    gl.ctx.destroy();
#ifdef PSPRECOMP_OPENXR
    psp_xr::stop();
#endif
    delete G;
    G = nullptr;
}

void core_drawable(int* w, int* h) { if (G) { *w = G->fb0_w; *h = G->fb0_h; } }

void core_drawable_query(SDL_Window* window, int* w, int* h) {
    int dw = 0, dh = 0;
    SDL_Vulkan_GetDrawableSize(window, &dw, &dh);
#ifdef PSPRECOMP_OPENXR
    if (psp_xr::active()) psp_xr::panel_size(&dw, &dh);
#endif
    if (G && dw > 0 && dh > 0 && (dw != G->fb0_w || dh != G->fb0_h)) {
        end_pass();
        create_fb0(dw, dh);
    }
    *w = dw; *h = dh;
}

static void log_stats() {
    Globals& gl = *G;
    static uint64_t swaps = 0, last_draws = 0, last_fb = 0;
    if (++swaps % 600 == 0) {
        std::fprintf(stderr, "[VKGL] %llu frames: %llu draws/frame, %llu feedback copies/frame, %zu pipelines, GPU %.2f ms/frame | CPU ms/frame: draw %.2f (incl. submit), submit %.2f in %.1f calls, upload %.2f, fence wait %.2f | buffer conflicts %.2f/frame (%.2f MB/frame) | passes %.1f/frame, clears folded %.1f/frame | strips joined %.0f/frame into %.0f draws\n", (unsigned long long)swaps,
                     (unsigned long long)((gl.draws - last_draws) / 600), (unsigned long long)((gl.feedback_draws - last_fb) / 600), gl.pipelines.size(),
                     gl.gpu_ms_n ? gl.gpu_ms_sum / (double)gl.gpu_ms_n : 0.0, gl.t_draw * 1e3 / 600, gl.t_submit * 1e3 / 600, (double)gl.n_submit / 600, gl.t_upload * 1e3 / 600, gl.t_wait * 1e3 / 600, (double)gl.conflict_copies / 600, (double)gl.conflict_bytes / 600 / 1048576.0, (double)gl.passes / 600, (double)gl.clears_folded / 600, (double)gl.joined_strips / 600, (double)gl.joined_draws / 600);
        gl.joined_strips = gl.joined_draws = 0; gl.conflict_copies = gl.conflict_bytes = 0; gl.passes = gl.clears_folded = 0;
        {   // GPU memory this layer holds (VMA), and what objects it is made of: a steady climb here is a leak
            VmaTotalStatistics vs; vmaCalculateStatistics(gl.vma, &vs);
            size_t ntex = 0, nbuf = 0, nrbo = 0, nfbo = 0; uint64_t texpx = 0;
            for (auto& t : gl.tex) if (t) { ntex++; texpx += (uint64_t)t->img.w * (uint64_t)t->img.h; }
            for (auto& b : gl.buf) if (b) nbuf++;
            for (auto& r : gl.rbo) if (r) nrbo++;
            for (auto& f : gl.fbo) if (f) nfbo++;
            size_t ndef = 0; for (auto& f : gl.frames) ndef += f.deferred.size();
            std::fprintf(stderr, "[VKMEM] VMA %.0f MB in %u allocations (%u blocks, %.0f MB reserved) | textures %zu (%.1f Mpx), buffers %zu, renderbuffers %zu, fbos %zu, deferred frees %zu, image table %zu, command buffers %zu\n",
                         (double)vs.total.statistics.allocationBytes / 1048576.0, vs.total.statistics.allocationCount, vs.total.statistics.blockCount,
                         (double)vs.total.statistics.blockBytes / 1048576.0, ntex, (double)texpx / 1e6, nbuf, nrbo, nfbo, ndef, gl.tex.size(), gl.frames[0].cbs.size() + gl.frames[1].cbs.size());
            static const bool sites = ENV_HOT("PSPRECOMP_VK_TEXSITES_OFF") == nullptr;
            if (sites) {   // which callers hold the live textures (a debug aid for a texture count that climbs)
                std::unordered_map<void*, size_t> by; for (auto& t : gl.tex) if (t) by[t->site]++;
                std::vector<std::pair<size_t, void*>> top; for (auto& kv : by) top.push_back({kv.second, kv.first});
                std::sort(top.rbegin(), top.rend());
                std::string line; for (size_t i = 0; i < top.size() && i < 6; i++) { char b[64]; std::snprintf(b, sizeof b, " %p=%zu", top[i].second, top[i].first); line += b; }
                std::fprintf(stderr, "[VKMEM] live textures by creator (base %p):%s\n", (void*)&obj_tex_site, line.c_str());
                std::vector<std::pair<size_t, void*>> mk; for (auto& kv : g_site_made) mk.push_back({kv.second, kv.first}); g_site_made.clear();
                std::sort(mk.rbegin(), mk.rend()); std::string ml; for (size_t i = 0; i < mk.size() && i < 6; i++) { char b[64]; std::snprintf(b, sizeof b, " %p=%zu", mk[i].second, mk[i].first); ml += b; }
                std::fprintf(stderr, "[VKMEM] textures made since the last line by creator:%s\n", ml.c_str());
            }
        }
        if (gl.passprof) {
            std::vector<std::pair<std::string, std::pair<double, uint64_t>>> v(gl.pp_acc.begin(), gl.pp_acc.end());
            std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.first > b.second.first; });
            for (size_t i = 0; i < v.size() && i < 24; i++)
                std::fprintf(stderr, "[VKPASS]   %-34s %6.2f ms/frame  (%.1f x/frame)\n", v[i].first.c_str(), v[i].second.first / 600.0, (double)v[i].second.second / 600.0);
            gl.pp_acc.clear();
        }
        gl.gpu_ms_sum = 0; gl.gpu_ms_n = 0; gl.t_draw = gl.t_submit = gl.t_wait = gl.t_upload = 0; gl.n_submit = 0;
        last_draws = gl.draws; last_fb = gl.feedback_draws;
    }
}

static bool g_hdr_dirty = false;
static bool g_vsync_dirty = false;   // vertical sync switched in the settings: new present mode (psp_present_sync.cpp)
void core_set_vsync(int v) { if (G && G->vsync != v) { G->vsync = v; g_vsync_dirty = true; } }
void core_set_hdr(bool on) { if (!G) return; G->ctx.set_hdr_wanted(on); g_hdr_dirty = true; }
std::string core_hdr_display_id() { return G ? G->ctx.hdr_display_id() : std::string(); }
int core_hdr_white() { return G ? G->ctx.hdr_white() : 0; }
int core_hdr_peak() { return G ? G->ctx.hdr_peak() : 0; }
bool core_hdr_wanted() { return G && G->ctx.hdr_wanted(); }
bool core_hdr_supported() { return G && G->ctx.hdr_supported(); }
void core_set_profile(bool on) { if (G) G->want_prof.store(on); }
double core_take_gpu_ms() {
    if (!G || !G->ts_period || !G->dr_gpu_n) return -1;
    const double ms = G->dr_gpu_sum / double(G->dr_gpu_n);
    G->dr_gpu_sum = 0; G->dr_gpu_n = 0;
    return ms;
}
bool core_take_perf(PerfSample* out) {
    if (!G || !out || !G->ts_period) return false;
    Globals& gl = *G;
    out->gpu_ms = gl.ov_gpu_n ? gl.ov_gpu_sum / (double)gl.ov_gpu_n : -1.0;
    out->passes.clear();
    if (gl.ov_gpu_n) {
        std::vector<std::pair<std::string, std::pair<double, uint64_t>>> v(gl.ov_pp.begin(), gl.ov_pp.end());
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.first > b.second.first; });
        for (size_t i = 0; i < v.size() && i < 4; i++) out->passes.push_back({v[i].first, v[i].second.first / (double)gl.ov_gpu_n});
    }
    gl.ov_gpu_sum = 0; gl.ov_gpu_n = 0; gl.ov_pp.clear();
    return true;
}

bool core_device_info(DeviceInfo* out) {
    if (!G || !out) return false;
    const VkPhysicalDeviceProperties& p = G->ctx.props();
    char b[96];
    out->name = G->ctx.device_name();
    std::snprintf(b, sizeof b, "Vulkan %u.%u.%u", VK_VERSION_MAJOR(p.apiVersion), VK_VERSION_MINOR(p.apiVersion), VK_VERSION_PATCH(p.apiVersion));
    out->api = b;
    const uint32_t v = p.driverVersion;
    if (p.vendorID == 0x10DE) std::snprintf(b, sizeof b, "%u.%u.%u.%u", (v >> 22) & 0x3ff, (v >> 14) & 0xff, (v >> 6) & 0xff, v & 0x3f);   // NVIDIA packs it differently
    else std::snprintf(b, sizeof b, "%u.%u.%u", VK_VERSION_MAJOR(v), VK_VERSION_MINOR(v), VK_VERSION_PATCH(v));
    out->driver = b;
    out->vendor = p.vendorID; out->discrete = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(G->ctx.physical(), &mp);
    uint64_t best = 0;
    for (uint32_t i = 0; i < mp.memoryHeapCount; ++i)
        if ((mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp.memoryHeaps[i].size > best) best = mp.memoryHeaps[i].size;
    out->vram_total_gb = best ? double(best) / 1073741824.0 : -1;
    return true;
}
int core_hdr_encoding() { return G ? G->ctx.swapchain().hdr : 0; }
const char* core_hdr_reason() { return G ? G->ctx.hdr_reason().c_str() : "The Vulkan renderer is not running."; }

// A picture (bottom row first) into the window's image, ready to be shown.
static void present_blit(VkCommandBuffer cb, Img& src, VkImage simg, VkExtent2D e) {
    barrier(cb, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    src.used_serial = G->serial;
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.image = simg; b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkImageBlit bl{};
    bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bl.srcOffsets[0] = {0, src.h, 0}; bl.srcOffsets[1] = {src.w, 0, 1};      // GL orientation -> window: flip y
    bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    bl.dstOffsets[1] = {(int32_t)e.width, (int32_t)e.height, 1};
    vkCmdBlitImage(cb, src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, simg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_NEAREST);
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask = 0;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
static VkSemaphore render_sem(uint32_t idx) {
    Globals& gl = *G; Context& c = gl.ctx;
    while (gl.render_sems.size() < c.swapchain().images.size()) {
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore sm; vkCreateSemaphore(gl.dev, &sci, nullptr, &sm); gl.render_sems.push_back(sm);
    }
    return gl.render_sems[idx];
}
#ifdef PSPRECOMP_OPENXR
static char mirror_env() { static const char c = [] { const char* e = std::getenv("PSPRECOMP_XR_MIRROR"); return e ? e[0] : '\0'; }(); return c; }
constexpr int kMirrorSlow = 10;   // this many pictures in a row that held the headset up: no more of them
bool xr_mirror_wanted(int* w, int* h) {
    if (!G || !psp_xr::active() || !G->ctx.swapchain().handle) return false;
    if (mirror_env() == '0' || G->xr_mirror_slow >= kMirrorSlow || std::chrono::steady_clock::now() - G->xr_mirror_t < std::chrono::milliseconds(15)) return false;   // a monitor's rate is enough
    SDL_Vulkan_GetDrawableSize(G->window, w, h);
    return *w > 0 && *h > 0 && !(SDL_GetWindowFlags(G->window) & SDL_WINDOW_MINIMIZED);
}
XrShown xr_shown() {
    const Globals& gl = *G;
    const bool keep = !gl.xr_hud && gl.xr_hud_keep;
    XrShown s{gl.xr_scene, keep ? gl.xr_hud_last : gl.xr_hud, keep ? gl.xr_parts_last : gl.xr_hud_parts, 0, 0, false};
    if (!s.scene && !psp_vr::eyes_shown().layers) s.hud = 0;   // (as in core_swap)
    const Tex* t = s.hud ? get_tex(s.hud) : nullptr;
    if (t && t->img.valid()) { s.hud_w = t->img.w; s.hud_h = t->img.h; } else s.hud = 0;
    s.panel = !(s.scene || s.hud) || gl.xr_panel;
    return s;
}
void set_xr_mirror(unsigned tex) { if (G) G->xr_mirror = tex; }
// The window's picture. After the headset has its own: nothing here may hold that up, so a window without a free image is left out.
static void mirror_present(Frame& f) {
    Globals& gl = *G; Context& c = gl.ctx;
    Tex* t = gl.xr_mirror ? get_tex(gl.xr_mirror) : nullptr;
    gl.xr_mirror = 0;
    int dw = 0, dh = 0; SDL_Vulkan_GetDrawableSize(gl.window, &dw, &dh);
    const auto plain = [&] { submit_now(VK_NULL_HANDLE, 0, VK_NULL_HANDLE, f.fence, false); };
    if (!t || !t->img.valid() || !c.swapchain().handle || dw <= 0 || dh <= 0) { plain(); return; }
    gl.xr_mirror_t = std::chrono::steady_clock::now();
    const auto renew = [&] {   // the semaphore may be left signalled by a failed acquire
        vkDeviceWaitIdle(gl.dev);
        std::string err; if (!c.create_swapchain(dw, dh, 0, &err)) { std::fprintf(stderr, "[XR] no picture on the monitor any more: %s\n", err.c_str()); c.destroy_swapchain(); }
        vkDestroySemaphore(gl.dev, f.acquire_sem, nullptr);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(gl.dev, &si, nullptr, &f.acquire_sem);
    };
    if (uint32_t(dw) != c.swapchain().extent.width || uint32_t(dh) != c.swapchain().extent.height) { static int at_w = 0, at_h = 0; if (at_w != dw || at_h != dh) { at_w = dw; at_h = dh; flush(); renew(); } }
    if (!c.swapchain().handle) { plain(); return; }
    uint32_t idx = 0;
    const VkResult r = vkAcquireNextImageKHR(gl.dev, c.swapchain().handle, 0, f.acquire_sem, VK_NULL_HANDLE, &idx);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
        if (r != VK_NOT_READY && r != VK_TIMEOUT) { flush(); renew(); }
        plain(); return;
    }
    VkCommandBuffer cb = main_cb();
    present_blit(cb, t->img, c.swapchain().images[idx], c.swapchain().extent);
    VkSemaphore done = render_sem(idx);
    submit_now(f.acquire_sem, VK_PIPELINE_STAGE_TRANSFER_BIT, done, f.fence, false);
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    VkSwapchainKHR sc = c.swapchain().handle; pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &done; pi.swapchainCount = 1; pi.pSwapchains = &sc; pi.pImageIndices = &idx;
    const auto t0 = std::chrono::steady_clock::now();
    const VkResult pr = vkQueuePresentKHR(c.queue(), &pi);   // returns at once, unless the driver has to copy the picture itself (a virtual or remote screen: 13 ms and more)
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    gl.xr_mirror_slow = ms > 3.0 && mirror_env() != '1' ? gl.xr_mirror_slow + 1 : 0;
    if (gl.xr_mirror_slow == kMirrorSlow) std::fprintf(stderr, "[XR] the window's picture holds the headset up (%.1f ms): no more of it (PSPRECOMP_XR_MIRROR=1 keeps it)\n", ms);
    if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_ERROR_SURFACE_LOST_KHR) renew();
}
void keep_xr_hud() { if (G) G->xr_hud_keep = true; }
bool can_foveate() { return G && G->create_rp2; }
void set_foveation(int level) {
    static constexpr float at[3][2] = {{0, 0}, {0.84f, 1.19f}, {0.7f, 1.04f}};   // 40 and 50 degrees, 35 and 46
    if (!can_foveate() || G->fov_env || G->fov_at[0] == at[level][0]) return;
    G->fov_at[0] = at[level][0]; G->fov_at[1] = at[level][1]; G->rate_w = 0;   // (a new image)
}
void set_full_rate(bool on) { if (G) G->full_rate = on; }
void set_xr_scene(unsigned tex) { if (G) { G->xr_scene = tex; if (Tex* t = get_tex(tex)) t->eyes = true; } }
void set_xr_hud(unsigned tex, unsigned parts) { if (G) { G->xr_hud = tex; G->xr_hud_parts = parts; } }
// The blit turns the picture the right way up; the copy keeps the sRGB values as they are.
static_assert(std::extent_v<decltype(Globals::xr_targets)> == psp_xr::LAYERS);
// Drawn, not copied: on the Quest each rectangle of a vkCmdCopyImage into the headset's image takes 3-4 ms of processor time, whatever its size.
static void xr_copy(Img& src, psp_xr::Layer l) {
    Globals& gl = *G;
    VkRect2D part[32]; uint32_t n = 0;
    if (l == psp_xr::HUD) {   // only the parts with something in them
        const int k = src.w / 480;
        for (int i = 0; i < std::min(32, psp_vr::hud_parts()); i++) if (gl.xr_hud_parts >> i & 1) {
            const psp_vr::HudPart& p = psp_vr::hud_part(i); int x, y; psp_vr::hud_cell(i, &x, &y);
            part[n++] = {{x * k, y * k}, {uint32_t(p.w * k), uint32_t(p.h * k)}};
        }
        psp_xr::set_hud_parts(gl.xr_hud_parts);
        if (!n) return;
    } else part[n++] = {{0, 0}, {uint32_t(src.w), uint32_t(src.h)}};
    if (!gl.xr_pipe) {
        VkAttachmentDescription at{}; at.format = VK_FORMAT_R8G8B8A8_SRGB; at.samples = VK_SAMPLE_COUNT_1_BIT;
        at.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; at.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        at.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; at.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; at.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkAttachmentReference cr{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sp{}; sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sp.colorAttachmentCount = 1; sp.pColorAttachments = &cr;
        VkSubpassDependency dep{VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0};
        VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ri.attachmentCount = 1; ri.pAttachments = &at; ri.subpassCount = 1; ri.pSubpasses = &sp; ri.dependencyCount = 1; ri.pDependencies = &dep;
        vkcheck(vkCreateRenderPass(gl.dev, &ri, nullptr, &gl.xr_pass), "headset render pass");
        // The game's pictures have the bottom row first. They hold sRGB values already and the headset's image encodes what is written, hence the decoding.
        static const char* vs = "#version 450\nvoid main() { gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n";
        static const char* fs = "#version 450\nlayout(set = 1, binding = 0) uniform sampler2D t;\nlayout(location = 0) out vec4 o;\n"
            "void main() {\n    vec4 c = texelFetch(t, ivec2(int(gl_FragCoord.x), textureSize(t, 0).y - 1 - int(gl_FragCoord.y)), 0);\n"
            "    o = vec4(mix(c.rgb / 12.92, pow((c.rgb + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c.rgb)), c.a);\n}\n";
        VkShaderModule m[2]{}; std::string err;
        for (int i = 0; i < 2; i++) {
            std::vector<uint32_t> code;
            if (!compile_cached(i ? Stage::Fragment : Stage::Vertex, i ? fs : vs, &code, &err)) { std::fprintf(stderr, "[XR] shader: %s\n", err.c_str()); std::abort(); }
            VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; mi.codeSize = code.size() * 4; mi.pCode = code.data();
            vkcheck(vkCreateShaderModule(gl.dev, &mi, nullptr, &m[i]), "headset shader");
        }
        PipeKey k; k.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; k.rp = uint64_t(uintptr_t(gl.xr_pass));
        gl.xr_pipe = create_pipeline(k, m[0], m[1]);
        for (VkShaderModule x : m) vkDestroyShaderModule(gl.dev, x, nullptr);
    }
    auto& targets = gl.xr_targets[l];
    if (psp_xr::size_changes(l, src.w, src.h)) {
        vkDeviceWaitIdle(gl.dev);
        drop_xr_targets(l);
    }
    int iw = 0, ih = 0;
    VkImage out = psp_xr::acquire(l, src.w, src.h, &iw, &ih);
    if (!out) return;
    auto& t = targets[out];
    if (!t.second) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = out; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = VK_FORMAT_R8G8B8A8_SRGB; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkcheck(vkCreateImageView(gl.dev, &vi, nullptr, &t.first), "headset image view");
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = gl.xr_pass; fi.attachmentCount = 1; fi.pAttachments = &t.first; fi.width = uint32_t(iw); fi.height = uint32_t(ih); fi.layers = 1;
        vkcheck(vkCreateFramebuffer(gl.dev, &fi, nullptr, &t.second), "headset framebuffer");
    }
    VkCommandBuffer cb = main_cb();
    const VkImageLayout was = src.layout;
    barrier(cb, src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    src.used_serial = gl.serial;
    SamplerParams sp; sp.min = sp.mag = GL_NEAREST;
    VkDescriptorImageInfo ii{vk_sampler(sp, 1), src.att_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorSet set = alloc_set1(gl.set1_layout);
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
    vkUpdateDescriptorSets(gl.dev, 1, &w, 0, nullptr);
    VkClearValue none{};
    VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    bi.renderPass = gl.xr_pass; bi.framebuffer = t.second; bi.renderArea.extent = {uint32_t(src.w), uint32_t(src.h)}; bi.clearValueCount = 1; bi.pClearValues = &none;
    if (gl.passprof) pp_mark(cb, l == psp_xr::HUD ? "copy HUD" : l == psp_xr::SCENE ? "copy scene" : "copy panel");
    vkCmdBeginRenderPass(cb, &bi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, gl.xr_pipe);
    gl.bound_pipe = VK_NULL_HANDLE;
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, gl.pipe_layout, 1, 1, &set, 0, nullptr);
    VkViewport vp{0, 0, float(src.w), float(src.h), 0, 1};
    vkCmdSetViewport(cb, 0, 1, &vp);
    for (uint32_t i = 0; i < n; i++) { vkCmdSetScissor(cb, 0, 1, &part[i]); vkCmdDraw(cb, 3, 1, 0, 0); }
    vkCmdEndRenderPass(cb);
    if (gl.passprof) pp_mark(cb, "other");
    if (was != VK_IMAGE_LAYOUT_UNDEFINED) barrier(cb, src, was);
}
#else
void keep_xr_hud() {}
bool xr_mirror_wanted(int*, int*) { return false; }
XrShown xr_shown() { return {}; }
void set_xr_mirror(unsigned) {}
bool can_foveate() { return false; }
void set_foveation(int) {}
void set_full_rate(bool) {}
void set_xr_scene(unsigned) {}
void set_xr_hud(unsigned, unsigned) {}
#endif

bool ab_on(const char* what) { return !G || G->ab || G->ab_what != what; }
// PSPRECOMP_VK_AB: one more picture (of a fight or not) and the time the one before took. Short turns (6 pictures = two of the game's steps at 90 Hz) tell small
// differences apart: both ways see the same moment of the fight. The mean difference over turns 1 0 0 1 comes with its own standard error.
static void ab_note(bool fight, double ms) {
    Globals& gl = *G; Frame& f = fr();
    if (!gl.ab_every) return;
    static int before = -1; static double sum[2] = {}, d1 = 0, d2 = 0; static int num[2] = {}, groups = 0;
    const int block = gl.ab_n / gl.ab_every, warm = std::max(1, 360 / (4 * gl.ab_every)) * 4;   // the fight's start is not counted: it has its own slow pictures
    if (before >= 0) { gl.ab_work[before] += ms; gl.ab_nw[before]++; sum[before] += ms; num[before]++; }
    if (block % 4 == 0 && gl.ab_n % gl.ab_every == 0) {
        if (num[0] && num[1]) { const double d = sum[1] / num[1] - sum[0] / num[0]; d1 += d; d2 += d * d; groups++; }
        sum[0] = sum[1] = 0; num[0] = num[1] = 0;
    }
    f.ab = before = fight && block >= warm && gl.ab_n % gl.ab_every >= (gl.ab_every < 30 ? 0 : 8) ? gl.ab : -1;   // in long turns the first ones, which may still have the other way's work in them, are left out
    if (!fight || ++gl.ab_n % gl.ab_every) return;
    gl.ab = (block + 2) / 2 % 2;   // 1 0 0 1 1 0 0 1 ..: what changes steadily over the fight falls on both alike
    const auto avg = [](double a, uint64_t n) { return a / double(std::max<uint64_t>(1, n)); };
    if (groups > 1 && block % 4 == 3 && (block / 4) % std::max(1, 90 / gl.ab_every) == 0) {
        const double m = d1 / groups;
        std::fprintf(stderr, "[AB] 0: gpu %.2f ms, work %.2f ms | 1: gpu %.2f ms, work %.2f ms | work 1 - 0: %+.3f ms +- %.3f | %d pictures\n", avg(gl.ab_gpu[0], gl.ab_ng[0]), avg(gl.ab_work[0], gl.ab_nw[0]),
                     avg(gl.ab_gpu[1], gl.ab_ng[1]), avg(gl.ab_work[1], gl.ab_nw[1]), m, std::sqrt(std::max(0.0, d2 / groups - m * m) / (groups - 1)), gl.ab_n);
    }
}
void core_swap() {
    Globals& gl = *G;
    { static unsigned n = 0; if (++n % 900 == 0) pipe_cache_flush(); }   // new pipelines recorded since: keep the list and the driver's cache on disk (a crash must not lose a whole run's worth)
    Context& c = gl.ctx;
    mirror_run();   // notes point into this frame's rings
    end_pass();
    // Window resized: new swapchain and default framebuffer (the content of the old one is dropped, like a GL resize).
    int dw = 0, dh = 0;
    SDL_Vulkan_GetDrawableSize(gl.window, &dw, &dh);
    Frame& f = fr();
#ifdef PSPRECOMP_OPENXR
    if (psp_xr::active()) {
        Tex* st = gl.xr_scene ? get_tex(gl.xr_scene) : nullptr;
        if (st && st->img.valid()) xr_copy(st->img, psp_xr::SCENE);
        Tex* ht = (st || psp_vr::eyes_shown().layers) && gl.xr_hud ? get_tex(gl.xr_hud) : nullptr;   // (a menu in layers has no scene)
        if (ht && ht->img.valid()) xr_copy(ht->img, psp_xr::HUD);
        else if (st && gl.xr_hud_keep) { psp_xr::keep_hud(); ht = st; }   // (ht: the panel stays away)
        gl.xr_hud_keep = false;
        ab_note(st != nullptr, psp_xr::last_work_ms());
        if (!(st || ht) || gl.xr_panel) xr_copy(gl.fb0_color, psp_xr::PANEL);   // over a fight only with something on it: an empty one costs the headset's chip as much
        gl.xr_panel = false;
        if (gl.xr_hud) { gl.xr_hud_last = gl.xr_hud; gl.xr_parts_last = gl.xr_hud_parts; }
        gl.xr_scene = gl.xr_hud = 0;
        const bool mirror = gl.xr_mirror != 0;
        if (mirror) flush(); else submit_now(VK_NULL_HANDLE, 0, VK_NULL_HANDLE, f.fence, false);
        if (mirror) { psp_xr::end_frame(); mirror_present(f); }
        f.end_serial = gl.serial - 1;
        f.fence_pending = true;
        if (!mirror) psp_xr::end_frame();
        psp_perfline::count_present();
        log_stats();
        gl.cur = (gl.cur + 1) % kFrames;
        frame_begin(gl.cur);
        psp_xr::next_frame();
        return;
    }
#endif
    if (gl.ab_every) {   // no headset: the time from picture to picture, so only runs without a frame limit tell anything; a fight = many draws
        static std::chrono::steady_clock::time_point last; static uint64_t draws = 0;
        const auto now = std::chrono::steady_clock::now(); const uint64_t n = gl.draws - draws;
        ab_note(n > 1500 && n < 100000, std::chrono::duration<double, std::milli>(now - last).count()); last = now; draws = gl.draws;
    }
    if (hdr_display_changed()) g_hdr_dirty = true;
    if ((g_hdr_dirty || g_vsync_dirty) && !gl.no_present && dw > 0 && dh > 0) {   // HDR or vertical sync switched in the settings: new swapchain (format / present mode), new default framebuffer
        g_hdr_dirty = false; g_vsync_dirty = false;
        vkDeviceWaitIdle(gl.dev);
        std::string herr;
        if (c.create_swapchain(dw, dh, gl.vsync, &herr)) create_fb0(dw, dh);
        else std::fprintf(stderr, "[VKGL] swapchain switch (HDR / vertical sync) failed: %s\n", herr.c_str());
        vkDestroySemaphore(gl.dev, f.acquire_sem, nullptr);
        VkSemaphoreCreateInfo hsi{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(gl.dev, &hsi, nullptr, &f.acquire_sem);
    }
    if (gl.no_present) {
        // Measurement mode: no swapchain, just run the frame (the default framebuffer is never shown).
        VkCommandBuffer cbn = main_cb();
        (void)cbn;
        submit_now(VK_NULL_HANDLE, 0, VK_NULL_HANDLE, f.fence, false);
        f.end_serial = gl.serial - 1;
        f.fence_pending = true;
        log_stats();
        gl.cur = (gl.cur + 1) % kFrames;
        frame_begin(gl.cur);
        return;
    }
    c.set_hdr_metadata(std::max(psp_hdr_peak(), psp_hdr_paper()), psp_hdr_paper());   // the paper white can be set above the peak
    uint32_t idx = 0;
    static double acq_ms = 0, pres_ms = 0, wait_ms = 0; static int swaps = 0; static double swap_t0 = 0;   // pacing diagnostics (PSPRECOMP_VK_SWAP_LOG=1)
    static const bool swap_log = ENV_HOT("PSPRECOMP_VK_SWAP_LOG") != nullptr;
    auto nowms = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    const double t_acq0 = swap_log ? nowms() : 0;
    swap_t0 = t_acq0;
    VkResult r;
    { psp_perfline::RtScope pf_acq(psp_perfline::RT_ACQUIRE);
    r = c.swapchain().handle ? vkAcquireNextImageKHR(gl.dev, c.swapchain().handle, UINT64_MAX, f.acquire_sem, VK_NULL_HANDLE, &idx) : VK_ERROR_SURFACE_LOST_KHR; }
    if (swap_log) acq_ms += nowms() - t_acq0;
    if (r == VK_ERROR_SURFACE_LOST_KHR || c.surface() == VK_NULL_HANDLE) {
        // Android destroyed the window (sleep / app switch) and gave SDL a new one: rebuild surface + swapchain, drop this frame's present.
        std::string err;
        if (!c.recreate_surface(&err) || dw <= 0 || dh <= 0 || !c.create_swapchain(dw, dh, gl.vsync, &err)) {
            std::fprintf(stderr, "[VKGL] surface lost, waiting for a window: %s\n", err.c_str());
            c.destroy_swapchain();
            submit_now(VK_NULL_HANDLE, 0, VK_NULL_HANDLE, f.fence, false);   // nothing to present: run the frame like measurement mode
            f.end_serial = gl.serial - 1;
            f.fence_pending = true;
            gl.cur = (gl.cur + 1) % kFrames;
            frame_begin(gl.cur);
            SDL_Delay(50);   // paused in the background: do not spin
            return;
        }
        std::fprintf(stderr, "[VKGL] surface recreated (%dx%d)\n", dw, dh);
        if (dw != gl.fb0_w || dh != gl.fb0_h) create_fb0(dw, dh);
        vkDestroySemaphore(gl.dev, f.acquire_sem, nullptr);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(gl.dev, &si, nullptr, &f.acquire_sem);
        r = vkAcquireNextImageKHR(gl.dev, c.swapchain().handle, UINT64_MAX, f.acquire_sem, VK_NULL_HANDLE, &idx);
    }
    if (r == VK_ERROR_OUT_OF_DATE_KHR || (dw > 0 && dh > 0 && ((uint32_t)dw != c.swapchain().extent.width || (uint32_t)dh != c.swapchain().extent.height))) {
        // acquire semaphore may be signalled if r == SUBOPTIMAL; recreate everything and skip this present
        vkDeviceWaitIdle(gl.dev);
        std::string err;
        if (dw > 0 && dh > 0) {
            c.create_swapchain(dw, dh, gl.vsync, &err);
            if (dw != gl.fb0_w || dh != gl.fb0_h) create_fb0(dw, dh);
        }
        // semaphores can be left signalled by a failed acquire: recreate them
        vkDestroySemaphore(gl.dev, f.acquire_sem, nullptr);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(gl.dev, &si, nullptr, &f.acquire_sem);
        r = vkAcquireNextImageKHR(gl.dev, c.swapchain().handle, UINT64_MAX, f.acquire_sem, VK_NULL_HANDLE, &idx);
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
        std::fprintf(stderr, "[VKGL] acquire failed (%d)\n", (int)r);
        finish();
        return;
    }
    // The frame's own work goes first, without waiting for the window's image. Only the copy into it waits, and it is not timed: with
    // vertical sync that wait is most of a refresh and would read as GPU load (dynamic resolution, the performance overlay).
    flush();
    g_untimed = true;
    VkCommandBuffer cb = main_cb();
    g_untimed = false;
    present_blit(cb, gl.fb0_color, c.swapchain().images[idx], c.swapchain().extent);
    VkSemaphore render_sem = vkgl::render_sem(idx);
    submit_now(f.acquire_sem, VK_PIPELINE_STAGE_TRANSFER_BIT, render_sem, f.fence, false);
    f.end_serial = gl.serial - 1;
    f.fence_pending = true;
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &render_sem;
    VkSwapchainKHR sc = c.swapchain().handle; pi.swapchainCount = 1; pi.pSwapchains = &sc; pi.pImageIndices = &idx;
    const double t_pr0 = swap_log ? nowms() : 0;
    VkResult pr;
    { psp_perfline::RtScope pf_qp(psp_perfline::RT_QPRESENT);
    pr = vkQueuePresentKHR(c.queue(), &pi); }
    psp_perfline::count_present();
    if (swap_log) {
        pres_ms += nowms() - t_pr0;
        static double prev_t = 0; static double ivl[64], dur[64]; static int ivn = 0;
        const double tn = nowms();
        if (swaps >= 500 && ivn < 64) { ivl[ivn] = tn - prev_t; dur[ivn++] = tn - swap_t0; }
        prev_t = tn;
        if (swaps == 599) {
            std::fprintf(stderr, "[VKGL] swap intervals ms (swap call ms):");
            for (int k = 0; k < ivn; k++) std::fprintf(stderr, " %.1f(%.1f)", ivl[k], dur[k]);
            std::fprintf(stderr, "\n"); ivn = 0;
        }
        if (++swaps == 600) {
            std::fprintf(stderr, "[VKGL] swap: acquire %.2f ms, present call %.2f ms per frame (600 frames)\n", acq_ms / swaps, pres_ms / swaps);
            acq_ms = pres_ms = wait_ms = 0; swaps = 0;
        }
    }
    if (pr == VK_ERROR_SURFACE_LOST_KHR) { vkDeviceWaitIdle(gl.dev); c.destroy_swapchain(); }   // rebuilt on the next swap
    else if (pr != VK_SUCCESS && pr != VK_SUBOPTIMAL_KHR && pr != VK_ERROR_OUT_OF_DATE_KHR) std::fprintf(stderr, "[VKGL] present failed (%d)\n", (int)pr);
    log_stats();
    gl.cur = (gl.cur + 1) % kFrames;
    frame_begin(gl.cur);
}

}  // namespace vkgl
