// Controller vibration for Dissidia (10 Dec, TODO "add controller vibration support"): watches the fighter this machine's player
// drives (dissidia_player_actor, framerate.cpp) at every frame end of a running battle and asks the runtime for a rumble
// (runtime/include/psp_rumble.h; strength = Settings > Controls > Vibration) when:
//   * his HP goes down (an HP attack landed): 0.35..1.0 by the share of max HP lost, 220..450 ms;
//   * his Bravery goes down while he is in a hit reaction (a Bravery attack landed): a short light buzz;
//   * his Bravery is broken (goes to 0 in a hit reaction): medium, 300 ms;
//   * he is knocked out (HP 0): full, 650 ms.
// View only: reads battle state, never writes it (online lock-step safe). PSPRECOMP_RUMBLE=0..3 overrides the setting,
// PSPRECOMP_RUMBLE_LOG=1 logs every rumble ([RUMBLE]).
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "psp_rumble.h"

uint32_t dissidia_player_actor();   // framerate.cpp
#include "psp_memory.h"

namespace {
uint8_t* g_ram = nullptr;
uint32_t rd(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + (a & 0x07FFFFFFu), 4); return v; }
bool ok(uint32_t a, uint32_t n) { return psp_guest_user_ok(a, n); }

struct Prev { uint32_t actor = 0; int hp = -1, brv = -1; } g_prev;

int script_of(uint32_t a) { return static_cast<int16_t>(rd(a + 0x180u) & 0xFFFFu); }
bool in_reaction(uint32_t a) { const int s = script_of(a); return s >= 500 && s <= 798; }   // FUN_08838074: a hit reaction
}  // namespace

// framerate.cpp, every frame end; running = a battle is running (its age counts).
void dissidia_rumble_frame(uint8_t* rdram, bool running) {
    g_ram = rdram;
    if (!running || psp_rumble_level() <= 0) { g_prev = Prev(); return; }
    const uint32_t a = dissidia_player_actor();
    if (!a || !ok(a, 0x12D0)) { g_prev = Prev(); return; }
    const uint32_t st = rd(a + 0x52Cu);
    if (!ok(st, 0x40)) { g_prev = Prev(); return; }
    const int32_t pend = static_cast<int32_t>(rd(st + 0x8u));
    const int hp = static_cast<int32_t>(rd(st + 0xCu)) - (pend > 0 ? pend : 0);
    const int brv = static_cast<int>(rd(st + 0x14u) & 0xFFFFu);
    const int hpmax = std::max(1, static_cast<int>(rd(a + 0x10B0u)));
    if (a != g_prev.actor) { g_prev = Prev{a, hp, brv}; return; }   // a new fighter (battle start, tag-in): no rumble for the change itself
    if (g_prev.hp > 0 && hp <= 0) psp_rumble(1.f, 1.f, 650);
    else if (hp < g_prev.hp) {
        const float share = std::min(1.f, static_cast<float>(g_prev.hp - hp) / (hpmax * 0.3f));
        psp_rumble(0.35f + 0.65f * share, 0.25f + 0.5f * share, 220 + static_cast<int>(230 * share));
    } else if (brv < g_prev.brv && in_reaction(a)) {
        if (brv == 0) psp_rumble(0.65f, 0.5f, 300);
        else psp_rumble(0.f, 0.3f, 90);
    }
    g_prev.hp = hp; g_prev.brv = brv;
}
