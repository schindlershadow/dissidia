// games/dissidia/runtime/nt_burst.cpp - an EX Burst with one timed press a round (docs/nt-moves.md "EX Burst"). For a fighter
// whose roster.txt line has `ringburst=ROUNDS,FIRST,LAST` only; every other fighter's burst runs the game's own code.
//
// 012's prompt mini-game (type 3) keeps its scratch block, its prompt picture, the foe's defence and the banner; only what decides
// is written here, in place of Bartz's round (FUN_08A31CFC). Scripts: 8101 the weapons come, then each round k a pair, 8102 + 2k
// the prompt (a ring closes on him; the model's motion draws it) and 8103 + 2k the strike, then 8500 after all rounds hit or 8501.
// TRIANGLE at FIRST..LAST ticks of the prompt starts the strike at once; earlier, or never, leaves out that strike alone. A press in
// the first third is the last strike's mashing: it says nothing.
//
// All state is in the guest's scratch block (rollback, replay and lock-step have it), and no dice are thrown but the game's own.
#include "gw.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "psp_game_module.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_menu_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_extra_lookup(uint32_t vaddr);
bool dissidia_roster_ring_burst(const uint8_t* rdram, uint32_t actor, int out[3]);   // roster.cpp: his ringburst=

namespace {
constexpr uint32_t OVL_BASE = 0x089DD4C0u, BURST = 0x08A405E0u, TICK = 0x089D5EACu;
constexpr uint32_t START = 0x08A3137Cu, ROUND = 0x08A31CFCu, IS_CPU = 0x08A406C8u;   // battle overlay (a0 = the mini-game object)
constexpr uint32_t SHOW_PROMPT = 0x08A3101Cu, BANNER = 0x08A3DDF4u, TRIANGLE = 0x08B3261Cu, CPU_PRESS = 0x08A6427Cu, CPU_RELEASE = 0x08A97098u, BRAIN_PAD = 0x530u;
constexpr uint32_t PLAY = 0x0882FA10u, QUEUE = 0x0882FB90u, SPRITE = 0x088D9F5Cu, SOUND = 0x088A24D4u;   // EBOOT
constexpr uint32_t OBJ_VARIANT = 8u, OBJ_SPEC = 0xCu, OBJ_SCRATCH = 0x14u, ACT_PLAYER = 0x130u, ACT_FLAGS = 0x188u, ACT_MOTION_TIME = 0x1A8u, ACT_BRAIN = 0x5C4u;
// the scratch block, as the game's own rounds use it
constexpr uint32_t HITS = 2u, SLOT = 3u, SLOT_HIT = 4u, STATE = 5u, STATE_TIME = 8u, CODE = 0x14u, MISSED = 0x18u, CPU_GOOD = 0x90u, ICON = 0x110u, FRAME = 0x138u, ROUND_NO = 0xE0u, CPU_DONE = 0xE4u;
constexpr uint8_t S_BEGIN = 0, S_WEAPONS = 10, S_PROMPT = 11, S_STRIKE = 12, S_END = 13;      // (not 1: the game's own computer presses then)
constexpr uint32_t WEAPONS_SCRIPT = 0x1FA5u, PERFECT = 0x2134u, NORMAL = 0x2135u, BUTTON = 2u;
constexpr uint32_t SND_GOOD = 0x1B7795u, SND_BAD = 0x2713u;
FuncPtr g_start = nullptr, g_round = nullptr, g_cpu = nullptr, g_show = nullptr, g_banner = nullptr, g_triangle = nullptr, g_cpu_press = nullptr, g_cpu_release = nullptr, g_play = nullptr, g_queue = nullptr, g_sprite = nullptr, g_sound = nullptr;
bool g_log = false;

bool ok(uint32_t a, uint32_t n) { return psp_guest_ok(a) && psp_guest_ok(a + n - 1u); }
template <class T> T rd(const uint8_t* r, uint32_t a) { T v; std::memcpy(&v, r + psp_off(a), sizeof v); return v; }
template <class T> void wr(uint8_t* r, uint32_t a, T v) { gw_memcpy(r, r + psp_off(a), &v, sizeof v); }

bool other_overlay(uint8_t* r, recomp_context* ctx, uint32_t addr) {
    const uint32_t id = rd<uint32_t>(r, OVL_BASE);
    if (id == 1u) return false;
    if (FuncPtr f = id == 2u ? dissidia_ovl_menu_lookup(addr) : dissidia_ovl_extra_lookup(addr)) f(r, ctx);
    return true;
}

struct Game {                     // calls into the game; the caller's registers are put back
    uint8_t* r; recomp_context* ctx; const recomp_context before;
    Game(uint8_t* rr, recomp_context* c) : r(rr), ctx(c), before(*c) {}
    ~Game() { *ctx = before; }
    uint32_t operator()(FuncPtr f, uint32_t a0, uint32_t a1 = 0, uint32_t a2 = 0, uint32_t a3 = 0) {
        *ctx = before;
        ctx->r[4] = static_cast<int32_t>(a0); ctx->r[5] = static_cast<int32_t>(a1); ctx->r[6] = static_cast<int32_t>(a2); ctx->r[7] = static_cast<int32_t>(a3); ctx->f[12] = ctx->f[13] = 0.f;
        f(r, ctx);
        return static_cast<uint32_t>(ctx->r[2]);
    }
};

bool mine(const uint8_t* r, uint32_t obj, int want[3]) {
    return ok(obj, 0x18u) && ok(rd<uint32_t>(r, obj), 0x1100u) && ok(rd<uint32_t>(r, obj + OBJ_SCRATCH), 0x148u) && dissidia_roster_ring_burst(r, rd<uint32_t>(r, obj), want);
}

// the picture of one prompt a round (the Warrior of Light's kind) instead of Bartz's two
void start_hook(uint8_t* r, recomp_context* ctx) {
    if (other_overlay(r, ctx, START)) return;
    const uint32_t obj = static_cast<uint32_t>(ctx->r[4]);
    int want[3];
    if (!mine(r, obj, want)) { g_start(r, ctx); return; }
    const uint32_t variant = rd<uint32_t>(r, obj + OBJ_VARIANT);
    wr<uint32_t>(r, obj + OBJ_VARIANT, 3u);
    g_start(r, ctx);
    wr(r, obj + OBJ_VARIANT, variant);
}

void round_hook(uint8_t* r, recomp_context* ctx) {
    if (other_overlay(r, ctx, ROUND)) return;
    const uint32_t obj = static_cast<uint32_t>(ctx->r[4]);
    int want[3];
    if (!mine(r, obj, want)) { g_round(r, ctx); return; }
    const uint32_t actor = rd<uint32_t>(r, obj), s = rd<uint32_t>(r, obj + OBJ_SCRATCH), player = actor + ACT_PLAYER;
    const uint8_t state = rd<uint8_t>(r, s + STATE);
    const uint32_t round = state == S_BEGIN ? 0u : rd<uint32_t>(r, s + ROUND_NO);
    const bool over = rd<uint32_t>(r, actor + ACT_FLAGS) & 1u;             // his motion has ended
    const bool sounds = !(rd<uint8_t>(r, rd<uint32_t>(r, obj + OBJ_SPEC) + 0x14u) & 0x20u);
    Game call(r, ctx);
    uint8_t now = state;
    const auto sprite = [&](uint32_t at, uint32_t anim) { if (const uint32_t p = rd<uint32_t>(r, s + at)) call(g_sprite, p, anim, 1u); };
    const auto prompt = [&](uint32_t k) {                                  // round k, or the end after the last
        wr(r, s + ROUND_NO, k);
        if (static_cast<int>(k) < want[0]) {
            wr<uint8_t>(r, s + SLOT, 0); wr<uint8_t>(r, s + SLOT_HIT, 0);
            wr<uint32_t>(r, s + CODE, BUTTON); wr<uint32_t>(r, s + MISSED, 0); wr<uint32_t>(r, s + CPU_DONE, 0);
            if (call(g_cpu, obj)) call(g_cpu_release, rd<uint32_t>(r, actor + ACT_BRAIN) + BRAIN_PAD, BUTTON);   // (or the press of the round before still counts)
            call(g_play, player, WEAPONS_SCRIPT + 1u + 2u * k, 0);
            call(g_show, obj, 0);
            now = S_PROMPT;
            return;
        }
        const uint32_t hits = rd<uint8_t>(r, s + HITS), end = static_cast<int>(hits) == want[0] ? PERFECT : NORMAL;
        if (g_log) std::fprintf(stderr, "[NTBURST] %u of %d: script %u\n", hits, want[0], end);
        call(g_banner, rd<uint32_t>(r, BURST), hits, static_cast<uint32_t>(want[0]));
        call(g_play, player, end, 0);
        call(g_queue, player, 1u);
        now = S_END;
    };
    if (state == S_BEGIN) {
        wr<uint32_t>(r, s + ROUND_NO, 0); wr<uint8_t>(r, s + HITS, 0);
        now = S_WEAPONS;
    } else if (state == S_WEAPONS) {
        if (over) prompt(0);
    } else if (state == S_PROMPT) {
        const float t = rd<float>(r, s + STATE_TIME) < 2.f ? 0.f : rd<float>(r, actor + ACT_MOTION_TIME);   // (at first it is still the time of the motion before: the computer pressed at once)
        const bool in = t >= static_cast<float>(want[1]) && t <= static_cast<float>(want[2]);
        // the computer: the game has thrown its dice for each round already (FUN_08A30D08), a round gone wrong is pressed too early
        if (!rd<uint32_t>(r, s + CPU_DONE) && t >= static_cast<float>(rd<uint32_t>(r, s + CPU_GOOD + 4u * round) ? (want[1] + want[2]) / 2 : want[1] * 2 / 3) && call(g_cpu, obj)) {
            wr<uint32_t>(r, s + CPU_DONE, 1);
            call(g_cpu_press, rd<uint32_t>(r, actor + ACT_BRAIN), BUTTON);
        }
        static uint32_t told = 0xFFu;                                          // (log only: the test scripts press at this line)
        if (!in && told == round) told = 0xFFu;
        if (g_log && in && told != round) told = round, std::fprintf(stderr, "[NTBURST] round %u: press now\n", round);
        const bool pressed = call(g_triangle, actor) & 0xFFu;
        if (pressed && in) {
            if (g_log) std::fprintf(stderr, "[NTBURST] round %u: hit at %.1f\n", round, t);
            wr<uint8_t>(r, s + HITS, static_cast<uint8_t>(rd<uint8_t>(r, s + HITS) + 1u));
            wr<uint8_t>(r, s + SLOT, 1); wr<uint8_t>(r, s + SLOT_HIT, 1);
            if (sounds) call(g_sound, 0, SND_GOOD, 1u);
            sprite(ICON, BUTTON * 2u + 1u); sprite(FRAME, 0x11u);
            call(g_play, player, WEAPONS_SCRIPT + 2u + 2u * round, 0);
            now = S_STRIKE;
        } else if (over || (pressed && t * 3.f >= static_cast<float>(want[1]))) {
            if (g_log) std::fprintf(stderr, "[NTBURST] round %u: missed, %s %.1f\n", round, pressed ? "pressed at" : "no press by", t);
            wr<uint32_t>(r, s + MISSED, 1);
            if (sounds) call(g_sound, 0, SND_BAD, 1u);
            sprite(FRAME, 0x11u);
            prompt(round + 1u);
        }
    } else if (state == S_STRIKE && over) prompt(round + 1u);
    if (now != state) wr(r, s + STATE, now);
    wr<float>(r, s + STATE_TIME, now == state ? rd<float>(r, s + STATE_TIME) + rd<float>(r, TICK) : 0.f);
}
}  // namespace

void dissidia_nt_burst_install() {              // roster.cpp, once, when a fighter has ringburst=
    g_log = ENV_HOT("PSPRECOMP_NT_LOG") != nullptr;
    struct { FuncPtr* f; uint32_t at; bool eboot; } all[] = {
        {&g_start, START, false}, {&g_round, ROUND, false}, {&g_cpu, IS_CPU, false}, {&g_show, SHOW_PROMPT, false}, {&g_banner, BANNER, false}, {&g_triangle, TRIANGLE, false},
        {&g_cpu_press, CPU_PRESS, false}, {&g_cpu_release, CPU_RELEASE, false}, {&g_play, PLAY, true}, {&g_queue, QUEUE, true}, {&g_sprite, SPRITE, true}, {&g_sound, SOUND, true}};
    bool have = true;
    for (auto& x : all) if (!(*x.f = x.eboot ? psp_dispatch_probe_lookup(x.at) : dissidia_ovl_battle_lookup(x.at))) { have = false; std::fprintf(stderr, "[ROSTER] ringburst: no function %08X\n", x.at); }
    std::fprintf(stderr, "[ROSTER] ringburst=: %s\n", have ? "on" : "NOT installed");
    if (!have) return;
    psp_dispatch_register(START, start_hook);
    psp_dispatch_register(ROUND, round_hook);
}
