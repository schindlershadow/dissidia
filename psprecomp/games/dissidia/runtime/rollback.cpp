// games/dissidia/runtime/rollback.cpp - GGPO-style rollback netcode for online 1-on-1 battles (PSPRECOMP_ROLLBACK=1).
// See docs/multiplayer.md "Rollback".
//
// PSPRECOMP_ROLLBACK_PROBE=1 (diagnostic): per frame of the game's frame loop (FUN_088EC010), which guest memory changed outside
// and inside the loop, as 4 KB pages / bytes, and which 64 KB blocks keep changing.
#include "psp_game_module.h"
#include "psp_runtime.h"
#include "hle/psp_hle.h"
#include "recomp.h"

#include <algorithm>
#include <atomic>
#include <thread>
#include <csignal>
#include <execinfo.h>
#include <pthread.h>
#include <unistd.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <vector>

bool dissidia_fight_logic_frame();   // framerate.cpp
bool dissidia_fight_on();
extern std::atomic<uint64_t> g_psp_io_activity;   // hle/psp_hle_io.cpp
bool dissidia_comm_rb_pads_changed(bool clear);
bool dissidia_comm_rb_mode();                                  // comm_battle.cpp
uint32_t dissidia_comm_rb_frame();
bool dissidia_comm_rb_take(uint32_t* from);
void dissidia_comm_rb_resim_pre(uint32_t frame);
void dissidia_comm_rb_resim_post(uint32_t frame);
void dissidia_comm_rb_stats(uint64_t* rollbacks, uint64_t* frames, uint64_t* predicted);
int dissidia_state_values(uint32_t* v, int max);   // netplay.cpp
const char* dissidia_state_name(int i);
int dissidia_state_max();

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
    for (auto& f : flags) w32(f.first + 40u, f.second);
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

// PSPRECOMP_ROLLBACK_WATCHDOG=1 (diagnostic): if the game thread does not enter a root pass for 3 s while a rollback battle runs, log where it is.
std::atomic<uint64_t> g_heartbeat{0};
std::atomic<int> g_phase{0};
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

namespace rb {

constexpr uint32_t LINE = 64, PAGE_SHIFT = 12;
constexpr uint32_t OFF_SPAN = 0x08000000u;
constexpr uint32_t WARM_DEFAULT = 150;      // gameplay frames in lock step while the shared (foreign) lines are learned
constexpr uint32_t SETTLE_FRAMES = 600;    // after the warm-up every page is looked at every frame for this long, then only the hot ones and a slice
constexpr uint32_t OUTSIDE_MIN = 6;        // a line written between passes in this many learning frames and never inside one belongs to another thread
constexpr uint32_t MAX_REC = 48;           // frames of undo kept
constexpr uint32_t COLD_SLICE = 4096;       // cold pages looked at per frame
constexpr uint32_t T_RESIM[3] = {0x08872F08u, 0x08865278u, 0x08864DD8u};

bool eligible(uint32_t page) { const uint32_t off = page << PAGE_SHIFT; return (off >= 0x00800000u && off < 0x03E00000u) || (off >= 0x04800000u && off < 0x06780000u); }   // user RAM and the model pool (high RAM below the sound heap: the sound thread shares that)

struct Undo { std::vector<std::pair<uint32_t, uint32_t>> r; std::vector<uint8_t> b; };   // (offset, length) and the old bytes
struct Rec { uint32_t frame = 0; Undo u; uint32_t hash = 0; bool done = false; std::vector<uint32_t> vals; };

uint8_t* shadow = nullptr;
std::vector<uint64_t> foreign;             // one bit per 64-byte line: written by others (only outside the passes)
std::vector<uint8_t> outside_cnt;          // (learning) in how many passes' gaps a line changed
std::vector<uint64_t> inside_bits;         // (learning) lines the game thread's passes wrote
std::vector<uint32_t> elig;                // eligible pages
std::vector<uint8_t> is_hot;
std::vector<uint32_t> hot;
uint32_t cold_cursor = 0;
std::deque<Rec> recs;
bool tracking = false, learning = false, drawn_since = false;
uint64_t last_io = 0;
uint32_t barrier = 0;
uint32_t logic_passes = 0, warm_frames = WARM_DEFAULT;
bool g_resim_on = false;

// statistics
struct Stats {
    uint64_t frames = 0, undo_bytes = 0, undo_lines = 0, late = 0, scan_us = 0, scan_n = 0;
    uint64_t rollbacks = 0, resim_frames = 0, resim_us = 0, restore_us = 0, max_depth = 0, no_rec = 0;
    uint64_t hist[10] = {}, barriers = 0, crossed = 0;
} st;

uint32_t force_every() { static const uint32_t e = [] { const char* v = std::getenv("PSPRECOMP_ROLLBACK_FORCE"); return v ? static_cast<uint32_t>(std::atoi(v)) : 0u; }(); return e; }   // test: roll back 4 frames every N frames with unchanged pads
bool log_on() { static const bool on = std::getenv("PSPRECOMP_ROLLBACK_LOG") != nullptr; return on; }
bool is_foreign(uint32_t line) { return foreign[line >> 6] >> (line & 63) & 1; }
void set_foreign(uint32_t line) { foreign[line >> 6] |= 1ull << (line & 63); }

void init_tracker() {
    shadow = static_cast<uint8_t*>(std::calloc(OFF_SPAN, 1));
    foreign.assign(OFF_SPAN / LINE / 64, 0);
    inside_bits.assign(OFF_SPAN / LINE / 64, 0);
    outside_cnt.assign(OFF_SPAN / LINE, 0);
    is_hot.assign(OFF_SPAN >> PAGE_SHIFT, 0);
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
    if (!is_hot[p]) { is_hot[p] = 1; hot.push_back(p); }
    return n;
}
void scan_all(Mode m, Undo* u) { for (uint32_t p : elig) scan_page(p, m, u); }
// The hot pages every time, and a slice of the others (a page that changes for the first time is then found, and counted as late).
void scan_fast(Undo* u, Mode m = UNDO) {
    static const bool full = std::getenv("PSPRECOMP_ROLLBACK_FULLSCAN") != nullptr;   // test: look at every page every frame (exact, 4 ms)
    if (full || st.frames < SETTLE_FRAMES) { for (uint32_t p : elig) if (scan_page(p, m, u) && !is_hot[p]) st.late++; return; }
    for (size_t i = 0; i < hot.size(); i++) scan_page(hot[i], m, u);
    for (uint32_t k = 0; k < COLD_SLICE && !elig.empty(); k++) {
        const uint32_t p = elig[cold_cursor++ % elig.size()];
        if (is_hot[p]) continue;
        if (scan_page(p, m, u)) st.late++;
    }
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

void log_stats(const char* why) {
    uint64_t rb, fr, pr; dissidia_comm_rb_stats(&rb, &fr, &pr);
    std::fprintf(stderr, "[ROLLBACK] %s: %llu frames tracked, undo %.0f B / %.1f lines per frame (hot pages %zu, late-found lines %llu, foreign lines %u), scan %.2f ms/frame; "
                 "%llu predicted frames, %llu rollbacks, %llu frames re-simulated (max depth %llu, %.2f ms per re-simulated frame, restore %.2f ms per rollback), %llu without undo\n",
                 why, (unsigned long long)st.frames, st.frames ? (double)st.undo_bytes / st.frames : 0.0, st.frames ? (double)st.undo_lines / st.frames : 0.0, hot.size(),
                 (unsigned long long)st.late, [] { uint32_t c = 0; for (uint64_t w : foreign) c += __builtin_popcountll(w); return c; }(),
                 st.scan_n ? st.scan_us / 1000.0 / st.scan_n : 0.0, (unsigned long long)pr, (unsigned long long)st.rollbacks, (unsigned long long)st.resim_frames,
                 (unsigned long long)st.max_depth, st.resim_frames ? st.resim_us / 1000.0 / st.resim_frames : 0.0, st.rollbacks ? st.restore_us / 1000.0 / st.rollbacks : 0.0,
                 (unsigned long long)st.no_rec);
    std::fprintf(stderr, "[ROLLBACK] loading barriers %llu (a rollback never crosses one: lock step until the pads before it are in), rollbacks that did cross one %llu\n", (unsigned long long)st.barriers, (unsigned long long)st.crossed);
    std::fprintf(stderr, "[ROLLBACK] depth histogram (frames re-simulated per rollback, 1..9+):");
    for (int i = 1; i < 10; i++) std::fprintf(stderr, " %llu", (unsigned long long)st.hist[i]);
    std::fprintf(stderr, "\n");
    (void)rb; (void)fr;
}

void stop() {
    if (!tracking) return;
    log_stats("battle over");
    tracking = false;
    free_tracker();
}

void run_resim_pass(uint8_t* rdram, recomp_context* ctx) {
    recomp_context saved = *ctx;
    std::vector<std::pair<uint32_t, uint32_t>> flags;
    uint32_t t = r32(ROOT_LIST + 4u);
    for (int i = 0; i < 100 && t >= 0x08800000u && t < 0x0A000000u; i++, t = r32(t + 52u)) {
        bool keep = false;
        for (uint32_t f : T_RESIM) keep |= r32(t) == f;
        if (!keep) { flags.push_back({t, r32(t + 40u)}); w32(t + 40u, 0u); }
    }
    g_orig_pump(rdram, ctx);
    for (auto& f : flags) w32(f.first + 40u, f.second);
    *ctx = saved;
}

// Rewind to the start of the pass of `from` and run the passes up to the one about to start again with the pads known now.
void rollback(uint8_t* rdram, recomp_context* ctx, uint32_t from) {
    size_t j = recs.size();
    for (size_t i = 0; i < recs.size(); i++) if (recs[i].frame == from && recs[i].done) { j = i; break; }
    if (j == recs.size()) { st.no_rec++; std::fprintf(stderr, "[ROLLBACK] cannot re-simulate from frame %u: no undo record (oldest %u)\n", from, recs.empty() ? 0 : recs.front().frame); return; }
    if (from < barrier) { st.crossed++; std::fprintf(stderr, "[ROLLBACK] warning: re-simulating from frame %u across a loading barrier at frame %u\n", from, barrier); }
    const double t0 = now_ms();
    std::vector<uint32_t> old_hash; for (size_t i = j; i < recs.size(); i++) old_hash.push_back(recs[i].hash);
    for (size_t i = recs.size(); i-- > j;) apply_undo(recs[i].u);
    const double t1 = now_ms();
    g_resim_on = true;
    dissidia_comm_rb_pads_changed(true);
    const size_t n = recs.size() - j;
    for (size_t i = j; i < recs.size(); i++) {
        dissidia_comm_rb_resim_pre(recs[i].frame);
        run_resim_pass(rdram, ctx);
        dissidia_comm_rb_resim_post(recs[i].frame);
        Undo u; scan_fast(&u);
        recs[i].u = std::move(u);
        std::vector<uint32_t> oldv = std::move(recs[i].vals);
        recs[i].hash = state_hash(&recs[i].vals);
        if (force_every() && !dissidia_comm_rb_pads_changed(false) && recs[i].hash != old_hash[i - j]) for (size_t k = 0, shown = 0; k < oldv.size() && k < recs[i].vals.size() && shown < 6; k++) if (oldv[k] != recs[i].vals[k]) { shown++; std::fprintf(stderr, "[ROLLBACK]   %s: %08X now, %08X before\n", dissidia_state_name((int)k), recs[i].vals[k], oldv[k]); }
        if (force_every() && !dissidia_comm_rb_pads_changed(false) && recs[i].hash != old_hash[i - j]) std::fprintf(stderr, "[ROLLBACK] VERIFY: frame %u hash %08X after the re-simulation, %08X before\n", recs[i].frame, recs[i].hash, old_hash[i - j]);
    }
    g_resim_on = false;
    const double t2 = now_ms();
    st.rollbacks++; st.resim_frames += n; st.resim_us += static_cast<uint64_t>((t2 - t1) * 1000); st.restore_us += static_cast<uint64_t>((t1 - t0) * 1000);
    st.max_depth = std::max<uint64_t>(st.max_depth, n);
    st.hist[std::min<size_t>(n, 9)]++;
    if (log_on()) std::fprintf(stderr, "[ROLLBACK] rolled back to frame %u, re-simulated %zu frame(s) in %.2f ms (restore %.2f ms), now at frame %u\n", from, n, t2 - t1, t1 - t0, dissidia_comm_rb_frame());
}

void root_hook(uint8_t* rdram, recomp_context* ctx) {
    g_heartbeat++; g_phase = 1;
    wd_start();
    if (static_cast<uint32_t>(ctx->r[4]) != ROOT_LIST || ctx->r[5] != 1 || ctx->r[6] != 1 || g_resim_on) { g_orig_pump(rdram, ctx); return; }
    if (!dissidia_comm_rb_mode() || !dissidia_fight_on()) { stop(); g_orig_pump(rdram, ctx); return; }
    if (!tracking) {
        init_tracker();
        tracking = true; learning = true; logic_passes = 0; st = Stats{};
        if (const char* e = std::getenv("PSPRECOMP_ROLLBACK_WARM")) warm_frames = static_cast<uint32_t>(std::max(10, std::atoi(e)));
        std::fprintf(stderr, "[ROLLBACK] on: %zu pages tracked, lock step for %u frames while the lines other threads write are learned\n", elig.size(), warm_frames);
    }
    const bool logic = dissidia_fight_logic_frame();
    if (learning) {
        // every root pass (also the drawn-only ones): what changes before it runs was written by other threads
        scan_all(FOREIGN, nullptr);
        g_orig_pump(rdram, ctx);
        scan_all(INSIDE, nullptr);
        if (logic && ++logic_passes >= warm_frames) {
            learning = false;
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
    if (!logic) { drawn_since = true; g_orig_pump(rdram, ctx); return; }
    const uint32_t frame = dissidia_comm_rb_frame();
    {   // what changed since the last gameplay pass ended (other threads, callbacks, drawn-only passes): part of the previous record, so a rollback undoes it too
        const double t0 = now_ms();
        Undo extra; scan_fast(&extra);
        if (!recs.empty()) { Undo& u = recs.back().u; u.r.insert(u.r.end(), extra.r.begin(), extra.r.end()); u.b.insert(u.b.end(), extra.b.begin(), extra.b.end()); }
        drawn_since = false;
        st.scan_us += static_cast<uint64_t>((now_ms() - t0) * 1000);
        // Loading (file reads) keeps state outside the RAM (file positions, the loader's thread): never roll back across a frame it ran in.
        const uint64_t io = g_psp_io_activity.load();
        if (io != last_io) { last_io = io; barrier = frame; st.barriers++; }
    }
    g_phase = 2;
    uint32_t from;
    if (dissidia_comm_rb_take(&from)) rollback(rdram, ctx, from);
    else if (force_every() && frame != 0xFFFFFFFFu && frame % force_every() == 0 && frame > 8) rollback(rdram, ctx, frame - 4);
    // (after a re-simulation every record is done and the shadow is the live memory)
    if (st.frames && st.frames % 600 == 0) log_stats("running");
    g_phase = 3;
    g_orig_pump(rdram, ctx);
    g_phase = 4;
    if (frame != 0xFFFFFFFFu) {   // the undo record of this pass: what it changed, with the old bytes
        const double t0 = now_ms();
        Undo u; scan_fast(&u);
        st.undo_bytes += u.b.size(); st.undo_lines += u.b.size() / LINE;
        recs.push_back(Rec{frame});
        recs.back().u = std::move(u);
        recs.back().hash = state_hash(&recs.back().vals);
        recs.back().done = true;
        while (recs.size() > MAX_REC) recs.pop_front();
        st.scan_us += static_cast<uint64_t>((now_ms() - t0) * 1000); st.scan_n++;
        st.frames++;
    }
}

}  // namespace rb

}  // namespace

bool dissidia_rb_predict_ok(uint32_t floor) { return rb::tracking && !rb::learning && floor >= rb::barrier; }
bool dissidia_rb_hash(uint32_t frame, uint32_t* h) {
    for (size_t i = rb::recs.size(); i-- > 0;) if (rb::recs[i].frame == frame && rb::recs[i].done) { *h = rb::recs[i].hash; return true; }
    return false;
}

void dissidia_rollback_install(uint8_t* rdram) {
    g_ram = rdram;
    const char* e = std::getenv("PSPRECOMP_ROLLBACK_PROBE");
    g_probe = e ? std::atoi(e) : 0;
    const bool engine = (e = std::getenv("PSPRECOMP_ROLLBACK")) && e[0] && e[0] != '0';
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
