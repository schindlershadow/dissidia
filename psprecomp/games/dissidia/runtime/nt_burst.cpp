// games/dissidia/runtime/nt_burst.cpp - an EX Burst that is played on FFXV's weapon wheel (docs/nt-moves.md "EX Burst"). For a fighter
// whose roster.txt line has `ringburst=ROUNDS,FIRST,LAST` only; every other fighter's burst runs the game's own code.
//
// 012's prompt mini-game (type 3) keeps its scratch block, its prompt picture, the foe's defence and the banner; only what decides
// is written here, in place of Bartz's round (FUN_08A31CFC). Scripts: 8101 the weapons come, then for each weapon k a pair, 8102 + 2k
// the prompt and 8103 + 2k the strike, then 8500 after all rounds hit or 8501. The weapons stand on a wheel (command_wheel.h): up,
// right, down, left. Each round lights one that has not had its turn, in an order the game's dice give; its direction on the D-pad
// between the ticks FIRST and LAST wins the strike, which starts when his motion has ended. Another direction,
// or none, leaves out that strike alone; that motion is played out too. A press before FIRST is the last round's: it says nothing.
//
// All state is in the guest's scratch block (rollback, replay and lock-step have it); the dice are the game's (FUN_08A3101C rolls its prompts so).
#include "command_wheel.h"
#include "gw.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "psp_game_module.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_menu_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_extra_lookup(uint32_t vaddr);
bool dissidia_roster_ring_burst(const uint8_t* rdram, uint32_t actor, int out[3]);   // roster.cpp: his ringburst=

namespace {
constexpr uint32_t OVL_BASE = 0x089DD4C0u, BURST = 0x08A405E0u, TICK = 0x089D5EACu;
constexpr uint32_t START = 0x08A3137Cu, ROUND = 0x08A31CFCu, IS_CPU = 0x08A406C8u;   // battle overlay (a0 = the mini-game object)
constexpr uint32_t BANNER = 0x08A3DDF4u, DICE = 0x09AF8B00u, CPU_PRESS = 0x08A6427Cu, CPU_RELEASE = 0x08A97098u, BRAIN_PAD = 0x530u;
constexpr uint32_t PLAY = 0x0882FA10u, QUEUE = 0x0882FB90u, SPRITE = 0x088D9F5Cu, SOUND = 0x088A24D4u;   // EBOOT
constexpr uint32_t OBJ_VARIANT = 8u, OBJ_SPEC = 0xCu, OBJ_SCRATCH = 0x14u, ACT_PLAYER = 0x130u, ACT_SCRIPT = 0x180u, ACT_FLAGS = 0x188u, ACT_MOTION_TIME = 0x1A8u, ACT_BRAIN = 0x5C4u;
// the scratch block, as the game's own rounds use it
constexpr uint32_t HITS = 2u, SLOT = 3u, SLOT_HIT = 4u, STATE = 5u, STATE_TIME = 8u, MISSED = 0x18u, CPU_GOOD = 0x90u, FRAME = 0x138u, ROUND_NO = 0xE0u, CPU_DONE = 0xE4u, ORDER = 0xE8u, DONE = 0xECu;   // ORDER: 2 bits a round, its weapon; DONE: a bit a weapon that hit, << 8 that missed
constexpr uint32_t PRESSED[4] = {0x08B3237Cu, 0x08B32574u, 0x08B32424u, 0x08B324CCu}, CPU_CODE[4] = {7u, 6u, 4u, 5u};   // up, right, down, left
constexpr const char* kWay[4] = {"up", "right", "down", "left"};
constexpr uint8_t S_BEGIN = 0, S_WEAPONS = 10, S_PROMPT = 11, S_STRIKE = 12, S_END = 13, S_JUDGED = 14;      // (not 1: the game's own computer presses then)
constexpr uint32_t WEAPONS_SCRIPT = 0x1FA5u, PERFECT = 0x2134u, NORMAL = 0x2135u;
constexpr uint32_t SND_GOOD = 0x1B7795u, SND_BAD = 0x2713u;
FuncPtr g_start = nullptr, g_round = nullptr, g_cpu = nullptr, g_banner = nullptr, g_pressed[4] = {}, g_cpu_press = nullptr, g_cpu_release = nullptr, g_play = nullptr, g_queue = nullptr, g_sprite = nullptr, g_sound = nullptr;
bool g_log = false;
struct { uint32_t actor = 0; double at = -10.; dissidia::CommandWheel w; } g_view;     // (view only)
double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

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

// the room for one prompt a round (the Warrior of Light's kind) instead of Bartz's two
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
    const auto weapon = [&](uint32_t k) { return rd<uint32_t>(r, s + ORDER) >> (2u * k) & 3u; };
    const auto done = [&](uint32_t bit) { wr<uint32_t>(r, s + DONE, rd<uint32_t>(r, s + DONE) | bit); };
    const float first = static_cast<float>(want[1]), last = static_cast<float>(want[2]);
    const auto prompt = [&](uint32_t k) {                                  // round k, or the end after the last
        wr(r, s + ROUND_NO, k);
        if (static_cast<int>(k) < want[0]) {
            wr<uint8_t>(r, s + SLOT, 0); wr<uint8_t>(r, s + SLOT_HIT, 0);
            wr<uint32_t>(r, s + MISSED, 0); wr<uint32_t>(r, s + CPU_DONE, 0);
            wr<uint32_t>(r, s + DONE, rd<uint32_t>(r, s + DONE) & 0xFFFFu);                         // (the wrong way of the round before)
            if (call(g_cpu, obj)) for (uint32_t c : CPU_CODE) call(g_cpu_release, rd<uint32_t>(r, actor + ACT_BRAIN) + BRAIN_PAD, c);   // (or the press of the round before still counts)
            call(g_play, player, WEAPONS_SCRIPT + 1u + 2u * weapon(k), 0);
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
        wr<uint32_t>(r, s + ROUND_NO, 0); wr<uint8_t>(r, s + HITS, 0); wr<uint32_t>(r, s + DONE, 0);
        uint32_t w[4] = {0, 1, 2, 3}, order = 0, dice = rd<uint32_t>(r, DICE);
        for (uint32_t i = static_cast<uint32_t>(want[0]) - 1u; i > 0u; i--) { dice = dice * 0x343FDu + 0x269EC3u; std::swap(w[i], w[(dice >> 16 & 0x7FFFu) % (i + 1u)]); }
        for (uint32_t i = 0; i < 4u; i++) order |= w[i] << (2u * i);
        wr<uint32_t>(r, DICE, dice); wr<uint32_t>(r, s + ORDER, order);
        if (const uint32_t p = rd<uint32_t>(r, s + FRAME)) call(g_sprite, p, 0x11u, 1u);          // (the game's own box stays away)
        now = S_WEAPONS;
    } else if (state == S_WEAPONS) {
        if (over) prompt(0);
    } else if (state == S_PROMPT) {
        const float t = rd<float>(r, s + STATE_TIME) < 2.f ? 0.f : rd<float>(r, actor + ACT_MOTION_TIME);   // (at first it is still the time of the motion before: the computer pressed at once)
        const bool in = t >= first && t <= last;
        const uint32_t lit = weapon(round);
        // the computer: the game has thrown its dice for each round already (FUN_08A30D08), a round gone wrong is the next direction
        if (!rd<uint32_t>(r, s + CPU_DONE) && t >= (first + last) * .5f && call(g_cpu, obj)) {
            wr<uint32_t>(r, s + CPU_DONE, 1);
            call(g_cpu_press, rd<uint32_t>(r, actor + ACT_BRAIN), CPU_CODE[(lit + (rd<uint32_t>(r, s + CPU_GOOD + 4u * round) ? 0u : 1u)) & 3u]);
        }
        static uint32_t told = 0xFFu;                                          // (log only: the test scripts press at this line)
        if (!in && told == round) told = 0xFFu;
        if (g_log && in && told != round) told = round, std::fprintf(stderr, "[NTBURST] round %u: press now (%s)\n", round, kWay[lit]);
        uint32_t pressed = 0; for (uint32_t i = 0; i < 4u; i++) if (call(g_pressed[i], actor) & 0xFFu) pressed |= 1u << i;
        if (in && pressed == 1u << lit) {
            if (g_log) std::fprintf(stderr, "[NTBURST] round %u: hit at %.1f\n", round, t);
            wr<uint8_t>(r, s + HITS, static_cast<uint8_t>(rd<uint8_t>(r, s + HITS) + 1u));
            wr<uint8_t>(r, s + SLOT, 1); wr<uint8_t>(r, s + SLOT_HIT, 1);
            if (sounds) call(g_sound, 0, SND_GOOD, 1u);
            done(1u << lit);
            now = S_JUDGED;
        } else if (over || t > last || (in && pressed)) {
            if (g_log) std::fprintf(stderr, "[NTBURST] round %u: missed, %s %.1f\n", round, in && pressed ? "another way at" : "no press by", t);
            wr<uint32_t>(r, s + MISSED, 1);
            if (sounds) call(g_sound, 0, SND_BAD, 1u);
            done(0x100u << lit);
            if (in) done(pressed << 16);
            now = S_JUDGED;
        }
    }
    if ((state == S_JUDGED || now == S_JUDGED) && over) {
        if (rd<uint32_t>(r, s + MISSED)) prompt(round + 1u);
        else call(g_play, player, WEAPONS_SCRIPT + 2u + 2u * weapon(round), 0), now = S_STRIKE;
    } else if (state == S_STRIKE && over) prompt(round + 1u);
    if (now != state) wr(r, s + STATE, now);
    wr<float>(r, s + STATE_TIME, now == state ? rd<float>(r, s + STATE_TIME) + rd<float>(r, TICK) : 0.f);

    const uint32_t k = rd<uint32_t>(r, s + ROUND_NO), marks = rd<uint32_t>(r, s + DONE);
    dissidia::CommandWheel& v = g_view.w;
    v.rounds = want[0]; v.hit = marks & 0xFFu; v.miss = marks >> 8 & 0xFFu; v.wrong = marks >> 16 & 0xFu; v.end = now == S_END;
    v.lit = now == S_PROMPT || now == S_JUDGED || now == S_STRIKE ? static_cast<int>(weapon(k)) : -1;
    v.t = now != S_PROMPT ? -1.f : now != state || rd<float>(r, s + STATE_TIME) < 2.f ? 0.f : rd<float>(r, actor + ACT_MOTION_TIME);
    v.last = static_cast<float>(want[2]);
    g_view.actor = actor; g_view.at = now_s();
}
}  // namespace

FuncPtr dissidia_nt_burst_hook(uint32_t at) { return psp_dispatch_probe_lookup(START) != start_hook ? nullptr : at == START ? start_hook : at == ROUND ? round_hook : nullptr; }   // (dissidia_roster_hook)
// where the burst of this fighter is, for the HUD; null: he has none now
const dissidia::CommandWheel* dissidia_nt_burst_wheel(const uint8_t* r, uint32_t actor) {
    if (!actor || actor != g_view.actor) return nullptr;
    if (now_s() - g_view.at > .3) return nullptr;
    const uint16_t script = rd<uint16_t>(r, actor + ACT_SCRIPT);
    return !g_view.w.end || ((script == PERFECT || script == NORMAL) && rd<float>(r, actor + ACT_MOTION_TIME) < 24.f) ? &g_view.w : nullptr;       // (it fades as "Perfect!" comes up)
}

void dissidia_nt_burst_install() {              // roster.cpp, once, when a fighter has ringburst=
    g_log = ENV_HOT("PSPRECOMP_NT_LOG") != nullptr;
    struct { FuncPtr* f; uint32_t at; bool eboot; } all[] = {
        {&g_start, START, false}, {&g_round, ROUND, false}, {&g_cpu, IS_CPU, false}, {&g_banner, BANNER, false}, {&g_pressed[0], PRESSED[0], false}, {&g_pressed[1], PRESSED[1], false}, {&g_pressed[2], PRESSED[2], false}, {&g_pressed[3], PRESSED[3], false},
        {&g_cpu_press, CPU_PRESS, false}, {&g_cpu_release, CPU_RELEASE, false}, {&g_play, PLAY, true}, {&g_queue, QUEUE, true}, {&g_sprite, SPRITE, true}, {&g_sound, SOUND, true}};
    bool have = true;
    for (auto& x : all) if (!(*x.f = x.eboot ? psp_dispatch_probe_lookup(x.at) : dissidia_ovl_battle_lookup(x.at))) { have = false; std::fprintf(stderr, "[ROSTER] ringburst: no function %08X\n", x.at); }
    std::fprintf(stderr, "[ROSTER] ringburst=: %s\n", have ? "on" : "NOT installed");
    if (!have) return;
    psp_dispatch_register(START, start_hook);
    psp_dispatch_register(ROUND, round_hook);
}
