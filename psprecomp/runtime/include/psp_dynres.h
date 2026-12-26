// Dynamic resolution: picks the battle's render scale from the GPU time and the frame time. The scale moves in steps of 0.1x
// (finer than the settings menu's), between 1x and the player's Render Scale.
#pragma once
#include <algorithm>
#include <cmath>

struct DynRes {
    float rs = 0;                // the scale in use; 0 = start at the maximum
    int over = 0, under = 0;     // looks in a row that asked for less / had room for more
    double last = -10;           // time of the last change, s
    double wait = 3;             // seconds on time before the scale may rise; doubles each time a rise had to be taken back
    bool rose = false;           // the last change was a rise
};

// The goal is a steady frame rate at the player's frame cap; the sharpest picture that allows it comes second.
// Call twice a second with the averages since the last call; gpu_ms < 0 = not measured. budget_ms = one frame at the wanted rate.
// full: the share of a frame from which the GPU counts as the reason. A Quest 3 needs 0.92: there one late frame in half a second is
// common and the processor's, and at 0.8 the scale fell from 2x to 1.2x without a frame gained.
// least: the lowest scale. A Quest 3's chip slows its clock when there is less to do, so its time stays near 14 ms at any scale and without a floor a 3v3 went
// from 2.5x to 1x; 2x already held the rate.
// Lower only when frames are late and the GPU is the reason: a slow CPU, or a phone GPU at low clocks that is still on time, is not.
inline float psp_dynres_update(DynRes& d, float max_rs, float gpu_ms, float frame_ms, float budget_ms, double now_s, float full = 0.8f, float least = 1.f) {
    if (d.rs <= 0 || d.rs > max_rs) { d = DynRes{}; d.rs = max_rs; d.last = now_s; return d.rs; }
    if (gpu_ms <= 0) { d.over = d.under = 0; return d.rs; }
    auto fit = [&](float share) { return std::floor(d.rs * std::sqrt(share * budget_ms / gpu_ms) * 10 + 0.001f) / 10; };   // the scale at which the GPU needs this share of a frame
    const bool late = frame_ms > 1.015f * budget_ms;   // one missed refresh in half a second counts
    d.over = late && gpu_ms > full * budget_ms ? d.over + (frame_ms > 1.2f * budget_ms ? 2 : 1) : 0;   // far off (a missed slot at 60 fps means 30): no second look
    const float up = std::min({fit(0.70f), std::floor(d.rs * 12.5f) / 10, max_rs});   // at most a quarter more at once
    d.under = up > d.rs + 0.05f ? d.under + 1 : 0;
    float n = d.rs;
    if (d.over >= 2 && now_s - d.last >= 1) n = std::max(least, std::min(d.rs - 0.1f, std::max(fit(0.75f), d.rs * 0.5f)));
    else if (d.under >= 6 && now_s - d.last >= d.wait) n = up;
    n = n >= max_rs - 0.05f ? max_rs : std::round(n * 10) / 10;
    if (n < d.rs && d.rose) d.wait = now_s - d.last < 20 ? std::min(d.wait * 2, 60.) : 3;
    if (n != d.rs) { d.rose = n > d.rs; d.rs = n; d.last = now_s; d.over = d.under = 0; }
    return d.rs;
}

// The frame rate to hold: the player's own battle frame cap, also online (1000 = Unlocked), at most what the screen can show with vertical sync
// (0 off, 1 on, 2 VRR). refresh 0 = not known, vrr_cap 0 = none. 0 = nothing to hold (Unlocked without vertical sync).
inline int psp_dynres_goal(int cap, int vsync, int refresh, int vrr_cap) {
    const int screen = vsync == 2 && vrr_cap > 0 ? vrr_cap : vsync ? refresh : 0;
    if (cap >= 1000) return screen;
    return screen > 0 ? std::min(cap, screen) : cap;
}
