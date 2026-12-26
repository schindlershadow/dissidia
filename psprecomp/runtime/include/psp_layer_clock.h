// The clock a layer's lifetime runs on (psp_ge_draw.cpp, game layer): it follows the pictures shown. A layer nobody publishes any more goes after its time, but a single long
// frame (a load, a stutter) adds at most 50 ms: the module could not publish either while the game stood still.
#pragma once
#include <algorithm>
#include <chrono>
struct PspLayerClock {
    using T = std::chrono::steady_clock::time_point;
    T real{}, t{};
    T now(T n) const { return t + std::clamp<std::chrono::steady_clock::duration>(n - real, std::chrono::steady_clock::duration::zero(), std::chrono::milliseconds(50)); }
    void picture(T n) { t = now(n); real = n; }   // a picture is shown
};
