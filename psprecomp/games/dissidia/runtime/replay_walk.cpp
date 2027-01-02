// games/dissidia/runtime/replay_walk.cpp: Battle Replays that play back as recorded with analogue walking on
// (docs/replay-fidelity.md).
//
// The game's record holds the buttons and the stick's 8 directions, not its angle, so a fight walked with input.cpp's
// full-angle movement drifts apart from its replay within seconds. The heading of every walked frame is kept here while
// the game records, indexed by the recorder's own frame count (a rollback that simulates a frame again overwrites it),
// written as WALK.BIN next to REPLAY.BIN when the game saves the replay, and handed back to the walk on playback.
//
// A battle with more than two fighters has no room in the record at all: the result screen's "save replay" is refused for it
// the way the game refuses a record that ran full.
//
//   PSPRECOMP_REPLAY_WALK=0         neither kept nor used (the behaviour before this file)
//   PSPRECOMP_REPLAY_TAG_SAVE=1     a tag team battle's replay may be saved all the same (it will not play back as recorded)
//   PSPRECOMP_REPLAY_WALK_OUT=<f>   test aid: WALK.BIN of the running recording, rewritten every recorded frame
#include "psp_env_hot.h"
#include "psp_game_module.h"
#include "psp_memory.h"
#include "hle/psp_hle.h"
#include "psp_runtime.h"
#include "recomp.h"
#include "replay_play.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

extern void (*g_psp_savedata_hook)(uint8_t* rdram, uint32_t param, uint32_t mode, bool after, int32_t& result);   // hle/psp_hle_utility.cpp
std::string psp_savedata_request_dir(uint8_t* rdram, uint32_t param, uint32_t mode);
bool psp_no_save();
void psp_net_notice(const char* key, int min_interval_s, const char* fmt, ...);   // hle/psp_hle_adhoc.cpp
int dissidia_tagteam_fighters(uint32_t* out, int max);   // tagteam.cpp

namespace {
constexpr uint32_t BS_PTR = 0x089D6A10u;
constexpr uint32_t RECORD = 0x088CA680u, START_REPLAY = 0x08889BACu, CAN_SAVE = 0x088CA528u;
constexpr uint32_t MAGIC = 0x20081106u, HEAD = 232, REC = 48568;
constexpr uint32_t O_RUNS = 8936, RUN_STRIDE = 16200, O_COUNT = 41336, MAX_RUNS = 5400;
constexpr uint32_t O_FRAMES = 48556, O_STATE = 48568, O_POS = 48612;   // the stage object: record, then the recorder / player's words
constexpr uint32_t MAX_FRAMES = 5400u * 255u;
constexpr char kFile[] = "WALK.BIN", kMagic[8] = {'D', 'S', 'P', 'W', 'A', 'L', 'K', '1'};

struct Step { float x = 0.f, y = 0.f; uint32_t kind = 0; };   // kind: 0 = the game's own 8 ways, 1 = local stick, 2 = lock-step heading
using Walk = std::vector<Step>;                               // [2 * frame + side]
struct Entry { uint32_t at; uint32_t kind; float x, y; };     // at = 2 * frame + side; the file's entry
static_assert(sizeof(Entry) == 16, "WALK.BIN entry");

uint8_t* g_ram = nullptr;
bool g_on = false, g_tag = false;             // g_tag: more than two fighters were seen in this recording
Walk g_rec;                                   // of the running or last recording
Walk g_play; bool g_playing = false;          // of the replay that was started last
std::map<uint64_t, Walk> g_loaded;            // read from save folders, by pads hash
FuncPtr g_orig_record = nullptr, g_orig_start = nullptr, g_orig_can = nullptr;
void (*g_prev_save_hook)(uint8_t*, uint32_t, uint32_t, bool, int32_t&) = nullptr;

uint32_t r32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + psp_off(a), 4); return v; }
bool ok(uint32_t a) { return psp_guest_user_ok(a); }
uint32_t le32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint32_t stage() { const uint32_t bs = r32(BS_PTR); if (!ok(bs)) return 0; const uint32_t st = r32(bs + 1992u); return ok(st) ? st : 0; }

// FNV-1a over the run counts and the runs in use: the setup block and the camera entries may change when a replay is saved again
bool pads_hash(const uint8_t* rec, uint64_t* out) {
    if (le32(rec) != MAGIC) return false;
    uint64_t h = 0xcbf29ce484222325ull;
    auto add = [&](const uint8_t* p, size_t n) { for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x100000001b3ull; } };
    for (uint32_t s = 0; s < 2; s++) {
        const uint32_t n = le32(rec + O_COUNT + 4 * s);
        if (!n || n > MAX_RUNS) return false;
        add(rec + O_COUNT + 4 * s, 4); add(rec + O_RUNS + RUN_STRIDE * s, 3 * n);
    }
    *out = h; return true;
}

// WALK.BIN, little endian: magic, u64 pads hash, u32 frames, u32 entries, entries
bool write_walk(const std::string& path, const Walk& w, uint64_t hash) {
    std::vector<Entry> e;
    for (size_t i = 0; i < w.size(); i++) if (w[i].kind) e.push_back({static_cast<uint32_t>(i), w[i].kind, w[i].x, w[i].y});
    const uint32_t n[2] = {static_cast<uint32_t>(w.size() / 2), static_cast<uint32_t>(e.size())};
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return false;
    bool good = std::fwrite(kMagic, 8, 1, f) == 1 && std::fwrite(&hash, 8, 1, f) == 1 && std::fwrite(n, 8, 1, f) == 1;
    if (good && !e.empty()) good = std::fwrite(e.data(), sizeof(Entry), e.size(), f) == e.size();
    return std::fclose(f) == 0 && good;
}
bool read_walk(const std::string& path, Walk* w, uint64_t* hash) {
    FILE* f = std::fopen(path.c_str(), "rb"); if (!f) return false;
    char m[8]; uint32_t n[2] = {0, 0};
    bool good = std::fread(m, 8, 1, f) == 1 && !std::memcmp(m, kMagic, 8) && std::fread(hash, 8, 1, f) == 1 && std::fread(n, 8, 1, f) == 1
                && n[0] <= MAX_FRAMES && n[1] <= 2 * n[0];
    if (good) {
        w->assign(2 * static_cast<size_t>(n[0]), Step{});
        for (uint32_t i = 0; i < n[1] && good; i++) {
            Entry e; good = std::fread(&e, sizeof e, 1, f) == 1 && e.at < w->size() && (e.kind == 1 || e.kind == 2)
                            && e.x >= -1.01f && e.x <= 1.01f && e.y >= -1.01f && e.y <= 1.01f;   // (also refuses NaN)
            if (good) (*w)[e.at] = {e.x, e.y, e.kind};
        }
    }
    std::fclose(f);
    if (!good) std::fprintf(stderr, "[REPLAYWALK] %s is damaged: not used\n", path.c_str());
    return good;
}
bool any_step(const Walk& w) { for (const Step& s : w) if (s.kind) return true; return false; }

// The live record belongs to g_rec only once its runs are closed; a save and "play again" both come after that.
const Walk* find_walk(uint64_t hash) {
    if (const uint32_t st = stage()) {   // (a playing record is in the same place: then its own walk is the right one)
        uint64_t h = 0;
        if (pads_hash(g_ram + psp_off(st), &h) && h == hash) { if (g_playing) return &g_play; if (!g_rec.empty()) return &g_rec; }
    }
    const auto it = g_loaded.find(hash);
    return it == g_loaded.end() ? nullptr : &it->second;
}

void record_hook(uint8_t* rdram, recomp_context* ctx) {
    g_orig_record(rdram, ctx);
    const uint32_t st = stage(); if (!st || r32(st + O_STATE) != 1u) return;
    const uint32_t f = r32(st + O_FRAMES); if (f > MAX_FRAMES) return;
    if (f <= 1) { g_tag = false; g_playing = false; }
    g_rec.resize(2 * static_cast<size_t>(f)); g_rec.resize(2 * static_cast<size_t>(f) + 2);   // this frame starts empty, later ones (before a rollback) go
    uint32_t who[8]; if (!g_tag && dissidia_tagteam_fighters(who, 8) > 2) g_tag = true;
    static const char* out = std::getenv("PSPRECOMP_REPLAY_WALK_OUT");
    if (out && out[0]) write_walk(out, g_rec, 0);
}

void start_hook(uint8_t* rdram, recomp_context* ctx) {   // FUN_08889BAC(bs, record, flag)
    const uint32_t rec = static_cast<uint32_t>(ctx->r[5]);
    uint64_t h = 0; Walk w;
    if (ok(rec) && ok(rec + REC - 1) && pads_hash(g_ram + psp_off(rec), &h)) if (const Walk* p = find_walk(h)) w = *p;
    g_orig_start(rdram, ctx);
    g_play.swap(w); g_playing = true;
    std::fprintf(stderr, "[REPLAYWALK] replay started, pads %016llx: %s\n", static_cast<unsigned long long>(h),
                 g_play.empty() ? "no walk data (8-way walking)" : "with its walk data");
}

void can_save_hook(uint8_t* rdram, recomp_context* ctx) {
    g_orig_can(rdram, ctx);
    static const bool allow = ENV_HOT("PSPRECOMP_REPLAY_TAG_SAVE") && ENV_HOT("PSPRECOMP_REPLAY_TAG_SAVE")[0] == '1';
    if (!g_tag || g_playing || allow || !ctx->r[2]) return;
    ctx->r[2] = 0;
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "[REPLAYWALK] more than two fighters: this battle's replay cannot be saved\n"); }
}

void save_hook(uint8_t* ram, uint32_t param, uint32_t mode, bool after, int32_t& result) {
    if (g_prev_save_hook) g_prev_save_hook(ram, param, mode, after, result);
    if (!after || result != 0 || !ram) return;
    const bool saving = mode == 1u || mode == 3u || mode == 5u, loading = mode == 0u || mode == 2u || mode == 4u || mode == 15u || mode == 16u;
    if (!saving && !loading) return;
    if (std::strncmp(reinterpret_cast<const char*>(ram + psp_off(param + 0x64u)), "REPLAY.BIN", 13) != 0) return;
    uint32_t buf, sz; std::memcpy(&buf, ram + psp_off(param + 0x74u), 4); std::memcpy(&sz, ram + psp_off(param + 0x7Cu), 4);
    if (sz < HEAD + REC || !ok(buf) || !ok(buf + HEAD + REC - 1)) return;
    if (loading) if (const int c = dissidia_replay_missing(ram + psp_off(buf + HEAD))) {   // the game would wait for that fighter's files for ever: for it, a save that did not load
        std::fprintf(stderr, "[REPLAY] refused: fighter %d of this replay is not installed\n", c);
        psp_net_notice("replay_missing", 5, "This replay has a fighter you don't have installed. It can't be played.");
        result = static_cast<int32_t>(0x80110306u);   // SCE_UTILITY_SAVEDATA_ERROR_LOAD_DATA_BROKEN
        return;
    }
    uint64_t h = 0; if (!pads_hash(ram + psp_off(buf + HEAD), &h)) return;
    const std::string dir = psp_savedata_request_dir(ram, param, mode); if (dir.empty()) return;
    const std::string path = dir + "/" + kFile;
    if (loading) {
        Walk w; uint64_t fh = 0;
        if (read_walk(path, &w, &fh)) { if (fh == h) g_loaded[h] = std::move(w); else std::fprintf(stderr, "[REPLAYWALK] %s belongs to another replay: not used\n", path.c_str()); }
        return;
    }
    if (psp_no_save()) return;
    const Walk* w = find_walk(h);
    if (!w || !any_step(*w)) { std::remove(path.c_str()); return; }   // a replay without analogue steps over one that had them
    const Walk keep = *w;
    std::fprintf(stderr, "[REPLAYWALK] %s %s\n", write_walk(path, keep, h) ? "saved" : "!!! could not write", path.c_str());
    g_loaded[h] = keep;
}

// Which side's pad this is and which frame the game is at; false when neither recording nor playing
bool where(uint32_t pad, uint32_t want_state, size_t* at) {
    if (!g_on) return false;
    const uint32_t st = stage(); if (!st || r32(st + O_STATE) != want_state || r32(st) != MAGIC) return false;
    const uint32_t bs = r32(BS_PTR);
    for (uint32_t s = 0; s < 2; s++) {
        const uint32_t f = r32(bs + 56u + 4u * s);
        if (!ok(f) || r32(f + 1440u) != pad) continue;
        *at = 2 * static_cast<size_t>(r32(st + (want_state == 1u ? O_FRAMES : O_POS))) + s; return true;
    }
    return false;
}
}  // namespace

// input.cpp walk_input_hook: the heading a walk takes while the game records ...
void dissidia_replay_walk_put(uint32_t pad, float x, float y, bool sync) {
    size_t at; if (!where(pad, 1u, &at) || at >= g_rec.size()) return;
    g_rec[at] = {x, y, sync ? 2u : 1u};
}
// ... and the one it took then, while a replay plays
bool dissidia_replay_walk_get(uint32_t pad, float* x, float* y, bool* sync) {
    size_t at; if (!g_playing || g_play.empty() || !where(pad, 2u, &at) || at >= g_play.size() || !g_play[at].kind) return false;
    *x = g_play[at].x; *y = g_play[at].y; *sync = g_play[at].kind == 2u; return true;
}
// For a replay that is read from its folder without the game's load dialog
void dissidia_replay_walk_load(const char* dir) {
    if (!g_on || !dir) return;
    Walk w; uint64_t h = 0; if (read_walk(std::string(dir) + "/" + kFile, &w, &h)) g_loaded[h] = std::move(w);
}

void dissidia_replay_walk_install(uint8_t* rdram) {   // hooks_main.cpp, after dissidia_saveguard_init
    g_ram = rdram;
    const char* e = ENV_HOT("PSPRECOMP_REPLAY_WALK"); g_on = !(e && e[0] == '0');
    g_orig_record = psp_dispatch_probe_lookup(RECORD); g_orig_start = psp_dispatch_probe_lookup(START_REPLAY); g_orig_can = psp_dispatch_probe_lookup(CAN_SAVE);
    if (!g_orig_record || !g_orig_start || !g_orig_can) { g_on = false; std::fprintf(stderr, "[REPLAYWALK] hooks NOT installed\n"); return; }
    psp_dispatch_register(RECORD, record_hook); psp_dispatch_register(CAN_SAVE, can_save_hook);
    if (!g_on) return;
    psp_dispatch_register(START_REPLAY, start_hook);
    g_prev_save_hook = g_psp_savedata_hook; g_psp_savedata_hook = save_hook;
}
