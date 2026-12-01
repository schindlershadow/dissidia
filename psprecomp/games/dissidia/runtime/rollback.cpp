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
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

bool dissidia_fight_logic_frame();   // framerate.cpp
bool dissidia_fight_on();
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

}  // namespace

void dissidia_rollback_install(uint8_t* rdram) {
    g_ram = rdram;
    const char* e = std::getenv("PSPRECOMP_ROLLBACK_PROBE");
    g_probe = e ? std::atoi(e) : 0;
    if (g_probe < 1) return;
    g_orig_pump = psp_dispatch_probe_lookup(RUNNER);
    if (!g_orig_pump) { std::fprintf(stderr, "[ROLLBACK] frame loop not found\n"); return; }
    psp_dispatch_register(RUNNER, g_probe == 3 ? probe3 : pump_probe);
    std::fprintf(stderr, "[ROLLBACK] probe %d on\n", g_probe);
}
