// games/dissidia/runtime/nt_engine.cpp - what fighters with Dissidia NT's own moves need and 012's engine has not
// (docs/nt-moves.md "The engine side"). For a fighter whose roster.txt line has `ntmoves=PERCENT` only; no other fighter's
// moves pass through here changed.
//
// * Timeline event 0x0840 (NT 0x0A09), keyed: warp to the marker he left. {speed, ticks, height, angle, distance, arrive
//   radius, most ticks, vertical speed}: the values of 012's homing dash 0x0D10, but towards his own newest projectile that
//   is parked and hits nobody (NT's thrown weapons leave one where they end). No such projectile: nothing happens.
//   0x0940 has a ninth value: the effect record (FEPA id) drawn from there back to where he was; it is 1 m long along z.
// * Timeline event 0x0241, keyed: fires a projectile as 0x0204 does, aimed with the stick. {projectile, its copy that flies where
//   he faces}: stick held elsewhere than towards the target: he turns there and fires the copy.
// * Timeline event 0x0242, keyed: the light of a way his clip takes him in one jump. {effect record as in 0x0940, metres}: from where he is on
//   along the way he faces; the event stands on the tick of the jump and runs before the game moves him.
// * Second set of moves (Noctis's Armiger): NT has a second list of commands that shares the clips of the first; here its
//   events carry 012's "EX Mode only" mark. At PERCENT of his HP or less his timelines run as in EX Mode. 0: never.
// * Timeline event 0x0243, keyed: a voice line with several recordings. {sound number of the first, how many}: one of them at random, never the one he said last.
// * A held foe stays held until the next blow of the string (roster.txt holdfoe=MOTION,UNTIL): NT's follow-ups strike up to 60 ticks after the
//   blow before, 012's hold and its stun end after 50 at most. While he plays such a follow-up a foe whom he holds already keeps his place and his stun
//   (goes along with him until he homes in, then stays put).
//
// Nothing is kept on the host here: the mark "this dash is a warp" is a bit of the actor's own homing block, so rollback, replay
// and lock-step have it.
#include "dmath.h"
#include "gw.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "psp_game_module.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_menu_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_extra_lookup(uint32_t vaddr);
int dissidia_roster_holds_foe(const uint8_t* rdram, uint32_t actor);   // roster.cpp: holdfoe= (2: and homing in on him)
int dissidia_roster_says(const uint8_t* rdram, uint32_t actor, uint32_t slot, uint32_t* first);   // roster.cpp: says=
uint32_t dissidia_roster_pick_line(uint32_t actor, uint32_t first, uint32_t n, uint32_t h);   // roster.cpp: saved with a rollback
bool dissidia_roster_free_warp(const uint8_t* rdram, uint32_t actor);   // roster.cpp: his warp, locked on to nobody
void dissidia_roster_uses_ex_step(const uint8_t* rdram, uint32_t actor);   // roster.cpp: the uses of his dash skill come back faster in EX Mode
int dissidia_roster_nt_moves(const uint8_t* rdram, uint32_t actor);   // roster.cpp: PERCENT of his ntmoves=, -1 = not such a fighter

bool dissidia_nt_second_set(const uint8_t* r, uint32_t actor);

namespace {
constexpr uint32_t KEYED_EVENT = 0x0882CEC0u;   // EBOOT: a keyed event (a0 = event, a1 = the player of the script; its actor +0x30)
constexpr uint32_t RANGED_WALK = 0x08828EECu;   // EBOOT: the ranged events of a timeline (a2 = mode, 1 normal, 2 EX Mode; t3 = player)
constexpr uint32_t KEYED_WALK = 0x08829104u;    // EBOOT: the keyed ones, the same
constexpr uint32_t HOMING_SET = 0x08A60BC8u;    // battle overlay: fills the homing block (f12-f19 values, a0 actor, a1 0, a2 fixed point, a3 0)
constexpr uint32_t HOMING_END = 0x08A604ACu;    // battle overlay: where the dash goes (a0 = out vec4, a2 = actor)
constexpr uint32_t HOLD_TICK = 0x08A51C80u;      // battle overlay: one tick of a foe held by a hit (a1 = the foe; docs/archive/hit-reaction 3.1)
constexpr uint32_t ACT_STRIKER = 0x304u, ACT_MOTION_T = 0x1A8u, HOLD_T = 0xC0u, HOLD_TICKS = 0xC4u, HOLD_FOLLOW = 0xC8u, HOLD_PHASE = 0xCEu;
constexpr float STUN_KEPT = 40.f;               // (the reaction's clip ends the stun at its tick 50)
constexpr uint32_t STATE_SET = 0x08834C10u, HOMING_STATE = 0xFu;
constexpr uint32_t TURN = 0x08836120u;           // EBOOT: turns a fighter (f12 = radians at most, a0 actor, a1 direction, a2 1 = away)
constexpr uint32_t ACT_FACING = 0x90u, ACT_POS = 0x80u, ACT_TARGET = 0x2FCu, ACT_STICK = 0x550u;   // (the stick in the world)
constexpr uint32_t OVL_BASE = 0x089DD4C0u, EMITTERS = 0x09AFB890u;
constexpr uint32_t ACT_HOMING = 0x314u, BLOCK_FLAGS = 0x7Cu, WARP_BIT = 0x40000000u;   // (a bit the game neither sets nor reads)
constexpr uint32_t ACT_STATUS = 0x52Cu, ACT_HP_MAX = 0x10B0u, ACT_KIND = 0x542u;
constexpr uint8_t EV_WARP = 0x40;               // 012's own keyed codes end at 0x37
constexpr uint8_t EV_WARP_ARGS = 8, EV_WARP_LIT = 9;
constexpr uint32_t FX_START = 0x088A9DE8u;       // EBOOT: starts an effect record by its id (a0 bank, a1 id, a2-a3-t0 0: tied to nobody) -> handle
constexpr uint32_t FX_FLAGS = 0xDCu;            // handle: metres +0, radians +0xC (Rx Ry Rz), scale +0x18; these flags say that they were set
constexpr float CHEST = 1.f;
constexpr uint32_t STAGE_WORLD = 0x08899300u, STAGE_SWEEP = 0x0889CF04u, ACT_BALL = 0x3A0u, ACT_CENTRE = 0x100u, ACT_AIM = 0x110u;   // EBOOT: the stage, a ball moved through it (what every step of a fighter does)
constexpr float RISE_STEP = 0.5f, RISE_MOST = 2.5f;       // m
constexpr uint8_t EV_AIMED = 0x41, EV_AIMED_ARGS = 2;
constexpr uint8_t EV_WAY = 0x42, EV_WAY_ARGS = 2;
constexpr uint8_t EV_LINE = 0x43, EV_LINE_ARGS = 2;
constexpr uint32_t VOICE_PLAY = 0x0884EA08u, ACT_VOICE = 0xCF0u;   // EBOOT: a fighter says something (a0 = his voice slot, a1 = the sound number)
constexpr uint32_t HIT_TEST = 0x08808EE4u, PINNED_BIT = 0x01000000u;   // EBOOT: does this hit meet that fighter (a0 -> the attack's record, its +0x34 the hit; a1 = the fighter)
constexpr uint32_t TAKEN_ADD = 0x088394B8u;      // EBOOT: a hit goes into the foe's list of hits taken (a0 = his combat module, a2 = the hit)
constexpr uint32_t CHASE_HIT = 0x08AB50F0u;      // battle overlay: has a hit of either fighter landed in this chase? Then it ends (a0 = the chase controller)
constexpr uint32_t ACT_MODULE = 0x534u, ENTRY = 0x40u, LANDED = 0x20u, TAKEN = 0x1A0u, LANDED_N = 0x300u, KEPT = 0x304u;   // the module: two lists of 6 entries, the hit of each, a count; KEPT: ours, retail leaves the bytes free
FuncPtr g_taken = nullptr, g_chase_hit = nullptr;
FuncPtr g_keyed = nullptr, g_rwalk = nullptr, g_kwalk = nullptr, g_set = nullptr, g_end = nullptr, g_state = nullptr, g_turn = nullptr, g_fx = nullptr, g_hold = nullptr, g_voice = nullptr, g_world = nullptr, g_sweep = nullptr, g_hit_test = nullptr;
bool g_log = false, g_was_low = false;    // (g_was_low: for the log only)

bool ok(uint32_t a, uint32_t n) { return psp_guest_ok(a) && psp_guest_ok(a + n - 1u); }
template <class T> T rd(const uint8_t* r, uint32_t a) { T v; std::memcpy(&v, r + psp_off(a), sizeof v); return v; }

// Another overlay may be resident at the battle overlay's addresses: then its own function runs.
bool other_overlay(uint8_t* r, recomp_context* ctx, uint32_t addr) {
    const uint32_t id = rd<uint32_t>(r, OVL_BASE);
    if (id == 1u) return false;
    if (FuncPtr f = id == 2u ? dissidia_ovl_menu_lookup(addr) : dissidia_ovl_extra_lookup(addr)) f(r, ctx);
    return true;
}

// His newest projectile that stands still (motion 2) and has no hit, or 0. Emitters and their projectiles are linked lists.
uint32_t marker_of(const uint8_t* r, uint32_t actor) {
    uint32_t best = 0; float age = 1e9f;
    uint32_t e = rd<uint32_t>(r, EMITTERS);
    for (int n = 0; n < 512 && ok(e, 0x130u); n++, e = rd<uint32_t>(r, e + 0x120u)) {
        const uint32_t rec = rd<uint32_t>(r, e + 0x24u);
        if (!ok(rec, 204u) || rd<uint16_t>(r, rec + 0x28u) != 2u || rd<uint16_t>(r, rec + 0x0Au) != 0xFFFFu) continue;
        uint32_t b = rd<uint32_t>(r, e + 0x3Cu);
        for (int k = 0; k < 64 && ok(b, 0x110u); k++, b = rd<uint32_t>(r, b + 0xF4u))
            if (rd<uint32_t>(r, b + 0x68u) == actor && !(rd<uint32_t>(r, b + 0x84u) & 0x11u) && rd<float>(r, b + 0x78u) <= age) { best = b; age = rd<float>(r, b + 0x78u); }
    }
    return best;
}

// the light of the way he takes: effect `id`, from `to` back to `from`. The handle lies in guest memory, so a rollback has it
void way_light(uint8_t* r, recomp_context* ctx, uint32_t actor, uint32_t id, const float* from, const float* to) {
    const uint32_t ms = rd<uint32_t>(r, actor + 0x390u);
    if (!g_fx || !ok(ms, 0x60u)) return;
    const float d[3] = {from[0] - to[0], from[1] - to[1], from[2] - to[2]}, len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(len > 0.5f)) return;
    ctx->r[4] = static_cast<int32_t>(rd<uint32_t>(r, ms + 0x5Cu)); ctx->r[5] = static_cast<int32_t>(id); ctx->r[6] = ctx->r[7] = ctx->r[8] = 0;
    g_fx(r, ctx);
    const uint32_t h = static_cast<uint32_t>(ctx->r[2]);
    if (g_log) std::fprintf(stderr, "[NTWARP] light %u, %.2f m: %s\n", id, len, h ? "drawn" : "NOT started");
    if (!h || !ok(h, 0x280u)) return;
    const float v[9] = {to[0], to[1], to[2], dm::atan2f_(-d[1], d[2]), dm::atan2f_(d[0], dm::hypotf_(d[1], d[2])), 0.f, 1.f, 1.f, len};
    gw_memcpy(r, r + psp_off(h), v, sizeof v);
    const uint32_t f = rd<uint32_t>(r, h + FX_FLAGS) | 0x1Cu;
    gw_memcpy(r, r + psp_off(h + FX_FLAGS), &f, 4);
}

// Does the stage stop a ball (x y z radius) that moves by d?
bool blocked(uint8_t* r, recomp_context* ctx, const float* ball, const float* d) {
    const recomp_context before = *ctx;
    const uint32_t base = (static_cast<uint32_t>(ctx->r[29]) - 0x400u) & ~15u;
    if (!ok(base, 0x400u)) return false;
    ctx->r[29] = static_cast<int32_t>(base);
    g_world(r, ctx);
    const uint32_t world = static_cast<uint32_t>(ctx->r[2]);
    bool hit = false;
    if (world) {
        gw_memset(r, r + psp_off(base), 0, 0x200u);        // (+0 the stack argument, +0x80 the way it got, +0x100 what it hit)
        gw_memcpy(r, r + psp_off(base + 0x40u), ball, 16);
        gw_memcpy(r, r + psp_off(base + 0x60u), d, 12);
        ctx->r[4] = static_cast<int32_t>(world); ctx->r[5] = static_cast<int32_t>(base + 0x100u); ctx->r[6] = static_cast<int32_t>(base + 0x40u); ctx->r[7] = static_cast<int32_t>(base + 0x60u);
        ctx->r[8] = static_cast<int32_t>(base + 0x80u); ctx->r[9] = 0x36; ctx->r[10] = 1; ctx->r[11] = 0;
        g_sweep(r, ctx);
        hit = (ctx->r[2] & 0xFF) == 1;
    }
    *ctx = before;
    return hit;
}

// 012 moves a warp through the stage like a step: a low edge on the way (the snow slabs of stage 12) held him where he was. Can he get to `to`?
// 0 = straight; above 0 = over an edge, so many metres up, across and down; below 0 = no: a wall, higher than RISE_MOST, or no room (or, with `ground`, no floor) there.
float way_over(uint8_t* r, recomp_context* ctx, uint32_t actor, const float* to, bool ground) {
    const uint32_t b = rd<uint32_t>(r, actor + ACT_BALL);
    if (!g_world || !g_sweep || !ok(b, 0x1Cu)) return 0.f;
    float d[3], ball[4];
    for (uint32_t i = 0; i < 3; i++) {
        d[i] = to[i] - rd<float>(r, actor + ACT_CENTRE + 4u * i);
        ball[i] = rd<float>(r, actor + ACT_POS + 4u * i) + rd<float>(r, b + 8u + 4u * i);
    }
    ball[1] += rd<float>(r, b + 0x14u); ball[3] = rd<float>(r, b + 0x18u);
    if (ground) {
        const float end[4] = {ball[0] + d[0], ball[1] + d[1] + 0.05f, ball[2] + d[2], ball[3]}, sink[3] = {0.f, -1.f, 0.f};
        if (!blocked(r, ctx, end, sink)) return -1.f;
    }
    if (!blocked(r, ctx, ball, d)) return 0.f;
    for (float up = RISE_STEP; up <= RISE_MOST; up += RISE_STEP) {
        const float top = up + std::max(d[1], 0.f);                                   // over both ends
        const float from[4] = {ball[0], ball[1] + top, ball[2], ball[3]}, across[3] = {d[0], 0.f, d[2]};
        const float over[4] = {from[0] + d[0], from[1], from[2] + d[2], ball[3]}, down[3] = {0.f, d[1] - top + 0.05f, 0.f};   // (he may stand on the floor there)
        if (!blocked(r, ctx, from, across) && !blocked(r, ctx, over, down)) return top;
    }
    return -1.f;
}

void warp(uint8_t* r, recomp_context* ctx, uint32_t ev, uint32_t actor) {
    uint32_t m = marker_of(r, actor);
    // value 3 (NT has 0 there): a move of our own that throws no marker goes to the foe with 012's own homing, stops this many metres off and goes value 4 metres at most
    float off = m ? 0.f : rd<float>(r, ev + 8u + 4u * 3u);
    if (const uint32_t t = off > 0.f ? rd<uint32_t>(r, actor + ACT_TARGET) : 0u; ok(t, 0x90u)) {
        m = t + ACT_POS;
        float d[3];
        for (uint32_t i = 0; i < 3; i++) d[i] = rd<float>(r, m + 4u * i) - rd<float>(r, actor + ACT_POS + 4u * i);
        off = std::max(off, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - rd<float>(r, ev + 8u + 4u * 4u));
    }
    if (g_log) std::fprintf(stderr, "[NTWARP] actor %08X at %.2f %.2f %.2f: %s", actor, rd<float>(r, actor + 0x100u), rd<float>(r, actor + 0x104u), rd<float>(r, actor + 0x108u), !m ? "no marker, stays\n" : off > 0.f ? "to the foe " : "to ");
    if (!m) return;
    if (g_log) std::fprintf(stderr, "%.2f %.2f %.2f\n", rd<float>(r, m), rd<float>(r, m + 4u), rd<float>(r, m + 8u));
    const recomp_context before = *ctx;
    const auto v = [&](uint32_t i) { return rd<float>(r, ev + 8u + 4u * i); };
    const float from[3] = {rd<float>(r, actor + ACT_POS), rd<float>(r, actor + ACT_POS + 4u) + CHEST, rd<float>(r, actor + ACT_POS + 8u)};
    float to[3] = {rd<float>(r, m), rd<float>(r, m + 4u) + v(2), rd<float>(r, m + 8u)};
    float over = 0.f, angle = 0.f;
    if (off <= 0.f) over = way_over(r, ctx, actor, to, false);
    else {                                       // as FUN_08A604AC: beside the foe's aim point, on his side, or round the foe where there is room
        const uint32_t foe = m - ACT_POS;
        const float x = rd<float>(r, actor + ACT_POS) - to[0], z = rd<float>(r, actor + ACT_POS + 8u) - to[2], len = std::max(std::sqrt(x * x + z * z), 1e-3f);
        for (const float a : {0.f, 0.7854f, -0.7854f, 1.5708f, -1.5708f, 2.3562f, -2.3562f, 3.1416f, 0.f}) {      // (the last: nowhere, so straight at the wall)
            const float c = dm::cosf_(a), n = dm::sinf_(a);
            to[0] = rd<float>(r, foe + ACT_AIM) + (x * c + z * n) / len * off; to[1] = rd<float>(r, foe + ACT_AIM + 4u) + v(2); to[2] = rd<float>(r, foe + ACT_AIM + 8u) + (z * c - x * n) / len * off;
            angle = a; over = way_over(r, ctx, actor, to, a != 0.f);
            if (over >= 0.f) break;
        }
    }
    if (g_log && (over != 0.f || angle != 0.f)) std::fprintf(stderr, "[NTWARP] %s, %.1f m up, %.0f degrees round the foe\n", over < 0.f ? "a wall on the way" : "an edge on the way", over, angle * 57.29578f);
    ctx->f[12] = v(0); ctx->f[13] = v(7) > 0.f ? v(7) : v(0); ctx->f[14] = std::max(v(1), 4.f); ctx->f[15] = v(2);   // speed, up/down, ticks, height
    ctx->f[16] = angle; ctx->f[17] = off; ctx->f[18] = v(5); ctx->f[19] = std::max(v(6), 4.f);          // (NT's 2 ticks are over before 012, which looks every 2, moves him; angle and distance are round a foe: none at a marker)
    ctx->r[4] = static_cast<int32_t>(actor); ctx->r[5] = 0; ctx->r[6] = off > 0.f ? 0 : 1; ctx->r[7] = 0;
    g_set(r, ctx);
    const uint32_t block = rd<uint32_t>(r, actor + ACT_HOMING);
    if (ok(block, 0x100u)) {
        const uint32_t f = rd<uint32_t>(r, block + BLOCK_FLAGS) | (off > 0.f ? 0u : WARP_BIT);
        gw_memcpy(r, r + psp_off(block + BLOCK_FLAGS), &f, 4);
        ctx->r[4] = static_cast<int32_t>(actor); ctx->r[5] = HOMING_STATE; ctx->r[6] = 0;
        g_state(r, ctx);
    }
    if (over > 0.f)                              // right over the end of his way: the dash takes him down
        for (uint32_t i = 0; i < 3; i++) {
            const float d = i == 1 ? over : to[i] - rd<float>(r, actor + ACT_CENTRE + 4u * i);
            for (const uint32_t at : {actor + ACT_POS + 4u * i, actor + ACT_CENTRE + 4u * i}) { const float p = rd<float>(r, at) + d; gw_memcpy(r, r + psp_off(at), &p, 4); }
        }
    if (r[psp_off(ev + 3u)] == EV_WARP_LIT) {
        const float to[3] = {rd<float>(r, m), rd<float>(r, m + 4u) + v(2), rd<float>(r, m + 8u)};
        way_light(r, ctx, actor, rd<uint32_t>(r, ev + 8u + 4u * 8u), from, to);
    }
    *ctx = before;
}

// Does the stick point elsewhere than at the target? Within 45 degrees of it the throw stays the one at the target (which has its height too).
bool aims_away(const uint8_t* r, uint32_t actor) {
    const float x = rd<float>(r, actor + ACT_STICK), z = rd<float>(r, actor + ACT_STICK + 8u), len = dm::hypotf_(x, z);
    if (!(len > 0.3f)) return false;
    const uint32_t t = rd<uint32_t>(r, actor + ACT_TARGET);
    if (!t || !ok(t, 0x90u)) return true;
    const float dx = rd<float>(r, t + ACT_POS) - rd<float>(r, actor + ACT_POS), dz = rd<float>(r, t + ACT_POS + 8u) - rd<float>(r, actor + ACT_POS + 8u);
    return x * dx + z * dz < 0.7071f * len * dm::hypotf_(dx, dz);
}

// The event is read-only: 012's own handler gets a copy of it as 0x0204 on the guest stack.
void aimed_throw(uint8_t* r, recomp_context* ctx, uint32_t ev, uint32_t actor) {
    const recomp_context before = *ctx;
    const bool free = dissidia_roster_free_warp(r, actor), away = free || aims_away(r, actor);
    const uint32_t way = free && !(dm::hypotf_(rd<float>(r, actor + ACT_STICK), rd<float>(r, actor + ACT_STICK + 8u)) > 0.3f) ? ACT_FACING : ACT_STICK;
    const uint32_t tmp = (static_cast<uint32_t>(ctx->r[29]) - 64u) & ~15u;
    if (!ok(tmp, 64u)) return;
    ctx->r[29] = static_cast<int32_t>(tmp - 64u);
    if (away) {
        const float dir[4] = {rd<float>(r, actor + way), 0.f, rd<float>(r, actor + way + 8u), 0.f};
        gw_memcpy(r, r + psp_off(tmp + 32u), dir, sizeof dir);
        ctx->f[12] = 3.14159265f; ctx->r[4] = static_cast<int32_t>(actor); ctx->r[5] = static_cast<int32_t>(tmp + 32u); ctx->r[6] = 0;
        g_turn(r, ctx);
    }
    uint8_t copy[16];
    std::memcpy(copy, r + psp_off(ev), 8);
    const uint32_t args[2] = {rd<uint32_t>(r, ev + (away ? 12u : 8u)), 0u};
    std::memcpy(copy + 8, args, 8);
    copy[2] = 0x04;
    gw_memcpy(r, r + psp_off(tmp), copy, sizeof copy);
    if (g_log) std::fprintf(stderr, "[NTWARP] actor %08X throws %u, %s (stick %.2f %.2f, faces %.2f %.2f)\n", actor, args[0], away ? way == ACT_FACING ? "straight ahead" : "where the stick points" : "at the target",
                            rd<float>(r, actor + ACT_STICK), rd<float>(r, actor + ACT_STICK + 8u), rd<float>(r, actor + 0x90u), rd<float>(r, actor + 0x98u));
    ctx->r[4] = static_cast<int32_t>(tmp); ctx->r[5] = before.r[5];
    g_keyed(r, ctx);
    *ctx = before;
}

void way_ahead(uint8_t* r, recomp_context* ctx, uint32_t ev, uint32_t actor) {
    const recomp_context before = *ctx;
    const float far = rd<float>(r, ev + 12u);
    float to[3], from[3];
    for (uint32_t i = 0; i < 3; i++) { from[i] = rd<float>(r, actor + ACT_POS + 4u * i) + (i == 1 ? CHEST : 0.f); to[i] = from[i] + far * rd<float>(r, actor + ACT_FACING + 4u * i); }
    way_light(r, ctx, actor, rd<uint32_t>(r, ev + 8u), from, to);
    *ctx = before;
}

// "At random" from the places of the two fighters: the same in a replay and on both sides of an online match.
uint32_t recording(const uint8_t* r, uint32_t actor, uint32_t first, uint32_t n) {
    const uint32_t foe = rd<uint32_t>(r, actor + ACT_TARGET);
    uint32_t h = 2166136261u;
    for (const uint32_t who : {actor, foe})
        for (uint32_t i = 0; i < 3 && who && ok(who, 0x90u); i++) h = (h ^ rd<uint32_t>(r, who + ACT_POS + 4u * i)) * 16777619u;
    h ^= h >> 15;
    return dissidia_roster_pick_line(actor, first, n, h);
}

void line(uint8_t* r, recomp_context* ctx, uint32_t ev, uint32_t actor) {
    const recomp_context before = *ctx;
    const uint32_t first = rd<uint32_t>(r, ev + 8u), n = std::clamp(rd<uint32_t>(r, ev + 12u), 1u, 64u), pick = recording(r, actor, first, n);
    const uint32_t tmp = (static_cast<uint32_t>(ctx->r[29]) - 64u) & ~15u;
    if (!ok(tmp, 64u)) return;
    ctx->r[29] = static_cast<int32_t>(tmp - 64u);
    uint8_t copy[20] = {};
    std::memcpy(copy, r + psp_off(ev), 8);
    copy[2] = 0x15; copy[3] = 3;
    const uint32_t id = first + pick;
    std::memcpy(copy + 8, &id, 4);
    gw_memcpy(r, r + psp_off(tmp), copy, sizeof copy);
    if (g_log) std::fprintf(stderr, "[NTLINE] actor %08X says %u, take %u of %u\n", actor, id, pick + 1u, n);
    ctx->r[4] = static_cast<int32_t>(tmp); ctx->r[5] = before.r[5];
    g_keyed(r, ctx);
    *ctx = before;
}

// says=: what the game itself makes him say (EX Mode, hurts, dashes, his defeat) has one number each
void voice_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t actor = static_cast<uint32_t>(ctx->r[4]) - ACT_VOICE, id = static_cast<uint32_t>(ctx->r[5]);
    uint32_t first = 0;
    if (const int n = dissidia_roster_says(r, actor, id % 10000u, &first)) {
        first += id - id % 10000u;
        const uint32_t pick = recording(r, actor, first, static_cast<uint32_t>(n));
        ctx->r[5] = static_cast<int32_t>(first + pick);
        if (g_log) std::fprintf(stderr, "[NTLINE] actor %08X says %u for %u, take %u of %d\n", actor, first + pick, id, pick + 1u, n);
    }
    g_voice(r, ctx);
}

void keyed_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t ev = static_cast<uint32_t>(ctx->r[4]), player = static_cast<uint32_t>(ctx->r[5]);
    const uint8_t code = r[psp_off(ev + 2u)], n = r[psp_off(ev + 3u)];
    if (!(code == EV_WARP && (n == EV_WARP_ARGS || n == EV_WARP_LIT)) && !(code == EV_AIMED && n == EV_AIMED_ARGS) && !(code == EV_WAY && n == EV_WAY_ARGS) && !(code == EV_LINE && n == EV_LINE_ARGS)) { g_keyed(r, ctx); return; }
    const uint32_t actor = ok(player, 0x34u) ? rd<uint32_t>(r, player + 0x30u) : 0u;
    if (rd<uint32_t>(r, OVL_BASE) == 1u && dissidia_roster_nt_moves(r, actor) >= 0) (code == EV_WARP ? warp : code == EV_WAY ? way_ahead : code == EV_LINE ? line : aimed_throw)(r, ctx, ev, actor);
}

// A foe blown away is invincible once he meets a wall (script 704 / 754) or the floor (702 / 752) until he can act again, so Armiger's arms, which strike after the blow, would all miss him. A hit with PINNED_BIT
// (no retail hit has it; moves.hit gives it to those that move nobody) gets past that, and past nothing else: he stays down, a recovery or a dodge (other scripts) still saves him. The bits are off for this one test only
void hit_test_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t test = static_cast<uint32_t>(ctx->r[4]), foe = static_cast<uint32_t>(ctx->r[5]);
    const uint32_t rec = ok(test, 4u) ? rd<uint32_t>(r, test) : 0u, hit = ok(rec, 0x40u) ? rd<uint32_t>(r, rec + 0x34u) : 0u;
    const int script = ok(foe, 0x400u) ? rd<int16_t>(r, foe + 0x180u) : 0;
    const uint32_t at = psp_off(foe + 0x190u);
    if (!ok(hit, 0xCu) || !(rd<uint32_t>(r, hit + 8u) & PINNED_BIT) || script < 700 || script > 798 || !(r[at] & 0x60u)) { g_hit_test(r, ctx); return; }
    const uint8_t was = r[at] & 0x60u;
    gw_b(r, at) = static_cast<uint8_t>(r[at] & ~0x60u);
    g_hit_test(r, ctx);
    gw_b(r, at) = static_cast<uint8_t>(r[at] | was);
    if (g_log) std::fprintf(stderr, "[NTPIN] foe %08X pinned or down (script %d): an arm strikes\n", foe, script);
}

// every other dash clears the mark
void set_hook(uint8_t* r, recomp_context* ctx) {
    if (other_overlay(r, ctx, HOMING_SET)) return;
    const uint32_t actor = static_cast<uint32_t>(ctx->r[4]);
    const uint32_t block = ok(actor, 0x400u) ? rd<uint32_t>(r, actor + ACT_HOMING) : 0u;
    if (ok(block, 0x100u)) {
        const uint32_t f = rd<uint32_t>(r, block + BLOCK_FLAGS);
        if (f & WARP_BIT) { const uint32_t g = f & ~WARP_BIT; gw_memcpy(r, r + psp_off(block + BLOCK_FLAGS), &g, 4); }
    }
    g_set(r, ctx);
}
void end_hook(uint8_t* r, recomp_context* ctx) {
    if (other_overlay(r, ctx, HOMING_END)) return;
    const uint32_t out = static_cast<uint32_t>(ctx->r[4]), actor = static_cast<uint32_t>(ctx->r[6]);
    g_end(r, ctx);
    const uint32_t block = ok(actor, 0x400u) ? rd<uint32_t>(r, actor + ACT_HOMING) : 0u;
    if (!ok(block, 0x100u) || !(rd<uint32_t>(r, block + BLOCK_FLAGS) & WARP_BIT)) return;
    float p[3];
    if (const uint32_t m = marker_of(r, actor)) { std::memcpy(p, r + psp_off(m), sizeof p); p[1] += rd<float>(r, block + 0x68u); }
    else std::memcpy(p, r + psp_off(block + 0x48u), sizeof p);            // it has gone: where he was going
    gw_memcpy(r, r + psp_off(out), p, sizeof p);
}

void hold_hook(uint8_t* r, recomp_context* ctx) {
    if (other_overlay(r, ctx, HOLD_TICK)) return;
    const uint32_t foe = static_cast<uint32_t>(ctx->r[5]);
    const uint32_t block = ok(foe, 0x400u) ? rd<uint32_t>(r, foe + ACT_HOMING) : 0u, by = block ? rd<uint32_t>(r, foe + ACT_STRIKER) : 0u;
    const int holds = by ? dissidia_roster_holds_foe(r, by) : 0;
    if (g_log && ok(block, 0x100u))
        std::fprintf(stderr, "[NTHOLD] foe %08X t %.0f of %.0f follow %.0f phase %d motion %.0f by %08X %s\n", foe, rd<float>(r, block + HOLD_T), rd<float>(r, block + HOLD_TICKS), rd<float>(r, block + HOLD_FOLLOW), r[psp_off(block + HOLD_PHASE)], rd<float>(r, foe + ACT_MOTION_T), by, by && dissidia_roster_holds_foe(r, by) ? "kept" : "");
    if (ok(block, 0x100u) && r[psp_off(block + HOLD_PHASE)] == 0 && holds) {
        const float ticks = rd<float>(r, block + HOLD_TICKS), t = std::min(rd<float>(r, block + HOLD_T), ticks), m = std::min(rd<float>(r, foe + ACT_MOTION_T), STUN_KEPT);
        gw_memcpy(r, r + psp_off(block + HOLD_T), &t, 4);
        const float follow = holds == 2 ? 0.0f : ticks;   // carried along he would stay 2 m ahead of one who homes in on him
        gw_memcpy(r, r + psp_off(block + HOLD_FOLLOW), &follow, 4);
        gw_memcpy(r, r + psp_off(foe + ACT_MOTION_T), &m, 4);
    }
    g_hold(r, ctx);
}

// the mode the timeline is read in: 2 (EX Mode) at low HP
void low_hp_mode(const uint8_t* r, recomp_context* ctx, uint32_t player) {
    if (ctx->r[6] == 1 && ok(player, 0x34u) && dissidia_nt_second_set(r, rd<uint32_t>(r, player + 0x30u))) ctx->r[6] = 2;
}
// Armiger's arms (PINNED_BIT) hit while the blow before them still counts. Retail asks for the LAST hit the foe took (the chase window, op 0x0120) and ends a running chase at any hit, so each arm would take the chase away.
// Hence the foe's last other hit is kept beside his list, the chase window looks at that one, and the chase does not hear of hits by arms alone. Their damage goes its own way (the list itself stays as it is)
bool by_arm(const uint8_t* r, uint32_t hit) { return ok(hit, 0x40u) && (rd<uint32_t>(r, hit + 8u) & PINNED_BIT); }
void taken_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t module = static_cast<uint32_t>(ctx->r[4]), hit = static_cast<uint32_t>(ctx->r[6]);
    if (ok(module, 0x310u) && !by_arm(r, hit)) gw_memcpy(r, r + psp_off(module + KEPT), &hit, 4);
    g_taken(r, ctx);
}
void chase_hit_hook(uint8_t* r, recomp_context* ctx) {
    if (other_overlay(r, ctx, CHASE_HIT)) return;
    const uint32_t ctl = static_cast<uint32_t>(ctx->r[4]);
    uint32_t cleared[2] = {0u, 0u};
    for (int i = 0; i < 2 && ok(ctl, 0x24u); i++) {
        const uint32_t actor = rd<uint32_t>(r, ctl + 0x1Cu + 4u * i), module = ok(actor, 0x600u) ? rd<uint32_t>(r, actor + ACT_MODULE) : 0u;
        if (!ok(module, 0x310u) || !(rd<uint32_t>(r, actor + 0x380u) & 0x200u)) continue;
        const uint32_t n = r[psp_off(module + LANDED_N)];
        bool arms = n > 0u;
        for (uint32_t k = 0; k < n && k < 6u; k++) arms = arms && by_arm(r, rd<uint32_t>(r, module + LANDED + ENTRY * k));
        if (arms) { gw_b(r, psp_off(actor + 0x381u)) &= 0xFDu; cleared[i] = actor; }
    }
    g_chase_hit(r, ctx);
    for (const uint32_t actor : cleared) if (actor) { gw_b(r, psp_off(actor + 0x381u)) |= 2u; if (g_log) std::fprintf(stderr, "[NTARM] %08X: an arm hits in a chase (state %u), which goes on\n", actor, rd<uint32_t>(r, ctl)); }
}
// A break holds the whole fight for a second and every press in it is lost: one by an arm would swallow the chase's button. While the chase can start (+0x190 bit 0x10) or goes on (+0x5B1 bit 0x80)
// an arm takes the foe's Bravery down to 0 and no further, as when retail's roll against a break fails; his next blow breaks the foe
// (called from tagteam.cpp, which hooks the start of a break already; a0 = the foe's damage handler: +0x10 he, +0x14 the other's handler; a1 = 1: his Bravery fell below 0)
bool arm_spares(const uint8_t* r, uint32_t handler, uint32_t why) {
    const uint32_t other = ok(handler, 0x40u) ? rd<uint32_t>(r, handler + 0x14u) : 0u, foe = other ? rd<uint32_t>(r, handler + 0x10u) : 0u, by = ok(other, 0x40u) ? rd<uint32_t>(r, other + 0x10u) : 0u;
    const uint32_t module = ok(foe, 0x600u) && ok(by, 0x600u) ? rd<uint32_t>(r, foe + ACT_MODULE) : 0u;
    if (why != 1 || !ok(module, 0x310u) || !by_arm(r, rd<uint32_t>(r, module + TAKEN))) return false;
    const bool chase = (r[psp_off(by + 0x5B1u)] & 0x80u) || (rd<uint32_t>(r, by + 0x190u) & 0x10u);
    if (g_log) std::fprintf(stderr, "[NTARM] an arm of %08X would break %08X: %s\n", by, foe, chase ? "not in a chase" : "done");
    return chase;
}
void rwalk_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t player = static_cast<uint32_t>(ctx->r[11]);
    low_hp_mode(r, ctx, player);
    const uint32_t actor = ok(player, 0x34u) ? rd<uint32_t>(r, player + 0x30u) : 0u;
    if (ctx->r[6] == 2 && actor) dissidia_roster_uses_ex_step(r, actor);
    const uint32_t foe = ok(actor, 0x600u) ? rd<uint32_t>(r, actor + 0x300u) : 0u, module = ok(foe, 0x600u) ? rd<uint32_t>(r, foe + ACT_MODULE) : 0u;
    const uint32_t last = ok(module, 0x310u) ? rd<uint32_t>(r, module + TAKEN) : 0u, kept = last ? rd<uint32_t>(r, module + KEPT) : 0u;
    if (!by_arm(r, last) || !ok(kept, 0x40u)) { g_rwalk(r, ctx); return; }
    gw_memcpy(r, r + psp_off(module + TAKEN), &kept, 4);
    g_rwalk(r, ctx);
    gw_memcpy(r, r + psp_off(module + TAKEN), &last, 4);
}
void kwalk_hook(uint8_t* r, recomp_context* ctx) { low_hp_mode(r, ctx, static_cast<uint32_t>(ctx->r[11])); g_kwalk(r, ctx); }
}  // namespace

bool dissidia_nt_arm_spares(const uint8_t* r, uint32_t handler, uint32_t why) { return arm_spares(r, handler, why); }

// PERCENT of his HP or less left, and not beaten: his second set of moves (roster.cpp shows the arms round him then too)
bool dissidia_nt_second_set(const uint8_t* r, uint32_t actor) {
    const int percent = dissidia_roster_nt_moves(r, actor);
    if (percent <= 0 || r[psp_off(actor + ACT_KIND)] != 0) return false;
    const uint32_t st = rd<uint32_t>(r, actor + ACT_STATUS);
    if (!ok(st, 0x10u)) return false;
    const int64_t left = static_cast<int64_t>(rd<int32_t>(r, st + 0xCu)) - rd<int32_t>(r, st + 8u), most = rd<int32_t>(r, actor + ACT_HP_MAX);
    const bool low = left > 0 && left * 100 <= most * percent;
    if (g_log && low != g_was_low) { g_was_low = low; std::fprintf(stderr, "[NTWARP] actor %08X has %lld of %lld HP: %s set of moves\n", actor, static_cast<long long>(left), static_cast<long long>(most), low ? "second" : "first"); }
    return low;
}

void dissidia_nt_engine_install() {             // roster.cpp, once, when a fighter has ntmoves=
    g_log = ENV_HOT("PSPRECOMP_NT_LOG") != nullptr;
    g_keyed = psp_dispatch_probe_lookup(KEYED_EVENT);
    g_rwalk = psp_dispatch_probe_lookup(RANGED_WALK);
    g_fx = psp_dispatch_probe_lookup(FX_START);
    g_kwalk = psp_dispatch_probe_lookup(KEYED_WALK);
    g_state = psp_dispatch_probe_lookup(STATE_SET);
    g_turn = psp_dispatch_probe_lookup(TURN);
    g_set = dissidia_ovl_battle_lookup(HOMING_SET);
    g_end = dissidia_ovl_battle_lookup(HOMING_END);
    g_hold = dissidia_ovl_battle_lookup(HOLD_TICK);
    g_world = psp_dispatch_probe_lookup(STAGE_WORLD);
    g_sweep = psp_dispatch_probe_lookup(STAGE_SWEEP);
    const bool all = g_hold && g_keyed && g_rwalk && g_kwalk && g_state && g_turn && g_set && g_end;
    std::fprintf(stderr, "[ROSTER] NT moves (ntmoves=): %s\n", all ? "warps and the second set of moves on" : "NOT installed, a function is missing");
    if (!all) return;
    psp_dispatch_register(KEYED_EVENT, keyed_hook);
    psp_dispatch_register(RANGED_WALK, rwalk_hook);
    psp_dispatch_register(KEYED_WALK, kwalk_hook);
    psp_dispatch_register(HOMING_SET, set_hook);
    psp_dispatch_register(HOMING_END, end_hook);
    psp_dispatch_register(HOLD_TICK, hold_hook);
    if ((g_hit_test = psp_dispatch_probe_lookup(HIT_TEST))) psp_dispatch_register(HIT_TEST, hit_test_hook);
    if ((g_taken = psp_dispatch_probe_lookup(TAKEN_ADD))) psp_dispatch_register(TAKEN_ADD, taken_hook);
    if ((g_chase_hit = dissidia_ovl_battle_lookup(CHASE_HIT))) psp_dispatch_register(CHASE_HIT, chase_hit_hook);
    if ((g_voice = psp_dispatch_probe_lookup(VOICE_PLAY))) psp_dispatch_register(VOICE_PLAY, voice_hook);
}
