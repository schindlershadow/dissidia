// Vertical sync, VRR and display refresh hints. See include/psp_present_sync.h.
#include "psp_present_sync.h"
#include "psp_edid.h"
#include "psp_env_hot.h"
#include "psp_vr.h"
#include "psp_frame_hint.h"
#include "psp_ge_draw.h"
#include "psp_perfline.h"
#include "psp_render_queue.h"
#include "psp_replay.h"

#include <SDL.h>
#include <SDL_syswm.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <filesystem>
#endif

#if defined(PSPRECOMP_HAVE_VKGL)
#include "vk/vkgl.h"
#endif
#ifdef __ANDROID__
#include <android/native_window.h>
#include <dlfcn.h>
#endif

namespace {

std::atomic<bool> g_auto{false};     // the player never chose: VRR on a capable screen in full screen, else On

int env_vsync() {
    const char* e = std::getenv("PSPRECOMP_VSYNC");
    if (e && !std::strcmp(e, "auto")) { g_auto = true; return 1; }
    if (e && !std::strcmp(e, "2")) return 2;
    return (e && *e && std::strcmp(e, "0") != 0) ? 1 : 0;   // unset or "0": off
}

std::atomic<int> g_vsync{-1};        // -1: not read from the environment yet
std::atomic<int> g_vsync_applied{-1};// what the presenting thread last applied (GL swap interval / Vulkan swapchain)
std::atomic<int> g_target_fps{0};
std::atomic<int> g_cap_fps{0};       // VRR: the battle's frame rate cap
std::atomic<int> g_refresh{0};       // the display's refresh rate
const char* const kVsyncName[3] = {"off", "on", "VRR"};

using Edid = std::vector<uint8_t>;
#if defined(_WIN32)
bool window_display_vrr(SDL_Window* w) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(w, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return false;
    MONITORINFOEXA mi{};
    mi.cbSize = sizeof mi;
    DISPLAY_DEVICEA dd{};
    dd.cb = sizeof dd;
    if (!GetMonitorInfoA(MonitorFromWindow(info.info.win.window, MONITOR_DEFAULTTONEAREST), &mi) ||
        !EnumDisplayDevicesA(mi.szDevice, 0, &dd, 1 /* EDD_GET_DEVICE_INTERFACE_NAME */)) return false;
    // "\\\\?\\DISPLAY#<model>#<instance>#{class}" -> HKLM\SYSTEM\CurrentControlSet\Enum\DISPLAY\<model>\<instance>\Device Parameters
    std::string id = dd.DeviceID;
    const size_t end = id.rfind('#');
    if (id.size() < 5 || end == std::string::npos || end < 4) return false;
    id = id.substr(4, end - 4);
    std::replace(id.begin(), id.end(), '#', '\\');
    Edid e(1024);
    DWORD n = DWORD(e.size());
    if (RegGetValueA(HKEY_LOCAL_MACHINE, ("SYSTEM\\CurrentControlSet\\Enum\\" + id + "\\Device Parameters").c_str(), "EDID",
                     RRF_RT_REG_BINARY, nullptr, e.data(), &n) != ERROR_SUCCESS) return false;
    return psp_edid_vrr(e.data(), n);
}
#elif defined(__linux__) && !defined(__ANDROID__)
// The kernel's connectors do not carry SDL's display names, so compare the size; when that finds none (a scaled desktop) or
// several, all of them must be capable.
bool window_display_vrr(SDL_Window* w) {
    SDL_DisplayMode dm{};
    const int di = SDL_GetWindowDisplayIndex(w);
    if (di < 0 || SDL_GetDesktopDisplayMode(di, &dm) != 0) return false;
    const std::string size = std::to_string(dm.w) + "x" + std::to_string(dm.h);
    int all = 0, all_vrr = 0, same = 0, same_vrr = 0;
    std::error_code ec;
    for (const auto& c : std::filesystem::directory_iterator("/sys/class/drm", ec)) {
        std::string status, mode;
        std::ifstream(c.path() / "status") >> status;
        if (status != "connected") continue;
        std::ifstream(c.path() / "modes") >> mode;   // the first one: the panel's own size
        std::ifstream f(c.path() / "edid", std::ios::binary);
        const Edid e((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const bool vrr = psp_edid_vrr(e.data(), e.size());
        all++; all_vrr += vrr;
        if (mode == size) { same++; same_vrr += vrr; }
    }
    return same ? same_vrr == same : all && all_vrr == all;
}
#else
bool window_display_vrr(SDL_Window*) { return false; }
#endif

// ---- present timing statistics (PSPRECOMP_PRESENT_STATS=1)
using Clock = std::chrono::steady_clock;
bool g_stats = false, g_stats_init = false;
Clock::time_point g_last{}, g_window_t0{};
std::vector<float> g_iv;   // present-to-present intervals of the current window, ms

void stats_report(Clock::time_point now) {
    if (g_iv.size() < 10) return;
    std::vector<float> s = g_iv;
    std::sort(s.begin(), s.end());
    double sum = 0, sq = 0;
    for (float v : s) { sum += v; sq += double(v) * v; }
    const double mean = sum / s.size(), sd = std::sqrt(std::max(0.0, sq / s.size() - mean * mean));
    const float med = s[s.size() / 2], p99 = s[std::min(s.size() - 1, size_t(s.size() * 0.99))];
    int uneven = 0;   // a frame shown for more than 1.5x the typical frame time: a visible hitch
    for (float v : s) if (v > med * 1.5f) uneven++;
    const int tf = g_target_fps.load();
    std::fprintf(stderr, "[PRESENT_STATS] %zu presents in %.1f s: mean %.2f ms, sd %.2f, median %.2f, p99 %.2f, max %.2f, "
                 "uneven %d; vsync %s, target %d fps\n",
                 s.size(), std::chrono::duration<double>(now - g_window_t0).count(), mean, sd, med, p99, s.back(), uneven,
                 kVsyncName[std::clamp(g_vsync_applied.load(), 0, 2)], tf);
    g_iv.clear();
    g_window_t0 = now;
}

#ifdef __ANDROID__
// ANativeWindow_setFrameRate is API 30; the APK's minSdk is lower, so look it up at run time.
using SetFrameRateFn = int32_t (*)(ANativeWindow*, float, int8_t);
SetFrameRateFn set_frame_rate_fn() {
    // The NDK puts it in libnativewindow (libandroid only re-exports it on some builds); RTLD_DEFAULT does not search either
    // from the app's linker namespace (both found on the Android 15 emulator).
    static SetFrameRateFn fn = [] {
        for (const char* lib : {"libnativewindow.so", "libandroid.so"}) {
            void* h = dlopen(lib, RTLD_NOW | RTLD_LOCAL);
            if (void* f = h ? dlsym(h, "ANativeWindow_setFrameRate") : nullptr) return reinterpret_cast<SetFrameRateFn>(f);
            const char* e = dlerror();
            std::fprintf(stderr, "[PRESENT] %s: %s\n", lib, e ? e : "no ANativeWindow_setFrameRate");
        }
        return static_cast<SetFrameRateFn>(nullptr);
    }();
    return fn;
}
void android_frame_rate(SDL_Window* w) {
    static ANativeWindow* s_win = nullptr;
    static int s_fps = -1;
    const int fps = g_target_fps.load();
    if (fps <= 0 || !w || psp_vr::headset()) return;   // in a headset OpenXR sets the rate (psp_xr.cpp); this vote is for the hidden window
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(w, &info) || info.subsystem != SDL_SYSWM_ANDROID) return;
    ANativeWindow* nw = info.info.android.window;
    if (!nw || (nw == s_win && fps == s_fps)) return;   // the surface is recreated after a resume: vote again then
    s_win = nw; s_fps = fps;
    if (SetFrameRateFn fn = set_frame_rate_fn()) {
        const int32_t r = fn(nw, float(fps), 0 /* ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT */);
        std::fprintf(stderr, "[PRESENT] asked the display for %d Hz (ANativeWindow_setFrameRate -> %d)\n", fps, r);
    } else {
        std::fprintf(stderr, "[PRESENT] ANativeWindow_setFrameRate not found (it needs Android 11): display refresh left to the system\n");
    }
}
#endif

}  // namespace

int psp_vsync_wanted() {
    int v = g_vsync.load();
    if (v < 0) { v = env_vsync(); g_vsync.store(v); }
    return v;
}

void psp_vsync_set(int mode) {
    g_auto = false;
    mode = std::clamp(mode, 0, 2);
    if (g_vsync.exchange(mode) != mode) std::fprintf(stderr, "[PRESENT] vertical sync %s (applied at the next frame)\n", kVsyncName[mode]);
}

void psp_vsync_set_auto() { g_auto = true; }

// Once a second: the window can enter full screen or move to another display. VRR works in full screen only.
static void update_auto(SDL_Window* w) {
    static Clock::time_point last{};
    static std::string display;
    static bool capable = false;
    const auto now = Clock::now();
    if (!w || !g_auto.load() || (last.time_since_epoch().count() && now - last < std::chrono::seconds(1))) return;
    last = now;
    const int di = SDL_GetWindowDisplayIndex(w);
    SDL_DisplayMode dm{};
    const char* name = di >= 0 && SDL_GetDesktopDisplayMode(di, &dm) == 0 ? SDL_GetDisplayName(di) : nullptr;
    const std::string id = std::string(name ? name : "?") + " " + std::to_string(dm.w) + "x" + std::to_string(dm.h);
    static Clock::time_point looked{};
    const bool changed = id != display;
    if (changed || (!capable && now - looked > std::chrono::seconds(5))) {   // again while not found: a screen that is waking up has no EDID yet
        looked = now;
        display = id;
        const bool had = std::exchange(capable, window_display_vrr(w));
        if (changed || had != capable) std::fprintf(stderr, "[PRESENT] display %s: %s VRR (from its EDID)\n", id.c_str(), capable ? "supports" : "does not report");
    }
    const int mode = capable && (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) ? 2 : 1;
    if (g_auto.load() && g_vsync.exchange(mode) != mode) std::fprintf(stderr, "[PRESENT] vertical sync %s (chosen by itself)\n", kVsyncName[mode]);
}

int psp_present_refresh_hz() { return g_refresh.load(std::memory_order_relaxed); }
int psp_present_cap_fps() { return g_cap_fps.load(std::memory_order_relaxed); }

// Once a second (the window can move to another display, the display can change its rate) and when the choice changes.
static void update_cap(SDL_Window* w, int mode) {
    static Clock::time_point last{};
    static int last_mode = -1;
    const auto now = Clock::now();
    if (mode == last_mode && now - last < std::chrono::seconds(1)) return;
    last = now; last_mode = mode;
    SDL_DisplayMode dm{};
    if (w) {   // the display's current mode: the window's own is the one it would use in full screen
        const int di = SDL_GetWindowDisplayIndex(w);
        if (di < 0 || SDL_GetCurrentDisplayMode(di, &dm) != 0) dm.refresh_rate = 0;
    }
    const int cap = mode == 2 ? psp_vrr_cap_for(dm.refresh_rate) : 0;
    g_refresh.store(dm.refresh_rate);
    if (g_cap_fps.exchange(cap) != cap) std::fprintf(stderr, "[PRESENT] VRR: display %d Hz, battles capped at %d fps (0 = no cap)\n", dm.refresh_rate, cap);
}

void psp_vsync_apply_gl() {
    const int on = psp_vsync_wanted();
    int got = 0;
    if (on) {
        // Adaptive (late swaps tear instead of waiting a whole refresh) where the driver has it, else plain vsync.
        if (SDL_GL_SetSwapInterval(-1) == 0) got = -1;
        else if (SDL_GL_SetSwapInterval(1) == 0) got = 1;
    } else {
        SDL_GL_SetSwapInterval(0);
    }
    g_vsync_applied.store(on);
    std::fprintf(stderr, "[PRESENT] GL swap interval %d (vertical sync %s)\n", got, kVsyncName[on]);
}

void psp_present_set_target_fps(int fps) { g_target_fps.store(fps); }

void psp_present_before_swap(SDL_Window* w) {
    psp_vsync_wanted();   // reads the environment the first time
    update_auto(w);
    const int want = psp_vsync_wanted();
    if (g_vsync_applied.load() != want) {
#if defined(PSPRECOMP_HAVE_VKGL)
        if (vkgl::active()) {
            vkgl::set_swap_interval(want);   // new swapchain (present mode) at this swap
            g_vsync_applied.store(want);
        } else
#endif
        psp_vsync_apply_gl();
    }
    update_cap(w, want);
#ifdef __ANDROID__
    android_frame_rate(w);
#endif
}

// PspStayAwake for this picture. Only with a graphics chip that shares the processor's power; never in Battery Saver. Android has its own way (psp_android.cpp).
static void stay_awake_frame() {
#if defined(PSPRECOMP_HAVE_VKGL) && !defined(__ANDROID__)
    static const char* e = ENV_HOT("PSPRECOMP_STAY_AWAKE");
    static const bool fits = [] { if (e && *e) return *e != '0'; vkgl::DeviceInfo d; return vkgl::active() && vkgl::device_info(&d) && !d.discrete && SDL_GetCPUCount() >= 4; }();
    if (!fits) return;
    static PspStayAwake stay; static const bool old = ENV_HOT("PSPRECOMP_STAY_AWAKE_OLD") != nullptr;
    int fps = psp_perfline::fps_cap.load(std::memory_order_relaxed);
    if (const int hz = psp_vsync_wanted() == 1 ? psp_present_refresh_hz() : 0; hz > 0 && fps > hz) fps = hz;   // the display's rate is the most there is
    const bool on = !g_psp_battery_saver && stay.frame(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count(), ge_draw_perf_gameplay(), fps > 0 ? 1000000000ll / fps : 0, psp_replay_showing() && !old);
    g_render_awake_until = on ? std::chrono::steady_clock::now() + std::chrono::milliseconds(100) : std::chrono::steady_clock::time_point{};   // (no pictures for longer: loading, paused)
    if (static bool was = false; on != was) { was = on; std::fprintf(stderr, "[RENDER] the render thread %s\n", on ? "stays awake: the fight is slower than its frame rate" : "sleeps between frames again"); }
#endif
}
static void (*g_grid)(double*, double*) = nullptr;
void psp_display_set_grid(void (*fn)(double*, double*)) { g_grid = fn; }
void psp_display_grid(double* next_ms, double* period_ms) {
    *next_ms = *period_ms = 0;
    if (g_grid) g_grid(next_ms, period_ms);
}

void psp_present_after_swap(bool real) {
    if (real) stay_awake_frame();
    static bool each = false;   // PSPRECOMP_PRESENT_STATS=2: a line per present (tools/fg_delay.py)
    if (!g_stats_init) {
        const char* e = ENV_HOT("PSPRECOMP_PRESENT_STATS");
        g_stats = e && *e && std::strcmp(e, "0") != 0;
        each = g_stats && std::strcmp(e, "2") == 0;
        g_stats_init = true;
    }
    if (!g_stats) return;
    const auto now = Clock::now();
    if (each) std::fprintf(stderr, "[PRESENT_T] %.3f %d\n", std::chrono::duration<double, std::milli>(now.time_since_epoch()).count(), int(real));
    if (g_last.time_since_epoch().count()) {
        const float ms = std::chrono::duration<float, std::milli>(now - g_last).count();
        if (ms < 1000.f) g_iv.push_back(ms);   // a loading pause is not a hitch
    } else {
        g_window_t0 = now;
    }
    g_last = now;
    if (now - g_window_t0 > std::chrono::seconds(5)) stats_report(now);
}
