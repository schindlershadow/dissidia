// games/dissidia/runtime/watch.cpp: Watch mode, a match from the spectator server shown by the game's own engine (docs/watch-mode.md).
//
// Start menu > Communications > Watch lists the live and the stored one-on-one matches. The chosen one is fought on its stage by its two
// fighters in the game's replay mode (mode 9: no lobby, no session, no lock-step) with a record made here whose pads are empty. The two
// fighters are puppets: every logic frame each one gets the position, facing, script, motion time, HP, Bravery and gauges the stream has
// for that moment, and nothing in the game may steer, hit or restart it. Their scripts still run, so their moves bring their own effects,
// projectiles, voices and sounds; what only a real hit would cause is taken from the stream's events.
//
//   PSPRECOMP_WATCH_FILE=<replay.bin>     start this match from the title (GET /api/matches/ID/replay.bin; needs PSPRECOMP_TEST_FAST_BOOT=1)
//   PSPRECOMP_WATCH_LOG=1                 [WATCH] lines every 300 ticks: how far the puppets were from the stream before each correction
//
// All of it is off unless a watched battle runs (g_on). An online match never starts one.
#include "psp_game_module.h"
#include "psp_env_hot.h"
#include "psp_memory.h"
#include "hle/psp_hle.h"
#include "../../../runtime/src/hle/psp_http.h"
#include "../../../runtime/src/hle/psp_savedata_dialog.h"
#include "psp_debug_cam.h"
#include "psp_ge_draw.h"
#include "psp_runtime.h"
#include "psp_spectate_cfg.h"
#include "recomp.h"
#include "gw.h"
#include "menu_layer.h"
#include "replay_play.h"
#include "tagteam_hud.h"
#include "watch.h"
#include "watch_json.h"
#include "watch_stream.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
std::string dissidia_roster_name(int char_id);          // a character the player's mods add ("" = none)
std::string dissidia_tagteam_char_name(int id);
uint32_t dissidia_tagteam_raw_pad();
void dissidia_menu_style_list(const std::string& title, const std::string& sub, const std::vector<std::pair<std::string, std::string>>& rows, int sel, const std::string& help, const std::string& footer);   // tagteam_menu.cpp
void dissidia_menu_style_clear();
void dissidia_menu_play_se(uint8_t* rdram, recomp_context* ctx, int id);
void dissidia_camera_set_view_slot(int slot);

namespace {

using watch::Json;
constexpr uint32_t BS_PTR = 0x089D6A10u, FRAME_STEP = 0x089D5EACu, SETUP = 0x09AFB8A0u, SETUP_SIDE = 0x1060u, STAGE_BRV = 0x08AE7CA0u;
constexpr uint32_t UPDATE = 0x0883C2E8u, SCRIPT_PLAY = 0x0882F0D4u, STATE_SET = 0x08834C10u, FACE = 0x08835BA4u;   // EBOOT
constexpr uint32_t SOUND = 0x088A24D4u, BGM_START = 0x0889F234u, CPU_RECORD = 0x088FA2ACu, STAGE_MAP = 0x08AB23A0u;
constexpr uint32_t CONTROL = 0x08B3526Cu, TAKE_HIT = 0x08B2DE00u, EX_ENTER = 0x08ACAFACu, EX_LEAVE = 0x08ACA77Cu;   // battle overlay
constexpr uint32_t EXC = 0x784u;                                                                                    // the fighter's EX controller
constexpr uint32_t B_START = 0x8, B_UP = 0x10, B_RIGHT = 0x20, B_DOWN = 0x40, B_LEFT = 0x80, B_L = 0x100, B_R = 0x200, B_TRI = 0x1000, B_CIRCLE = 0x2000, B_CROSS = 0x4000, B_SQUARE = 0x8000;
enum : uint8_t { E_HP_MOVE = 23, E_SE = 24, E_VOICE = 25, E_BGM = 26 };

uint8_t* g_ram = nullptr;
bool env_log() { static const bool v = ENV_HOT("PSPRECOMP_WATCH_LOG") != nullptr; return v; }
uint32_t r32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + psp_off(a), 4); return v; }
uint32_t r16(uint32_t a) { uint16_t v; std::memcpy(&v, g_ram + psp_off(a), 2); return v; }
float rdf(uint32_t a) { float v; std::memcpy(&v, g_ram + psp_off(a), 4); return v; }
void w32(uint32_t a, uint32_t v) { gw_memcpy(g_ram, g_ram + psp_off(a), &v, 4); }
void wrf(uint32_t a, float v) { gw_memcpy(g_ram, g_ram + psp_off(a), &v, 4); }
bool ok(uint32_t a) { return psp_guest_user_ok(a); }

// ================= the match =================
struct Match {
    watch::Stream s;
    int stage = -1, chars[2] = {}, costumes[2] = {}, levels[2] = {100, 100}, assists[2] = {-1, -1}, assist_costumes[2] = {1, 1}, hp_max[2] = {};
    std::string names[2];
    int16_t scalers[21];
    bool live = false, ended = false;
};
std::mutex g_mu;                                     // g_dl
struct Download { std::atomic<bool> busy{false}; std::vector<uint8_t> body; std::string err; int status = 0, next = 0; bool ready = false; };
std::shared_ptr<Download> g_dl;                      // the request now running or answered (a dropped one finishes on its own copy)
std::unique_ptr<Match> g_m;
std::string g_live_id; int g_live_from = 0; std::chrono::steady_clock::time_point g_live_next{}; int g_live_fail = 0;

bool http_get(const std::string& path) {             // one request at a time; the answer is in g_dl
    const std::string base = psp_spectate_cfg::http_base();
    if (base.empty() || (g_dl && g_dl->busy.load())) return false;
    auto d = std::make_shared<Download>(); d->busy = true; g_dl = d;
    const std::string url = base + path;
    std::thread([d, url] {
        psp_http::Request q; q.url = url; q.timeout_ms = 10000; q.max_redirects = 3;
        psp_http::Response r = psp_http::perform(q);
        { std::lock_guard<std::mutex> l(g_mu); d->status = r.status; d->err = r.error; d->next = std::atoi(r.header("X-Next").c_str()); d->body = std::move(r.body); d->ready = true; }
        d->busy = false;
    }).detach();
    return true;
}
// true once: the answer has come
bool http_done(int& status, std::vector<uint8_t>& body, std::string& err, int& next) {
    if (!g_dl) return false;
    std::lock_guard<std::mutex> l(g_mu);
    if (!g_dl->ready) return false;
    status = g_dl->status; body = std::move(g_dl->body); err = g_dl->err; next = g_dl->next; g_dl.reset();
    return true;
}

// Why the game cannot show this match ("" = it can)
std::string refuse(const Json& fighters) {
    if (fighters.size() != 2) return "Only one-on-one matches can be shown in the game. This one is on the website.";
    for (size_t i = 0; i < 2; i++) {
        const int c = fighters[i]["char"].i();
        if (c < 1 || c > 255 || (c > 33 && dissidia_roster_name(c).empty())) return "A fighter in this match is not in your game.";
    }
    return {};
}
// Reads the INFO record into the match. "" = fine, else why not
std::string read_info(Match& m) {
    Json j; if (!Json::parse(m.s.info, j)) return "The match could not be read.";
    const Json& f = j["fighters"];
    if (std::string w = refuse(f); !w.empty()) return w;
    m.stage = j["stage"].i(-1);
    for (size_t i = 0; i < 2; i++) {
        m.chars[i] = f[i]["char"].i(); m.costumes[i] = std::clamp(f[i]["costume"].i(1), 0, 63); m.hp_max[i] = std::clamp(f[i]["hp_max"].i(), 0, 99999);
        const Json& b = f[i]["build"];
        m.levels[i] = std::clamp(b["level"].i(100), 1, 100); m.assists[i] = b["assist"].i(-1); m.assist_costumes[i] = std::clamp(b["assist_costume"].i(1), 0, 63);
        if (m.assists[i] <= 0 || m.assists[i] > 127) m.assists[i] = -1;
        for (const Json& p : j["players"].arr) if (p["pid"].i(-1) == f[i]["owner"].i(-2)) m.names[i] = p["name"].s();
        if (m.names[i].empty()) m.names[i] = "CPU";
    }
    static const int16_t kScalers[21] = {100, 100, 100, 100, 100, 100, 2, 100, 100, 20, 25, 10, 100, 100, 100, 100, 100, 100, 100, 100, 5};   // the rules "None"
    const Json& sc = j["details"]["scalers"];
    for (size_t i = 0; i < 21; i++) m.scalers[i] = static_cast<int16_t>(sc.size() == 21 ? sc[i].i(kScalers[i]) : kScalers[i]);
    return {};
}
bool load_records(Match& m, const std::vector<uint8_t>& b) { return m.s.load(b.data(), b.size()); }

// ================= the battle's record =================
constexpr size_t REC = 48568, REC_SETUP = 4, REC_TAIL = REC_SETUP + 2 * 0x1060, REC_RUNS = 8936, REC_COUNT = 41336, REC_FRAMES = 48556;

uint32_t battle_stage(int id) {   // the stream's stage id (what the battle loaded) -> the setup block's stage value, by the round dialog's own list (docs/spectator.md "Stage ids", menu-quickbattle.md 3.2)
    static const int8_t kIds[19] = {-1, 0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15, 16, 17, 21, 20, 18, 19};
    int row = 11;                 // Order's Sanctuary
    for (int i = 1; i < 19; i++) if (kIds[i] == id) row = i;
    if (id == 11) row = 31;       // Edge of Madness (Omega)
    return r16(STAGE_MAP + 2u * static_cast<uint32_t>(row));
}
// One fighter's 0x1060 byte setup record, by the game's own CPU record builder (it writes the live setup block, which is put back)
bool fighter_record(uint8_t* rdram, recomp_context* ctx, const Match& m, uint32_t side, uint8_t* out) {
    FuncPtr f = psp_dispatch_probe_lookup(CPU_RECORD); if (!f) return false;
    const uint32_t rec = SETUP + SETUP_SIDE * side;
    const std::vector<uint8_t> keep(g_ram + psp_off(rec), g_ram + psp_off(rec) + SETUP_SIDE);
    const recomp_context save = *ctx;
    const uint32_t sp = static_cast<uint32_t>(ctx->r[29]) - 0x100u;
    ctx->r[29] = static_cast<int32_t>(sp);
    w32(sp + 0x80u, 0xFFFFFFFFu); w32(sp + 0x84u, 0xFFFFFFFFu);           // no item overrides
    w32(sp, sp + 0x80u); w32(sp + 4u, static_cast<uint32_t>(m.costumes[side]));
    const int32_t a[8] = {static_cast<int32_t>(side), m.chars[side], 8, m.levels[side], 0, m.levels[side], m.assists[side], m.assists[side] < 0 ? -1 : m.assist_costumes[side]};
    for (int i = 0; i < 8; i++) ctx->r[4 + i] = a[i];
    f(rdram, ctx);
    *ctx = save;
    std::memcpy(out, g_ram + psp_off(rec), SETUP_SIDE);
    gw_memcpy(g_ram, g_ram + psp_off(rec), keep.data(), SETUP_SIDE);
    const int16_t human[3] = {0, -1, -1}; std::memcpy(out + 0xF34, human, 6);   // nobody's brain: no CPU type, level, strength
    int16_t model; std::memcpy(&model, out + 0xF3A, 2);
    return model > 0;
}
bool make_record(uint8_t* rdram, recomp_context* ctx, const Match& m, std::vector<uint8_t>& rec) {
    rec.assign(REC, 0);
    auto p16 = [&](size_t o, uint32_t v) { rec[o] = uint8_t(v); rec[o + 1] = uint8_t(v >> 8); };
    auto p32 = [&](size_t o, uint32_t v) { std::memcpy(&rec[o], &v, 4); };
    p32(0, 0x20081106u);
    for (uint32_t s = 0; s < 2; s++) if (!fighter_record(rdram, ctx, m, s, &rec[REC_SETUP + SETUP_SIDE * s])) return false;
    // the rest of the setup block, as a retail one-on-one's replay has it (docs/battle-replay.md)
    const size_t t = REC_TAIL;
    p32(t, 0x0001007Fu); p32(t + 4, 0x0001007Fu);
    p32(t + 8, 1u); p16(t + 12, battle_stage(m.stage)); p16(t + 14, 0xFFFF);    // seed, stage
    p32(t + 16, 0xFF000103u);                                                   // the rule header: no judgement
    for (size_t i = 0; i < 21; i++) p16(t + 46 + 2 * i, static_cast<uint16_t>(m.scalers[i]));
    p32(t + 360, 0x0000FFFFu); p32(t + 364, 0x0000FFFFu);                       // no quest judges
    for (uint32_t s = 0; s < 2; s++) {                                          // the team lists: one member each
        uint8_t* q = &rec[t + 399 + 56 * s];
        q[0] = 1; q[6] = static_cast<uint8_t>(m.chars[s]); std::memset(q + 7, 0xFF, 9); std::memset(q + 21, 0xFF, 3); std::memset(q + 25, 0xFF, 3);
        std::memset(&rec[t + 496 + 16 * s], 0xFF, 14);
    }
    rec[t + 528] = 0x64;
    for (uint32_t p = 0; p < 2; p++) {                                          // pads: nothing pressed, 85 minutes of it
        const uint32_t n = 1200; p32(REC_COUNT + 4 * p, n);
        for (uint32_t i = 0; i < n; i++) rec[REC_RUNS + 16200 * p + 3 * i + 2] = 255;
    }
    p32(REC_FRAMES, 1200u * 255u);
    return true;
}

// ================= the puppets =================
bool g_on = false, g_starting = false;
double g_pos = 0, g_base = 0;    // the tick shown; its value at the last 30 Hz step
uint32_t g_counter = 0;          // the replay mode's own frame counter, at the last frame
int g_idx = -1, g_view = 0;
float g_speed = 1.f; bool g_paused = false;
uint32_t g_scratch = 0;
size_t g_event = 0;              // the next event
bool g_ours = false;             // a script started by this file is let through
FuncPtr g_o_update = nullptr, g_o_play = nullptr, g_o_state = nullptr, g_o_control = nullptr, g_o_hit = nullptr;
struct Puppet { uint32_t actor = 0; uint16_t script = 0, mtime = 0; bool ex = false; } g_p[4];   // two fighters, their two assists
struct Err { double pos = 0, mt = 0; uint32_t n = 0, late = 0, scripts = 0; } g_err;
struct Cue { uint8_t kind; uint32_t cue; double at; };
std::vector<Cue> g_heard, g_wait;            // sounds the game made by itself; the stream's, waiting to see whether the game makes them
uint32_t g_bgm[4] = {};                      // the last track start's arguments
int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string g_banner; int g_banner_side = 0; int64_t g_banner_until = 0, g_bar_until = 0;

int puppet(uint32_t actor) { if (g_on && actor) for (int i = 0; i < 4; i++) if (g_p[i].actor == actor) return i; return -1; }

void place(uint32_t a, const float v[3]) {
    for (uint32_t i = 0; i < 3; i++) {
        const float d = v[i] - rdf(a + 0x80u + 4u * i);
        for (uint32_t o : {0x30u, 0x80u, 0x100u, 0x110u}) wrf(a + o + 4u * i, rdf(a + o + 4u * i) + d);   // the root and its copies keep their offsets
        wrf(a + 0xE0u + 4u * i, 0.f);                                                                     // no velocity of its own
    }
}
void face(uint8_t* rdram, recomp_context* ctx, uint32_t a, uint8_t yaw) {
    const float t = yaw / 256.f * 6.2831853f; const recomp_context in = *ctx;
    wrf(g_scratch, std::sin(t)); wrf(g_scratch + 4, 0.f); wrf(g_scratch + 8, std::cos(t));
    ctx->r[4] = static_cast<int32_t>(a); ctx->r[5] = static_cast<int32_t>(g_scratch);
    if (FuncPtr f = psp_dispatch_probe_lookup(FACE)) f(rdram, ctx);
    *ctx = in;
}
void start_script(uint8_t* rdram, recomp_context* ctx, uint32_t a, uint16_t script) {
    const recomp_context in = *ctx;
    ctx->r[4] = static_cast<int32_t>(a + 0x130u); ctx->r[5] = script; ctx->r[6] = 0; ctx->f[12] = 0.f; ctx->f[13] = 0.f;
    g_ours = true; if (FuncPtr f = psp_dispatch_probe_lookup(0x0882FA10u)) f(rdram, ctx); g_ours = false;
    *ctx = in; g_err.scripts++;
}
void stats(uint32_t a, const watch::Fighter& f, int hp_max) {
    const uint32_t st = r32(a + 0x52Cu); if (!ok(st)) return;
    if (hp_max > 0 && r32(st + 0xCu) != uint32_t(hp_max)) w32(st + 0xCu, uint32_t(hp_max));
    w32(st + 8u, r32(st + 0xCu) - std::min<uint32_t>(f.hp, r32(st + 0xCu)));                      // damage taken
    w32(st + 0x14u, (r32(st + 0x14u) & 0xFFFF0000u) | uint16_t(f.brv));
    wrf(st + 0x18u, f.ex * 50.f);
    if (f.assist != 255) wrf(st + 0x1Cu, f.assist * 50.f);
}
void ex_mode(uint8_t* rdram, recomp_context* ctx, uint32_t a, Puppet& p, bool want) {
    if (p.ex == want) return;
    p.ex = want;
    const recomp_context in = *ctx;
    ctx->r[4] = static_cast<int32_t>(a + EXC);
    const uint32_t state = r32(a + EXC + 4u);
    if (want && state == 0) { if (FuncPtr f = dissidia_ovl_battle_lookup(EX_ENTER)) f(rdram, ctx); }
    else if (!want && state != 0) { if (FuncPtr f = dissidia_ovl_battle_lookup(EX_LEAVE)) f(rdram, ctx); w32(a + EXC + 4u, 0u); }
    *ctx = in;
    std::fprintf(stderr, "[WATCH] tick %.0f: EX Mode %s\n", g_pos, want ? "on" : "off");
}

void fighter_update(uint8_t* rdram, recomp_context* ctx, uint32_t a, int i, const watch::Fighter& f, const watch::Fighter* next) {
    Puppet& p = g_p[i];
    ex_mode(rdram, ctx, a, p, (f.flags & watch::F_EX) != 0);
    const bool restarted = p.script == f.script && f.mtime + 8 < p.mtime;   // the same script again
    if (f.script && (r16(a + 0x180u) != f.script || restarted)) start_script(rdram, ctx, a, f.script);
    p.script = f.script; p.mtime = f.mtime;
    const float u = static_cast<float>(g_pos - std::floor(g_pos));
    float v[3] = {f.x, f.y, f.z}, want = f.mtime / 4.f;
    if (next && u > 0.f) {   // between two ticks (60 frames a second, slow motion); a jump is not smoothed
        const float dx = next->x - f.x, dy = next->y - f.y, dz = next->z - f.z;
        if (dx * dx + dy * dy + dz * dz < 25.f) { v[0] += dx * u; v[1] += dy * u; v[2] += dz * u; }
        if (next->script == f.script && next->mtime > f.mtime && next->mtime - f.mtime < 16) want += (next->mtime - f.mtime) / 4.f * u;
    }
    place(a, v); face(rdram, ctx, a, f.yaw);
    if (std::fabs(rdf(a + 0x1A8u) - want) > 0.26f) { wrf(a + 0x1A8u, want); g_err.late++; }   // this update poses the model at the motion time it finds
    g_o_update(rdram, ctx);
    const float dx = rdf(a + 0x80u) - v[0], dy = rdf(a + 0x84u) - v[1], dz = rdf(a + 0x88u) - v[2];
    g_err.pos += std::sqrt(dx * dx + dy * dy + dz * dz); g_err.mt += std::fabs(rdf(a + 0x1A8u) - want); g_err.n++;
    place(a, v); stats(a, f, g_m->hp_max[i]);
}
void update_hook(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t a = static_cast<uint32_t>(ctx->r[4]);
    const int i = puppet(a);
    if (i >= 0 && i < 2) if (const watch::Fighter* f = g_m->s.at(g_idx, i)) { fighter_update(rdram, ctx, a, i, *f, g_m->s.at(g_idx + 1, i)); return; }
    if (i >= 2) if (const watch::Ents* e = g_m->s.ents_at(uint32_t(g_pos)); e && e->assist[i - 2].on) {   // the assist: no motion time in the stream, its script plays from where it starts
        const watch::Assist& s = e->assist[i - 2]; const float v[3] = {s.x, s.y, s.z};
        if (s.script && s.script != g_p[i].script) start_script(rdram, ctx, a, s.script);
        g_p[i].script = s.script;
        place(a, v); face(rdram, ctx, a, s.yaw); g_o_update(rdram, ctx); place(a, v);
        return;
    }
    g_o_update(rdram, ctx);
}
// FUN_0882F0D4 is the one place every script start goes through (FUN_0882FA10, the state logic, a script's own follow-up)
void play_hook(uint8_t* rdram, recomp_context* ctx) { const int i = puppet(static_cast<uint32_t>(ctx->r[4]) - 0x130u); if (g_ours || i < 0 || i > 1) g_o_play(rdram, ctx); }
void state_hook(uint8_t* rdram, recomp_context* ctx) { const int i = puppet(static_cast<uint32_t>(ctx->r[4])); if (i < 0 || i > 1) g_o_state(rdram, ctx); }
void control_hook(uint8_t* rdram, recomp_context* ctx) { if (puppet(static_cast<uint32_t>(ctx->r[4])) < 0) g_o_control(rdram, ctx); }
void hit_hook(uint8_t* rdram, recomp_context* ctx) { if (puppet(static_cast<uint32_t>(ctx->r[4])) < 0) g_o_hit(rdram, ctx); }
void hook(FuncPtr& o, uint32_t at, FuncPtr h) { o = psp_dispatch_probe_lookup(at); if (o) psp_dispatch_register(at, h); else std::fprintf(stderr, "[WATCH] %08X not found\n", at); }
void hook_ovl(FuncPtr& o, uint32_t at, FuncPtr h) { o = dissidia_ovl_battle_lookup(at); if (o) psp_dispatch_register(at, h); else std::fprintf(stderr, "[WATCH] overlay %08X not found\n", at); }
// The hooks are only there while a watched battle runs: every other battle runs the original functions
bool g_leaving = false;   // the viewer left: the battle is being taken down
void hooks(bool on) {
    static bool in = false; if (in == on) return;
    in = on;
    if (on) { hook(g_o_update, UPDATE, update_hook); hook(g_o_play, SCRIPT_PLAY, play_hook); hook(g_o_state, STATE_SET, state_hook); hook_ovl(g_o_control, CONTROL, control_hook); hook_ovl(g_o_hit, TAKE_HIT, hit_hook); return; }
    for (const auto& h : {std::pair<uint32_t, FuncPtr>{UPDATE, g_o_update}, {SCRIPT_PLAY, g_o_play}, {STATE_SET, g_o_state}, {CONTROL, g_o_control}, {TAKE_HIT, g_o_hit}}) if (h.second) psp_dispatch_register(h.first, h.second);
}

// ================= the stream's events =================
void sound(uint8_t* rdram, recomp_context* ctx, const Cue& c) {
    FuncPtr f = psp_dispatch_probe_lookup(SOUND); if (!f) return;
    const recomp_context in = *ctx;
    ctx->r[4] = 1; ctx->r[5] = static_cast<int32_t>(c.cue); ctx->r[6] = c.kind; ctx->r[7] = 0;
    f(rdram, ctx); *ctx = in;
}
void events(uint8_t* rdram, recomp_context* ctx, bool quiet) {
    const auto& ev = g_m->s.events;
    static uint32_t made = 0;
    for (; g_event < ev.size() && ev[g_event].tick <= g_pos; g_event++) {
        const watch::Event& e = ev[g_event];
        if (e.type == E_BGM && e.b == 1) {
            const uint32_t id = uint32_t(e.value) & 1023u;
            if (g_bgm[0] && id != g_bgm[1]) if (FuncPtr f = psp_dispatch_probe_lookup(BGM_START)) {
                const recomp_context in = *ctx;
                ctx->r[4] = static_cast<int32_t>(g_bgm[0]); ctx->r[5] = static_cast<int32_t>(id); ctx->r[6] = static_cast<int32_t>(g_bgm[2]); ctx->r[7] = static_cast<int32_t>(g_bgm[3]);
                std::fprintf(stderr, "[WATCH] tick %.0f: music %u -> %u\n", g_pos, g_bgm[1], id);
                f(rdram, ctx); *ctx = in; g_bgm[1] = id;
            }
        }
        if (quiet) continue;
        if (e.type == E_SE || e.type == E_VOICE) g_wait.push_back({uint8_t(e.type == E_SE ? 1 : 2), uint32_t(e.value), double(e.tick)});
        if (e.type == E_HP_MOVE && e.a < 2) { g_banner = e.extra; g_banner_side = e.a; g_banner_until = now_ms() + 2500; }
    }
    // The puppets' scripts ask for their own sounds within a few ticks of the recorded ones. What has not come by then is a sound of a hit, a guard, an orb: made here.
    for (size_t i = 0; i < g_wait.size();) {
        auto h = std::find_if(g_heard.begin(), g_heard.end(), [&](const Cue& c) { return c.kind == g_wait[i].kind && c.cue == g_wait[i].cue && std::fabs(c.at - g_wait[i].at) <= 4; });
        if (h != g_heard.end()) g_heard.erase(h);
        else if (g_pos - g_wait[i].at < 3) { i++; continue; }
        else { sound(rdram, ctx, g_wait[i]); made++; }
        g_wait.erase(g_wait.begin() + static_cast<long>(i));
    }
    g_heard.erase(std::remove_if(g_heard.begin(), g_heard.end(), [](const Cue& c) { return g_pos - c.at > 8 || c.at > g_pos + 1; }), g_heard.end());
    if (env_log()) { static uint32_t next = 0; if (g_pos >= next || g_pos + 900 < next) { next = uint32_t(g_pos) + 900; std::fprintf(stderr, "[WATCH] tick %.0f: %u sounds made from the stream so far\n", g_pos, made); } }
}

// ================= the viewer =================
std::atomic<uint32_t> g_pressed{0};
constexpr float kSpeeds[] = {0.25f, 0.5f, 1.f, 2.f, 4.f};
uint32_t first_tick() { return g_m->s.ticks.empty() ? 0 : g_m->s.ticks.front().tick; }
uint32_t last_tick() { return g_m->s.ticks.empty() ? 0 : g_m->s.ticks.back().tick; }
void seek(double to) {
    g_pos = std::clamp(to, double(first_tick()), double(last_tick())); g_base = g_pos;
    const auto& ev = g_m->s.events;
    g_event = static_cast<size_t>(std::upper_bound(ev.begin(), ev.end(), g_pos, [](double v, const watch::Event& e) { return v < e.tick; }) - ev.begin());
    if (g_event) for (size_t i = g_event; i-- > 0;) if (ev[i].type == E_BGM) { g_event = i; break; }   // the track playing there (events() runs over the rest quietly)
    g_wait.clear(); g_heard.clear(); g_banner_until = 0; for (Puppet& p : g_p) { p.script = 0; p.mtime = 0; }
}
void controls() {
    const uint32_t b = g_pressed.exchange(0); if (!b) return;
    g_bar_until = now_ms() + 4000;
    if (b & B_LEFT) seek(g_pos - 150);
    if (b & B_RIGHT) seek(g_pos + 150);
    if (b & B_CROSS) g_paused = !g_paused;
    if (b & (B_UP | B_DOWN)) { int i = 0; while (i < 4 && kSpeeds[i] < g_speed) i++; g_speed = kSpeeds[std::clamp(i + ((b & B_UP) ? 1 : -1), 0, 4)]; }
    if (b & B_TRI) { g_view ^= 1; dissidia_camera_set_view_slot(g_view); }
    if (b & B_SQUARE) { psp_debug_cam_set(true); if (psp_debug_cam_frozen()) psp_debug_cam_toggle_freeze(); }
}
std::string clock_text(double ticks) { char b[24]; const int s = int(std::max(0.0, ticks) / 30); std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return b; }
bool g_bar_shown = false;
void overlay() {
    static std::string last; static int skip = 0;
    if (++skip % 6 && !g_paused) return;
    const int64_t t = now_ms();
    const bool bar = t < g_bar_until || g_paused, ban = t < g_banner_until;
    const double a = first_tick(), z = last_tick(); const float part = z > a ? float((g_pos - a) / (z - a)) : 0.f;
    char sp[16]; std::snprintf(sp, sizeof sp, "%gx", g_speed);
    std::string head = g_m->names[0] + "  vs  " + g_m->names[1], state = std::string(g_paused ? "Paused" : g_m->live && !g_m->ended ? "Live" : "Replay") + "  " + sp + "  " + clock_text(g_pos - a) + " / " + clock_text(z - a);
    const std::string banner = ban ? g_banner : std::string(); const int side = g_banner_side;
    const std::string key = (bar ? head + state : std::string()) + "|" + banner + "|" + std::to_string(side);
    if (key == last) return;
    last = key; g_bar_shown = bar || ban;
    dissidia_layer_job_post(0, [=] {
        if (!bar && banner.empty()) { ge_draw_set_game_overlay(nullptr, 0, 0); return; }
        std::lock_guard<std::recursive_mutex> hl(tagteam_hud_mutex());
        static dissidia::MenuLayer l; using C = dissidia::LayerColor;
        l.begin_raw(2);
        if (bar) {
            l.band(100.f, 24.f, 380.f, 69.f, [](float, float) { return C{14, 18, 50, 0.62f}; });
            const C w{255, 255, 255, 0.95f};
            l.text(head, true, 7.f, 240.f - l.text(head, true, 7.f, 0, 0, w, true) / 2, 33.f, w);
            l.text(state, true, 6.f, 240.f - l.text(state, true, 6.f, 0, 0, w, true) / 2, 42.f, C{190, 205, 255, 0.95f});
            l.band(112.f, 46.f, 368.f, 48.f, [&](float x, float) { return x < 112.f + 256.f * part ? C{120, 170, 255, 0.95f} : C{255, 255, 255, 0.25f}; });
            const char* const h[2] = {"Cross: pause    Left / Right: 5 s    Up / Down: speed", "Triangle: other fighter    Square: free camera    Circle: leave"};
            for (int i = 0; i < 2; i++) l.text(h[i], false, 6.f, 240.f - l.text(h[i], false, 6.f, 0, 0, w, true) / 2, 57.f + 8.f * float(i), C{220, 224, 240, 0.9f});
        }
        if (!banner.empty()) {
            const float bw = l.text(banner, true, 8.f, 0, 0, C{0, 0, 0, 0}, true), x = side == 0 ? 14.f : 466.f - bw;
            l.band(x - 8.f, 73.f, x + bw + 8.f, 86.f, [](float, float) { return C{14, 18, 50, 0.6f}; });
            l.text(banner, true, 8.f, x, 82.5f, C{255, 255, 255, 0.95f});
        }
        const auto img = l.bake(); ge_draw_set_game_overlay(img->data(), l.width(), l.height());
    });
}

// A live match: the records since the last answer, twice a second
void live_poll() {
    if (!g_m->live || g_m->ended) return;
    int st = 0, next = 0; std::vector<uint8_t> b; std::string err;
    if (http_done(st, b, err, next)) {
        if (st == 200) {
            g_live_fail = 0; g_live_from = next;
            for (size_t o = 0; o + 4 <= b.size();) { uint32_t n; std::memcpy(&n, &b[o], 4); o += 4; if (!n || n > b.size() - o) break; g_m->s.add(&b[o], n); o += n; }
            if (!g_m->s.end.empty()) g_m->ended = true;
        } else if (st == 404 || st == 410 || ++g_live_fail > 20) { g_m->ended = true; std::fprintf(stderr, "[WATCH] the live match is over (%d %s)\n", st, err.c_str()); }
    }
    if (const auto t = std::chrono::steady_clock::now(); !g_dl && t >= g_live_next) { g_live_next = t + std::chrono::milliseconds(500); http_get("/api/live/" + g_live_id + "/replay.bin?from=" + std::to_string(g_live_from)); }
}

void leave_battle() {
    g_on = false; hooks(false); g_paused = false; g_speed = 1.f; g_view = 0; dissidia_camera_set_view_slot(-1);
    if (psp_debug_cam_active()) psp_debug_cam_set(false);
    if (g_bar_shown) { g_bar_shown = false; dissidia_layer_job_post(0, [] { ge_draw_set_game_overlay(nullptr, 0, 0); }); }
}

const char* file() { static const char* e = [] { const char* v = std::getenv("PSPRECOMP_WATCH_FILE"); return v && v[0] ? v : nullptr; }(); return e; }

// ================= the start menu's screen =================
struct Item { std::string id, left, right, why; bool live = false; };
struct Screen { bool open = false; int step = 0, sel = 0, wait = 0; uint32_t prev = 0xFFFFFFFFu; std::vector<Item> items; std::string note; } g_scr;   // step: 0 live list, 1 stored list, 2 list shown, 3 the match loads
constexpr int kRows = 11;

std::string row_name(const Json& f) { const int c = f["char"].i(); return c > 33 && dissidia_roster_name(c).empty() ? "?" : dissidia_tagteam_char_name(c); }
void add_items(const std::vector<uint8_t>& body, bool live) {
    Json j; if (!Json::parse(std::string(body.begin(), body.end()), j)) { g_scr.note = "The server's answer could not be read."; return; }
    for (const Json& m : j["matches"].arr) {
        Item it; it.live = live; it.id = m["id"].s(); const Json& f = m["fighters"];
        if (it.id.empty() || it.id.find_first_not_of("0123456789abcdefr") != std::string::npos) continue;
        it.why = refuse(f);
        if (f.size() == 2) it.left = row_name(f[size_t(0)]) + " vs " + row_name(f[size_t(1)]); else it.left = m["mode_name"].s() + ", " + std::to_string(f.size()) + " fighters";
        it.right = f[size_t(0)]["name"].s() + " / " + f[f.size() > 1 ? f.size() - 1 : 0]["name"].s();
        it.right = (live ? "LIVE  " : clock_text(m["duration"].d() * 30) + "  ") + it.right.substr(0, 40);
        while (!it.right.empty() && (it.right.back() & 0xC0) == 0x80) it.right.pop_back();   // (not in the middle of a letter)
        g_scr.items.push_back(std::move(it));
    }
}

// PSPRECOMP_TEST_FAST_WATCH=<live | stored | match id>[,...] (test aid, with PSPRECOMP_TEST_FAST_BOOT=1): the start menu opens on its Communications
// list, Watch opens by itself and takes the first match of that kind; after that match is left, the next one of the list.
// "fight" = the fast start's own Quick Battle fight instead (is a normal battle still normal after a watched one?).
struct Test { std::vector<std::string> want; size_t at = 0; int wait = 0; };
Test& test() {
    static Test t = [] { Test o; const char* e = std::getenv("PSPRECOMP_TEST_FAST_WATCH"); for (std::string s = e ? e : ""; !s.empty(); ) { const size_t c = s.find(','); o.want.push_back(s.substr(0, c)); s = c == std::string::npos ? "" : s.substr(c + 1); } return o; }();
    return t;
}
bool test_choose() {   // the list is up: moves the cursor to the wanted match; true = confirm it
    Test& t = test(); if (t.at == 0 || t.at > t.want.size() || ++t.wait != 60) return false;
    const std::string& w = t.want[t.at - 1];
    for (size_t i = 0; i < g_scr.items.size(); i++) {
        const Item& it = g_scr.items[i];
        if (w == "live" ? it.live : w == "stored" ? !it.live : it.id == w) { g_scr.sel = int(i); std::fprintf(stderr, "[WATCH] test: match %s chosen (%zu listed)\n", it.id.c_str(), g_scr.items.size()); return true; }
    }
    std::fprintf(stderr, "[WATCH] test: no match '%s' in the list (%zu listed)\n", w.c_str(), g_scr.items.size()); return false;
}
}  // namespace

// ---- API ----
bool dissidia_watch_test_on() { return !test().want.empty(); }
bool dissidia_watch_test_open() { Test& t = test(); if (t.at >= t.want.size() || g_on || g_starting) return false; if (++t.wait < 30) return false; t.wait = 0; t.at++; return true; }
bool dissidia_watch_test_fight() { const Test& t = test(); return t.at && t.at <= t.want.size() && t.want[t.at - 1] == "fight"; }
bool dissidia_watch_file_on() { return file() != nullptr; }
bool dissidia_watch_active() { return g_on || g_starting; }
bool dissidia_watch_frozen() { return g_on && g_paused; }
void dissidia_watch_note_sound(uint32_t kind, uint32_t cue) { if (g_on && g_heard.size() < 256) g_heard.push_back({uint8_t(kind), cue, g_pos}); }
void dissidia_watch_note_bgm(uint32_t a0, uint32_t id, uint32_t a2, uint32_t a3) { g_bgm[0] = a0; g_bgm[1] = id; g_bgm[2] = a2; g_bgm[3] = a3; }

uint32_t dissidia_watch_pad(uint32_t raw) {
    static uint32_t prev = 0;
    if (g_starting && g_ram && r32(0x089DD4C0u) == 1) {                 // the VS page waits for Cross: nobody plays, so it goes on by itself
        static uint32_t polls = 0; const uint32_t m = r32(BS_PTR);
        prev = raw; return ok(m) && r32(m + 0x48u) < 2u && ++polls % 12 < 3 ? B_CROSS : 0u;
    }
    if (!g_on) { prev = raw; return raw; }
    g_pressed.fetch_or(raw & ~prev & (B_LEFT | B_RIGHT | B_UP | B_DOWN | B_CROSS | B_TRI | B_SQUARE | B_CIRCLE | B_START)); prev = raw;
    return 0u;   // (Start would open the replay editor's menu: camera data, "Save data")
}

void dissidia_watch_open() { g_scr = Screen{}; g_scr.open = true; g_dl.reset(); if (!http_get("/api/live")) { g_scr.step = 2; g_scr.note = "No spectator server is set (Settings > Network)."; } }
bool dissidia_watch_screen_active() { return g_scr.open; }

int dissidia_watch_screen_frame(uint8_t* rdram, recomp_context* ctx) {
    g_ram = rdram;
    Screen& s = g_scr;
    const uint32_t raw = dissidia_tagteam_raw_pad(), pressed = raw & ~s.prev; s.prev = raw;
    int st = 0, next = 0; std::vector<uint8_t> b; std::string err;
    if (s.step != 2 && http_done(st, b, err, next)) {
        if (s.step == 0 || s.step == 1) {
            if (st == 200) add_items(b, s.step == 0); else s.note = err.empty() ? "The spectator server answered " + std::to_string(st) + "." : "No answer from the spectator server: " + err;
            if (s.step == 0) { s.step = 1; http_get("/api/matches?limit=100"); } else s.step = 2;
        } else {
            auto m = std::make_unique<Match>(); const Item& it = s.items[size_t(s.sel)];
            std::string why = st == 200 && load_records(*m, b) ? read_info(*m) : "The match could not be loaded.";
            if (why.empty() && m->s.ticks.empty()) why = "The match has not started yet.";
            if (!why.empty()) { s.note = why; s.step = 2; }
            else { m->live = it.live; m->ended = !it.live; g_live_id = it.id; g_live_from = next; g_live_fail = 0; g_m = std::move(m); s.open = false; dissidia_menu_style_clear(); return 1; }
        }
    }
    const int n = int(s.items.size());
    if (s.step == 2 || s.step == 1) {
        if (n && (pressed & (B_UP | B_DOWN | B_L | B_R))) { s.sel = (pressed & B_UP) ? (s.sel + n - 1) % n : (pressed & B_DOWN) ? (s.sel + 1) % n : std::clamp(s.sel + ((pressed & B_R) ? kRows : -kRows), 0, n - 1); s.note.clear(); dissidia_menu_play_se(rdram, ctx, 1); }
        if (s.step == 2 && n && ((pressed & B_CROSS) || test_choose())) {
            const Item& it = s.items[size_t(s.sel)];
            if (!it.why.empty()) { s.note = it.why; dissidia_menu_play_se(rdram, ctx, 4); }
            else if (http_get(it.live ? "/api/live/" + it.id + "/replay.bin?from=0" : "/api/matches/" + it.id + "/replay.bin")) { s.step = 3; s.note.clear(); dissidia_menu_play_se(rdram, ctx, 1); }
        }
    }
    if (pressed & B_CIRCLE) {
        dissidia_menu_play_se(rdram, ctx, 2); g_dl.reset();
        if (s.step == 3) s.step = 2; else { s.open = false; dissidia_menu_style_clear(); return 2; }
    }
    std::vector<std::pair<std::string, std::string>> rows; const int top = std::clamp(s.sel - kRows / 2, 0, std::max(0, n - kRows));
    for (int i = top; i < std::min(n, top + kRows); i++) rows.push_back({s.items[size_t(i)].left, s.items[size_t(i)].right});
    const std::string help = !s.note.empty() ? s.note : s.step == 3 ? "Loading the match ..." : s.step < 2 ? "Asking the spectator server ..." : n ? s.items[size_t(s.sel)].why : "No matches yet.";
    dissidia_menu_style_list("WATCH", n ? "Matches  (" + std::to_string(s.sel + 1) + " / " + std::to_string(n) + ")" : "Matches", rows, s.sel - top, help, "Up/Down: match   L/R: page   Cross: watch   Circle: back");
    return 0;
}

// FUN_0888A8C8, how a replay battle (mode 9) is left: it opens the replay editor on its save list. A watched match goes back to the start menu, with the list it was
// chosen from open (0x09B6D830: list, row, launch code, "list open"; docs/battle-engine/main-menu.md).
static FuncPtr g_o_leave = nullptr; static bool g_watched = false;
// The save data in memory (save root 0x08BAED38 + 0xF08, docs/research/vcking101/roster-and-save.md): a battle's end pays out PP and counts records. A watched
// match is nobody's battle, so what it changed there is put back before the menu (and its autosave) comes up.
constexpr uint32_t SAVE_AT = 0x08BAED38u + 0xF08u, SAVE_LEN = 0x3ECC8u;
static std::vector<uint8_t> g_save;
static void save_restore() {
    if (g_save.size() != SAVE_LEN) return;
    uint8_t* now = g_ram + psp_off(SAVE_AT); uint32_t n = 0, first = 0;
    for (uint32_t i = 0; i < SAVE_LEN; i++) if (now[i] != g_save[i] && !n++) first = i;
    if (n) gw_memcpy(g_ram, now, g_save.data(), SAVE_LEN);
    std::fprintf(stderr, "[WATCH] save data in memory put back: %u byte(s) differed, the first at +0x%X\n", n, first);
    g_save.clear();
}
static void leave_hook(uint8_t* rdram, recomp_context* ctx) {
    FuncPtr f = g_watched ? psp_dispatch_probe_lookup(0x089E0BDCu) : nullptr;
    if (!f) { g_o_leave(rdram, ctx); return; }
    g_watched = false; g_ram = rdram; save_restore();
    w32(0x09B6D830u, 2u); w32(0x09B6D834u, 0u); w32(0x09B6D838u, 0xFFFFFFFFu); w32(0x09B6D83Cu, 1u);
    const recomp_context save = *ctx; ctx->r[4] = static_cast<int32_t>(r32(0x089E75C4u)); ctx->r[5] = 0;
    f(rdram, ctx); *ctx = save;
    std::fprintf(stderr, "[WATCH] back to the start menu\n");
}

bool dissidia_watch_launch(uint8_t* rdram, recomp_context* ctx) {
    g_ram = rdram;
    if (file() && !g_m) {
        std::ifstream in(file(), std::ios::binary); const std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto m = std::make_unique<Match>();
        std::string why = load_records(*m, b) && !m->s.ticks.empty() ? read_info(*m) : "damaged or no recording";
        if (!why.empty()) { std::fprintf(stderr, "[WATCH] FAILED: %s: %s\n", file(), why.c_str()); return false; }
        m->ended = true; g_m = std::move(m);
    }
    std::vector<uint8_t> rec;
    if (!g_m || !make_record(rdram, ctx, *g_m, rec) || !dissidia_replay_play_record(rdram, ctx, rec.data())) { std::fprintf(stderr, "[WATCH] FAILED: the battle could not be made\n"); g_m.reset(); return false; }
    g_starting = g_watched = true;
    { const uint8_t* at = rdram + psp_off(SAVE_AT); g_save.assign(at, at + SAVE_LEN); }
    if (!g_o_leave && (g_o_leave = psp_dispatch_probe_lookup(0x0888A8C8u))) psp_dispatch_register(0x0888A8C8u, leave_hook);
    std::fprintf(stderr, "[WATCH] %s match: chars %d and %d, costumes %d and %d, stage %d, %zu ticks, %zu events\n", g_m->live ? "live" : "stored", g_m->chars[0], g_m->chars[1], g_m->costumes[0], g_m->costumes[1], g_m->stage, g_m->s.ticks.size(), g_m->s.events.size());
    return true;
}

void dissidia_watch_frame(uint8_t* rdram, recomp_context* ctx) {
    if (!g_starting && !g_on) return;
    g_ram = rdram;
    const uint32_t bs = r32(BS_PTR);
    const bool battle = ok(bs) && r32(0x089DD4C0u) == 1;                              // the battle overlay
    if (g_on && !battle) { std::fprintf(stderr, "[WATCH] left at tick %.0f\n", g_pos); leave_battle(); g_starting = false; g_m.reset(); g_dl.reset(); dissidia_replay_stop(); return; }
    if (g_m) live_poll();
    if (!battle) return;
    const bool fight = r32(bs + 0x48u) == 3 && ok(r32(bs + 56u)) && ok(r32(bs + 60u));
    uint32_t counter = 0; bool pads = false; dissidia_replay_progress(&counter, &pads);
    if (!g_on) {
        if (!fight) return;
        for (uint32_t i = 0; i < 2; i++) { g_p[i] = Puppet{}; g_p[i].actor = r32(bs + 56u + 4u * i); g_p[2 + i] = Puppet{}; g_p[2 + i].actor = ok(r32(g_p[i].actor + 0x1108u)) ? r32(g_p[i].actor + 0x1108u) : 0u; }
        if (!g_scratch) g_scratch = psp_kmem_bump_alloc_named(16, "WATCH_VEC");
        g_on = true; g_starting = g_leaving = false; g_counter = counter; g_pressed = 0; g_bar_until = now_ms() + 6000;
        static const char* from = std::getenv("PSPRECOMP_WATCH_FROM");   // test aid: a stored match starts at this tick
        seek(g_m->live ? double(last_tick()) - 30 : from ? std::atof(from) : 0);
        g_idx = std::max(0, g_m->s.find(uint32_t(g_pos)));
        hooks(true);
        std::fprintf(stderr, "[WATCH] puppets %08X %08X, assists %08X %08X, from tick %.0f\n", g_p[0].actor, g_p[1].actor, g_p[2].actor, g_p[3].actor, g_pos);
        return;
    }
    {   // Circle / Start leaves; the end of the fight is left after its VICTORY, before the rewards. FUN_0888A8EC = "Return to Creation" in the replay editor's menu
        static int64_t over = 0; const uint32_t ph = r32(bs + 0x48u), b = g_pressed.load();
        if (ph != 4u) over = 0; else if (!over) over = now_ms();
        const bool go = ph == 3u ? (b & (B_CIRCLE | B_START)) != 0 : ph == 4u && ((b & (B_CIRCLE | B_START | B_CROSS)) || now_ms() - over > 7000);
        if (go && !g_leaving) {
            g_leaving = true; g_paused = false;
            const recomp_context save = *ctx;
            if (FuncPtr f = psp_dispatch_probe_lookup(0x0888A8ECu)) f(rdram, ctx);
            *ctx = save; std::fprintf(stderr, "[WATCH] leaving at tick %.0f (phase %u)\n", g_pos, ph);
        }
        if (g_leaving) return;
    }
    if (!fight) { if (g_bar_shown && r32(bs + 0x48u) > 3u) { g_bar_shown = false; g_bar_until = g_banner_until = 0; dissidia_layer_job_post(0, [] { ge_draw_set_game_overlay(nullptr, 0, 0); }); } return; }   // the result
    controls();
    const double before = g_pos;
    if (!g_paused) {
        // the replay mode counts one frame per 30 Hz step; a frame drawn between two steps shows the time between two ticks
        const uint32_t d = counter - g_counter; g_counter = counter;
        if (d && d < 100) { g_base += d * double(g_speed); g_pos = g_base; } else g_pos = g_base + 0.5 * g_speed;
        if (g_base > last_tick()) g_base = last_tick();   // the end, or a live stream that has not got further yet
        if (g_pos > last_tick()) g_pos = last_tick();
    } else g_counter = counter;
    g_idx = std::max(0, g_m->s.find(uint32_t(g_pos)));
    events(rdram, ctx, g_speed > 2.f || g_pos - before > 30);
    if (const watch::Ents* e = g_m->s.ents_at(uint32_t(g_pos))) if (const uint32_t b = r32(STAGE_BRV); ok(b)) w32(b + 8u, e->stage_brv);
    overlay();
    if (env_log() && g_err.n >= 600) {
        std::fprintf(stderr, "[WATCH] tick %.0f: %.3f m and %.2f motion ticks off before the correction, %u scripts started, %u motion jumps\n", g_pos, g_err.pos / g_err.n, g_err.mt / g_err.n, g_err.scripts, g_err.late);
        g_err = Err{};
    }
}
