// Differential test + bench: vfpu_dot (dispatch), vfpu_dot_sse2, vfpu_dot_avx2 vs vfpu_dot_reference (bit-exact).
// Usage: test_vfpu_dot [millions_of_cases] [seed] [--bench]
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <chrono>
float vfpu_dot_reference(const float a[4], const float b[4]);
float vfpu_dot(const float a[4], const float b[4]);
float vfpu_dot_sse2(const float a[4], const float b[4]);
float vfpu_dot_avx2(const float a[4], const float b[4]);

static uint64_t s0, s1;
static inline uint64_t rnd() { uint64_t x = s0, y = s1; s0 = y; x ^= x << 23; s1 = x ^ y ^ (x >> 17) ^ (y >> 26); return s1 + y; }
static inline uint32_t r32() { return (uint32_t)(rnd() >> 16); }
static inline bool both_nan_or_same(float a, float b) { uint32_t x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); return x == y; }

// One biased random float.
static uint32_t gen(int mode, uint32_t base_exp) {
    uint32_t sign = (r32() & 1) << 31, m = r32() & 0x7FFFFF;
    switch (mode) {
    case 0: return r32();                                          // anything
    case 1: return sign | ((base_exp + (r32() % 5) - 2) << 23) | m;      // clustered exponents
    case 2: return sign | ((base_exp + (r32() % 70)) << 23) | m;         // spread near alignment limit (28+)
    case 3: { static const uint32_t sp[] = {0, 0x80000000u, 0x7F800000u, 0xFF800000u, 0x7FC00000u, 0x00000001u, 0x007FFFFFu, 0x00800000u, 0x3F800000u, 0xBF800000u, 0x7F7FFFFFu};
              return sp[r32() % 11]; }
    case 4: return sign | ((base_exp + (r32() & 3)) << 23) | (m & 0x7FF000) | ((r32() & 1) ? 0 : (r32() & 7));  // few mantissa bits: ties
    case 5: return sign | ((r32() % 3 == 0 ? r32() % 4 : base_exp) << 23) | m; // denormal/tiny mixes
    default: return sign | ((r32() % 254 + 1) << 23) | m;
    }
}

int main(int argc, char** argv) {
    double M = argc > 1 && argv[1][0] != '-' ? atof(argv[1]) : 10;
    uint64_t seed = argc > 2 && argv[2][0] != '-' ? strtoull(argv[2], 0, 0) : 1;
    bool bench = false;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--bench")) bench = true;
    s0 = seed * 0x9E3779B97F4A7C15ull + 1; s1 = seed ^ 0xD1B54A32D192ED03ull;
    for (int i = 0; i < 20; i++) rnd();
    uint64_t n = (uint64_t)(M * 1e6), bad[3] = {0, 0, 0};
    __builtin_cpu_init();
    bool avx2 = __builtin_cpu_supports("avx2");
    for (uint64_t k = 0; k < n; k++) {
        uint32_t base = 100 + r32() % 60;
        int mode = r32() % 8; if (mode > 5) mode = 1 + (mode - 6) * 0;
        int mixmode = r32() % 4;  // 0: all same mode, else per-lane mixing
        uint32_t A[4], B[4], c = 0;
        // cancellation: b2 = -b1 style pairs
        for (int i = 0; i < 4; i++) {
            int m1 = mixmode ? (r32() % 7) : mode, m2 = mixmode ? (r32() % 7) : mode;
            A[i] = gen(m1, base); B[i] = gen(m2, 253 - base + 0);
        }
        c = r32() % 6;
        if (c == 0) { A[1] = A[0]; B[1] = B[0] ^ 0x80000000u; }                       // exact cancel
        else if (c == 1) { A[1] = A[0] ^ ((r32() & 1) << 31); B[1] = B[0] ^ 0x80000000u ^ (1u << (r32() % 23)); }  // near cancel
        else if (c == 2) { A[2] = A[0]; B[2] = B[0] ^ 0x80000000u; A[3] = A[1]; B[3] = B[1] ^ 0x80000000u; }
        float a[4], b[4]; memcpy(a, A, 16); memcpy(b, B, 16);
        float r = vfpu_dot_reference(a, b);
        if (!both_nan_or_same(r, vfpu_dot(a, b))) { if (bad[0]++ < 5) printf("MISMATCH dispatch %08x %08x %08x %08x . %08x %08x %08x %08x\n", A[0], A[1], A[2], A[3], B[0], B[1], B[2], B[3]); }
        if (!both_nan_or_same(r, vfpu_dot_sse2(a, b))) bad[1]++;
        if (avx2 && !both_nan_or_same(r, vfpu_dot_avx2(a, b))) { if (bad[2]++ < 5) printf("MISMATCH avx2 %08x %08x %08x %08x . %08x %08x %08x %08x\n", A[0], A[1], A[2], A[3], B[0], B[1], B[2], B[3]); }
    }
    printf("cases %llu  mismatches: dispatch %llu sse2 %llu avx2 %llu (avx2 %s)\n", (unsigned long long)n, (unsigned long long)bad[0], (unsigned long long)bad[1], (unsigned long long)bad[2], avx2 ? "yes" : "no");
    if (bench) {
        const int N = 4096; static float A[N][4], B[N][4]; static float out[N];
        for (int i = 0; i < N; i++) for (int j = 0; j < 4; j++) {
            uint32_t u = ((r32() & 1) << 31) | ((120 + r32() % 12) << 23) | (r32() & 0x7FFFFF), v = ((r32() & 1) << 31) | ((120 + r32() % 12) << 23) | (r32() & 0x7FFFFF);
            memcpy(&A[i][j], &u, 4); memcpy(&B[i][j], &v, 4);
        }
        auto run = [&](const char* name, float (*f)(const float*, const float*)) {
            double best = 1e9; float acc = 0;
            for (int rep = 0; rep < 200; rep++) {
                auto t0 = std::chrono::steady_clock::now();
                for (int i = 0; i < N; i++) out[i] = f(A[i], B[i]);
                auto t1 = std::chrono::steady_clock::now();
                double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / N; if (ns < best) best = ns; acc += out[rep];
            }
            printf("  %-10s %6.2f ns/op (%g)\n", name, best, acc);
        };
        run("reference", vfpu_dot_reference); run("sse2(old)", vfpu_dot_sse2);
        if (avx2) run("avx2", vfpu_dot_avx2);
        run("dispatch", vfpu_dot);
    }
    return bad[0] + bad[1] + bad[2] ? 1 : 0;
}
