// Controller vibration: see include/psp_rumble.h.
#include "psp_rumble.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>

SDL_GameController* psp_rumble_p1_pad();   // psp_event_loop.cpp: the controller player 1 reads (nullptr: keyboard / none)

namespace {
std::atomic<int> g_level{2};
std::mutex g_m;
struct Req { float low = 0, high = 0; int ms = 0; bool fresh = false; } g_req;
std::chrono::steady_clock::time_point g_busy_until{};
float g_busy_strength = 0;
bool g_log = false;
SDL_Haptic* g_haptic = nullptr;
bool g_haptic_tried = false;

float scale() { const int v = g_level.load(); return v <= 0 ? 0.f : v == 1 ? 0.45f : v == 2 ? 0.75f : 1.f; }

#ifdef __ANDROID__
// The device's own vibrator (SDL lists it as a haptic device on Android): handhelds like the Retroid Pocket and phones with touch controls.
bool device_vibrate(float strength, int ms) {
    if (!g_haptic_tried) {
        g_haptic_tried = true;
        if (SDL_InitSubSystem(SDL_INIT_HAPTIC) == 0 && SDL_NumHaptics() > 0) {
            g_haptic = SDL_HapticOpen(0);
            if (g_haptic && SDL_HapticRumbleInit(g_haptic) != 0) { SDL_HapticClose(g_haptic); g_haptic = nullptr; }
        }
        std::fprintf(stderr, "[RUMBLE] device vibrator %s\n", g_haptic ? "found" : "not available");
    }
    return g_haptic && SDL_HapticRumblePlay(g_haptic, std::clamp(strength, 0.f, 1.f), static_cast<Uint32>(ms)) == 0;
}
#else
bool device_vibrate(float, int) { return false; }
#endif
}  // namespace

int psp_rumble_level() { return g_level.load(); }
void psp_rumble_set_level(int v) { g_level = std::clamp(v, 0, 3); }

void psp_rumble(float low, float high, int ms) {
    static const bool init = [] { const char* e = std::getenv("PSPRECOMP_RUMBLE_LOG"); g_log = e && *e && *e != '0';
        if (const char* l = std::getenv("PSPRECOMP_RUMBLE")) psp_rumble_set_level(std::atoi(l)); return true; }();
    (void)init;
    if (g_level.load() <= 0 || ms <= 0) return;
    std::lock_guard<std::mutex> lk(g_m);
    const float s = std::max(low, high);
    if (std::chrono::steady_clock::now() < g_busy_until && s < g_busy_strength) return;
    g_req = Req{std::clamp(low, 0.f, 1.f), std::clamp(high, 0.f, 1.f), std::min(ms, 2000), true};
}

void psp_rumble_pump() {
    Req r;
    {
        std::lock_guard<std::mutex> lk(g_m);
        if (!g_req.fresh) return;
        r = g_req;
        g_req.fresh = false;
        g_busy_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(r.ms);
        g_busy_strength = std::max(r.low, r.high);
    }
    const float k = scale();
    if (k <= 0) return;
    bool done = false;
    if (SDL_GameController* gc = psp_rumble_p1_pad())
        done = SDL_GameControllerRumble(gc, static_cast<Uint16>(std::min(1.f, r.low * k) * 65535.f), static_cast<Uint16>(std::min(1.f, r.high * k) * 65535.f),
                                        static_cast<Uint32>(r.ms)) == 0;
    if (!done) done = device_vibrate(std::max(r.low, r.high) * k, r.ms);
    if (g_log) std::fprintf(stderr, "[RUMBLE] low %.2f high %.2f %d ms x%.2f -> %s\n", r.low, r.high, r.ms, k, done ? "played" : "no vibration device");
}
