// GL-on-Vulkan layer (docs/VULKAN_PORT.md): with PSPRECOMP_RENDERER=vulkan, glad's GL pointers are replaced by
// vkgl_api.cpp. Images are stored in GL orientation (row 0 = bottom), so coordinates behave as in GL; only the window
// present flips, culling front-face is inverted, and clip depth is remapped to [0,w] in the vertex shader.
#pragma once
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
bool init(SDL_Window* window, int vsync, std::string* err);
void shutdown();
/// SDL_GL_SwapWindow equivalent: submit the frame, flip-blit the default framebuffer to the swapchain, present.
void swap();
void set_swap_interval(int vsync);   // 0 off, 1 on, 2 VRR (psp_present_sync.h)
/// SDL_GL_GetDrawableSize equivalent. Also resizes the default framebuffer to the new size (so a resize is never seen
/// half-applied by the renderer).
void drawable_size(SDL_Window* window, int* w, int* h);
bool can_instance();              // two eyes in one draw: the device has clip distances
void set_xr_hud(unsigned tex, unsigned parts);    // headset: the game's 2D over a fight, for the next swap; parts: a bit for each part (psp_vr::HudPart) with something in it
void keep_xr_hud();               // headset: the HUD of the last swap once more, nothing new in it
bool ab_on(const char* what);     // PSPRECOMP_VK_AB=<pictures>,<what>: false / true by turns, every so many pictures of a fight, for comparing two ways in one run ([AB] lines); always true for anything else
void set_xr_scene(unsigned tex);  // headset: the picture for both eyes behind the window's (0 = none: the window's picture is opaque), for the next swap
bool xr_mirror_wanted(int* w, int* h);   // headset on a PC: the window can take a picture of what it shows now; its size
struct XrShown { unsigned scene, hud, parts; int hud_w, hud_h; bool panel; };
XrShown xr_shown();               // what the next swap gives the headset (the panel is framebuffer 0)
void set_xr_mirror(unsigned tex);   // the window's picture for the next swap
bool can_foveate();               // headset: the device takes a shading rate image
void set_foveation(int level);    // headset: 0 off, 1 low, 2 high: one colour for several pixels away from the lens' middle, from the next render pass on
void set_full_rate(bool on);      // the following draws are left out of it (fine lines, cut-out textures)
void set_instances(int n);        // copies of every following draw (gl_InstanceID); set it back to 1
bool active();
/// What the Vulkan device is, for the debug overlay (the GL strings of this layer are placeholders).
struct DeviceInfo {
    std::string name;            // VkPhysicalDeviceProperties::deviceName
    std::string api;             // "Vulkan 1.2.xxx"
    std::string driver;          // decoded driverVersion
    unsigned vendor = 0;
    bool discrete = false;       // a graphics card, not a GPU sharing the memory with the CPU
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
void mirror_off();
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
/// Dynamic resolution. keep_images(true): the memory of deleted render targets is kept for new ones of any size (at most 1 GB), so
/// a render scale switch needs no new memory. take_gpu_ms(): GPU time per frame, averaged since its last call;
/// -1 = none measured. Call both on the GL thread.
void keep_images(bool on);
double take_gpu_ms();
/// "Preparing graphics": warmup_shaders compiles the shaders of assets/shaders.pack (PSPRECOMP_SHADER_PACK=<file>)
/// missing from the SPIR-V cache, with a progress screen. selftest draws known scenes to test the Vulkan driver; false
/// (with *why) = it draws wrong, shut the layer down and fall back. Call both after init().
bool selftest(std::string* why);
void warmup_shaders();
/// Builds the pipelines earlier runs recorded (<cache>/pipelines_<device>.rec), so no draw waits for the driver's
/// compile mid-fight: in the background when the driver's cache was loaded, else behind the same progress screen. Call
/// after warmup_shaders().
void warmup_pipelines();

}  // namespace vkgl
