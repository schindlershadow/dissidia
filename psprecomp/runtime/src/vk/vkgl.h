// GL-on-Vulkan layer (docs/VULKAN_PORT.md): with PSPRECOMP_RENDERER=vulkan, glad's GL pointers are replaced by
// vkgl_api.cpp. Images are stored in GL orientation (row 0 = bottom), so coordinates behave as in GL; only the window
// present flips, culling front-face is inverted, and clip depth is remapped to [0,w] in the vertex shader.
#pragma once
#include "../../include/psp_fg_host.h"   // FgHandle, FgGpu
#include <cstdint>
#include <string>
#include <vector>

struct SDL_Window;

namespace vkgl {

/// PSPRECOMP_RENDERER=vulkan (or "vk") and Vulkan is usable here; asking for it on a machine without Vulkan falls back to OpenGL.
bool requested();
/// Whether a Vulkan 1.1 device can be used on this machine (probed once, needs SDL video initialised). *why says why not.
bool available(std::string* why);
/// Creates the Vulkan context for `window` (which must have been created with SDL_WINDOW_VULKAN) and installs the GL
/// entry points into glad's pointers. Returns false (with *err) if Vulkan cannot be used; nothing is installed then.
bool init(SDL_Window* window, bool vsync, std::string* err);
void shutdown();
/// SDL_GL_SwapWindow equivalent: submit the frame, flip-blit the default framebuffer to the swapchain, present.
void swap();
/// Timed presentation (off by default: swap() presents at once). On, swap() queues the frame and a presenter thread shows
/// it at its due time. Call these on the render thread.
void present_timed(bool on);
/// Due time of the next swap(), in std::chrono::steady_clock ms (without one: the next step of the frame rate's grid).
/// wait_until (same clock): no waiting for a free queue slot after it (0: at most 100 ms).
void present_due(double due_ms, double wait_until = 0, bool real = true);
/// Forget the queued frames and wait until the presenter thread is idle.
void present_drop();
void present_drop_generated();
/// Since the presenter started (it ends with present_timed(false)): frames on screen, skipped as late, replaced by a
/// newer one or not queued for want of a free slot.
void present_counts(uint64_t* shown, uint64_t* late, uint64_t* replaced, uint64_t* real_lost = nullptr);
/// The last swap() was queued: the presenter thread times its present.
bool present_queued();
/// Nothing is queued for the screen and nothing is on its way there.
bool present_drained();
/// Waits until the queued frames are on screen, at most timeout_ms.
void present_wait_drained(int timeout_ms);
/// A failure (no presenter thread, no queue image, device lost) turned timed presentation off since it was last turned on.
bool present_failed();
/// The window is minimised: nothing is presented (and no swapchain is rebuilt) until it is back.
bool minimized();
/// The swapchain stays as timed presentation needs it (MAILBOX with vertical sync), so switching timed presentation on and
/// off does not rebuild it. Frames shown directly meanwhile do not tear either, and with vertical sync on they are held to
/// the screen's refresh rate.
void present_keep(bool on);
void set_swap_interval(bool vsync);
/// SDL_GL_GetDrawableSize equivalent. Also resizes the default framebuffer to the new size (so a resize is never seen
/// half-applied by the renderer).
void drawable_size(SDL_Window* window, int* w, int* h);
bool active();
/// What the Vulkan device is, for the debug overlay (the GL strings of this layer are placeholders).
struct DeviceInfo {
    std::string name;            // VkPhysicalDeviceProperties::deviceName
    std::string api;             // "Vulkan 1.2.xxx"
    std::string driver;          // decoded driverVersion
    unsigned vendor = 0;
    double vram_total_gb = -1;   // largest device-local heap
};
bool device_info(DeviceInfo* out);
/// The device samples ASTC LDR blocks of this GL_COMPRESSED_RGBA_ASTC_*_KHR format (glCompressedTexImage2D works; issue #145).
bool astc_ldr(unsigned gl_format);
/// Deferred second copy of draws, for the HDR highlight layer (psp_ge_draw.cpp). Between mirror_to and mirror_off every draw is also
/// noted for framebuffer `fbo`, blended there with (src, dst), without depth writes. The notes are drawn in one render pass by
/// mirror_flush(), or by itself before the depth buffer they are tested against is cleared and in
/// glFinish: a pass per draw would cost a tiled GPU a full tile load and store each time. `clear`: the layer is cleared to 0 first. mirror_drop: forget what was noted for `fbo`.
/// `times`: each draw is drawn that often (a stage piece that shines stronger than its own colour).
/// `depth`: keep the draw's depth test (against the depth buffer as it is when the notes are drawn).
void mirror_to(unsigned fbo, unsigned src, unsigned dst, bool clear, int times = 1, bool depth = true);
/// The same for a second layer (the HUD over the scene, psp_ge_draw.cpp), with alpha factors of its own; its draws keep their
/// depth / stencil tests and writes, so `fbo` has a depth-stencil of its own.
void mirror_hud(unsigned fbo, unsigned white_fbo, unsigned src, unsigned dst, unsigned asrc, unsigned adst, bool clear, bool solid = false);   // solid: the noted draw writes alpha 1; white_fbo: replayed there too, cleared to 1
void mirror_off();   // both
void mirror_flush();
void mirror_drop(unsigned fbo);
unsigned long long mirror_runs();   // changes with every replay
/// GPU time, for the performance overlay. take_perf() returns the averages since its last call: gpu_ms = GPU time per frame (timestamp
/// queries around every submission), passes = the most expensive render passes / other GPU work, per frame, largest first.
/// set_profile(true) turns the per-pass recording on (a few timestamps per pass), off again when the overlay is closed.
struct PerfSample {
    double gpu_ms = -1;
    struct Pass { std::string label; double ms; };
    std::vector<Pass> passes;
};
void set_profile(bool on);
bool take_perf(PerfSample* out);
/// "Preparing graphics": warmup_shaders compiles the shaders of assets/shaders.pack (PSPRECOMP_SHADER_PACK=<file>)
/// missing from the SPIR-V cache, with a progress screen. selftest draws known scenes to test the Vulkan driver; false
/// (with *why) = it draws wrong, shut the layer down and fall back. Call both after init().
bool selftest(std::string* why);
void warmup_shaders();
/// Builds the pipelines earlier runs recorded (<cache>/pipelines_<device>.rec), so no draw waits for the driver's
/// compile mid-fight: in the background when the driver's cache was loaded, else behind the same progress screen. Call
/// after warmup_shaders().
void warmup_pipelines();

// Frame generation: images and a timeline semaphore shared with the host program (vkgl_share.cpp; psp_fg_host.h moves the
// handles). Without PSPRECOMP_HAVE_FG all of these fail. Render thread only, except timeline_reached. The GPU never waits
// for the host (it may die at any time): the CPU asks first.
bool fg_supported(std::string* why);
bool fg_gpu(FgGpu* out);
/// An RGBA8 texture whose memory the host can import. `handle` is the caller's until FgHost::open takes it: set it to -1 then.
struct SharedImage { unsigned tex = 0; FgHandle handle = -1; };
bool create_shared_image(int w, int h, SharedImage* out);
void destroy_shared_image(SharedImage* s);
/// The one timeline semaphore. The handle belongs to the caller like an image's.
bool create_timeline(FgHandle* h);
/// Closes an exported handle that no host took over (-1: nothing).
void close_handle(FgHandle h);
void destroy_timeline();   // not while another thread is in timeline_reached
/// CPU wait until the timeline is at `v`; false after `ms` milliseconds or on an error. Any thread.
bool timeline_reached(uint64_t v, uint32_t ms);
/// CPU wait until the GPU has finished the last real frame handed over (swap); false after `ms` milliseconds or on an
/// error. True when there is none. It never waits for anything the host signals.
bool wait_last_frame(uint32_t ms);
/// The next write replaces the whole image: what it holds (the host's by now) is not taken over.
void discard_contents(unsigned tex);
/// The whole GL state (not the objects' contents), for work done in the middle of the game's drawing.
void state_save();
void state_restore();
/// Back to GENERAL + EXTERNAL ownership without a signal, after sampling an acquired image the host will write again.
void return_to_host(unsigned tex);
/// GENERAL + EXTERNAL ownership, then submits. Always signals `signal` (there is no release without a signal); does
/// nothing for an unknown texture or without a timeline.
/// False, with nothing signalled: the counter is already at signal (the host over-signalled): treat it as lost.
bool release_to_host(unsigned tex, uint64_t signal);
/// Takes the image back after the host's signal `wait`. False, with nothing queued, unless `wait` is already reached.
bool acquire_from_host(unsigned tex, uint64_t wait);

}  // namespace vkgl
