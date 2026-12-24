// psp_fg.cpp: see psp_fg.h. So far only what the Settings row needs: the choice and whether it can be turned on.
#include "psp_fg.h"

#ifdef PSPRECOMP_HAVE_FG
#include "vk/vkgl.h"
#include <mutex>
#include <thread>
#endif
#include <atomic>

namespace {
std::atomic<FgMode> g_mode{FgMode::Off};
std::atomic<int> g_target{0};
#ifdef PSPRECOMP_HAVE_FG
// vkgl is for the render thread, which is the main one (psp_event_loop.cpp): the one running static initialisers here.
const std::thread::id g_render_thread = std::this_thread::get_id();
std::mutex g_mutex;
bool g_available = false;
std::string g_why = "Frame generation is not ready yet.";
#endif
}  // namespace

void psp_fg_set_mode(FgMode m) { g_mode = m; }
FgMode psp_fg_mode() { return g_mode; }
void psp_fg_set_target(int fps) { g_target = fps; }
void psp_fg_allow(bool) {}
int psp_fg_real_cap(int target) { return target; }

bool psp_fg_available(std::string* why) {
#ifdef PSPRECOMP_HAVE_FG
    std::lock_guard<std::mutex> lock(g_mutex);
    if (std::this_thread::get_id() == g_render_thread) {
        g_why.clear();
        // On OpenGL it can be picked wherever Vulkan can (picking it switches); the GPU is asked once Vulkan runs.
        g_available = vkgl::active() ? vkgl::fg_supported(&g_why) : vkgl::available(&g_why);
    }
    if (why) *why = g_why;
    return g_available;
#else
    if (why) *why = "Frame generation is not available on this platform.";
    return false;
#endif
}

bool psp_fg_present(GLuint) { return false; }
FgStats psp_fg_stats() { return {}; }
