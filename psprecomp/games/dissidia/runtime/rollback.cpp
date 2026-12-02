// games/dissidia/runtime/rollback.cpp - GGPO-style rollback netcode for online 1-on-1 battles (PSPRECOMP_ROLLBACK=1).
// See docs/multiplayer.md "Rollback".
//
// PSPRECOMP_ROLLBACK_PROBE=1 (diagnostic): per frame of the game's frame loop (FUN_088EC010), which guest memory changed outside
// and inside the loop, as 4 KB pages / bytes, and which 64 KB blocks keep changing.
#include "psp_game_module.h"
#include "psp_runtime.h"
#include "hle/psp_hle.h"
#include "recomp.h"
#include "psp_ge_draw.h"

#include <algorithm>
#include <atomic>
#include <thread>
#include <functional>
#if defined(__GLIBC__) || defined(__APPLE__)   // backtraces for the watchdog (not on Android API < 33 or Windows)
#define PSPRECOMP_HAVE_BACKTRACE 1
#endif
#ifdef PSPRECOMP_HAVE_BACKTRACE
#include <csignal>
#include <execinfo.h>
#include <pthread.h>
#include <unistd.h>
#endif
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <array>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <vector>

bool dissidia_fight_logic_frame();   // framerate.cpp
bool dissidia_fight_on();
bool dissidia_comm_rs_take(uint32_t* id);                      // comm_battle.cpp: resync (the second fighter's request, once)
bool dissidia_comm_rs_host();
void dissidia_comm_rs_request(uint32_t frame);
void dissidia_comm_rs_send(const uint8_t* data, size_t len);
bool dissidia_comm_rs_poll(std::vector<uint8_t>* out);
void dissidia_comm_rs_finish(uint32_t frame, bool ok);
extern std::atomic<uint64_t> g_psp_io_activity;   // hle/psp_hle_io.cpp
extern std::atomic<uint64_t> g_psp_io_game_activity;
extern std::atomic<size_t> g_psp_io_game_tid;
void psp_io_take_game_ranges(std::vector<std::pair<uint32_t, uint32_t>>* out);
bool dissidia_comm_rb_pads_changed(bool clear);
bool dissidia_comm_rb_mode();                                  // comm_battle.cpp
uint32_t dissidia_comm_rb_frame();
bool dissidia_comm_rb_take(uint32_t* from);
void dissidia_comm_rb_resim_pre(uint32_t frame);
void dissidia_comm_rb_resim_post(uint32_t frame);
void dissidia_comm_rb_stats(uint64_t* rollbacks, uint64_t* frames, uint64_t* predicted);
// The tag team's N-stream provider (tagteam_net.cpp); the engine below talks to one provider at a time (the pad link's or this one).
bool dissidia_ttrb_mode();
uint32_t dissidia_ttrb_frame();
bool dissidia_ttrb_take(uint32_t* from);
bool dissidia_ttrb_pads_changed(bool clear);
void dissidia_ttrb_resim_begin();
void dissidia_ttrb_resim_pre(recomp_context* ctx, uint32_t frame);
void dissidia_ttrb_resim_post(uint32_t frame);
void dissidia_ttrb_resim_end();
void dissidia_ttrb_stats(uint64_t* rollbacks, uint64_t* frames, uint64_t* predicted);
bool dissidia_ttrb_rs_take(uint32_t* id);            // a non-host's pending request (once)
bool dissidia_ttrb_rs_host();
void dissidia_ttrb_rs_request(uint32_t frame);
void dissidia_ttrb_rs_send(const uint8_t* to, const uint8_t* data, size_t len);   // to = nullptr: the host (every other player; only the host answers)
bool dissidia_ttrb_rs_poll(std::vector<uint8_t>* out, uint8_t from[6]);
void dissidia_ttrb_rs_finish(uint32_t frame, bool ok);
uint32_t dissidia_ttrb_sig();                                  // tag team host-side state that changes at discrete events (extras, KO flow, call-ins)
void dissidia_ttrb_host_save(std::vector<uint8_t>* out);       // host-side scalars the tag machinery advances per frame (restored for a re-simulated frame)
void dissidia_ttrb_host_load(const std::vector<uint8_t>& in);
int dissidia_state_values(uint32_t* v, int max);   // netplay.cpp
const char* dissidia_state_name(int i);
int dissidia_state_max();

extern std::atomic<uint32_t> g_ge_restore_epoch;   // psp_render_queue.cpp
extern std::atomic<bool> g_ge_resim;
int render_queue_wait_caught_up(int timeout_ms);
void psp_ge_take_list_ranges(std::vector<std::pair<uint32_t, uint32_t>>* out);   // psp_render_queue.cpp: memory the GE read display-list commands from   // runtime: every queued GE list is finished or stalled at its stall address

namespace {

constexpr uint32_t RUNNER = 0x0888245Cu;      // the task-list runner FUN_0888245C(list, mask, value)
constexpr uint32_t ROOT_LIST = 0x08C13B40u;   // the root list: one pass per game frame (timers, net, pad, scene, frame end)
constexpr uint32_t RAM_LO = 0x00800000u, RAM_HI = 0x04000000u;   // offsets of the guest user RAM that is scanned (0x08800000 .. 0x0C000000)
constexpr uint32_t PAGE = 4096;

uint8_t* g_ram = nullptr;
uint32_t r32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + (a & 0x07FFFFFFu), 4); return v; }
void w32(uint32_t a, uint32_t v) { std::memcpy(g_ram + (a & 0x07FFFFFFu), &v, 4); }
FuncPtr g_orig_pump = nullptr;
int g_probe = 0;
std::vector<uint8_t> g_shadow;

double now_ms() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Diff { uint32_t pages = 0; uint64_t bytes = 0; };

// Compare the live RAM with the shadow; update the shadow. Fills per-64KB-block change counts.
std::map<uint32_t, uint32_t>* g_words = nullptr;   // when set: every changed word (4 B) address counted
Diff scan(std::map<uint32_t, uint32_t>* blocks, std::map<uint32_t, uint64_t>* bytes_by_block) {
    Diff d;
    for (uint32_t off = RAM_LO; off < RAM_HI; off += PAGE) {
        const uint8_t* a = g_ram + off;
        uint8_t* b = g_shadow.data() + (off - RAM_LO);
        if (std::memcmp(a, b, PAGE) == 0) continue;
        d.pages++;
        uint32_t nb = 0;
        for (uint32_t i = 0; i < PAGE; i += 8) {
            uint64_t x, y;
            std::memcpy(&x, a + i, 8); std::memcpy(&y, b + i, 8);
            if (x != y) { uint64_t m = x ^ y; for (int k = 0; k < 8; k++) nb += ((m >> (8 * k)) & 0xFF) != 0; }
        }
        d.bytes += nb;
        if (g_words) for (uint32_t i = 0; i < PAGE; i += 4) if (std::memcmp(a + i, b + i, 4)) (*g_words)[0x08000000u + off + i]++;
        if (blocks) (*blocks)[off >> 16]++;
        if (bytes_by_block) (*bytes_by_block)[off >> 16] += nb;
        std::memcpy(b, a, PAGE);
    }
    return d;
}

struct Acc { uint64_t frames = 0, pages = 0, bytes = 0, maxpages = 0, maxbytes = 0; double ms = 0; };
void add(Acc& a, const Diff& d, double ms) {
    a.frames++; a.pages += d.pages; a.bytes += d.bytes; a.maxpages = std::max<uint64_t>(a.maxpages, d.pages); a.maxbytes = std::max<uint64_t>(a.maxbytes, d.bytes); a.ms += ms;
}
void print(const char* what, const Acc& a) {
    if (!a.frames) return;
    std::fprintf(stderr, "[RBPROBE] %-7s frames %llu: pages avg %.1f max %llu, bytes avg %.0f max %llu, scan %.2f ms\n", what, (unsigned long long)a.frames,
                 (double)a.pages / a.frames, (unsigned long long)a.maxpages, (double)a.bytes / a.frames, (unsigned long long)a.maxbytes, a.ms / a.frames);
}

void pump_probe(uint8_t* rdram, recomp_context* ctx) {
    if (static_cast<uint32_t>(ctx->r[4]) != ROOT_LIST || ctx->r[5] != 1 || ctx->r[6] != 1) { g_orig_pump(rdram, ctx); return; }
    static Acc outside, inside_logic, inside_drawn;
    static std::map<uint32_t, uint32_t> blk_out, blk_in;
    static std::map<uint32_t, uint64_t> by_out, by_in;
    static uint64_t n = 0, started = 0;
    static std::map<uint32_t, uint32_t> words_out;
    if (!dissidia_fight_on()) { static uint64_t idle = 0; if (++idle % 600 == 0) std::fprintf(stderr, "[RBPROBE] idle pump %llu\n", (unsigned long long)idle); g_orig_pump(rdram, ctx); started = 0; return; }
    const bool logic = dissidia_fight_logic_frame();
    if (g_shadow.empty()) { g_shadow.assign(RAM_HI - RAM_LO, 0); }
    double t = now_ms();
    if (!started) { scan(nullptr, nullptr); started = 1; blk_out.clear(); blk_in.clear(); by_out.clear(); by_in.clear(); outside = inside_logic = inside_drawn = Acc{}; n = 0; }
    else { g_words = &words_out; Diff d = scan(&blk_out, &by_out); g_words = nullptr; add(outside, d, now_ms() - t); }
    g_orig_pump(rdram, ctx);
    t = now_ms();
    Diff d = scan(logic ? &blk_in : nullptr, logic ? &by_in : nullptr);
    add(logic ? inside_logic : inside_drawn, d, now_ms() - t);
    if (++n % 150 == 0) {
        print("outside", outside); print("in-logic", inside_logic); print("in-drawn", inside_drawn);
        std::fprintf(stderr, "[RBPROBE] blocks (64 KB) changed: inside logic frames / outside, [addr count avg_bytes]\n");
        for (auto& [b, c] : blk_in) std::fprintf(stderr, "[RBPROBE]   in  %08X x%u (%.0f B/frame)\n", 0x08000000u + (b << 16), c, (double)by_in[b] / std::max<uint64_t>(1, inside_logic.frames));
        for (auto& [b, c] : blk_out) std::fprintf(stderr, "[RBPROBE]   out %08X x%u (%.0f B/frame)\n", 0x08000000u + (b << 16), c, (double)by_out[b] / std::max<uint64_t>(1, outside.frames));
        { std::vector<std::pair<uint32_t, uint32_t>> v(words_out.begin(), words_out.end()); std::sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.second > y.second; }); for (size_t i = 0; i < v.size() && i < 40; i++) std::fprintf(stderr, "[RBPROBE]   outword %08X x%u\n", v[i].first, v[i].second); std::fprintf(stderr, "[RBPROBE]   outside distinct words %zu\n", v.size()); words_out.clear(); }
        outside = inside_logic = inside_drawn = Acc{}; blk_in.clear(); blk_out.clear(); by_in.clear(); by_out.clear();
    }
}


// ---- probe 3: is a re-simulation of a root pass deterministic? ----
// Full copies of the tracked regions at the start of every logic pass; every PSPRECOMP_ROLLBACK_PROBE_EVERY passes the last D passes are
// run again from the copy (pad input unchanged, no input from outside) and the fighters' state values and the memory are compared with
// what the real passes left.
constexpr uint32_t R_LO[2] = {0x00800000u, 0x04800000u}, R_HI[2] = {0x03E00000u, 0x08000000u};   // user RAM and the high RAM (model pool, sound heap); not the stacks, not VRAM
struct Snap { uint64_t frame = 0; std::vector<uint8_t> mem; std::vector<uint32_t> vals; std::vector<uint8_t> stack; uint32_t sp = 0; };
constexpr uint32_t STACK_WIN = 0x8000;
constexpr int RING = 6;
Snap g_ring[RING];
std::vector<uint32_t> g_after[RING];   // state values after the pass of ring slot
bool g_resim = false;
uint64_t g_cnt = 0;
std::vector<uint32_t> g_excl = {0x08883EE8u, 0x08875540u};
std::vector<uint32_t> g_only;   // PSPRECOMP_ROLLBACK_ONLY=<fn>,...: bisect: only these root tasks run in a resim

void copy_regions(std::vector<uint8_t>& m) {
    size_t n = 0; for (int r = 0; r < 2; r++) n += R_HI[r] - R_LO[r];
    m.resize(n); size_t at = 0;
    for (int r = 0; r < 2; r++) { std::memcpy(m.data() + at, g_ram + R_LO[r], R_HI[r] - R_LO[r]); at += R_HI[r] - R_LO[r]; }
}
void put_regions(const std::vector<uint8_t>& m) {
    size_t at = 0;
    for (int r = 0; r < 2; r++) { std::memcpy(g_ram + R_LO[r], m.data() + at, R_HI[r] - R_LO[r]); at += R_HI[r] - R_LO[r]; }
}
std::vector<uint32_t> state_vals() { std::vector<uint32_t> v(dissidia_state_max()); int n = dissidia_state_values(v.data(), (int)v.size()); v.resize(n); return v; }

// Report where the live memory differs from `m`.
void diff_report(const char* what, const std::vector<uint8_t>& m) {
    size_t at = 0; uint64_t total = 0; std::map<uint32_t, uint64_t> blk; std::vector<std::pair<uint64_t, uint32_t>> runs;
    for (int r = 0; r < 2; r++) {
        const uint32_t n = R_HI[r] - R_LO[r];
        for (uint32_t o = 0; o < n;) {
            if (g_ram[R_LO[r] + o] == m[at + o]) { o++; continue; }
            uint32_t b = o, last = o;
            for (; o < n && o - last < 16; o++) if (g_ram[R_LO[r] + o] != m[at + o]) last = o;
            uint32_t cnt = 0; for (uint32_t k = b; k <= last; k++) cnt += g_ram[R_LO[r] + k] != m[at + k];
            total += cnt; blk[(R_LO[r] + b) >> 16] += cnt; runs.push_back({cnt, 0x08000000u + R_LO[r] + b});
            o = last + 1;
        }
        at += n;
    }
    std::fprintf(stderr, "[RBPROBE] %s: %llu bytes differ in %zu runs\n", what, (unsigned long long)total, runs.size());
    for (auto& [b, c] : blk) std::fprintf(stderr, "[RBPROBE]   block %08X: %llu bytes\n", 0x08000000u + (b << 16), (unsigned long long)c);
    std::sort(runs.begin(), runs.end(), [](auto& x, auto& y) { return x.first > y.first; });
    for (size_t i = 0; i < runs.size() && i < 25; i++) std::fprintf(stderr, "[RBPROBE]   run %08X (%llu B)\n", runs[i].second, (unsigned long long)runs[i].first);
}
int vals_diff(const char* what, const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    int bad = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); i++) if (a[i] != b[i]) { if (bad++ < 6) std::fprintf(stderr, "[RBPROBE]   %s: %s %08X vs %08X\n", what, dissidia_state_name((int)i), a[i], b[i]); }
    return bad;
}

void run_root(uint8_t* rdram, recomp_context* ctx, bool filtered) {
    recomp_context saved = *ctx;
    std::vector<std::pair<uint32_t, uint32_t>> flags;
    if (filtered) {
        uint32_t t = r32(ROOT_LIST + 4u);
        for (int i = 0; i < 100 && t >= 0x08800000u && t < 0x0A000000u; i++, t = r32(t + 52u))
            { bool x = false; for (uint32_t f : g_excl) x |= r32(t) == f; if (!g_only.empty()) { x = true; for (uint32_t f : g_only) if (r32(t) == f) x = false; } if (x) { flags.push_back({t, r32(t + 40u)}); w32(t + 40u, 0u); } }
    }
    g_orig_pump(rdram, ctx);
    // A skipped task's flag word was zeroed for this pass; a task that did run (the scene) may have set it meanwhile (enabling or disabling another task):
    // that is kept, only our own zero is put back (PSPRECOMP_ROLLBACK_FLAGS_OLD=1: always the saved value).
    static const bool flags_old = std::getenv("PSPRECOMP_ROLLBACK_FLAGS_OLD") != nullptr;
    static const bool flog = std::getenv("PSPRECOMP_ROLLBACK_FLAGLOG") != nullptr;
    for (auto& f : flags) {
        const uint32_t now = r32(f.first + 40u);
        if (now != 0u && flog) { static int n = 0; if (n++ < 40) std::fprintf(stderr, "[ROLLBACK] task %08X: flag word set to %08X during a re-simulated pass (was %08X)\n", r32(f.first), now, f.second); }
        if (flags_old || now == 0u) w32(f.first + 40u, f.second);
    }
    *ctx = saved;
}

void probe3(uint8_t* rdram, recomp_context* ctx) {
    static const int depth = std::getenv("PSPRECOMP_ROLLBACK_PROBE_DEPTH") ? std::atoi(std::getenv("PSPRECOMP_ROLLBACK_PROBE_DEPTH")) : 4;
    static const int every = std::getenv("PSPRECOMP_ROLLBACK_PROBE_EVERY") ? std::atoi(std::getenv("PSPRECOMP_ROLLBACK_PROBE_EVERY")) : 60;
    static bool once = [] { if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_EXCL")) { g_excl.clear(); for (const char* q = e; *q;) { g_excl.push_back((uint32_t)std::strtoul(q, nullptr, 16)); const char* c = std::strchr(q, ','); if (!c) break; q = c + 1; } } return true; }();
    (void)once;
    static bool once2 = [] { if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_ONLY")) { for (const char* q = e; *q;) { g_only.push_back((uint32_t)std::strtoul(q, nullptr, 16)); const char* c = std::strchr(q, ','); if (!c) break; q = c + 1; } } return true; }();
    (void)once2;
    static std::vector<uint32_t> only2 = [] { std::vector<uint32_t> v; if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_ONLY2")) for (const char* q = e; *q;) { v.push_back((uint32_t)std::strtoul(q, nullptr, 16)); const char* c = std::strchr(q, ','); if (!c) break; q = c + 1; } return v; }();
    if (g_resim && !only2.empty() && ctx->r[5] == 1 && ctx->r[6] == 1 && static_cast<uint32_t>(ctx->r[4]) != ROOT_LIST) {
        const uint32_t list = static_cast<uint32_t>(ctx->r[4]);
        bool scene = false; uint32_t t = r32(list + 4u);
        for (int i = 0; i < 100 && t >= 0x08800000u && t < 0x0A000000u; i++, t = r32(t + 52u)) if (r32(t) == 0x08841798u) scene = true;
        if (scene) {
            std::vector<std::pair<uint32_t, uint32_t>> fl; t = r32(list + 4u);
            for (int i = 0; i < 100 && t >= 0x08800000u && t < 0x0A000000u; i++, t = r32(t + 52u)) { bool keep = false; for (uint32_t f : only2) keep |= r32(t) == f; if (!keep) { fl.push_back({t, r32(t + 40u)}); w32(t + 40u, 0u); } }
            g_orig_pump(rdram, ctx);
            for (auto& f : fl) w32(f.first + 40u, f.second);
            return;
        }
    }
    if (static_cast<uint32_t>(ctx->r[4]) != ROOT_LIST || ctx->r[5] != 1 || ctx->r[6] != 1 || g_resim || !dissidia_fight_logic_frame()) { g_orig_pump(rdram, ctx); return; }
    const uint64_t n = ++g_cnt;
    static std::vector<uint8_t> outer;   // PSPRECOMP_ROLLBACK_OUTER=1: which memory outside the tracked regions a real pass writes
    static const bool outer_on = std::getenv("PSPRECOMP_ROLLBACK_OUTER") != nullptr;
    auto outer_cmp = [&](bool report) {
        const uint32_t segs[3][2] = {{0x00000000u, 0x00800000u}, {0x03E00000u, 0x08000000u}, {0, 0}};
        if (outer.empty()) outer.assign(0x08000000u, 0);
        std::map<uint32_t, uint32_t> blk; uint64_t tot = 0;
        for (int i = 0; i < 2; i++) for (uint32_t o = segs[i][0]; o < segs[i][1]; o += 8) { if (std::memcmp(g_ram + o, outer.data() + o, 8)) { blk[o >> 12] += 8; tot += 8; std::memcpy(outer.data() + o, g_ram + o, 8); } }
        if (report && tot) { std::fprintf(stderr, "[RBPROBE] outer: %llu bytes changed in the pass:", (unsigned long long)tot); int k = 0; for (auto& [b, c] : blk) if (k++ < 12) std::fprintf(stderr, " %08X(%u)", (b << 12) + 0x08000000u, c); std::fprintf(stderr, "\n"); }
    };
    if (outer_on) outer_cmp(false);
    Snap& s = g_ring[n % RING];
    s.frame = n; copy_regions(s.mem); s.vals = state_vals();
    s.sp = static_cast<uint32_t>(ctx->r[29]) & 0x07FFFFFFu; s.stack.assign(g_ram + s.sp - STACK_WIN, g_ram + s.sp);
    run_root(rdram, ctx, false);
    if (outer_on && n % 30 == 0) outer_cmp(true);
    g_after[n % RING] = state_vals();
    if (n < 200 || n % every != 0) return;
    // the test: rewind to the start of pass n-depth+1, run depth passes again
    std::vector<uint8_t> now; copy_regions(now);
    const std::vector<uint32_t> vnow = g_after[n % RING];
    const uint64_t first = n - depth + 1;
    if (g_ring[first % RING].frame != first) return;
    g_resim = true;
    put_regions(g_ring[first % RING].mem);
    static const bool use_stack = !std::getenv("PSPRECOMP_ROLLBACK_NOSTACK");
    if (use_stack) std::memcpy(g_ram + g_ring[first % RING].sp - STACK_WIN, g_ring[first % RING].stack.data(), STACK_WIN);
    int bad = 0;
    const double t0 = now_ms();
    for (uint64_t k = first; k <= n; k++) {
        run_root(rdram, ctx, true);
        std::vector<uint32_t> v = state_vals();
        char w[48]; std::snprintf(w, sizeof w, "pass %llu", (unsigned long long)k);
        bad += vals_diff(w, v, g_after[k % RING]);
    }
    const double ms = now_ms() - t0;
    {   // a second resim from the same copy: do two resims agree with each other?
        std::vector<uint32_t> r1 = state_vals();
        std::vector<uint8_t> m1; copy_regions(m1);
        put_regions(g_ring[first % RING].mem);
        if (use_stack) std::memcpy(g_ram + g_ring[first % RING].sp - STACK_WIN, g_ring[first % RING].stack.data(), STACK_WIN);
        diff_report("sanity: restored vs copy", g_ring[first % RING].mem);
        for (uint64_t k = first; k <= n; k++) run_root(rdram, ctx, true);
        std::vector<uint32_t> r2 = state_vals();
        diff_report("resim2 memory vs resim1 memory", m1);
        std::fprintf(stderr, "[RBPROBE] second resim vs first resim: %d value(s) differ\n", vals_diff("resim2", r2, r1));
    }
    g_resim = false;
    std::fprintf(stderr, "[RBPROBE] resim of %d passes at %llu: %d state value(s) differ, %.2f ms (%.2f ms/pass)\n", depth, (unsigned long long)n, bad, ms, ms / depth);
    {   const uint32_t timer = r32(0x089D69E0u);
        float a, b, c; uint32_t x, y, z; std::memcpy(&x, &g_ring[first % RING].mem[0x089D5EACu - 0x08000000u - R_LO[0]], 4); std::memcpy(&y, &now[0x089D5EACu - 0x08000000u - R_LO[0]], 4); z = r32(0x089D5EACu);
        std::memcpy(&a, &x, 4); std::memcpy(&b, &y, 4); std::memcpy(&c, &z, 4);
        std::fprintf(stderr, "[RBPROBE] global step before %.3f real-after %.3f resim-after %.3f; timer %08X +0x18 live %08X\n", a, b, c, timer, r32(timer + 0x18u)); }
    diff_report("memory after resim vs after real pass", now);
    {   // the fighter structs word by word: before the pass / after the real pass / after the resim
        const uint32_t battle = r32(0x089D6A10u);
        for (int f = 0; f < 2; f++) {
            const uint32_t a = r32(battle + 56 + 4 * f) & 0x07FFFFFFu; int shown = 0;
            const std::vector<uint8_t>& pre = g_ring[first % RING].mem;
            for (uint32_t o = 0; o < 0x1100 && shown < 30; o += 4) {
                uint32_t x, y, z; const size_t idx = a - R_LO[0] + o;
                std::memcpy(&x, &pre[idx], 4); std::memcpy(&y, &now[idx], 4); std::memcpy(&z, g_ram + a + o, 4);
                if (y != z) { shown++; std::fprintf(stderr, "[RBPROBE]   fighter%d +%03X: before %08X real %08X resim %08X\n", f, o, x, y, z); }
            }
        }
    }
    put_regions(now);   // go on with the real state
}


// ======================================================================================================================
// The rollback engine (PSPRECOMP_ROLLBACK=1, a 1-on-1 fight on the pad link, comm_battle.cpp).
//
// One game frame is one pass of the root task list (FUN_0888245C(0x08C13B40, 1, 1)), run by the main thread; probe 3 showed that
// re-running a pass from a restored copy of guest RAM reproduces the fighters exactly (no other state matters: the game keeps
// nothing in host memory that the passes read, as long as the high RAM (model pool: skeleton poses) is part of the copy).
// A re-simulation runs only the tasks that matter (pad update 08872F08, the scene 08865278, the global step 08864DD8; the
// frame end, the net task and the rest are left out).
//
// Memory is tracked as differences: a shadow copy of the RAM is compared against the live RAM once per gameplay frame (hot 4 KB
// pages every time, the others in a rotating slice) and the 64-byte lines that changed are logged as an undo record (their old
// bytes). Rolling back N frames applies the newest N undo records backwards; nothing but changed lines is ever stored. Lines
// that other threads write (audio streaming, loading) are found in the first frames, while the battle still runs in lock step,
// by comparing the RAM between two passes (nothing of the game thread runs there), and are never restored.
// ======================================================================================================================

// PSPRECOMP_ROLLBACK_WATCHDOG=1 (diagnostic, where backtraces exist): if the game thread does not enter a root pass for 3 s while a rollback battle runs, log where it is.
std::atomic<uint64_t> g_heartbeat{0};
std::atomic<int> g_phase{0};
#ifdef PSPRECOMP_HAVE_BACKTRACE
pthread_t g_main_thread;
void wd_signal(int) { void* a[40]; const int n = backtrace(a, 40); const char m[] = "[WATCHDOG] main thread backtrace:\n"; (void)!write(2, m, sizeof m - 1); backtrace_symbols_fd(a, n, 2); }
void wd_start() {
    static bool started = false;
    if (started || !std::getenv("PSPRECOMP_ROLLBACK_WATCHDOG")) return;
    started = true;
    g_main_thread = pthread_self();
    std::signal(SIGUSR2, wd_signal);
    std::thread([] {
        uint64_t last = 0; int stuck = 0;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            const uint64_t h = g_heartbeat.load();
            if (h == last && h) { if (++stuck == 3) { std::fprintf(stderr, "[WATCHDOG] no root pass for 3 s, phase %d\n", g_phase.load()); pthread_kill(g_main_thread, SIGUSR2); } }
            else stuck = 0;
            last = h;
        }
    }).detach();
}
#else
void wd_start() {}
#endif

// ---- the provider the engine runs on: the pad link (1-on-1) or the tag team's lock-step (N streams) ----
bool P_tt() { return dissidia_ttrb_mode(); }
bool P_mode() { return dissidia_comm_rb_mode() || dissidia_ttrb_mode(); }
uint32_t P_frame() { return P_tt() ? dissidia_ttrb_frame() : dissidia_comm_rb_frame(); }
bool P_take(uint32_t* f) { return P_tt() ? dissidia_ttrb_take(f) : dissidia_comm_rb_take(f); }
bool P_pads_changed(bool c) { return P_tt() ? dissidia_ttrb_pads_changed(c) : dissidia_comm_rb_pads_changed(c); }
void P_resim_begin() { if (P_tt()) dissidia_ttrb_resim_begin(); }
void P_resim_end() { if (P_tt()) dissidia_ttrb_resim_end(); }
void P_resim_pre(recomp_context* ctx, uint32_t f) { if (P_tt()) dissidia_ttrb_resim_pre(ctx, f); else dissidia_comm_rb_resim_pre(f); }
void P_resim_post(uint32_t f) { if (P_tt()) dissidia_ttrb_resim_post(f); else dissidia_comm_rb_resim_post(f); }
void P_stats(uint64_t* a, uint64_t* b, uint64_t* c) { if (P_tt()) dissidia_ttrb_stats(a, b, c); else dissidia_comm_rb_stats(a, b, c); }
bool P_rs_take(uint32_t* f) { return P_tt() ? dissidia_ttrb_rs_take(f) : dissidia_comm_rs_take(f); }
bool P_rs_host() { return P_tt() ? dissidia_ttrb_rs_host() : dissidia_comm_rs_host(); }
void P_rs_request(uint32_t f) { if (P_tt()) dissidia_ttrb_rs_request(f); else dissidia_comm_rs_request(f); }
void P_rs_send(const uint8_t* to, const uint8_t* d, size_t n) { if (P_tt()) dissidia_ttrb_rs_send(to, d, n); else dissidia_comm_rs_send(d, n); }
bool P_rs_poll(std::vector<uint8_t>* out, uint8_t from[6]) { if (P_tt()) return dissidia_ttrb_rs_poll(out, from); std::memset(from, 0, 6); return dissidia_comm_rs_poll(out); }
void P_rs_finish(uint32_t f, bool ok) { if (P_tt()) dissidia_ttrb_rs_finish(f, ok); else dissidia_comm_rs_finish(f, ok); }
uint32_t P_sig() { return P_tt() ? dissidia_ttrb_sig() : 0u; }
void P_host_save(std::vector<uint8_t>* o) { if (P_tt()) dissidia_ttrb_host_save(o); else o->clear(); }
void P_host_load(const std::vector<uint8_t>& i) { if (P_tt()) dissidia_ttrb_host_load(i); }

namespace rb {

constexpr uint32_t LINE = 64, PAGE_SHIFT = 12;
constexpr uint32_t OFF_SPAN = 0x08000000u;
constexpr uint32_t WARM_DEFAULT = 60;       // gameplay frames in lock step while the shared (foreign) lines are learned (2 s; PSPRECOMP_ROLLBACK_WARM)
constexpr double ACTIVE_MS = 2.0, FAR_MS = 0.4, LEARN_SCAN_MS = 3.0;   // time budgets per frame: the non-hot pages of active blocks / the rest of memory / any page while learning (PSPRECOMP_ROLLBACK_SCAN_MS scales them)
constexpr uint32_t OUTSIDE_MIN = 6;        // a line written between passes in this many learning frames and never inside one belongs to another thread
constexpr uint32_t MAX_REC = 96;           // frames of undo kept (3 s: a resync over a slow path rewinds to a check some seconds old)
constexpr uint32_t T_RESIM[3] = {0x08872F08u, 0x08865278u, 0x08864DD8u};

constexpr uint32_t NOISE_FLAG = 0x80000000u;
std::vector<uint64_t> noise;   // lines that differ between the two copies by design (camera, HUD, pointers): left out of a repair
bool noise_bit(uint32_t line) { return !noise.empty() && (noise[line >> 6] >> (line & 63) & 1); }
void set_noise(uint32_t line) { if (noise.empty()) noise.assign(OFF_SPAN / LINE / 64, 0); noise[line >> 6] |= 1ull << (line & 63); }
bool eligible(uint32_t page) { const uint32_t off = page << PAGE_SHIFT; return (off >= 0x00800000u && off < 0x03E00000u) || (off >= 0x04800000u && off < 0x06780000u); }   // user RAM and the model pool (high RAM below the sound heap: the sound thread shares that)

struct Undo { std::vector<std::pair<uint32_t, uint32_t>> r; std::vector<uint8_t> b; };   // (offset, length) and the old bytes
struct Rec { uint32_t frame = 0; Undo u; uint32_t hash = 0; bool done = false; std::vector<uint32_t> vals; uint32_t sig = 0; std::vector<uint8_t> host; };   // sig: host-side event signature after the pass; host: host-side scalars at its start

uint8_t* shadow = nullptr;
std::vector<uint64_t> foreign;             // one bit per 64-byte line: written by others (only outside the passes)
std::vector<uint8_t> outside_cnt;          // (learning) in how many passes' gaps a line changed
std::vector<uint64_t> inside_bits;         // (learning) lines the game thread's passes wrote
std::vector<uint32_t> elig;                // eligible pages
std::vector<uint8_t> is_hot;
std::vector<uint16_t> blk_hot;             // hot pages per 64 KB block
std::vector<uint32_t> hot;
uint32_t cold_cursor = 0;
uint32_t slice_active = 2048, slice_far = 256, slice_learn = 3072;   // pages looked at per frame (from the measured memcmp speed of this device, see calibrate())
uint32_t act_cursor = 0;
std::vector<uint32_t> active_np;           // eligible pages in 64 KB blocks that hold a hot page (when the block got its first one)
std::vector<uint8_t> in_active;
bool far_found = false;                    // a page of a block without hot pages changed (just now)
std::deque<Rec> recs;
bool tracking = false, learning = false, drawn_since = false;
uint64_t last_io = 0;
int trace_left = 0;
std::vector<uint32_t> g_end_vals; uint32_t g_end_frame = 0; double g_end_ms = 0; bool g_wait_end = false; const bool g_between_on = std::getenv("PSPRECOMP_ROLLBACK_WAITDIFF") != nullptr;
uint32_t barrier = 0, forced_for = 0xFFFFFFFFu;
uint32_t noise_at[2] = {0, 0};
uint32_t logic_passes = 0, warm_frames = WARM_DEFAULT;
bool g_resim_on = false;
bool g_in_root = false;

// statistics
struct Stats {
    uint64_t frames = 0, undo_n = 0, undo_bytes = 0, undo_lines = 0, late = 0, scan_us = 0, scan_n = 0;
    uint64_t rollbacks = 0, resim_frames = 0, resim_us = 0, restore_us = 0, max_depth = 0, no_rec = 0;
    uint64_t far_barriers = 0, new_hot_active = 0, new_hot_cold = 0;   // pages that became hot: in a 64 KB block that already had a hot page / in a block that had none
    uint64_t ge_wait_us = 0, ge_waits = 0, kept_lines = 0, undone_lines = 0;
    uint64_t hist[10] = {}, barriers = 0, crossed = 0, resyncs = 0, rs_lines = 0, rs_diff_lines = 0, rs_applied = 0;
} st;

uint32_t force_every() { static const uint32_t e = [] { const char* v = std::getenv("PSPRECOMP_ROLLBACK_FORCE"); return v ? static_cast<uint32_t>(std::atoi(v)) : 0u; }(); return e; }   // test: roll back 4 frames every N frames with unchanged pads
bool log_on() { static const bool on = std::getenv("PSPRECOMP_ROLLBACK_LOG") != nullptr; return on; }
bool is_foreign(uint32_t line) { return foreign[line >> 6] >> (line & 63) & 1; }
void set_foreign(uint32_t line) { foreign[line >> 6] |= 1ull << (line & 63); }

void init_tracker() {
    shadow = static_cast<uint8_t*>(std::calloc(OFF_SPAN, 1));
    foreign.assign(OFF_SPAN / LINE / 64, 0);
    // The display object FUN_0899FBE4 swaps every frame (0x09AF67E8: +44 / +48 the draw and the shown frame buffer): presentation state, never put back. An undo of it
    // (the swaps of the drawn-only passes since the rollback point are an odd or even number) made the next frame draw into the frame buffer that is on show: one frame
    // without fighters and HUD, in 105 of 107 repeated buffer addresses and 40 % of all rollbacks (measured 2 Dec). PSPRECOMP_ROLLBACK_DISPLAY_FOREIGN=0: undone as before.
    if (!(std::getenv("PSPRECOMP_ROLLBACK_DISPLAY_FOREIGN") && std::getenv("PSPRECOMP_ROLLBACK_DISPLAY_FOREIGN")[0] == '0'))
        for (uint32_t a = 0x09AF67C0u; a < 0x09AF6840u; a += LINE) set_foreign((a & 0x07FFFFFFu) / LINE);
    inside_bits.assign(OFF_SPAN / LINE / 64, 0);
    outside_cnt.assign(OFF_SPAN / LINE, 0);
    is_hot.assign(OFF_SPAN >> PAGE_SHIFT, 0);
    blk_hot.assign(OFF_SPAN >> 16, 0);
    in_active.assign(OFF_SPAN >> PAGE_SHIFT, 0); active_np.clear(); act_cursor = 0; far_found = false;
    hot.clear(); elig.clear(); recs.clear();
    static uint8_t zero[4096];
    for (uint32_t p = 0; p < (OFF_SPAN >> PAGE_SHIFT); p++) {
        if (!eligible(p)) continue;
        elig.push_back(p);
        const uint8_t* a = g_ram + (static_cast<size_t>(p) << PAGE_SHIFT);
        if (std::memcmp(a, zero, 4096)) std::memcpy(shadow + (static_cast<size_t>(p) << PAGE_SHIFT), a, 4096);
    }
    cold_cursor = 0;
}
void calibrate();
void rs_reset();
// Memory the game thread's file reads filled is data the simulation only reads (loaded models, tables): a rollback must not put the old bytes back, and a repair must not copy it.
// Called before every scan of a gameplay pass so those lines never enter an undo record.
uint64_t g_io_new_lines = 0;   // lines a game-thread read filled that were not known as foreign before (a streaming refill of a known buffer adds none)
void mark_io_foreign() {
    static std::vector<std::pair<uint32_t, uint32_t>> r;
    psp_io_take_game_ranges(&r);
    for (auto& [a, n] : r) {
        if (a + n > OFF_SPAN) continue;
        for (uint32_t l = a / LINE; l <= (a + n - 1) / LINE; l++) { if (!is_foreign(l)) g_io_new_lines++; set_foreign(l); }
    }
    r.clear();
    static const bool nolist = std::getenv("PSPRECOMP_ROLLBACK_GELISTS") != nullptr;   // test: display lists stay state (old behaviour)
    psp_ge_take_list_ranges(&r);
    if (!nolist) for (auto& [a, n] : r) {
        if (a + n > OFF_SPAN) continue;
        for (uint32_t l = a / LINE; l <= (a + n - 1) / LINE; l++) set_foreign(l);
    }
    r.clear();
}
void free_tracker() { std::free(shadow); shadow = nullptr; recs.clear(); hot.clear(); elig.clear(); is_hot.clear(); foreign.clear(); }

enum Mode { FOREIGN, UNDO, SYNC, INSIDE, OUTSIDE };
// Compare one page with its shadow. FOREIGN: changed lines are marked as written by others. UNDO: changed lines that are not foreign go
// into `u` with their old bytes. SYNC: the shadow just follows. Returns the lines that changed.
uint32_t scan_page(uint32_t p, Mode m, Undo* u) {
    const size_t base = static_cast<size_t>(p) << PAGE_SHIFT;
    const uint8_t* a = g_ram + base;
    uint8_t* sh = shadow + base;
    if (!std::memcmp(a, sh, 4096)) return 0;
    uint32_t n = 0;
    for (uint32_t l = 0; l < 4096 / LINE; l++) {
        if (!std::memcmp(a + l * LINE, sh + l * LINE, LINE)) continue;
        n++;
        const uint32_t line = static_cast<uint32_t>((base + l * LINE) / LINE);
        if (m == FOREIGN) { if (outside_cnt[line] < 255) outside_cnt[line]++; }
        else if (m == OUTSIDE) set_foreign(line);
        else if (m == INSIDE) inside_bits[line >> 6] |= 1ull << (line & 63);
        else if (m == UNDO && !is_foreign(line)) {
            const uint32_t off = static_cast<uint32_t>(base + l * LINE);
            if (!u->r.empty() && u->r.back().first + u->r.back().second == off) u->r.back().second += LINE; else u->r.push_back({off, LINE});
            u->b.insert(u->b.end(), sh + l * LINE, sh + (l + 1) * LINE);
        }
        std::memcpy(sh + l * LINE, a + l * LINE, LINE);
    }
    if (!is_hot[p]) {
        is_hot[p] = 1; hot.push_back(p);
        if (blk_hot[p >> 4]++) st.new_hot_active++;
        else {
            st.new_hot_cold++; far_found = true;
            for (uint32_t q = p & ~15u; q < (p & ~15u) + 16; q++) if (eligible(q) && !in_active[q]) { in_active[q] = 1; if (!is_hot[q]) active_np.push_back(q); }
        }
        in_active[p] = 1;
    }
    return n;
}
void scan_all(Mode m, Undo* u) { for (uint32_t p : elig) scan_page(p, m, u); }
// Which pages are looked at each frame. A page the game starts writing is only seen when it is looked at, and a change seen late sits in the wrong
// undo record (a rollback in between restores the page to the wrong moment: the copies drift apart; measured with a slice of all pages: a diverged
// fight within 170 frames, with every page every frame: none). So: the hot pages (written before) every frame; the other pages of the 64 KB blocks
// that hold a hot page ("active": 87 % of the pages that became hot later were there, the heap grows, effects fill buffers) in rotating parts sized to
// this device's memory speed (every frame where it can: a desktop looks at all of them, a Steam Deck at a third); the rest of memory (activations of
// a block no hot page was in: rare after the first 2 s) in a small slice, and such a find is a loading barrier (no rollback from before it). Looking
// at every page every frame costs 67 ms on the Deck, 20 ms on the RP6, 6 ms on a desktop.
void scan_slice(uint32_t far_pages, uint32_t active_pages, Mode m, Undo* u) {
    for (size_t i = 0; i < hot.size(); i++) scan_page(hot[i], m, u);
    for (uint32_t k = 0, n = static_cast<uint32_t>(active_np.size()); k < active_pages && n; k++) {
        const uint32_t p = active_np[act_cursor++ % n];
        if (!is_hot[p]) scan_page(p, m, u);
    }
    for (uint32_t k = 0; k < far_pages && !elig.empty(); k++) {
        const uint32_t p = elig[cold_cursor++ % elig.size()];
        if (is_hot[p] || in_active[p]) continue;
        if (scan_page(p, m, u)) st.late++;
    }
}
void scan_fast(Undo* u, Mode m = UNDO) {
    static const bool full = std::getenv("PSPRECOMP_ROLLBACK_FULLSCAN") != nullptr;   // test: look at every page every frame (exact, slow)
    if (full) { for (uint32_t p : elig) scan_page(p, m, u); return; }
    scan_slice(slice_far, slice_active, m, u);
}
// Time a compare of equal pages to size the slices. (init_tracker has just copied the live memory into the shadow.)
void calibrate() {
    const size_t n = std::min<size_t>(elig.size(), 1536);
    if (!n) return;
    volatile int sink = 0;
    const double t0 = now_ms();
    for (size_t i = 0; i < n; i++) { const uint32_t p = elig[i * elig.size() / n]; sink += std::memcmp(g_ram + (static_cast<size_t>(p) << PAGE_SHIFT), shadow + (static_cast<size_t>(p) << PAGE_SHIFT), 4096); }
    const double per_page_ms = std::max(0.0002, (now_ms() - t0) / n);
    double scale = 1.0;
    if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_SCAN_MS")) scale = std::max(0.1, std::atof(e));
    slice_active = static_cast<uint32_t>(std::clamp(ACTIVE_MS * scale / per_page_ms, 256.0, 8192.0));
    slice_far = static_cast<uint32_t>(std::clamp(FAR_MS * scale / per_page_ms, 64.0, 2048.0));
    slice_learn = static_cast<uint32_t>(std::clamp(LEARN_SCAN_MS * scale / per_page_ms, 256.0, 8192.0));
    std::fprintf(stderr, "[ROLLBACK] page compare %.2f us: per frame the hot pages, %u of the other pages of active blocks, %u pages of the rest of memory (%u frames for all of it), %u while learning\n",
                 per_page_ms * 1000, slice_active, slice_far, static_cast<uint32_t>((elig.size() + slice_far - 1) / slice_far), slice_learn);
}
// The GE thread reads the display lists (and what they point at) from guest RAM while the game goes on. An undo (or a repair) that puts older bytes back
// under a list that is queued but not yet run makes it run through zeroed memory ("Hit command limit without END", then every DrawSync times out: a Deck, whose GE
// is behind by a frame or more, drew at 1 frame/s after its first rollback). So every restore first waits until the GE has run everything the game wrote.
void ge_quiesce() {
    g_ge_restore_epoch++;
    static const bool off = std::getenv("PSPRECOMP_ROLLBACK_NOGEWAIT") != nullptr;
    if (off) return;
    const double t0 = now_ms();
    const int r = render_queue_wait_caught_up(1000);
    const double ms = now_ms() - t0;
    st.ge_wait_us += static_cast<uint64_t>(ms * 1000); st.ge_waits++;
    if (r < 0) std::fprintf(stderr, "[ROLLBACK] the GE did not catch up in 1 s before a restore\n");
    else if (ms > 15) { static int n = 0; if (n++ < 20) std::fprintf(stderr, "[ROLLBACK] waited %.1f ms for the GE before a restore\n", ms); }
}
void apply_undo(const Undo& u) {
    size_t at = u.b.size();
    for (size_t i = u.r.size(); i-- > 0;) {   // newest range first (a record can hold the same line twice)
        const auto [off, len] = u.r[i];
        at -= len;
        std::memcpy(g_ram + off, u.b.data() + at, len);
        std::memcpy(shadow + off, u.b.data() + at, len);
    }
}

uint32_t state_hash(std::vector<uint32_t>* keep = nullptr) {
    static std::vector<uint32_t> v;
    v.resize(dissidia_state_max());
    const int n = dissidia_state_values(v.data(), static_cast<int>(v.size()));
    if (keep) keep->assign(v.begin(), v.begin() + n);
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) for (int k = 0; k < 4; k++) { h ^= (v[i] >> (8 * k)) & 0xFFu; h *= 16777619u; }
    return n ? h : 0;
}

// The state hash (and its values) of the frames played in lock step while the foreign lines are learned: there are no undo records yet, but the
// checks can start at frame 10 and a difference from the first frame on shows up (and says which value) instead of the first check being at frame 170.
struct Early { uint32_t hash = 0; std::vector<uint32_t> vals; };
std::map<uint32_t, Early> early;
void early_hash(uint32_t frame) {
    if (frame == 0xFFFFFFFFu) return;
    Early& e = early[frame];
    e.hash = state_hash(&e.vals);
    while (early.size() > 400) early.erase(early.begin());
}

void log_stats(const char* why) {
    uint64_t rb, fr, pr; P_stats(&rb, &fr, &pr);
    std::fprintf(stderr, "[ROLLBACK] %s: %llu frames tracked, undo %.0f B / %.1f lines per frame (hot pages %zu, late-found lines %llu, foreign lines %u), scan %.2f ms/frame; "
                 "%llu predicted frames, %llu rollbacks, %llu frames re-simulated (max depth %llu, %.2f ms per re-simulated frame, restore %.2f ms per rollback), %llu without undo\n",
                 why, (unsigned long long)st.frames, st.undo_n ? (double)st.undo_bytes / st.undo_n : 0.0, st.undo_n ? (double)st.undo_lines / st.undo_n : 0.0, hot.size(),
                 (unsigned long long)st.late, [] { uint32_t c = 0; for (uint64_t w : foreign) c += __builtin_popcountll(w); return c; }(),
                 st.scan_n ? st.scan_us / 1000.0 / st.scan_n : 0.0, (unsigned long long)pr, (unsigned long long)st.rollbacks, (unsigned long long)st.resim_frames,
                 (unsigned long long)st.max_depth, st.resim_frames ? st.resim_us / 1000.0 / st.resim_frames : 0.0, st.rollbacks ? st.restore_us / 1000.0 / st.rollbacks : 0.0,
                 (unsigned long long)st.no_rec);
    std::fprintf(stderr, "[ROLLBACK] pages that became hot: %llu in a 64 KB block that had a hot page, %llu in a block that had none (%llu of those after the warm-up were treated as barriers)\n", (unsigned long long)st.new_hot_active, (unsigned long long)st.new_hot_cold, (unsigned long long)st.far_barriers);
    std::fprintf(stderr, "[ROLLBACK] loading barriers %llu (a rollback never crosses one: lock step until the pads before it are in), rollbacks that did cross one %llu, resyncs %llu\n", (unsigned long long)st.barriers, (unsigned long long)st.crossed, (unsigned long long)st.resyncs);
    std::fprintf(stderr, "[ROLLBACK] rollbacks put back %llu lines, %llu of them were not written again by the re-simulation and kept their live value\n", (unsigned long long)st.undone_lines, (unsigned long long)st.kept_lines);
    std::fprintf(stderr, "[ROLLBACK] depth histogram (frames re-simulated per rollback, 1..9+):");
    for (int i = 1; i < 10; i++) std::fprintf(stderr, " %llu", (unsigned long long)st.hist[i]);
    std::fprintf(stderr, "\n");
    (void)rb; (void)fr;
}

void stop() {
    if (!tracking) return;
    log_stats("battle over");
    tracking = false;
    rs_reset(); early.clear();
    noise.clear(); noise_at[0] = noise_at[1] = 0;
    free_tracker();
}

// What changed between two gameplay passes (the drawn-only passes: HUD, effects, camera smoothing; wait passes; the game thread's callbacks such as the BGM
// refill; the other threads) was appended to the previous record, so a rollback put it back 1-8 frames in time and the re-simulation (the three sim tasks
// only) never wrote it forward again: HUD, effects, model pool and the audio streamer's bookkeeping jumped back (the Deck flashed; its BGM stalled).
// Now those lines are only synchronised (the shadow follows) and never restored; a line a gameplay pass writes is still restored from its own record.
// Default: unchanged (undone); PSPRECOMP_ROLLBACK_NO_EXTRA=1: not undone (experimental, see the keep-live note in rollback()).
bool undo_extra() { static const bool on = std::getenv("PSPRECOMP_ROLLBACK_NO_EXTRA") == nullptr; return on; }
void append_extra(Undo& extra) {
    if (!undo_extra() || recs.empty()) return;
    Undo& u = recs.back().u; u.r.insert(u.r.end(), extra.r.begin(), extra.r.end()); u.b.insert(u.b.end(), extra.b.begin(), extra.b.end());
}

void run_resim_pass(uint8_t* rdram, recomp_context* ctx, bool full = false) {
    { static bool once = std::getenv("PSPRECOMP_ROLLBACK_TASKLOG") != nullptr;   // diagnostic: the root list's tasks in run order (function, flag word at +40)
      if (once) { once = false; std::fprintf(stderr, "[ROLLBACK] root list tasks:"); uint32_t q = r32(ROOT_LIST + 4u);
        for (int i = 0; i < 100 && q >= 0x08800000u && q < 0x0A000000u; i++, q = r32(q + 52u)) std::fprintf(stderr, " %08X(f%X,%s)", r32(q), r32(q + 40u), (r32(q) == T_RESIM[0] || r32(q) == T_RESIM[1] || r32(q) == T_RESIM[2]) ? "SIM" : "-"); std::fprintf(stderr, "\n"); } }
    recomp_context saved = *ctx;
    std::vector<std::pair<uint32_t, uint32_t>> flags;
    uint32_t t = r32(ROOT_LIST + 4u);
    static int x_lo = -1, x_hi = -1; static bool x_init = false;   // diagnostic bisect: PSPRECOMP_ROLLBACK_RESIM_IDX=lo-hi also keeps the root list's tasks lo..hi (0-based)
    if (!x_init) { x_init = true; if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_RESIM_IDX")) std::sscanf(e, "%d-%d", &x_lo, &x_hi); }
    for (int i = 0; !full && i < 100 && t >= 0x08800000u && t < 0x0A000000u; i++, t = r32(t + 52u)) {
        bool keep = i >= x_lo && i <= x_hi;
        for (uint32_t f : T_RESIM) keep |= r32(t) == f;
        if (!keep) { flags.push_back({t, r32(t + 40u)}); w32(t + 40u, 0u); }
    }
    g_orig_pump(rdram, ctx);
    for (auto& f : flags) w32(f.first + 40u, f.second);
    *ctx = saved;
}

void dump_recs(const char* why) {
    std::fprintf(stderr, "[ROLLBACK] records (%s): %zu, frames", why, recs.size());
    for (size_t i = recs.size() > 24 ? recs.size() - 24 : 0; i < recs.size(); i++) std::fprintf(stderr, " %u%s", recs[i].frame, recs[i].done ? "" : "?");
    std::fprintf(stderr, "\n");
}
// Rewind to the start of the pass of `from` and run the passes up to the one about to start again with the pads known now.
void rollback(uint8_t* rdram, recomp_context* ctx, uint32_t from) {
    size_t j = recs.size();
    for (size_t i = 0; i < recs.size(); i++) if (recs[i].frame == from && recs[i].done) { j = i; break; }
    if (j == recs.size()) { st.no_rec++; dump_recs("no record"); std::fprintf(stderr, "[ROLLBACK] cannot re-simulate from frame %u: no undo record (oldest %u)\n", from, recs.empty() ? 0 : recs.front().frame); return; }
    for (size_t i = j + 1; i < recs.size(); i++) if (recs[i].frame != recs[i - 1].frame + 1) {   // a frame delivered where no pass was recorded: re-simulating the records would play frames twice (or skip some)
        st.no_rec++; dump_recs("not consecutive");
        std::fprintf(stderr, "[ROLLBACK] cannot re-simulate from frame %u: the records skip from frame %u to %u (left to the next check / resync)\n", from, recs[i - 1].frame, recs[i].frame);
        return;
    }
    if (from < barrier) {
        // The frames in between ran a loading step (file reads, their callbacks, allocations) or, in a tag battle, a host-side event. The bytes the reads wrote are left alone
        // (mark_io_foreign); the rest of what the loader did is rolled back with everything else. PSPRECOMP_ROLLBACK_NOCROSS=1 (all battles) / PSPRECOMP_ROLLBACK_CROSS=0 (tag battles
        // only; measured 1 Dec: then a resync, ~1 s, follows nearly every barrier, with it the copies split once in ~800 frames): no rollback then (the copy keeps the frames it played
        // with the guessed pad and the next check / resync brings the copies back in line).
        static const bool nocross = std::getenv("PSPRECOMP_ROLLBACK_NOCROSS") != nullptr;
        static const bool cross_ok = !(std::getenv("PSPRECOMP_ROLLBACK_CROSS") && std::getenv("PSPRECOMP_ROLLBACK_CROSS")[0] == '0');
        st.crossed++;
        if (nocross || (P_tt() && !cross_ok)) { std::fprintf(stderr, "[ROLLBACK] late word for frame %u not re-simulated: a barrier at frame %u lies between (left to the next check / resync)\n", from, barrier); return; }
        if (log_on()) { dump_recs("crossing"); std::fprintf(stderr, "[ROLLBACK] re-simulating from frame %u across a loading barrier at frame %u\n", from, barrier); }
    }
    const double t0 = now_ms();
    std::vector<uint32_t> old_hash; for (size_t i = j; i < recs.size(); i++) old_hash.push_back(recs[i].hash);
    ge_quiesce();
    // Lines the undo puts back that the re-simulation (the three sim tasks) does not write again belong to code that is not re-run (HUD, effects, camera smoothing, the model
    // pool's skinning, the BGM streamer): put back to what they held before the rollback, so presentation state never goes back in time while the simulation has
    // been re-run forward (measured: one frame without fighters / HUD after nearly every rollback). Opt-in (PSPRECOMP_ROLLBACK_KEEP_LIVE=1): it cut the repeated buffer addresses 39 % -> 7 % of rollbacks but is not verified for sim exactness.
    static const bool keep_live = std::getenv("PSPRECOMP_ROLLBACK_KEEP_LIVE") && std::getenv("PSPRECOMP_ROLLBACK_KEEP_LIVE")[0] == '1';
    std::unordered_map<uint32_t, uint32_t> live_at; std::vector<uint8_t> live_b; std::unordered_set<uint32_t> written;
    if (keep_live) for (size_t i = j; i < recs.size(); i++) for (auto& rg : recs[i].u.r) for (uint32_t o = rg.first; o < rg.first + rg.second; o += LINE)
        if (live_at.emplace(o, static_cast<uint32_t>(live_b.size())).second) live_b.insert(live_b.end(), g_ram + o, g_ram + o + LINE);
    static const int dbg = std::getenv("PSPRECOMP_ROLLBACK_DBG") ? std::atoi(std::getenv("PSPRECOMP_ROLLBACK_DBG")) : 0;   // visual bisect only (breaks the simulation): 1 = no undo, 2 = undo but no re-simulation
    if (dbg != 1) for (size_t i = recs.size(); i-- > j;) apply_undo(recs[i].u);
    const double t1 = now_ms();
    g_resim_on = true; g_ge_resim = true;
    P_pads_changed(true);
    P_resim_begin();
    P_host_load(recs[j].host);   // the host-side scalars as the pass of `from` first saw them
    const size_t n = recs.size() - j;
    for (size_t i = j; i < recs.size(); i++) {
        P_host_save(&recs[i].host);
        P_resim_pre(ctx, recs[i].frame);
        static const bool lastfull = std::getenv("PSPRECOMP_ROLLBACK_LASTFULL") != nullptr;
        if (dbg != 2) run_resim_pass(rdram, ctx, lastfull && i + 1 == recs.size());
        P_resim_post(recs[i].frame);
        Undo u; scan_fast(&u);
        if (keep_live) for (auto& rg : u.r) for (uint32_t o = rg.first; o < rg.first + rg.second; o += LINE) written.insert(o);
        recs[i].u = std::move(u);
        std::vector<uint32_t> oldv = std::move(recs[i].vals);
        recs[i].hash = state_hash(&recs[i].vals);
        { const uint32_t sg = P_sig(); if (i > 0 && sg != recs[i - 1].sig) { barrier = std::max(barrier, recs[i].frame + 1); st.barriers++; } recs[i].sig = sg; }
        if ((force_every() || forced_for != 0xFFFFFFFFu) && !P_pads_changed(false) && recs[i].hash != old_hash[i - j]) for (size_t k = 0, shown = 0; k < oldv.size() && k < recs[i].vals.size() && shown < 6; k++) if (oldv[k] != recs[i].vals[k]) { shown++; std::fprintf(stderr, "[ROLLBACK]   %s: %08X now, %08X before\n", dissidia_state_name((int)k), recs[i].vals[k], oldv[k]); }
        if ((force_every() || forced_for != 0xFFFFFFFFu) && !P_pads_changed(false) && recs[i].hash != old_hash[i - j]) std::fprintf(stderr, "[ROLLBACK] VERIFY: frame %u hash %08X after the re-simulation, %08X before\n", recs[i].frame, recs[i].hash, old_hash[i - j]);
    }
    P_resim_end();
    g_resim_on = false; g_ge_resim = false;
    if (keep_live) { size_t kept = 0; for (auto& [o, at] : live_at) if (!written.count(o)) { std::memcpy(g_ram + o, live_b.data() + at, LINE); std::memcpy(shadow + o, live_b.data() + at, LINE); kept++; }
        st.kept_lines += kept; st.undone_lines += live_at.size(); }
    const double t2 = now_ms();
    st.rollbacks++; st.resim_frames += n; st.resim_us += static_cast<uint64_t>((t2 - t1) * 1000); st.restore_us += static_cast<uint64_t>((t1 - t0) * 1000);
    st.max_depth = std::max<uint64_t>(st.max_depth, n);
    st.hist[std::min<size_t>(n, 9)]++;
    { static const bool vt = std::getenv("PSPRECOMP_INTERP_TRACE") != nullptr; if (vt) std::fprintf(stderr, "[RBEV] next list seq %u: rolled back to frame %u, %zu frame(s) re-simulated in %.2f ms\n", ge_interp_current_tag().seq + 0u, from, n, t2 - t0); }
    if (log_on()) std::fprintf(stderr, "[ROLLBACK] rolled back to frame %u, re-simulated %zu frame(s) in %.2f ms (restore %.2f ms), now at frame %u\n", from, n, t2 - t1, t1 - t0, P_frame());
}


// ---- resync: only the memory that differs travels; the game never stops for it ----
// The second fighter asks (REQ f) after a check of frame f differed. Neither copy rewinds while the messages travel: each builds a snapshot of the
// state after frame f of its hot pages (the live pages with the undo records of the frames after f put back, only in the copy). The first fighter
// sends a 16-bit hash of every 64-byte line of its snapshot, the second compares with its own, asks for the lines that differ and keeps what comes.
// When everything is in, the second fighter goes back to the frame (undo records), patches those lines and re-simulates forward with the pads it
// has (a few ms a frame, once). Everything is advanced from the root pass hook in small steps; the pad exchange (rb_frame) goes on all the time, so a
// slow or lossy path costs a resync that gives up quietly (after a few seconds), never a stalled or ended battle. Every message is <= ~450 bytes (a
// larger one is split by the ad-hoc layer, and one lost piece loses the whole message). Payloads (after the pad link's header):
// 0 REQ id n seq(2) x n (n = 0: all) | 1 HASH id seq total n {page(2) 64 x hash(2)} | 2 NEED id n {page(2) mask(8)} | 3 DATA id page(2) mask(8) lines (<= 6) | 4 DONE id | 5 ABORT id
// (6 VALS is the check's values, handled by the pad link). id = the frame (+ NOISE_FLAG for a learning pass).
bool is_ptr_word(uint32_t w) { return w >= 0x08800000u && w < 0x10000000u; }
// A guest pointer in a line is a heap layout, which differs between the copies by design (each allocates for its own view): the words that hold one are left out of the hash and never copied
// (the rest of the line, the floats and counters beside it, are state: the first versions skipped such lines whole and a repair left them different).
uint16_t line_hash(const uint8_t* p) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 64; i += 4) {
        uint32_t w; std::memcpy(&w, p + i, 4);
        if (is_ptr_word(w)) w = 0;
        for (int k = 0; k < 4; k++) { h ^= (w >> (8 * k)) & 0xFFu; h *= 16777619u; }
    }
    const uint16_t r = static_cast<uint16_t>(h ^ (h >> 16));
    return r ? r : 1u;
}
void p32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
void p16(std::vector<uint8_t>& v, uint32_t x) { v.push_back(static_cast<uint8_t>(x)); v.push_back(static_cast<uint8_t>(x >> 8)); }
void p64(std::vector<uint8_t>& v, uint64_t x) { for (int i = 0; i < 8; i++) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
uint32_t g32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
uint16_t g16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint64_t g64(const uint8_t* p) { return g32(p) | (static_cast<uint64_t>(g32(p + 4)) << 32); }

// A line with a guest pointer in it is a heap layout, which differs between the copies by design (each allocates for its own view): never patched.
bool has_ptr(const uint8_t* p) { for (int i = 0; i < 64; i += 4) { uint32_t w; std::memcpy(&w, p + i, 4); if (w >= 0x08800000u && w < 0x10000000u) return true; } return false; }
constexpr size_t PAGES_PER_PACKET = 3;     // 3 x (2 + 128) + 9 = 399 bytes
constexpr int LINES_PER_DATA = 6;          // 6 x 64 + 14 = 398 bytes
constexpr size_t NEEDS_PER_PACKET = 36;    // 36 x 10 + 6 = 366 bytes
constexpr int PACKETS_PER_PASS = 24;       // sent per root pass at least (30 passes a second: 720 packets, 290 KB a second)
constexpr double GUEST_IDLE_MS = 3500, GUEST_MAX_MS = 10000, HOST_IDLE_MS = 14000;

// The memory of the hot pages as it was after frame f.
struct Snap {
    std::vector<uint32_t> pages;
    std::vector<int32_t> slot;   // page -> index in `pages`, -1 when not in the snapshot
    std::vector<uint8_t> data;
    const uint8_t* line(uint32_t line_no) const {
        const int32_t s = slot[line_no >> 6];
        return s >= 0 ? data.data() + static_cast<size_t>(s) * 4096 + (line_no & 63) * LINE : g_ram + static_cast<size_t>(line_no) * LINE;
    }
};
size_t rec_after(uint32_t f) { for (size_t i = 0; i < recs.size(); i++) if (recs[i].frame == f + 1 && recs[i].done) return i; return recs.size(); }
bool build_snap(uint32_t f, const std::vector<uint32_t>& pages, Snap& s) {
    const size_t j = rec_after(f);
    if (j == recs.size()) return false;
    s.pages = pages;
    s.slot.assign(OFF_SPAN >> PAGE_SHIFT, -1);
    s.data.resize(pages.size() * 4096);
    for (size_t i = 0; i < pages.size(); i++) { s.slot[pages[i]] = static_cast<int32_t>(i); std::memcpy(s.data.data() + i * 4096, g_ram + (static_cast<size_t>(pages[i]) << PAGE_SHIFT), 4096); }
    for (size_t r = recs.size(); r-- > j;) {   // newest first: the oldest record's bytes end up in the copy
        const Undo& u = recs[r].u;
        size_t at = u.b.size();
        for (size_t i = u.r.size(); i-- > 0;) {
            const auto [off, len] = u.r[i];
            at -= len;
            for (uint32_t k = 0; k < len; k += LINE) {
                const uint32_t o = off + k, pg = o >> PAGE_SHIFT;
                const int32_t sl = s.slot[pg];
                if (sl >= 0) std::memcpy(s.data.data() + static_cast<size_t>(sl) * 4096 + (o & 4095), u.b.data() + at + k, LINE);
            }
        }
    }
    return true;
}

using Mac = std::array<uint8_t, 6>;
// One requesting player (1-on-1: the second fighter; tag battle: every other human asks the roster host): its own send queue and pacing, the snapshot and hashes are shared.
struct HostPeer {
    double last = 0; bool done = false;
    size_t cursor = 0;                          // the next HASH packet to send
    std::deque<uint16_t> resend;                // HASH packets asked for again
    bool second_round = false;                  // every HASH packet goes out twice the first time (a lost one would cost a round trip and more)
    std::deque<std::vector<uint8_t>> out;       // DATA answers
    std::set<std::pair<uint32_t, uint64_t>> queued;   // (page, mask) answers waiting in `out` (a repeated NEED does not queue them twice)
};
struct HostSess {
    bool on = false; uint32_t id = 0;
    Snap snap; std::vector<uint16_t> hashes;   // 64 per snapshot page, 0 = a line other threads write (not compared)
    size_t total = 0;                           // HASH packets
    std::map<Mac, HostPeer> peers;
    double last_pump = 0;
    uint32_t needs_in = 0, data_out = 0, hashes_out = 0, pumps = 0; double t_start = 0;
} g_host;
struct GuestSess {
    bool on = false, learn = false, ready = false; uint32_t id = 0, f = 0;
    double t0 = 0, last_rx = 0, last_req = 0, last_need = 0, last_data = 0, last_hash = 0;
    std::vector<std::pair<uint32_t, uint64_t>> ask_q;   // NEED entries still to be sent (a few packets a pass)
    Snap snap;
    std::map<uint32_t, std::array<uint16_t, 64>> theirs;
    std::set<uint16_t> got; uint16_t total = 0;
    std::map<std::pair<uint32_t, uint64_t>, std::vector<uint8_t>> need;   // (page, mask) -> the lines once they are here
    size_t left = 0;           // line groups asked for and not here yet
    uint32_t data_in = 0, hash_in = 0, asked = 0, passes = 0;
} g_guest;

std::vector<uint8_t> rs_msg(uint8_t kind, uint32_t id) { std::vector<uint8_t> o{kind}; p32(o, id); return o; }

void host_end(const char* why) { if (g_host.on) std::fprintf(stderr, "[ROLLBACK] resync (serving frame %u to %zu player(s)): %s (%u hash packets, %u NEED entries in, %u line packets out; %u root passes in %.0f ms)\n", g_host.id & ~NOISE_FLAG, g_host.peers.size(), why, g_host.hashes_out, g_host.needs_in, g_host.data_out, g_host.pumps, now_ms() - g_host.t_start); g_host = HostSess{}; }
// `from` = who sent it (the tag provider's MAC; the pad link has one peer: zeros).
void host_message(const std::vector<uint8_t>& m, const uint8_t* from) {
    const uint32_t id = g32(&m[1]);
    Mac who; std::memcpy(who.data(), from, 6);
    if (m[0] == 0 && m.size() >= 6) {   // REQ
        if (g_host.on && g_host.id != id) {
            if (!(g_host.peers.size() == 1 && g_host.peers.count(who))) {   // another frame than the one being served to other players: this player gives up at once (NAK)
                auto o = rs_msg(5, id); P_rs_send(from, o.data(), o.size());
                return;
            }
            host_end("replaced by a newer request");   // (the one player it served has dropped that resync and asks again)
        }
        if (!g_host.on) {
            g_host = HostSess{};
            std::vector<uint32_t> pages = hot;
            std::sort(pages.begin(), pages.end());
            if (learning || !build_snap(id & ~NOISE_FLAG, pages, g_host.snap)) {
                std::fprintf(stderr, "[ROLLBACK] resync from frame %u asked for: no undo record that far back (oldest %u): answering ABORT\n", id & ~NOISE_FLAG, recs.empty() ? 0 : recs.front().frame);
                auto o = rs_msg(5, id); P_rs_send(from, o.data(), o.size());
                g_host = HostSess{};
                return;
            }
            g_host.on = true; g_host.id = id; g_host.t_start = now_ms();
            g_host.hashes.assign(pages.size() * 64, 0);
            for (size_t i = 0; i < pages.size(); i++) for (uint32_t l = 0; l < 64; l++) {
                const uint32_t ln = pages[i] * 64 + l;
                g_host.hashes[i * 64 + l] = is_foreign(ln) ? 0 : line_hash(g_host.snap.line(ln));
            }
            g_host.total = (pages.size() + PAGES_PER_PACKET - 1) / PAGES_PER_PACKET;
            if (log_on()) std::fprintf(stderr, "[ROLLBACK] resync: serving the state after frame %u (%zu pages, %zu packets)\n", id & ~NOISE_FLAG, pages.size(), g_host.total);
        }
        HostPeer& pe = g_host.peers[who];
        pe.done = false; pe.last = now_ms();
        const uint32_t n = m[5];
        if (n == 0) { pe.cursor = 0; pe.second_round = true; }   // (first ask: everything)
        else for (uint32_t k = 0; k < n && 6 + 2 * (k + 1) <= m.size(); k++) { const uint16_t seq = g16(&m[6 + 2 * k]); if (seq < g_host.total && pe.resend.size() < 512) pe.resend.push_back(seq); }
    } else if (g_host.on && g_host.id == id && g_host.peers.count(who)) {
        HostPeer& pe = g_host.peers[who];
        pe.last = now_ms();
        if (m[0] == 2 && m.size() >= 6) {   // NEED
            const uint32_t n = m[5];
            for (uint32_t k = 0; k < n && 6 + 10 * (k + 1) <= m.size(); k++) {
                const uint32_t pg = g16(&m[6 + 10 * k]); const uint64_t mask = g64(&m[8 + 10 * k]);
                if (pg >= g_host.snap.slot.size() || g_host.snap.slot[pg] < 0) continue;
                g_host.needs_in++;
                if (!pe.queued.insert({pg, mask}).second) continue;
                auto o = rs_msg(3, id); p16(o, pg); p64(o, mask);
                for (uint32_t l = 0; l < 64; l++) if (mask >> l & 1) { const uint8_t* q = g_host.snap.line(pg * 64 + l); o.insert(o.end(), q, q + LINE); }
                pe.out.push_back(std::move(o));
                st.rs_lines += __builtin_popcountll(mask);
            }
        } else if (m[0] == 4) {   // DONE: the session ends when every player that asked is done
            pe.done = true;
            bool all = true; for (auto& [k, v] : g_host.peers) all = all && v.done;
            if (all) host_end("done");
        }
    }
}
void host_hash_packet(size_t seq, const Mac& to) {
    auto o = rs_msg(1, g_host.id); p16(o, seq); p16(o, g_host.total);
    const size_t first = seq * PAGES_PER_PACKET, n = std::min(PAGES_PER_PACKET, g_host.snap.pages.size() - first);
    o.push_back(static_cast<uint8_t>(n));
    for (size_t k = 0; k < n; k++) {
        p16(o, g_host.snap.pages[first + k]);
        for (uint32_t l = 0; l < 64; l++) p16(o, g_host.hashes[(first + k) * 64 + l]);
    }
    P_rs_send(to.data(), o.data(), o.size());
    g_host.hashes_out++;
}
void host_pump() {
    if (!g_host.on) return;
    const double now = now_ms();
    // packets per pass and player: at least PACKETS_PER_PASS, more when the passes are far apart (a slow frame rate, a waiting game): about 1 packet a millisecond
    const int per = std::clamp(static_cast<int>((g_host.last_pump ? now - g_host.last_pump : 0) * 1.0), PACKETS_PER_PASS, 80);
    g_host.last_pump = now; g_host.pumps++;
    for (auto it = g_host.peers.begin(); it != g_host.peers.end();) {
        HostPeer& pe = it->second; const Mac& to = it->first;
        int budget = per;
        while (budget > 0 && !pe.out.empty()) {
            const auto& o = pe.out.front();
            P_rs_send(to.data(), o.data(), o.size());
            pe.queued.erase({g16(&o[5]), g64(&o[7])});
            pe.out.pop_front(); budget--; g_host.data_out++;
        }
        while (budget > 0 && !pe.resend.empty()) { host_hash_packet(pe.resend.front(), to); pe.resend.pop_front(); budget--; }
        while (budget > 0 && pe.cursor < g_host.total) {
            host_hash_packet(pe.cursor++, to); budget--;
            if (pe.cursor == g_host.total && pe.second_round) { pe.second_round = false; pe.cursor = 0; }
        }
        if (now_ms() - pe.last > HOST_IDLE_MS) it = g_host.peers.erase(it); else ++it;
    }
    if (g_host.peers.empty()) host_end("the other copy went quiet");
}

void guest_end(bool ok, const char* why) {
    if (!g_guest.on) return;
    const bool learn = g_guest.learn;
    const uint32_t f = g_guest.f;
    if (!learn || !ok) {
        std::fprintf(stderr, "[ROLLBACK] %s from the state after frame %u: %s in %.0f ms (%zu line groups asked for, %u answers in of %u asked; %u of %u hash packets in; %u root passes)\n", learn ? "by-design differences learned" : "resync", f, why, now_ms() - g_guest.t0, g_guest.need.size(), g_guest.data_in, g_guest.asked, g_guest.hash_in, (unsigned)g_guest.total, g_guest.passes);
    }
    if (ok) { auto o = rs_msg(4, g_guest.id); for (int i = 0; i < 2; i++) P_rs_send(nullptr, o.data(), o.size()); }
    g_guest = GuestSess{};
    P_rs_finish(ok && !learn ? f : 0xFFFFFFFFu, ok);
}
void guest_start(uint32_t id) {
    g_guest = GuestSess{};
    g_guest.on = true; g_guest.id = id; g_guest.f = id & ~NOISE_FLAG; g_guest.learn = (id & NOISE_FLAG) != 0;
    g_guest.t0 = g_guest.last_rx = now_ms(); g_guest.last_req = 0;
    std::vector<uint32_t> pages = hot;
    std::sort(pages.begin(), pages.end());
    if (learning || !build_snap(g_guest.f, pages, g_guest.snap)) { std::fprintf(stderr, "[ROLLBACK] resync from frame %u: no undo record that far back (oldest %u)%s\n", g_guest.f, recs.empty() ? 0 : recs.front().frame, learning ? " (still learning)" : ""); g_guest.on = false; P_rs_finish(0xFFFFFFFFu, false); }
}
// A page of the other copy's hashes arrived: which of its lines differ from this copy's state after the frame? (learning pass: those are the by-design ones)
void guest_compare_page(uint32_t pg, const std::array<uint16_t, 64>& h) {
    GuestSess& g = g_guest;
    uint64_t mask = 0;
    for (uint32_t l = 0; l < 64; l++) {
        const uint32_t line = pg * 64 + l;
        if (h[l] == 0 || is_foreign(line)) continue;
        if (noise_bit(line) && !g.learn) continue;
        const uint8_t* mine = g.snap.line(line);
        if (line_hash(mine) != h[l]) { if (g.learn) set_noise(line); else mask |= 1ull << l; }
    }
    uint64_t part = 0; int c = 0;
    auto add = [&](uint64_t pm) { g.need[{pg, pm}]; g.ask_q.push_back({pg, pm}); g.left++; };
    for (uint32_t l = 0; l < 64; l++) if (mask >> l & 1) { part |= 1ull << l; st.rs_diff_lines++; if (++c == LINES_PER_DATA) { add(part); part = 0; c = 0; } }
    if (part) add(part);
}
void guest_message(const std::vector<uint8_t>& m) {
    GuestSess& g = g_guest;
    if (g32(&m[1]) != g.id) return;
    g.last_rx = now_ms();
    if (m[0] == 5) { guest_end(false, "the other copy has no record that far back"); return; }
    if (m[0] == 1 && m.size() >= 10) {
        const uint16_t seq = g16(&m[5]); g.total = g16(&m[7]); const uint32_t n = m[9];
        if (!g.got.count(seq) && m.size() >= 10 + n * 130) {
            g.got.insert(seq); g.hash_in++; g.last_hash = now_ms();
            for (uint32_t k = 0; k < n; k++) {
                const uint8_t* q = &m[10 + k * 130];
                std::array<uint16_t, 64> h; for (int l = 0; l < 64; l++) h[l] = g16(q + 2 + 2 * l);
                guest_compare_page(g16(q), h);   // (asks for the differing lines right away: the data starts while the other hashes are still coming)
            }
        }
    } else if (m[0] == 3 && m.size() >= 15) {
        const uint32_t pg = g16(&m[5]); const uint64_t mask = g64(&m[7]);
        auto it = g.need.find({pg, mask});
        if (it != g.need.end() && it->second.empty() && m.size() >= 15 + static_cast<size_t>(__builtin_popcountll(mask)) * LINE) { it->second.assign(m.begin() + 15, m.begin() + 15 + __builtin_popcountll(mask) * LINE); g.left--; g.data_in++; g.last_data = now_ms(); }
    }
}
void guest_pump() {
    GuestSess& g = g_guest;
    if (!g.on || g.ready) return;
    g.passes++;
    const double t = now_ms();
    if (t - g.last_rx > GUEST_IDLE_MS || t - g.t0 > GUEST_MAX_MS) { guest_end(false, "GAVE UP (no answer; the battle goes on)"); return; }
    const bool all_hashes = g.total && g.got.size() >= g.total;
    if (!all_hashes && t - std::max(g.last_req, g.last_hash) > (g.total ? 350 : 700)) {   // nothing new for a moment: ask for all (first time) or for the packets still missing
        auto o = rs_msg(0, g.id);
        if (!g.total) o.push_back(0);
        else {
            std::vector<uint16_t> miss;
            for (uint16_t q = 0; q < g.total && miss.size() < 40; q++) if (!g.got.count(q)) miss.push_back(q);
            o.push_back(static_cast<uint8_t>(miss.size()));
            for (uint16_t q : miss) p16(o, q);
        }
        P_rs_send(nullptr, o.data(), o.size());
        g.last_req = t;
    }
    if (all_hashes && !g.left && g.ask_q.empty()) {
        if (g.learn) {
            uint32_t c = 0; for (uint64_t w : noise) c += __builtin_popcountll(w);
            std::fprintf(stderr, "[ROLLBACK] by-design differences learned from the state after frame %u: done in %.0f ms, %u lines differ between the copies so far\n", g.f, now_ms() - g.t0, c);
            guest_end(true, "done");
        } else if (!g.need.size()) guest_end(true, "the hot pages agree (nothing to patch)");
        else g.ready = true;
        return;
    }
    if (g.ask_q.empty() && g.left && t - std::max(g.last_need, g.last_data) > 450 && g.last_need) {   // quiet: ask again for what is still missing
        for (auto& [k, v] : g.need) if (v.empty()) g.ask_q.push_back(k);
        g.last_need = t;
    }
    for (int packets = 0; packets < 8 && !g.ask_q.empty(); packets++) {
        const size_t n = std::min(NEEDS_PER_PACKET, g.ask_q.size());
        auto o = rs_msg(2, g.id); o.push_back(static_cast<uint8_t>(n));
        for (size_t k = 0; k < n; k++) { p16(o, g.ask_q[k].first); p64(o, g.ask_q[k].second); }
        P_rs_send(nullptr, o.data(), o.size());
        g.asked += static_cast<uint32_t>(n);
        g.ask_q.erase(g.ask_q.begin(), g.ask_q.begin() + n);
        g.last_need = t;
    }
}
// Called on every root pass while the battle is tracked (not re-simulating): serve, ask, collect. Never blocks.
void rs_service() {
    std::vector<uint8_t> m;
    uint8_t from[6];
    int guard = 600;
    const bool host = P_rs_host();
    while (guard-- > 0 && P_rs_poll(&m, from)) {
        if (m.size() < 5) continue;
        if (m[0] == 0 || m[0] == 2 || m[0] == 4) { if (host) host_message(m, from); }
        else if (g_guest.on && !host) guest_message(m);
    }
    if (host) host_pump();
    else {
        uint32_t id;
        if (!g_guest.on && P_rs_take(&id)) guest_start(id);
        guest_pump();
    }
}
void rs_reset() { g_host = HostSess{}; g_guest = GuestSess{}; }

// The patched copy goes back to the frame, takes the host's lines and plays forward again with the pads it has.
void rs_apply(uint8_t* rdram, recomp_context* ctx) {
    GuestSess& g = g_guest;
    const size_t j = rec_after(g.f);
    if (j == recs.size()) { guest_end(false, "GAVE UP (the frame is out of the undo window by now)"); return; }
    for (size_t i = j + 1; i < recs.size(); i++) if (recs[i].frame != recs[i - 1].frame + 1) { guest_end(false, "dropped (the undo records skip a frame: a re-simulation would play frames twice)"); P_rs_finish(0xFFFFFFFFu, true); return; }
    static const bool nocross = std::getenv("PSPRECOMP_ROLLBACK_NOCROSS") != nullptr;
    if (nocross && barrier > g.f) { guest_end(false, "dropped (a loading step ran after its frame: rewinding over it is not safe; asking again from a newer frame)"); P_rs_finish(0xFFFFFFFFu, true); return; }
    const double t0 = now_ms();
    ge_quiesce();
    for (size_t i = recs.size(); i-- > j;) apply_undo(recs[i].u);
    uint32_t applied = 0;
    for (auto& [k, bytes] : g.need) {
        size_t at = 0;
        for (uint32_t l = 0; l < 64; l++) if (k.second >> l & 1) {
            const size_t off = (static_cast<size_t>(k.first) * 64 + l) * LINE;
            bool any = false;
            for (int w = 0; w < 64; w += 4) {   // word by word: the pointer words (the host's or ours) stay as they are
                uint32_t theirs_w, mine_w; std::memcpy(&theirs_w, &bytes[at + w], 4); std::memcpy(&mine_w, g_ram + off + w, 4);
                if (is_ptr_word(theirs_w) || is_ptr_word(mine_w) || theirs_w == mine_w) continue;
                std::memcpy(g_ram + off + w, &theirs_w, 4); std::memcpy(shadow + off + w, &theirs_w, 4); any = true;
            }
            if (any) applied++;
            at += LINE;
        }
    }
    st.rs_applied += applied;
    g_resim_on = true; g_ge_resim = true;
    P_resim_begin();
    P_host_load(recs[j].host);
    for (size_t i = j; i < recs.size(); i++) {
        P_host_save(&recs[i].host);
        P_resim_pre(ctx, recs[i].frame);
        run_resim_pass(rdram, ctx);
        P_resim_post(recs[i].frame);
        Undo u; scan_fast(&u);
        recs[i].u = std::move(u);
        recs[i].hash = state_hash(&recs[i].vals);
        { const uint32_t sg = P_sig(); if (i > 0 && sg != recs[i - 1].sig) barrier = std::max(barrier, recs[i].frame + 1); recs[i].sig = sg; }
    }
    P_resim_end();
    g_resim_on = false; g_ge_resim = false;
    st.resyncs++;
    char why[96]; std::snprintf(why, sizeof why, "done (%u lines patched, %zu frames re-simulated, %.1f ms)", applied, recs.size() - j, now_ms() - t0);
    guest_end(true, why);
}

void root_hook(uint8_t* rdram, recomp_context* ctx) {
    g_heartbeat++; g_phase = 1;
    g_psp_io_game_tid.store(std::hash<std::thread::id>()(std::this_thread::get_id()), std::memory_order_relaxed);
    wd_start();
    if (static_cast<uint32_t>(ctx->r[4]) != ROOT_LIST || ctx->r[5] != 1 || ctx->r[6] != 1 || g_resim_on) {
        static const bool lg = std::getenv("PSPRECOMP_ROLLBACK_OTHERPASS_LOG") != nullptr;
        if (lg && tracking && !g_resim_on && !g_in_root) { static int n = 0; if (n++ < 200) std::fprintf(stderr, "[ROLLBACK] other runner call: list %08X mask %llX value %llX at frame %u (in root %d)\n", (uint32_t)ctx->r[4], (unsigned long long)ctx->r[5], (unsigned long long)ctx->r[6], P_frame(), (int)g_in_root); }
        // The loading passes (the root list with mask 2): the net update runs there in lock step (comm_battle.cpp), and a late pad that differs from a guess is re-simulated here too
        // (this pass may be the only one for a while: the game's loading loop calls nothing else).
        if (tracking && !learning && !g_resim_on && static_cast<uint32_t>(ctx->r[4]) == ROOT_LIST && ctx->r[5] == 2 && ctx->r[6] == 2 && P_mode() && dissidia_fight_on() && !g_guest.ready) {
            uint32_t from;
            if (P_take(&from)) {
                mark_io_foreign();
                Undo extra; scan_fast(&extra);   // (what changed since the last recorded pass belongs to its record, as at the start of a gameplay pass)
                append_extra(extra);
                rollback(rdram, ctx, from);
            }
        }
        if (g_between_on && tracking && !g_resim_on && static_cast<uint32_t>(ctx->r[4]) == ROOT_LIST && ctx->r[5] == 2) {   // test (WAITDIFF): what does a loading pass change, with and without a delivered frame?
            std::vector<uint32_t> b4, af; state_hash(&b4); const uint32_t f0 = P_frame();
            g_orig_pump(rdram, ctx);
            state_hash(&af);
            static int n = 0, nc = 0; n++;
            if (af != b4) { nc++; if (nc < 40) { std::fprintf(stderr, "[ROLLBACK] LOADPASS: frame %u -> %u (%s) changed:", f0, P_frame(), P_frame() == f0 ? "NOT delivered" : "delivered"); for (size_t k = 0; k < b4.size() && k < af.size(); k++) if (b4[k] != af[k]) std::fprintf(stderr, " %s", dissidia_state_name((int)k)); std::fprintf(stderr, " (%d of %d loading passes)\n", nc, n); } }
            return;
        }
        g_orig_pump(rdram, ctx); return; }
    struct InPass { InPass() { g_in_root = true; } ~InPass() { g_in_root = false; } } in_pass;   // (the lock-step delivers frames only inside a root pass: see dissidia_rb_in_root_pass)
    if (!P_mode() || !dissidia_fight_on()) { stop(); g_orig_pump(rdram, ctx); return; }
    if (!tracking) {
        {   // the ranges the game thread's reads filled since boot (menus, loading screens) are not battle state: only reads from now on are foreign (they made 97-105 thousand lines foreign)
            std::vector<std::pair<uint32_t, uint32_t>> stale; psp_io_take_game_ranges(&stale); psp_ge_take_list_ranges(&stale);
        }
        init_tracker();
        calibrate();
        tracking = true; learning = true; logic_passes = 0; st = Stats{};
        if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_WARM")) warm_frames = static_cast<uint32_t>(std::max(10, std::atoi(e)));
        std::fprintf(stderr, "[ROLLBACK] on: %zu pages tracked, lock step for %u frames while the lines other threads write are learned\n", elig.size(), warm_frames);
    }
    rs_service();   // resync messages (every pass; never waits)
    mark_io_foreign();
    const bool logic = dissidia_fight_logic_frame();
    if (learning) {
        // around every gameplay pass: what changes before it runs was written by other threads (or by the drawn-only passes, which are not re-run: not state either)
        if (!logic) { g_orig_pump(rdram, ctx); return; }
        const uint32_t lframe = dissidia_comm_rb_frame();
        scan_slice(slice_learn, slice_learn / 2, FOREIGN, nullptr);
        g_orig_pump(rdram, ctx);
        mark_io_foreign();
        scan_slice(slice_learn, slice_learn / 2, INSIDE, nullptr);
        early_hash(lframe);
        if (++logic_passes >= std::max<uint32_t>(warm_frames, 2 * static_cast<uint32_t>((elig.size() + slice_learn - 1) / slice_learn))) {
            learning = false; far_found = false;
            for (uint32_t l = 0; l < OFF_SPAN / LINE; l++) if (outside_cnt[l] >= OUTSIDE_MIN && !(inside_bits[l >> 6] >> (l & 63) & 1)) set_foreign(l);   // streaming buffers, not one-off callbacks
            outside_cnt.clear(); outside_cnt.shrink_to_fit();
            for (size_t i = 0; i < 0; i++) foreign[i] &= ~inside_bits[i];   // lines the passes write too are the game's state: restored (a race with the other writer is the lesser evil)
            inside_bits.clear(); inside_bits.shrink_to_fit();
            { std::map<uint32_t, uint32_t> blk; for (uint32_t l = 0; l < OFF_SPAN / LINE; l++) if (is_foreign(l)) blk[(l * LINE) >> 12]++;
              std::fprintf(stderr, "[ROLLBACK] foreign lines by page:"); int k = 0; for (auto& [pg, c] : blk) if (k++ < 60) std::fprintf(stderr, " %08X(%u)", 0x08000000u + (pg << 12), c); std::fprintf(stderr, "\n"); }
            std::fprintf(stderr, "[ROLLBACK] learned %u foreign lines; prediction and rollback start\n", [] { uint32_t c = 0; for (uint64_t w : foreign) c += __builtin_popcountll(w); return c; }());
        }
        return;
    }
    if (!logic) {
        drawn_since = true;
        const uint32_t fb = P_frame();
        std::vector<uint8_t> hp; P_host_save(&hp);
        std::vector<uint32_t> nl_before; if (g_between_on) state_hash(&nl_before);
        g_orig_pump(rdram, ctx);
        if (g_between_on) { std::vector<uint32_t> a; state_hash(&a); static int nn = 0, nc = 0; nn++; if (a != nl_before) { nc++; if (nc < 30) std::fprintf(stderr, "[ROLLBACK] NONLOGIC: a pass that is not a gameplay frame (frame %u -> %u, drawn-only/not running) changed the state (%d of %d such passes)\n", fb, P_frame(), nc, nn); } }
        if (fb != 0xFFFFFFFFu && P_frame() != fb) {   // a frame was delivered in a pass the engine does not count as gameplay (the battle is not "running": a load, a hold): kept as a marker record, never rolled back across
            Undo u; scan_fast(&u);
            recs.push_back(Rec{fb}); recs.back().u = std::move(u); recs.back().hash = state_hash(&recs.back().vals); recs.back().done = true; recs.back().host = std::move(hp); recs.back().sig = P_sig();
            barrier = std::max(barrier, fb + 1); st.barriers++;
            static int nb = 0; if (nb++ < 30) std::fprintf(stderr, "[ROLLBACK] barrier after frame %u (delivered in a pass that is not a gameplay frame)\n", fb);
            while (recs.size() > MAX_REC) recs.pop_front();
        }
        return;
    }
    const uint32_t frame = P_frame();
    if (g_between_on) {   // test (PSPRECOMP_ROLLBACK_WAITDIFF): does the hashed state change between two gameplay passes (loading loops, other threads)? A rollback undoes such changes and never redoes them
        std::vector<uint32_t> nv; state_hash(&nv);
        if (!g_end_vals.empty() && nv != g_end_vals) { static int n = 0; if (n++ < 60) { std::fprintf(stderr, "[ROLLBACK] BETWEEN: state changed between the pass ending at frame %u and the pass at frame %u:", g_end_frame, frame); for (size_t k = 0; k < nv.size() && k < g_end_vals.size(); k++) if (nv[k] != g_end_vals[k]) std::fprintf(stderr, " %s(%08X>%08X)", dissidia_state_name((int)k), g_end_vals[k], nv[k]); std::fprintf(stderr, " [t %.1f ms ago, %s]\n", now_ms() - g_end_ms, g_wait_end ? "after a wait pass" : "after a delivering pass"); } }
    }
    {   // what changed since the last gameplay pass ended (other threads, callbacks, drawn-only passes): part of the previous record, so a rollback undoes it too
        const double t0 = now_ms();
        mark_io_foreign();
        Undo extra; scan_fast(&extra);
        append_extra(extra);
        drawn_since = false;
        st.scan_us += static_cast<uint64_t>((now_ms() - t0) * 1000);
        // Loading (file reads) keeps state outside the RAM (file positions, the loader's thread): never roll back across a frame it ran in.
        static const bool io_all = std::getenv("PSPRECOMP_ROLLBACK_IO_ALL") != nullptr;   // reads by every thread (the audio streaming too) stop a rollback; default: the game thread's only
        const uint64_t io = io_all ? g_psp_io_activity.load() : g_psp_io_game_activity.load();
        static const bool io_old = std::getenv("PSPRECOMP_ROLLBACK_IO_BARRIER_ALL") != nullptr;   // every game-thread read is a barrier (old rule)
        static uint64_t last_new = 0;
        const bool new_mem = g_io_new_lines != last_new; last_new = g_io_new_lines;
        // A read into memory already known as foreign (the BGM stream's ring refilled once a second) changes nothing the simulation or a rollback could see: no barrier.
        if (io != last_io && (new_mem || io_old)) { last_io = io; barrier = frame; st.barriers++; static int nb = 0; if (nb++ < 30) std::fprintf(stderr, "[ROLLBACK] loading barrier at frame %u (file IO)\n", frame); trace_left = 3; } else last_io = io;
        // A page in a part of memory where nothing was written before started changing: when it did is unknown (the far slice looks rarely), so its undo bytes may be
        // from the wrong moment for a rollback to before now: treated like a loading barrier (the pads before it are awaited, no prediction across).
        if (far_found) { far_found = false; barrier = std::max(barrier, frame); st.far_barriers++; }
    }
    {   // test: PSPRECOMP_ROLLBACK_CORRUPT=<frame>: the second fighter's copy moves fighter 0 a little (a desync to repair)
        static const uint32_t cf = std::getenv("PSPRECOMP_ROLLBACK_CORRUPT") ? static_cast<uint32_t>(std::atoi(std::getenv("PSPRECOMP_ROLLBACK_CORRUPT"))) : 0xFFFFFFFFu;
        if (frame >= cf && frame < cf + 40 && !P_rs_host()) { const uint32_t a = r32(0x089D6A10u + 0) ? r32(r32(0x089D6A10u) + 56) : 0; if (a) { float x; std::memcpy(&x, g_ram + (a & 0x07FFFFFFu) + 0x80, 4); x += 0.25f; std::memcpy(g_ram + (a & 0x07FFFFFFu) + 0x80, &x, 4); std::fprintf(stderr, "[ROLLBACK] test: fighter 0 moved by 0.25 on this copy at frame %u\n", frame); } }
    }
    {   static const uint32_t rf = std::getenv("PSPRECOMP_ROLLBACK_RESYNC_AT") ? static_cast<uint32_t>(std::atoi(std::getenv("PSPRECOMP_ROLLBACK_RESYNC_AT"))) : 0xFFFFFFFFu;   // test: a resync with nothing wrong (how much memory differs by design)
        if (frame == rf) P_rs_request(frame - 6); }
    {   // the by-design differences are learned twice (two moments the copies agree), then a repair leaves them out
        if (noise_at[0] == 0 && !learning) { noise_at[0] = frame + 40; noise_at[1] = frame + 160; }
        // (a request freezes both copies for up to 2-4 s: not while the game is still loading, a loading barrier within the last 90 frames postpones it; PSPRECOMP_ROLLBACK_NOISE_EARLY=1 = old)
        static const bool early = std::getenv("PSPRECOMP_ROLLBACK_NOISE_EARLY") != nullptr;
        for (int k = 0; k < 2; k++) if (noise_at[k] && frame == noise_at[k] && !P_rs_host()) {
            if (!early && frame < barrier + 90 && frame < 3000) { noise_at[k] = frame + 30; if (k == 0 && noise_at[1] < noise_at[0] + 120) noise_at[1] = noise_at[0] + 120; continue; }
            P_rs_request((frame - 12) | NOISE_FLAG);
        }
    }
    g_phase = 2;
    uint32_t from;
    if (g_guest.ready) rs_apply(rdram, ctx);
    else if (P_take(&from)) rollback(rdram, ctx, from);
    else if (force_every() && frame != 0xFFFFFFFFu && frame % force_every() == 0 && frame > 8 && frame - 4 >= barrier) rollback(rdram, ctx, frame - 4);
    else if (std::getenv("PSPRECOMP_ROLLBACK_FORCE_BARRIER") && frame != 0xFFFFFFFFu && frame > 8 && frame == barrier + 2 && forced_for != barrier) {   // test: roll back across the newest barrier with unchanged pads (VERIFY lines say whether that is exact)
        forced_for = barrier;
        std::fprintf(stderr, "[ROLLBACK] test: forced rollback from frame %u across the barrier at frame %u\n", frame - 4, barrier);
        rollback(rdram, ctx, frame - 4);
    }
    const uint64_t rb_before = st.rollbacks;
    // (after a re-simulation every record is done and the shadow is the live memory)
    if (st.frames && st.frames % 600 == 0) log_stats("running");
    g_phase = 3;
    const uint64_t io_pre = g_psp_io_game_activity.load();
    std::vector<uint8_t> host_pre; P_host_save(&host_pre);
    static const bool waitdiff = std::getenv("PSPRECOMP_ROLLBACK_WAITDIFF") != nullptr;   // test: does a pass that delivered no frame (the lock-step waited) change the hashed state?
    std::vector<uint32_t> wd_before; if (waitdiff) state_hash(&wd_before);
    g_orig_pump(rdram, ctx);
    { static const bool pw = std::getenv("PSPRECOMP_ROLLBACK_POSTWAIT") != nullptr; if (pw && st.rollbacks != rb_before) ge_quiesce(); }   // experiment: the GE finishes this pass's list before the next pass starts
    if (waitdiff && P_frame() == frame) {
        std::vector<uint32_t> wd_after; state_hash(&wd_after);
        static int nw = 0, nwc = 0; nw++;
        if (wd_after != wd_before) { nwc++; if (nwc < 40) { std::fprintf(stderr, "[ROLLBACK] WAITDIFF: a pass at frame %u that delivered nothing changed:", frame); for (size_t k = 0; k < wd_before.size() && k < wd_after.size(); k++) if (wd_before[k] != wd_after[k]) std::fprintf(stderr, " %s", dissidia_state_name((int)k)); std::fprintf(stderr, " (%d of %d such passes changed state)\n", nwc, nw); } }
    }
    g_phase = 4;
    static const bool trace_on = std::getenv("PSPRECOMP_ROLLBACK_TRACE") != nullptr;   // per-pass debug lines after a barrier (off by default)
    if (trace_on && trace_left > 0) { trace_left--; std::fprintf(stderr, "[ROLLBACK] trace: pass at frame %u -> %u, %zu records, newest %u\n", frame, P_frame(), recs.size(), recs.empty() ? 0 : recs.back().frame); }
    if (g_between_on) { state_hash(&g_end_vals); g_end_frame = P_frame(); g_end_ms = now_ms(); g_wait_end = P_frame() == frame; }
    mark_io_foreign();
    if (frame != 0xFFFFFFFFu && P_frame() == frame && !recs.empty()) {   // the pass delivered no frame (the lock-step made the game wait): what it changed belongs to the previous record
        Undo u; scan_fast(&u);
        append_extra(u);
    } else if (frame != 0xFFFFFFFFu) {   // the undo record of this pass: what it changed, with the old bytes
        { const uint32_t fa = P_frame(); static int nj = 0; if (fa != frame + 1 && nj++ < 30) std::fprintf(stderr, "[ROLLBACK] a pass moved the frame counter from %u to %u (not by one)\n", frame, fa); }
        const double t0 = now_ms();
        Undo u; scan_fast(&u);
        { static const bool il = std::getenv("PSPRECOMP_ROLLBACK_IOLINES") != nullptr;   // diagnostic: which lines are written only by the passes that ran file IO (the BGM streamer's state)
          if (il) { static std::map<uint32_t, std::pair<uint32_t, uint32_t>> cnt; static uint32_t passes = 0, io_passes = 0; const bool iop = g_psp_io_game_activity.load() != io_pre; passes++; io_passes += iop;
            for (auto& rg : u.r) for (uint32_t o = rg.first; o < rg.first + rg.second; o += LINE) { auto& c = cnt[o]; c.first++; c.second += iop; }
            if (passes % 600 == 0) { std::fprintf(stderr, "[IOLINES] %u passes, %u with game-thread IO; lines written in >=2 IO passes and in no other pass:", passes, io_passes);
              std::map<uint32_t, uint32_t> pg; for (auto& [o, c] : cnt) if (c.second >= 2 && c.first == c.second) pg[(o >> 12)]++;
              for (auto& [q, n] : pg) std::fprintf(stderr, " %08X(%u)", 0x08000000u + (q << 12), n); std::fprintf(stderr, "\n"); } } }
        st.undo_bytes += u.b.size(); st.undo_lines += u.b.size() / LINE; st.undo_n++;
        recs.push_back(Rec{frame});
        recs.back().u = std::move(u);
        recs.back().hash = state_hash(&recs.back().vals);
        recs.back().done = true;
        recs.back().host = std::move(host_pre);
        { const uint32_t sg = P_sig(); if (recs.size() > 1 && sg != recs[recs.size() - 2].sig) { barrier = std::max(barrier, frame + 1); st.barriers++; static int nb = 0; if (nb++ < 30) std::fprintf(stderr, "[ROLLBACK] barrier after frame %u (tag machinery state changed)\n", frame); } recs.back().sig = sg; }
        while (recs.size() > (g_guest.on ? 360u : MAX_REC)) recs.pop_front();   // (a resync in progress needs the records back to its frame)
        st.scan_us += static_cast<uint64_t>((now_ms() - t0) * 1000); st.scan_n++;
        st.frames++;
        if (st.frames == 120) { log_stats("first 120 frames"); st.scan_us = st.scan_n = st.undo_bytes = st.undo_lines = st.undo_n = 0; }
    }
}

}  // namespace rb

}  // namespace

bool dissidia_rb_resim_active() { return rb::g_resim_on; }
bool dissidia_rb_in_root_pass() { return rb::g_in_root; }
bool dissidia_rb_ready() { return rb::tracking && !rb::learning; }
bool dissidia_rb_predict_ok(uint32_t floor) { return rb::tracking && !rb::learning && floor >= rb::barrier; }
bool dissidia_rb_vals(uint32_t frame, std::vector<uint32_t>* v) {   // the state values after a frame's pass (for the desync check of confirmed frames)
    for (size_t i = rb::recs.size(); i-- > 0;) if (rb::recs[i].frame == frame && rb::recs[i].done) { *v = rb::recs[i].vals; return true; }
    return false;
}
uint32_t dissidia_rb_barrier() { return rb::barrier; }
void dissidia_rb_note_barrier(uint32_t frame) { if (frame > rb::barrier) { rb::barrier = frame; rb::st.barriers++; } }
bool dissidia_rb_hash(uint32_t frame, uint32_t* h) {
    for (size_t i = rb::recs.size(); i-- > 0;) if (rb::recs[i].frame == frame && rb::recs[i].done) { *h = rb::recs[i].hash; return true; }
    auto e = rb::early.find(frame);
    if (e != rb::early.end()) { *h = e->second.hash; return true; }
    return false;
}
// The hashed values of a frame (for the log of a difference): how many were copied.
int dissidia_rb_vals(uint32_t frame, uint32_t* v, int max) {
    const std::vector<uint32_t>* src = nullptr;
    for (size_t i = rb::recs.size(); i-- > 0;) if (rb::recs[i].frame == frame && rb::recs[i].done) { src = &rb::recs[i].vals; break; }
    if (!src) { auto e = rb::early.find(frame); if (e != rb::early.end()) src = &e->second.vals; }
    if (!src) return 0;
    const int n = std::min<int>(max, static_cast<int>(src->size()));
    for (int i = 0; i < n; i++) v[i] = (*src)[i];
    return n;
}
const char* dissidia_rb_val_name(int i) { return dissidia_state_name(i); }

void dissidia_rollback_install(uint8_t* rdram) {
    g_ram = rdram;
    const char* e = std::getenv("PSPRECOMP_ROLLBACK_PROBE");
    g_probe = e ? std::atoi(e) : 0;
    const bool engine = !((e = std::getenv("PSPRECOMP_ROLLBACK")) && e[0] == '0');
    if (g_probe < 1 && !engine) return;
    if (g_probe < 1) {
        g_orig_pump = psp_dispatch_probe_lookup(RUNNER);
        if (!g_orig_pump) { std::fprintf(stderr, "[ROLLBACK] task runner not found\n"); return; }
        psp_dispatch_register(RUNNER, rb::root_hook);
        std::fprintf(stderr, "[ROLLBACK] rollback netcode on (max %s frames ahead)\n", std::getenv("PSPRECOMP_ROLLBACK_MAX") ? std::getenv("PSPRECOMP_ROLLBACK_MAX") : "8");
        return;
    }
    g_orig_pump = psp_dispatch_probe_lookup(RUNNER);
    if (!g_orig_pump) { std::fprintf(stderr, "[ROLLBACK] frame loop not found\n"); return; }
    psp_dispatch_register(RUNNER, g_probe == 3 ? probe3 : pump_probe);
    std::fprintf(stderr, "[ROLLBACK] probe %d on\n", g_probe);
}
