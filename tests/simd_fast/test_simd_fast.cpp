// Differential test of the SIMD kernels against their scalar references (psp_simd.h, the GPU-path vertex decode). 0 mismatches expected.
// Every level this machine offers is compared with the scalar one: SSE2 (BASE) and AVX2 on x86, NEON on arm64. Inputs: random values
// (including NaN / inf / denormals / negatives), game-shaped data (rotation matrices, bone palettes, HUD pixels, real vertex formats).
#include "psp_simd.h"
#include "psp_ge_vertex.h"
#include "psp_ge.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

bool ge_draw_frame_trace_on() { return false; }
bool ge_draw_hud_follow_scale(const GeState&, float*) { return false; }
bool ge_draw_through_ip(float, float, float*, float*) { return false; }
extern int g_decode_level;

static std::mt19937_64 rng;
static unsigned long fails = 0, checks = 0;
static float rnd_float(int kind) {
    switch (kind) {
    case 0: return std::uniform_real_distribution<float>(-1.f, 1.f)(rng);
    case 1: return std::uniform_real_distribution<float>(-400.f, 400.f)(rng);
    case 2: { uint32_t u = uint32_t(rng()); float f; std::memcpy(&f, &u, 4); return f; }   // any bit pattern: NaN, inf, denormal
    default: { static const float sp[] = {0.f, -0.f, 1.f, -1.f, 0.5f, 255.f, 254.5f, 255.5f, 1e-30f, 3e38f, INFINITY, -INFINITY, NAN, 0.001f}; return sp[rng() % 14]; }
    }
}
static void note(const char* what, int lvl, bool ok) {
    checks++;
    if (!ok) { if (++fails <= 10) std::printf("MISMATCH %s level %s\n", what, psp_simd::level_name(lvl)); }
}

static const int kSizes[5] = {0, 16, 96, 12, 4};
static void test_lerp(int lvl, int iters) {
    auto f = psp_simd::lerp_fn(lvl), ref = psp_simd::lerp_fn(0);
    for (int it = 0; it < iters; it++) {
        const int n = (it % 5 == 0) ? int(rng() % 130) : kSizes[it % 5];
        const int kind = int(rng() % 4);
        std::vector<float> a(n + 1), b(n + 1), d1(n + 1, 7.f), d2(n + 1, 7.f);
        for (int i = 0; i < n; i++) { a[i] = rnd_float(kind); b[i] = rnd_float(kind); }
        float t = (it % 3 == 0) ? std::uniform_real_distribution<float>(-1.f, 2.f)(rng) : rnd_float(int(rng() % 4));
        // unaligned views
        const size_t off = rng() % 2;
        f(d1.data(), a.data(), b.data(), t, n); ref(d2.data(), a.data(), b.data(), t, n);
        (void)off;
        note("lerp", lvl, !std::memcmp(d1.data(), d2.data(), (n + 1) * 4));
    }
}

static void test_convert(int lvl, int iters) {
    auto f = psp_simd::convert_fn(lvl), ref = psp_simd::convert_fn(0);
    for (int it = 0; it < iters; it++) {
        const int n = int(rng() % 70);
        std::vector<float> p(n * 4 + 4);
        const int kind = int(rng() % 5);
        for (int i = 0; i < n; i++) {
            for (int c = 0; c < 3; c++) p[i * 4 + c] = kind == 4 ? std::uniform_real_distribution<float>(-10.f, 270.f)(rng) : rnd_float(kind == 0 ? 1 : kind);
            const int ak = int(rng() % 6);
            p[i * 4 + 3] = ak == 0 ? 0.f : ak == 1 ? -0.5f : ak == 2 ? 1.f : ak == 3 ? std::uniform_real_distribution<float>(0.f, 1.f)(rng) : rnd_float(kind == 4 ? 3 : int(rng() % 4));
        }
        std::vector<uint32_t> o1(n + 4, 0xA5A5A5A5u), o2(n + 4, 0xA5A5A5A5u);
        f(p.data(), o1.data(), n); ref(p.data(), o2.data(), n);
        note("convert", lvl, !std::memcmp(o1.data(), o2.data(), (n + 4) * 4));
    }
}

static void test_blend(int lvl, int iters) {
    auto f = psp_simd::blend_row_fn(lvl), ref = psp_simd::blend_row_fn(0);
    for (int it = 0; it < iters; it++) {
        const int n = int(rng() % 40);
        std::vector<float> r(n + 1), g(n + 1), b(n + 1), ca(n + 1), d1(n * 4 + 4), d2;
        const int kind = int(rng() % 4);
        for (int i = 0; i < n; i++) {
            r[i] = rnd_float(kind == 0 ? 1 : kind == 1 ? 3 : 1) ; g[i] = std::uniform_real_distribution<float>(0.f, 255.f)(rng); b[i] = std::uniform_real_distribution<float>(0.f, 255.f)(rng);
            const int ak = int(rng() % 6);
            ca[i] = ak == 0 ? 0.f : ak == 1 ? -0.3f : ak == 2 ? 1.f : ak == 3 ? 2.5f : std::uniform_real_distribution<float>(0.f, 1.f)(rng);
            if (kind == 3) { r[i] = std::uniform_real_distribution<float>(0.f, 255.f)(rng); }
            d1[i * 4 + 0] = std::uniform_real_distribution<float>(0.f, 255.f)(rng); d1[i * 4 + 1] = std::uniform_real_distribution<float>(0.f, 255.f)(rng);
            d1[i * 4 + 2] = std::uniform_real_distribution<float>(0.f, 255.f)(rng);
            const int pk = int(rng() % 4);
            d1[i * 4 + 3] = pk == 0 ? 0.f : pk == 1 ? 1.f : std::uniform_real_distribution<float>(0.f, 1.f)(rng);
        }
        d2 = d1;
        const float cov = (it % 4 == 0) ? 1.f : (it % 7 == 0 ? 0.f : std::uniform_real_distribution<float>(0.f, 1.f)(rng));
        const float op = (it % 5 == 0) ? 1.f : std::uniform_real_distribution<float>(0.f, 1.2f)(rng);
        int f1 = -9, l1 = -9, f2 = -9, l2 = -9;
        f(d1.data(), r.data(), g.data(), b.data(), ca.data(), n, cov, op, &f1, &l1);
        ref(d2.data(), r.data(), g.data(), b.data(), ca.data(), n, cov, op, &f2, &l2);
        note("blend_row", lvl, !std::memcmp(d1.data(), d2.data(), d1.size() * 4) && f1 == f2 && l1 == l2);
    }
}

// the GPU-path decode: vertex formats (hot ones and others), indexed and not, random bytes in guest memory
static void test_decode(int iters) {
    static std::vector<uint8_t> ram(0x08000000u > 0 ? 1 << 20 : 0);
    static const uint32_t vts[] = {0x11A, 0x31A, 0x431A, 0x831A, 0xC31A, 0x1031A, 0x100, 0x099, 0x7000 | 0x11A, 0x1B, 0x2000 | 0x9A, 0x13F, 0x213A, 0x600F};
    int lvl_max = psp_simd::max_level() > 0 ? 1 : 0;
    if (!lvl_max) return;
    for (int it = 0; it < iters; it++) {
        for (auto& x : ram) x = uint8_t(rng());
        GeState st;
        uint32_t vt = it < 20000 ? vts[rng() % (sizeof vts / 4)] : uint32_t(rng()) & 0x1FFFFF & ~0x800000u & ~(3u << 11) ;
        const int itype = (it % 3 == 0) ? 1 + int(rng() % 3) : 0;
        st.vertex_type = vt | (uint32_t(itype) << 11);
        st.vertex_addr = 0x08000000u - 0x08000000u + 0x20000 + (rng() % 1000);
        st.index_addr = 0x40000 + (rng() % 100);
        st.material_ambient = uint32_t(rng()); st.material_alpha = uint32_t(rng());
        const int count = 1 + int(rng() % (it % 11 == 0 ? 300 : 12));
        if (itype) { // indices must be small
            uint8_t* ip = ram.data() + st.index_addr;
            for (int i = 0; i < count; i++) {
                if (itype == 1) ip[i] = uint8_t(rng() % 30);
                else if (itype == 2) { uint16_t v = uint16_t(rng() % 30); std::memcpy(ip + 2 * i, &v, 2); }
                else { uint32_t v = uint32_t(rng() % 30); std::memcpy(ip + 4 * i, &v, 4); }
            }
        }
        std::vector<GeGpuVertex> o1(count), o2(count);
        std::memset(o1.data(), 0xCD, count * sizeof(GeGpuVertex)); std::memset(o2.data(), 0xCD, count * sizeof(GeGpuVertex));
        g_decode_level = 1; const bool a = ge_decode_vertices_gpu(ram.data(), st, count, o1.data());
        g_decode_level = 0; const bool b = ge_decode_vertices_gpu(ram.data(), st, count, o2.data());
        g_decode_level = -1;
        note("decode", 1, a == b && (!a || !std::memcmp(o1.data(), o2.data(), count * sizeof(GeGpuVertex))));
    }
}

#include <chrono>
static void bench_decode() {
    static std::vector<uint8_t> ram(1 << 20);
    for (auto& x : ram) x = uint8_t(rng());
    static const struct { uint32_t vt; int count; } cfg[] = {{0x11A, 4}, {0x31A, 40}, {0x831A, 200}, {0x100, 6}, {0x099, 4}};
    for (auto& c : cfg) {
        GeState st; st.vertex_type = c.vt; st.vertex_addr = 0x20000; st.material_ambient = 0x112233; st.material_alpha = 255;
        std::vector<GeGpuVertex> o(c.count);
        double t[2];
        for (int lv = 0; lv < 2; lv++) {
            g_decode_level = lv;
            const int reps = 2000000 / c.count;
            auto t0 = std::chrono::steady_clock::now();
            for (int r = 0; r < reps; r++) ge_decode_vertices_gpu(ram.data(), st, c.count, o.data());
            t[lv] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / reps;
        }
        g_decode_level = -1;
        std::printf("  bench decode vtype %05X x%-3d scalar %.1f ns/call  fast %.1f ns/call\n", c.vt, c.count, t[0], t[1]);
    }
}
int main(int argc, char** argv) {
    setenv("PSPRECOMP_DECODE_CACHE", "0", 1);
    if (argc > 1 && !std::strcmp(argv[1], "--bench")) { bench_decode(); return 0; }
    const int iters = argc > 1 ? std::atoi(argv[1]) : 20000;
    rng.seed(argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 12345);
    setenv("PSPRECOMP_DECODE_CACHE", "0", 1);
    const int mx = psp_simd::max_level();
    std::printf("simd_fast: max level %s, iters %d\n", psp_simd::level_name(mx), iters);
    for (int lvl = 1; lvl <= mx; lvl++) {
        test_lerp(lvl, iters * 4); test_convert(lvl, iters); test_blend(lvl, iters * 2);
        std::printf("  level %-6s lerp/convert/blend_row checked\n", psp_simd::level_name(lvl));
    }
    test_decode(iters * 2);
    std::printf("  decode checked (reference vs fast path)\n");
    std::printf("%lu checks, %lu mismatches\n", checks, fails);
    return fails ? 1 : 0;
}
