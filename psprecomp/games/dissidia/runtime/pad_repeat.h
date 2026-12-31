#pragma once
// How many of a copy's own pads go into every packet of the lock-step pad link (comm_battle.cpp).
#include <algorithm>
#include <cstdint>

constexpr uint32_t PAD_HISTORY = 8;   // played pads that are kept, and the least that is repeated

// Everything kept. A copy that waits at frame f has the other's pads up to f - 1, so the other stands at f - 1 - (its delay, 8 at most) or
// later and may lack this copy's pads from there on: with fewer, a dropout as long as the delay left both waiting for good.
inline uint32_t pad_repeat_lockstep(uint32_t newest, uint32_t oldest_kept) {
    const uint32_t n = oldest_kept <= newest ? newest - oldest_kept + 1 : 1;
    return std::min(std::max(n, PAD_HISTORY), std::min(newest + 1, 64u));
}
