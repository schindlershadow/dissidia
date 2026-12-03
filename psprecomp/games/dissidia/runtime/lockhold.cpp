// games/dissidia/runtime/lockhold.cpp - HOLD Lock On (L, ~0.4 s) puts the lock on the EX Core when one is out; with none nothing changes; a tap keeps
// cycling. Works in every battle mode (plain 1v1 / tag team / FFA, offline and online). It was part of the tag team code (battle-flow, 2 Dec) and
// so never ran in a plain 1v1.
//
// Lock-step safe (online): the decision reads only the fighter's own controller object (actor +0x5A0; it is filled by the game from the synced
// per-player pad slot once per delivered frame, see tagteam_net.cpp pad_update_hook / ctrl_all_hook) and counts the hold in gameplay-tick
// lengths (dissidia_logic_tick_len(), one brain tick of the fighter = one gameplay tick), never the local SDL pad or the wall clock. It writes only
// the fighter's lock selector, which every copy does for the same fighter on the same tick. PSPRECOMP_TAGTEAM_LOCKHOLD_OFF=1 turns it off,
// PSPRECOMP_LOCKHOLD_LOG=1 logs.
#include "psp_memory.h"
#include "psp_game_module.h"
#include "psp_runtime.h"
#include "recomp.h"
#include "hle/psp_hle.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

extern FuncPtr ovl_battle_lookup(uint32_t vaddr);
float dissidia_logic_tick_len();                 // framerate.cpp: battle-age (1/60 s) units per gameplay tick
uint32_t dissidia_tagteam_battle_gen();          // tagteam.cpp
void dissidia_tagteam_lockhold_core(uint32_t owner);   // tagteam.cpp: keeps the tag team's lock cycle state in step (selector now on the EX core)

namespace {
constexpr uint32_t ACT_BRAIN = 0x5C4u, ACT_LOCKBLK = 0x5ACu, ACT_CTRL = 0x5A0u, LOCK_NEAREST_CORE = 0x08B40A50u;
constexpr uint32_t BTN_L = 0x10000u;   // the controller's own held word (+0, a 64-bit mask in the game's bit order: L 0x10000, R 0x20000, Square 0x8000 ..., not the PSP SceCtrl mask)
constexpr float HOLD_AGE = 24.f;   // 0.4 s in battle-age units (1/60 s)

uint8_t* g_r = nullptr;
uint32_t rd(uint32_t a) { uint32_t v; std::memcpy(&v, g_r + (a & 0x07FFFFFFu), 4); return v; }
void wr(uint32_t a, uint32_t v) { std::memcpy(g_r + (a & 0x07FFFFFFu), &v, 4); }
bool ok(uint32_t a, uint32_t n) { return psp_guest_user_ok(a, n); }
bool env(const char* n) { return std::getenv(n) != nullptr; }

uint32_t call2(recomp_context* ctx, uint32_t addr, uint32_t a0, uint32_t a1) {
    FuncPtr f = ovl_battle_lookup(addr);
    if (!f) return 0;
    const recomp_context saved = *ctx;
    ctx->r[4] = static_cast<int32_t>(a0); ctx->r[5] = static_cast<int32_t>(a1);
    f(g_r, ctx);
    const uint32_t v = static_cast<uint32_t>(ctx->r[2]);
    *ctx = saved;
    return v;
}

struct Hold { float age = 0.f; bool fired = false, swallow = false; uint32_t gen = ~0u; };
std::map<uint32_t, Hold> g_hold;   // by fighter
FuncPtr g_orig_lhandler = nullptr;
constexpr uint32_t LOCK_L_HANDLER = 0x08B3AFD4u;   // the lock block's L toggle, called by the character handler when L is released (a0 = lock block, +248 = its fighter)

// After a hold that moved the lock to the EX core the release of that L must not toggle the lock again (retail's release would take the lock off the
// core / cycle it on). The tap-and-cycle behaviour of every other L stays retail's. State comes from the same synced input as the hold itself.
void lhandler_hook(uint8_t* rdram, recomp_context* ctx) {
    g_r = rdram;
    const uint32_t L = static_cast<uint32_t>(ctx->r[4]);
    if (ok(L, 0x200)) { auto it = g_hold.find(rd(L + 248u)); if (it != g_hold.end() && it->second.swallow) { it->second.swallow = false; return; } }
    g_orig_lhandler(rdram, ctx);
}
}

// Called from the brain tick hook for every brain (owner = its fighter). Only a pad-driven fighter is looked at.
void dissidia_lockhold_tick(uint8_t* rdram, recomp_context* ctx, uint32_t owner) {
    static const bool off = env("PSPRECOMP_TAGTEAM_LOCKHOLD_OFF");
    if (off || !owner) return;
    g_r = rdram;
    if (env("PSPRECOMP_LOCKHOLD_LOG")) { static int n = 0; if (n++ < 12 && ok(owner, 0x12D0)) { const uint32_t b = rd(owner + ACT_BRAIN); std::fprintf(stderr, "[LOCKHOLD] tick owner %08X kind %u brain %08X mode54 %u\n", owner, g_r[(owner + 0x542u) & 0x07FFFFFFu], b, ok(b, 0x60) ? rd(b + 0x54u) : 99u); } }
    if (!ok(owner, 0x12D0) || g_r[(owner + 0x542u) & 0x07FFFFFFu] != 0) return;   // not a fighter
    const uint32_t brain = rd(owner + ACT_BRAIN);
    if (!ok(brain, 0x60) || rd(brain + 0x54u) == 0u) return;                      // not pad-driven
    const uint32_t ctrl = rd(owner + ACT_CTRL);
    if (!ok(ctrl, 0x50)) return;
    Hold& h = g_hold[owner]; const uint32_t gen = dissidia_tagteam_battle_gen();
    if (h.gen != gen) { h = Hold(); h.gen = gen; }
    static const bool lg = env("PSPRECOMP_LOCKHOLD_LOG");
    if (lg) { static uint32_t last[12]; static int n = 0; uint32_t cur[12]; for (int i = 0; i < 12; i++) cur[i] = rd(ctrl + 4u * i);
        if (std::memcmp(cur, last, sizeof cur) && n++ < 300) { std::memcpy(last, cur, sizeof cur); std::fprintf(stderr, "[LOCKHOLD] ctrl %08X:", ctrl); for (int i = 0; i < 12; i++) std::fprintf(stderr, " %08X", cur[i]); std::fprintf(stderr, "\n"); } }
    if (lg) { const uint32_t L0 = rd(owner + ACT_LOCKBLK), h0 = ok(L0, 0x200) ? rd(L0 + 304u) : 0u; static uint32_t lk = ~0u; const uint32_t key = ok(h0, 0x40) ? (rd(L0 + 264u) << 8 | rd(h0 + 28u)) : 0xFFFFu; if (key != lk && ok(h0, 0x40)) { lk = key; std::fprintf(stderr, "[LOCKHOLD] owner %08X lock mode %u selector %u target %08X\n", owner, rd(L0 + 264u), rd(h0 + 28u), rd(owner + 0x2FCu)); } }
    if (!g_orig_lhandler) { g_orig_lhandler = ovl_battle_lookup(LOCK_L_HANDLER); if (g_orig_lhandler) psp_dispatch_register(LOCK_L_HANDLER, lhandler_hook); }
    if (rd(ctrl) & BTN_L) { if (h.age == 0.f && !h.fired) h.swallow = false; if (!h.fired) h.age += dissidia_logic_tick_len(); } else { h.age = 0.f; h.fired = false; }
    if (h.fired || h.age < HOLD_AGE) return;
    const uint32_t L = rd(owner + ACT_LOCKBLK), h1 = ok(L, 0x200) ? rd(L + 304u) : 0u;
    if (!ok(h1, 0x40) || rd(L + 264u) != 1) return;   // wait for a lock (mode 1) to hold on
    h.fired = true;   // once per hold
    const bool core = call2(ctx, LOCK_NEAREST_CORE, h1, L) != 0;
    if (core) { h.swallow = true; wr(h1 + 28u, 2); dissidia_tagteam_lockhold_core(owner); }
    if (lg || env("PSPRECOMP_TAGTEAM_LOG")) std::fprintf(stderr, "[LOCKHOLD] owner %08X L held %.0f: %s\n", owner, h.age, core ? "lock on the EX core" : "no EX core out, nothing changes");
}

// Rollback (rollback.cpp P_host_save / P_host_load): the hold state is per frame state of the synced input (the hold counter, once-per-hold, the swallowed release).
// A rollback puts it back to the re-simulated frame's start, or the re-simulated brain ticks counted the hold again (the copies switched the lock to the EX core on different
// frames, and a swallowed release was lost: the lock stayed on the core; Deck vs RP6 2 Dec night).
void dissidia_lockhold_host_save(std::vector<uint8_t>* out) {
    for (const auto& [owner, h] : g_hold) {
        const size_t at = out->size(); out->resize(at + 4 + sizeof(Hold));
        std::memcpy(out->data() + at, &owner, 4); std::memcpy(out->data() + at + 4, &h, sizeof(Hold));
    }
}
void dissidia_lockhold_host_load(const uint8_t* p, size_t n) {
    g_hold.clear();
    for (size_t at = 0; at + 4 + sizeof(Hold) <= n; at += 4 + sizeof(Hold)) { uint32_t owner; Hold h; std::memcpy(&owner, p + at, 4); std::memcpy(&h, p + at + 4, sizeof(Hold)); g_hold[owner] = h; }
}
