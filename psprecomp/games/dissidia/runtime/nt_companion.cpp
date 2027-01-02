// games/dissidia/runtime/nt_companion.cpp - Angelo, who stays in the world by herself (docs/spawned-objects.md; tools/ntmod/companion.py
// makes her object and its rows). Roster token `companion=WAITROW,SECONDS,RUSHACTION`; no other fighter's objects pass through here changed.
//
// An object of 012 goes when the event that called it ends. Hers have the row flag 0x20: they stay until their list entry's +0x18 is set.
//   * A row's time is up (row +0xE ticks, 0 = its motion ended): the row +0xC further on follows where she stands, or she goes.
//   * WAITROW: she waits SECONDS of battle time, then she goes.
//   * She goes with her owner's KO, tag-out and form change (Angel Wing). Called again, the one who is there goes: never two.
//   * Row +0x10: 1 = it begins where she waits, 2 = it stays in the air, 4 = she flies and her first hit ends it, 8 = her owner holds her (012's own
//     hold: the event that called her lets her go), 16 = no row at all: who waits goes. In every row but 2 she falls to the floor, and it ends only there.
//   * Flying: her timeline's lunge (0x0548) gives the speed, aim_hook the way: at the foe at first, then as the row's turn lets her (NT's projectiles).
//   * Brave button held in a bravery attack while she waits: RUSHACTION, in the air RUSHACTION + 1.
//   * In Rinoa's intro she has a clip for NT's scene, and plays on with Rinoa while the intro is held for it (framerate.cpp). In 012's scene she is not (camera.cpp).
// Her place is the object's own, the times lie in bytes of the entry and the object that 012 no longer uses by then: a rollback has it all.
#include "gw.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "psp_game_module.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
bool dissidia_tagteam_off_stage(uint32_t a);   // tagteam.cpp

namespace {
constexpr uint32_t ENTRY_TICK = 0x088501D8u;     // EBOOT: one tick of an entry of a fighter's objects (a0)
constexpr uint32_t SPAWN = 0x08850574u;          // EBOOT: a0 the list, a1 row, a2 id, t0 / t1 fade ticks -> entry
constexpr uint32_t VANISH = 0x0884EEF4u, NEXT_ROW = 0x0884EDE4u;    // EBOOT: an entry (a0) ends, with a1 = 1 unseen from now on; EBOOT: an entry (a0) goes on with another row (a1; a2, a3 fade ticks) where it is
constexpr uint32_t FIND_ROW = 0x08850A40u;       // EBOOT: a0 row number -> row
constexpr uint32_t STEP = 0x08838300u;           // EBOOT: f0 = ticks an object (a0) lives in this frame, 0 while it stands still
constexpr uint32_t START_ACTION = 0x08B382B8u;   // battle overlay: a0 actor, a1 input kind, a2 the record he is in: with +0x198 bit 0x40 only another one may start, with 0x80 only the same
constexpr uint32_t PLYA_SELECT = 0x0884A294u;    // EBOOT: the action for an input (a1 actor) -> record
constexpr uint32_t STAGE_WORLD = 0x08899300u, STAGE_FLOOR = 0x088976E4u;   // EBOOT: the stage; the height of its floor below a point (-100: none)
constexpr uint32_t ADD_SPEED = 0x08835034u;      // EBOOT: an actor (a0) moves f12 m more in this tick, along the unit vector at a1
constexpr uint32_t TURN_TO = 0x08835F60u;        // EBOOT: an actor (a0) turns to another (a1), by at most f12 radians
constexpr uint32_t PLACE = 0x08851480u;          // EBOOT: where an object (a1) belongs: its owner's bone or place, its offset, swept against the stage -> matrix a0
constexpr uint32_t HIT_LAND = 0x0880AD28u, HIT_BY = 0x18u;      // EBOOT: a hit (a1) lands; who struck it
constexpr uint32_t PLYA_HOLDER = 0x089D4974u, OVL_BASE = 0x089DD4C0u;
constexpr uint32_t E_ROW = 4u, E_OBJ = 8u, E_LEFT = 0xCu, E_ID = 0x10u, E_STATE = 0x12u, E_FADE_OUT = 0x16u, E_GO = 0x18u, E_SIZE = 0x20u, ENTRIES = 16u, LIST_OWNER = 0x200u;
constexpr uint32_t R_CHAR = 4u, R_OBJECT = 8u, R_NEXT = 0xCu, R_TICKS = 0xEu, R_HOW = 0x10u, R_TURN = 0x12u, R_STEEP = 0x14u, R_STOP = 0x16u, R_AIM = 0x18u, ROW = 0x3Cu;
constexpr uint32_t ACT_MOTION_T = 0x1A8u, ACT_FLAGS = 0x188u, O_OWNER = 0x5D4u, O_HELD = 0x550u, O_PITCH = 0x554u, O_LOCAL_Y = 0x584u, O_BONE = 0x60Au, ACT_BASE_Y = 0x34u, ACT_FOE = 0x300u, ACT_KIND = 0x542u, ACT_LIST = 0xD64u;   // O_HELD, O_PITCH: the offset she was placed with
constexpr uint32_t ACT_STATUS = 0x52Cu, ACT_FORM = 0xD60u, ACT_INPUT = 0x388u, ACT_STATE = 0x380u, ACT_SCRIPT = 0x180u, ACT_X = 0x80u, ACT_Y = 0x84u, ACT_Z = 0x88u, ACT_FLOOR = 0x3C0u, ACT_GATE = 0x198u, ACT_MOVESET = 0x390u;
constexpr uint32_t CIRCLE_HELD = 0x400000u, HP_ATTACK = 0x80u, HAS_HIT = 0x800u;
constexpr uint8_t ONLY_ANOTHER = 0x40u;
constexpr int16_t FROM_WAIT = 1, IN_THE_AIR = 2, FLIES = 4, HELD = 8, GO = 16;     // bits of R_HOW
constexpr float FALL = 0.1f, STEP_UP = 1.f, PLACED = 4.f;     // m a tick (from Angelo Cannon to the floor in NT's 18 frames); m; ticks until the object is where it was called
constexpr float RAD = 0.01745329f, CHEST = 1.f;
constexpr int16_t ON_OWNER = 0x4000;             // O_BONE: the owner's place in the world
constexpr float HOLD = 12.f, LET_GO_FIRST = -1.f;    // ticks; the press that called her does not count
constexpr float IN_AIR = 0.5f;            // m above the floor: the game's own test says airborne for a clip that leaves it
constexpr int16_t NO_ID = -2;                    // the event that called her does not find her any more

struct Companion { int row; float ticks; int rush; };
std::vector<Companion> g_companions;
FuncPtr g_tick = nullptr, g_spawn = nullptr, g_next = nullptr, g_find = nullptr, g_step = nullptr, g_start = nullptr, g_select = nullptr, g_world = nullptr, g_floor_below = nullptr, g_add_speed = nullptr, g_turn_to = nullptr, g_place = nullptr, g_land = nullptr, g_vanish = nullptr;
uint32_t g_rusher = 0, g_rush_rec = 0, g_rush_table = 0;   // while START_ACTION runs
bool g_log = false;

bool ok(uint32_t a, uint32_t n) { return psp_guest_ok(a) && psp_guest_ok(a + n - 1u); }
template <class T> T rd(const uint8_t* r, uint32_t a) { T v; std::memcpy(&v, r + psp_off(a), sizeof v); return v; }
template <class T> void wr(uint8_t* r, uint32_t a, T v) { gw_memcpy(r, r + psp_off(a), &v, sizeof v); }

uint32_t call(uint8_t* r, recomp_context* ctx, FuncPtr f, uint32_t a0, uint32_t a1 = 0, uint32_t a2 = 0, uint32_t a3 = 0, float* f0 = nullptr) {
    const recomp_context before = *ctx;
    ctx->r[4] = static_cast<int32_t>(a0); ctx->r[5] = static_cast<int32_t>(a1); ctx->r[6] = static_cast<int32_t>(a2); ctx->r[7] = static_cast<int32_t>(a3);
    f(r, ctx);
    const uint32_t v = static_cast<uint32_t>(ctx->r[2]);
    if (f0) *f0 = ctx->f[0];
    *ctx = before;
    return v;
}

// whose row is it? The rows of one companion have the object and the fighter of her WAITROW
const Companion* companion_of(uint8_t* r, recomp_context* ctx, uint32_t row) {
    if (!ok(row, ROW)) return nullptr;
    for (const Companion& c : g_companions) {
        const uint32_t w = call(r, ctx, g_find, static_cast<uint32_t>(c.row));
        if (ok(w, ROW) && rd<uint16_t>(r, w + R_OBJECT) == rd<uint16_t>(r, row + R_OBJECT) && r[psp_off(w + R_CHAR)] == r[psp_off(row + R_CHAR)]) return &c;
    }
    return nullptr;
}

// how long a row that is not WAITROW plays already, counted in the same bytes (a motion that has ended counts no further)
float entry_age(uint8_t* r, recomp_context* ctx, uint32_t entry, uint32_t obj) {
    float dt = 0.f;
    call(r, ctx, g_step, obj, 0, 0, 0, &dt);
    const float t = rd<float>(r, entry + E_LEFT) + dt;
    wr(r, entry + E_LEFT, t);
    return t;
}

void go_on(uint8_t* r, recomp_context* ctx, uint32_t entry, uint32_t row) {
    const uint32_t obj = rd<uint32_t>(r, entry + E_OBJ);
    wr(r, entry + E_LEFT, 0.f);
    wr(r, obj + ACT_STATE, rd<uint32_t>(r, obj + ACT_STATE) & ~HAS_HIT);
    call(r, ctx, g_next, entry, row, 0, rd<uint16_t>(r, entry + E_FADE_OUT));
}

// she falls to the floor below her, or steps up on it -> is she there?
bool settle(uint8_t* r, recomp_context* ctx, uint32_t obj) {
    if (rd<float>(r, obj + ACT_MOTION_T) < PLACED) return false;
    const recomp_context before = *ctx;
    const uint32_t sp = (static_cast<uint32_t>(before.r[29]) - 0x400u) & ~0xFu, at = sp + 0x40u, out = sp + 0x100u;
    const float y = rd<float>(r, obj + ACT_Y);
    float floor = -100.f;
    ctx->r[29] = static_cast<int32_t>(sp);
    g_world(r, ctx);
    if (const int32_t world = ctx->r[2]) {
        const float from[4] = {rd<float>(r, obj + ACT_X), y + STEP_UP, rd<float>(r, obj + ACT_Z), 1.f};
        for (uint32_t i = 0; i < 4; i++) wr(r, at + 4u * i, from[i]);
        ctx->r[29] = static_cast<int32_t>(sp); ctx->r[4] = world; ctx->r[5] = static_cast<int32_t>(out); ctx->r[6] = static_cast<int32_t>(at);
        ctx->r[7] = 0x22; ctx->r[8] = 1; ctx->r[9] = ctx->r[10] = 0;
        g_floor_below(r, ctx);
        floor = ctx->f[0];
    }
    *ctx = before;
    if (!(floor > -50.f)) return true;           // no floor: she stays where she is
    float dt = 0.f;
    call(r, ctx, g_step, obj, 0, 0, 0, &dt);
    const float now = std::fmax(floor, y - FALL * dt);
    if (now != y) wr(r, obj + ACT_Y, now);
    return now <= floor;
}

void leave(uint8_t* r, uint32_t entry, const char* why) {
    if (g_log) std::fprintf(stderr, "[COMPANION] %08X goes: %s\n", entry, why);
    wr<uint8_t>(r, entry + E_GO, 1);
}

uint32_t action_record(const uint8_t* r, uint32_t actor, int id, uint32_t* table) {
    const uint32_t ms = rd<uint32_t>(r, actor + ACT_MOVESET), t = ok(ms, 0x8Cu) ? rd<uint32_t>(r, ms + 0x88u) : 0u, n = ok(t, 8u) ? rd<uint32_t>(r, t + 4u) : 0u;
    for (uint32_t i = 0; i < n && n <= 4096u; i++)
        if (const uint32_t a = t + 8u + i * 0x74u; ok(a, 0x74u) && rd<uint16_t>(r, a) == id) { *table = t; return a; }
    return 0;
}

void select_hook(uint8_t* r, recomp_context* ctx) {
    if (!g_rush_rec || static_cast<uint32_t>(ctx->r[5]) != g_rusher) { g_select(r, ctx); return; }
    if (const uint32_t holder = rd<uint32_t>(r, PLYA_HOLDER); ok(holder, 4u)) wr(r, holder, g_rush_table);
    ctx->r[2] = static_cast<int32_t>(g_rush_rec);
}

// the brave button kept down in a bravery attack
void rush(uint8_t* r, recomp_context* ctx, const Companion& c, uint32_t obj, uint32_t owner, float dt) {
    const bool held = rd<uint32_t>(r, owner + ACT_INPUT) & CIRCLE_HELD;
    const bool brave = rd<int16_t>(r, owner + ACT_SCRIPT) >= 10000 && !(rd<uint32_t>(r, owner + ACT_STATE) & HP_ATTACK);
    float t = rd<float>(r, obj + O_HELD);
    t = !held ? 0.f : t < 0.f || !brave ? t : t + dt;
    wr(r, obj + O_HELD, t);
    if (t < HOLD || rd<uint32_t>(r, OVL_BASE) != 1u) return;
    wr(r, obj + O_HELD, LET_GO_FIRST);
    const int id = c.rush + (rd<float>(r, owner + ACT_Y) - rd<float>(r, owner + ACT_FLOOR) > IN_AIR ? 1 : 0);
    g_rush_rec = action_record(r, owner, id, &g_rush_table);
    g_rusher = owner;
    g_select = psp_dispatch_probe_lookup(PLYA_SELECT); psp_dispatch_register(PLYA_SELECT, select_hook);      // only for this call: roster.cpp hooks it too, whenever it likes
    const bool started = g_rush_rec && call(r, ctx, g_start, owner, 1, r[psp_off(owner + ACT_GATE)] & ONLY_ANOTHER ? 0u : g_rush_rec);
    psp_dispatch_register(PLYA_SELECT, g_select);
    g_rusher = g_rush_rec = 0;
    if (g_log) std::fprintf(stderr, "[COMPANION] owner %08X: action %d %s\n", owner, id, started ? "started" : "NOT started");
}

void tick(uint8_t* r, recomp_context* ctx, uint32_t entry) {
    if (!ok(entry, E_SIZE) || rd<int16_t>(r, entry + E_STATE) != 1 || r[psp_off(entry + E_GO)]) return;
    const uint32_t row = rd<uint32_t>(r, entry + E_ROW), obj = rd<uint32_t>(r, entry + E_OBJ);
    const Companion* c = companion_of(r, ctx, row);
    const uint32_t owner = c && ok(obj, 0x620u) ? rd<uint32_t>(r, obj + O_OWNER) : 0u;
    if (!ok(owner, 0x1100u)) return;
    const uint32_t st = rd<uint32_t>(r, owner + ACT_STATUS);
    if (ok(st, 0x10u) && rd<int32_t>(r, st + 0xCu) <= rd<int32_t>(r, st + 8u)) return leave(r, entry, "her owner is beaten");
    if (dissidia_tagteam_off_stage(owner)) return leave(r, entry, "her owner left the field");
    if (r[psp_off(owner + ACT_FORM)]) return leave(r, entry, "her owner changed form");
    if (rd<int16_t>(r, row + R_HOW) & HELD) return;
    const bool there = (rd<int16_t>(r, row + R_HOW) & IN_THE_AIR) || settle(r, ctx, obj);
    const int number = rd<int32_t>(r, row);
    if (number != c->row) {
        const int ticks = rd<int16_t>(r, row + R_TICKS), next = rd<int16_t>(r, row + R_NEXT);
        const bool struck = (rd<int16_t>(r, row + R_HOW) & FLIES) && (rd<uint32_t>(r, obj + ACT_STATE) & HAS_HIT);
        if (struck ? false : ticks > 0 ? entry_age(r, ctx, entry, obj) < float(ticks) : !(rd<uint32_t>(r, obj + ACT_FLAGS) & 1u) || !there) return;
        if (!next) return leave(r, entry, "done");
        if (g_log) std::fprintf(stderr, "[COMPANION] %08X: row %d -> %d at %.2f %.2f %.2f\n", entry, number, number + next, rd<float>(r, obj + ACT_X), rd<float>(r, obj + ACT_Y), rd<float>(r, obj + ACT_Z));
        return go_on(r, ctx, entry, static_cast<uint32_t>(number + next));
    }
    float left = rd<float>(r, entry + E_LEFT), dt = 0.f;
    if (!(left > 0.f)) { left = c->ticks; wr(r, obj + O_HELD, LET_GO_FIRST); }
    call(r, ctx, g_step, obj, 0, 0, 0, &dt);
    left -= dt;
    if (left <= 0.f) return leave(r, entry, "her time is up");
    wr(r, entry + E_LEFT, left);
    rush(r, ctx, *c, obj, owner, dt);
}

// the row of an actor that is a companion, or 0
uint32_t row_of(uint8_t* r, recomp_context* ctx, uint32_t obj) {
    const uint32_t owner = ok(obj, 0x620u) && r[psp_off(obj + ACT_KIND)] == 3u ? rd<uint32_t>(r, obj + O_OWNER) : 0u;
    if (!ok(owner, 0x1100u)) return 0;
    for (uint32_t e = owner + ACT_LIST; e < owner + ACT_LIST + ENTRIES * E_SIZE; e += E_SIZE)
        if (const uint32_t row = rd<uint32_t>(r, e + E_ROW); rd<int16_t>(r, e + E_STATE) == 1 && rd<uint32_t>(r, e + E_OBJ) == obj) return companion_of(r, ctx, row) ? row : 0u;
    return 0;
}

// The game sweeps her body from her owner's place to hers; from his feet on the floor that ends where it began. So from his chest
void place_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t obj = static_cast<uint32_t>(ctx->r[5]);
    if (!row_of(r, ctx, obj) || rd<int16_t>(r, obj + O_BONE) != ON_OWNER) { g_place(r, ctx); return; }
    const uint32_t base = rd<uint32_t>(r, obj + O_OWNER) + ACT_BASE_Y;
    const float y = rd<float>(r, base), local = rd<float>(r, obj + O_LOCAL_Y);
    wr(r, base, y + CHEST); wr(r, obj + O_LOCAL_Y, local - CHEST);
    g_place(r, ctx);
    wr(r, base, y); wr(r, obj + O_LOCAL_Y, local);
}

// the way she flies
void aim_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t obj = static_cast<uint32_t>(ctx->r[4]), way = static_cast<uint32_t>(ctx->r[5]);
    const uint32_t mine = row_of(r, ctx, obj), row = mine && (rd<int16_t>(r, mine + R_HOW) & FLIES) ? mine : 0u, owner = row ? rd<uint32_t>(r, obj + O_OWNER) : 0u, foe = owner ? rd<uint32_t>(r, owner + ACT_FOE) : 0u;
    if (ok(foe, 0x620u) && ok(way, 12u)) {
        const float x = rd<float>(r, foe + ACT_X) - rd<float>(r, obj + ACT_X), z = rd<float>(r, foe + ACT_Z) - rd<float>(r, obj + ACT_Z);
        const float y = rd<float>(r, foe + ACT_Y) + .1f * rd<int16_t>(r, row + R_AIM) - rd<float>(r, obj + ACT_Y), flat = std::sqrt(x * x + z * z), to = std::atan2(y, flat);
        const float steep = RAD * rd<int16_t>(r, row + R_STEEP);
        float pitch = rd<float>(r, obj + O_PITCH), dt = 0.f;
        call(r, ctx, g_step, obj, 0, 0, 0, &dt);
        if (const float turn = .01f * RAD * rd<int16_t>(r, row + R_TURN) * dt; rd<float>(r, obj + ACT_MOTION_T) <= PLACED + 1.f) pitch = std::fmin(std::fmax(to, -steep), steep);
        else if (turn > 0.f && std::sqrt(flat * flat + y * y) > .1f * rd<int16_t>(r, row + R_STOP)) {
            pitch += std::fmin(std::fmax(to - pitch, -turn), turn);
            const recomp_context before = *ctx;
            ctx->r[5] = static_cast<int32_t>(foe); ctx->f[12] = turn;
            g_turn_to(r, ctx);
            *ctx = before;
        }
        wr(r, obj + O_PITCH, pitch);
        const float fx = rd<float>(r, way), fz = rd<float>(r, way + 8u), n = std::sqrt(fx * fx + fz * fz);
        if (n > 0.f) { wr(r, way, fx / n * std::cos(pitch)); wr(r, way + 4u, std::sin(pitch)); wr(r, way + 8u, fz / n * std::cos(pitch)); }
    }
    g_add_speed(r, ctx);
}

// the game tells only her owner that she hit
void land_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t hit = static_cast<uint32_t>(ctx->r[5]), obj = ok(hit, HIT_BY + 4u) ? rd<uint32_t>(r, hit + HIT_BY) : 0u;
    if (row_of(r, ctx, obj)) wr(r, obj + ACT_STATE, rd<uint32_t>(r, obj + ACT_STATE) | HAS_HIT);
    g_land(r, ctx);
}

void tick_hook(uint8_t* r, recomp_context* ctx) {
    tick(r, ctx, static_cast<uint32_t>(ctx->r[4]));
    g_tick(r, ctx);
}

void spawn_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t list = static_cast<uint32_t>(ctx->r[4]), number = static_cast<uint32_t>(ctx->r[5]), row = call(r, ctx, g_find, number);
    const Companion* c = companion_of(r, ctx, row);
    if (!c || !ok(list, LIST_OWNER + 4u)) { g_spawn(r, ctx); return; }
    const int16_t how = rd<int16_t>(r, row + R_HOW);
    for (uint32_t e = list; e < list + ENTRIES * E_SIZE; e += E_SIZE) {
        if (rd<int16_t>(r, e + E_STATE) != 1 || companion_of(r, ctx, rd<uint32_t>(r, e + E_ROW)) != c) continue;
        const uint32_t has = rd<uint32_t>(r, rd<uint32_t>(r, e + E_ROW)), obj = rd<uint32_t>(r, e + E_OBJ);
        const bool again = has == number && ok(obj, 0x620u) && rd<float>(r, obj + ACT_MOTION_T) < 4.f;      // (an event calls for its first two ticks)
        if (!again && (how & FROM_WAIT) && has == static_cast<uint32_t>(c->row)) go_on(r, ctx, e, number);
        else if (!again) { leave(r, e, how & GO ? "sent away" : "called again"); wr<int16_t>(r, e + E_FADE_OUT, 0); call(r, ctx, g_vanish, e, 1); continue; }
        ctx->r[2] = 0;                          // the event has nothing to place
        return;
    }
    if (how & GO) { ctx->r[2] = 0; return; }
    g_spawn(r, ctx);
    if (how & HELD) return;
    if (const uint32_t e = static_cast<uint32_t>(ctx->r[2]); ok(e, E_SIZE)) {
        wr(r, e + E_ID, NO_ID); wr(r, e + E_LEFT, 0.f);
        if (g_log) std::fprintf(stderr, "[COMPANION] %08X: row %u called by %08X\n", e, number, rd<uint32_t>(r, list + LIST_OWNER));
    }
}
}  // namespace

bool dissidia_nt_companion_row(uint8_t* rdram, recomp_context* ctx, uint32_t number) {     // camera.cpp: does this row call a companion?
    return !g_companions.empty() && g_find && companion_of(rdram, ctx, call(rdram, ctx, g_find, number));
}
// framerate.cpp: whose intro an object (kind 3) plays in, or 0
uint32_t dissidia_nt_companion_intro(uint8_t* rdram, recomp_context* ctx, uint32_t obj) {
    const uint32_t row = g_companions.empty() || !g_find ? 0u : row_of(rdram, ctx, obj), owner = row && (rd<int16_t>(rdram, row + R_HOW) & HELD) ? rd<uint32_t>(rdram, obj + O_OWNER) : 0u;
    return owner && rd<uint16_t>(rdram, owner + ACT_SCRIPT) == 1100u ? owner : 0u;
}
// roster.cpp: the value of a companion= token, as the file is read
bool dissidia_nt_companion_token(const char* value) {
    int row = 0, action = 0; float seconds = 0.f;
    if (std::sscanf(value, "%d,%f,%d", &row, &seconds, &action) != 3 || row <= 0 || !(seconds > 0.f)) return false;
    g_companions.push_back({row, seconds * 60.f, action});
    return true;
}

void dissidia_nt_companion_install() {          // roster.cpp, with its other hooks
    if (g_companions.empty()) return;
    g_log = ENV_HOT("PSPRECOMP_NT_LOG") != nullptr;
    g_tick = psp_dispatch_probe_lookup(ENTRY_TICK); g_spawn = psp_dispatch_probe_lookup(SPAWN); g_next = psp_dispatch_probe_lookup(NEXT_ROW);
    g_find = psp_dispatch_probe_lookup(FIND_ROW); g_step = psp_dispatch_probe_lookup(STEP);
    g_start = dissidia_ovl_battle_lookup(START_ACTION); g_world = psp_dispatch_probe_lookup(STAGE_WORLD); g_floor_below = psp_dispatch_probe_lookup(STAGE_FLOOR);
    g_add_speed = psp_dispatch_probe_lookup(ADD_SPEED); g_turn_to = psp_dispatch_probe_lookup(TURN_TO); g_place = psp_dispatch_probe_lookup(PLACE); g_land = psp_dispatch_probe_lookup(HIT_LAND); g_vanish = psp_dispatch_probe_lookup(VANISH);
    const bool all = g_tick && g_spawn && g_next && g_find && g_step && g_start && g_world && g_floor_below && g_add_speed && g_turn_to && g_place && g_land && g_vanish;
    std::fprintf(stderr, "[ROSTER] companion (companion=): %s\n", all ? "waits in the world" : "NOT installed, a function is missing");
    if (!all) return;
    psp_dispatch_register(ENTRY_TICK, tick_hook);
    psp_dispatch_register(SPAWN, spawn_hook);
    psp_dispatch_register(ADD_SPEED, aim_hook);
    psp_dispatch_register(PLACE, place_hook);
    psp_dispatch_register(HIT_LAND, land_hook);
}
