// games/dissidia/runtime/replay_play.cpp: plays one of the game's own Battle Replay saves with no menu walk
// (docs/battle-replay.md; tools/replay_convert.py drives it).
//
//   PSPRECOMP_REPLAY_PLAY=<save folder>   the title's way out starts this replay instead of the start menu (needs PSPRECOMP_TEST_FAST_BOOT=1)
//   PSPRECOMP_REPLAY_QUIT=1               leave the process once the fight is over and the recording is closed
//   PSPRECOMP_REPLAY_FF=<x>               fast-forward at x times real time while it plays (0 = as fast as frames render)
//
// REPLAY.BIN decrypts to a 232 byte header and the 48568 byte record that the replay list hands to FUN_08889BAC. The
// list app leaves with bs_set_mode(9), FUN_08889BAC(bs, record, 0), FUN_08889808(bs) (ovl_menu FUN_08A40C98); the same
// three calls are made here.
#include "psp_game_module.h"
#include "psp_env_hot.h"
#include "psp_memory.h"
#include "hle/psp_hle.h"
#include "psp_runtime.h"
#include "recomp.h"
#include "replay_play.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

void psp_display_fast_forward(int64_t ms, int factor);                                                    // hle/psp_hle_display.cpp
bool psp_savedata_read_secure(const std::string& dir, const char* file, const uint8_t key[16], std::vector<uint8_t>& out, std::string& detail, std::string& err);   // hle/psp_hle_utility.cpp

namespace {

constexpr uint32_t BS_PTR = 0x089D6A10u, HEAP_PTR = 0x089D5E98u;
constexpr uint32_t KEY = 0x089CB708u;                          // the replay slot's own save key (save descriptor +11156, FUN_088B0AF8); not the game data's
constexpr size_t HEAD = 232, REC = 48568;                      // the file's own header, the record behind it
constexpr uint32_t O_RUNS = 8936, RUN_STRIDE = 16200, O_COUNT = 41336, O_FRAMES = 48556, MAX_RUNS = 5400;
constexpr uint32_t O_LEFT = 48596, O_NEXT = 48604, O_POS = 48612;   // the player's own words behind the record

uint8_t* g_ram = nullptr;
std::vector<uint8_t> g_file;
DissidiaReplay g_info;
bool g_started = false;

uint32_t r32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + psp_off(a), 4); return v; }
uint32_t le32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
bool ok(uint32_t a) { return psp_guest_user_ok(a); }

bool guest(uint8_t* rdram, recomp_context* ctx, uint32_t fn, std::initializer_list<uint32_t> a) {
    FuncPtr f = psp_dispatch_probe_lookup(fn);
    if (!f) { std::fprintf(stderr, "[REPLAY] %08X not found\n", fn); return false; }
    int r = 4;
    for (uint32_t v : a) ctx->r[r++] = static_cast<int32_t>(v);
    f(rdram, ctx);
    return true;
}

// The record's own sizes, from its run-length pads (docs/battle-replay.md)
bool inspect(const uint8_t* rec) {
    g_info.frames = le32(rec + O_FRAMES);
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t n = le32(rec + O_COUNT + 4 * p);
        if (n > MAX_RUNS) return false;
        g_info.runs[p] = n; g_info.pad_frames[p] = 0;
        for (uint32_t i = 0; i < n; i++) g_info.pad_frames[p] += rec[O_RUNS + RUN_STRIDE * p + 3 * i + 2];
    }
    // FNV-1a over the record: the replay's identity, the same for every copy of the save
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < REC; i++) { h ^= rec[i]; h *= 0x100000001b3ull; }
    g_info.hash = h;
    return g_info.runs[0] && g_info.runs[1];
}
}  // namespace

bool dissidia_roster_mod_char(int char_id);         // roster.cpp
uint64_t dissidia_net_added_off();                 // net_packs.cpp
void dissidia_replay_walk_load(const char* dir);   // replay_walk.cpp
bool dissidia_replay_on() { static const bool on = [] { const char* e = std::getenv("PSPRECOMP_REPLAY_PLAY"); return e && e[0]; }(); return on; }
const DissidiaReplay* dissidia_replay_info() { return g_started && dissidia_replay_on() ? &g_info : nullptr; }

// The first added fighter of a record (either side, or an assist) that this install has not, 0 = all are here
int dissidia_replay_missing(const uint8_t* rec) {
    for (uint32_t s = 0; s < 2; s++) for (uint32_t o : {0x1058u, 0x105Au}) {
        const int c = rec[4 + 0x1060 * s + o];
        if (c > 33 && (!dissidia_roster_mod_char(c) || (c < 64 && (dissidia_net_added_off() >> c & 1u)))) return c;
    }
    return 0;
}

// tagteam_menu.cpp sm_push_hook, in place of the start menu's push (menu overlay loaded, the game's save loaded: its key is known)
bool dissidia_replay_launch(uint8_t* rdram, recomp_context* ctx) {
    g_ram = rdram;
    const char* dir = std::getenv("PSPRECOMP_REPLAY_PLAY");
    std::string err;
    if (!psp_savedata_read_secure(dir, "REPLAY.BIN", g_ram + psp_off(KEY), g_file, g_info.detail, err)) { std::fprintf(stderr, "[REPLAY] FAILED: %s: %s\n", dir, err.c_str()); return false; }
    if (g_file.size() < HEAD + REC || !inspect(g_file.data() + HEAD)) { std::fprintf(stderr, "[REPLAY] FAILED: %s: not a Battle Replay (%zu bytes)\n", dir, g_file.size()); return false; }
    std::string d = g_info.detail; for (char& c : d) if (c == '\n' || c == '\r') c = ' ';
    std::fprintf(stderr, "[REPLAY] playing %s: '%s' id %016llx, %u frames\n", dir, d.c_str(), static_cast<unsigned long long>(g_info.hash), g_info.frames);
    dissidia_replay_walk_load(dir);   // WALK.BIN, the angles the fighters walked at (docs/replay-fidelity.md)
    return dissidia_replay_play_record(rdram, ctx, g_file.data() + HEAD);
}

bool dissidia_replay_play_record(uint8_t* rdram, recomp_context* ctx, const uint8_t* rec) {
    g_ram = rdram;
    if (!inspect(rec)) return false;
    if (const int c = dissidia_replay_missing(rec)) { std::fprintf(stderr, "[REPLAY] FAILED: fighter %d of this replay is not installed\n", c); return false; }
    const recomp_context save = *ctx;
    const uint32_t bs = r32(BS_PTR), heap = r32(HEAP_PTR);
    if (!ok(bs) || !ok(heap)) return false;
    if (!guest(rdram, ctx, 0x0885C6CCu, {heap, uint32_t(REC), 0, 0, 1, 0})) { *ctx = save; return false; }
    const uint32_t buf = static_cast<uint32_t>(ctx->r[2]);
    if (!ok(buf)) { *ctx = save; std::fprintf(stderr, "[REPLAY] FAILED: no memory for the record\n"); return false; }
    std::memcpy(g_ram + psp_off(buf), rec, REC);
    guest(rdram, ctx, 0x0888964Cu, {bs, 9, 0, 0, 0});
    guest(rdram, ctx, 0x08889BACu, {bs, buf, 0});
    guest(rdram, ctx, 0x0885C538u, {heap, buf, 0});   // (the record was copied into the stage object)
    guest(rdram, ctx, 0x08889808u, {bs});
    *ctx = save;
    g_started = true;
    std::fprintf(stderr, "[REPLAY] record %016llx: %u frames, pad runs %u / %u%s\n", static_cast<unsigned long long>(g_info.hash), g_info.frames,
                 g_info.runs[0], g_info.runs[1], g_info.runs[0] >= MAX_RUNS || g_info.runs[1] >= MAX_RUNS ? " (the recorder was full: the replay stops early)" : "");
    return true;
}
void dissidia_replay_stop() { g_started = false; }

// How far playback has got: frames played, and whether every recorded pad run was used up
bool dissidia_replay_progress(uint32_t* pos, bool* pads_done) {
    if (!g_started) return false;
    const uint32_t bs = r32(BS_PTR); if (!ok(bs)) return false;
    const uint32_t st = r32(bs + 1992u); if (!ok(st)) return false;
    *pos = r32(st + O_POS);
    *pads_done = true;
    for (uint32_t p = 0; p < 2; p++) if (r32(st + O_NEXT + 4 * p) < g_info.runs[p] || r32(st + O_LEFT + 4 * p) > 0) *pads_done = false;
    return true;
}

static uint32_t g_result_frames = 0;
bool dissidia_replay_result() { return g_result_frames > 90; }

void dissidia_replay_frame() {   // every frame, game thread (spectate.cpp)
    if (!g_started) return;
    static const char* ff = std::getenv("PSPRECOMP_REPLAY_FF");
    if (ff) psp_display_fast_forward(5000, std::atoi(ff));
    if (!dissidia_replay_on()) return;
    static uint32_t max_pos = 0; static bool said = false;
    const uint32_t scene = r32(BS_PTR);
    if (ok(scene) && r32(scene + 0x48u) >= 4) g_result_frames++;   // bs+0x48, the fight phase: 4 = result (docs/battle-engine/scene.md)
    uint32_t pos = 0; bool done = false;
    if (!dissidia_replay_progress(&pos, &done)) return;
    if (pos > max_pos) max_pos = pos;
    static auto t_log = std::chrono::steady_clock::now(); static uint32_t p_log = 0;   // a line every 5 s: how far, how fast
    if (const auto t = std::chrono::steady_clock::now(); t - t_log >= std::chrono::seconds(5)) {
        const uint32_t bs = r32(BS_PTR);
        std::fprintf(stderr, "[REPLAY] frame %u of %u, %.1fx, phase %u\n", pos, g_info.frames, (pos >= p_log ? pos - p_log : 0) / 30.0 / std::chrono::duration<double>(t - t_log).count(), r32(bs + 0x48u));
        t_log = t; p_log = pos;
    }
    if (done && !said && pos) { said = true; std::fprintf(stderr, "[REPLAY] recorded pads used up at frame %u of %u\n", pos, g_info.frames); }
}
