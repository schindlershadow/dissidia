// SIMD kernels with scalar references: see psp_simd.h.
#include "psp_simd.h"
#include "psp_env_hot.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <atomic>
#include <cstring>

#if defined(PSP_SIMD_X86)
#include <immintrin.h>
#elif defined(PSP_SIMD_NEON)
#include <arm_neon.h>
#endif

#if defined(PSP_SIMD_X86) && !defined(__AVX2__) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#endif

namespace psp_simd {

// ---------------------------------------------------------------------------------------------------------------- dispatch
int max_level() {
#if defined(PSP_SIMD_X86)
#if defined(__AVX2__)
    return L_AVX2;
#elif defined(__GNUC__) || defined(__clang__)
    // cpuid / xgetbv by hand (header-only): __builtin_cpu_supports needs the compiler runtime's __cpu_model, which the zig-built static Linux runtime does not link
    static const int m = [] {
        unsigned a = 0, b = 0, c = 0, d = 0;
        if (!__get_cpuid(1, &a, &b, &c, &d) || !(c & (1u << 27)) || !(c & (1u << 28))) return static_cast<int>(L_BASE);   // OSXSAVE + AVX
        unsigned lo = 0, hi = 0; __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
        if ((lo & 6u) != 6u) return static_cast<int>(L_BASE);                                                               // the OS saves XMM + YMM
        if (!__get_cpuid_count(7, 0, &a, &b, &c, &d)) return static_cast<int>(L_BASE);
        return (b & (1u << 5)) ? static_cast<int>(L_AVX2) : static_cast<int>(L_BASE);
    }();
    return m;
#else
    return L_BASE;
#endif
#elif defined(PSP_SIMD_NEON)
    return L_BASE;
#else
    return L_SCALAR;
#endif
}

int level() {
    static const int l = [] {
        int m = max_level();
        const char* e = ENV_HOT("PSPRECOMP_SIMD");
        if (e && e[0]) {
            const int v = std::atoi(e);
            if (v <= 0) return int(L_SCALAR);
            if (v == 1) return std::min(m, int(L_BASE));
        }
        return m;
    }();
    return l;
}

const char* level_name(int lvl) {
    if (lvl <= L_SCALAR) return "scalar";
    if (lvl == L_AVX2) return "avx2";
#if defined(PSP_SIMD_NEON)
    return "neon";
#else
    return "sse2";
#endif
}
const char* level_name() { return level_name(level()); }

// ---------------------------------------------------------------------------------------------------------------- lerp
namespace {
void lerp_scalar(float* dst, const float* a, const float* b, float t, int n) {
    for (int i = 0; i < n; i++) dst[i] = a[i] + (b[i] - a[i]) * t;
}
#if defined(PSP_SIMD_X86)
void lerp_sse2(float* dst, const float* a, const float* b, float t, int n) {
    const __m128 tv = _mm_set1_ps(t);
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        const __m128 va = _mm_loadu_ps(a + i), vb = _mm_loadu_ps(b + i);
        _mm_storeu_ps(dst + i, _mm_add_ps(va, _mm_mul_ps(_mm_sub_ps(vb, va), tv)));
    }
    for (; i < n; i++) dst[i] = a[i] + (b[i] - a[i]) * t;
}
#if !defined(__AVX2__)
__attribute__((target("avx2")))
#endif
void lerp_avx2(float* dst, const float* a, const float* b, float t, int n) {
    const __m256 tv = _mm256_set1_ps(t);
    int i = 0;
    for (; i + 8 <= n; i += 8) {
        const __m256 va = _mm256_loadu_ps(a + i), vb = _mm256_loadu_ps(b + i);
        _mm256_storeu_ps(dst + i, _mm256_add_ps(va, _mm256_mul_ps(_mm256_sub_ps(vb, va), tv)));
    }
    const __m128 t4 = _mm_set1_ps(t);
    for (; i + 4 <= n; i += 4) {
        const __m128 va = _mm_loadu_ps(a + i), vb = _mm_loadu_ps(b + i);
        _mm_storeu_ps(dst + i, _mm_add_ps(va, _mm_mul_ps(_mm_sub_ps(vb, va), t4)));
    }
    for (; i < n; i++) dst[i] = a[i] + (b[i] - a[i]) * t;
}
#elif defined(PSP_SIMD_NEON)
void lerp_neon(float* dst, const float* a, const float* b, float t, int n) {
    const float32x4_t tv = vdupq_n_f32(t);
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        const float32x4_t va = vld1q_f32(a + i), vb = vld1q_f32(b + i);
        vst1q_f32(dst + i, vaddq_f32(va, vmulq_f32(vsubq_f32(vb, va), tv)));   // separate mul and add: no fused multiply-add
    }
    for (; i < n; i++) dst[i] = a[i] + (b[i] - a[i]) * t;
}
#endif
}  // namespace

LerpFn lerp_fn(int lvl) {
#if defined(PSP_SIMD_X86)
    if (lvl >= L_AVX2 && max_level() >= L_AVX2) return lerp_avx2;
    if (lvl >= L_BASE) return lerp_sse2;
#elif defined(PSP_SIMD_NEON)
    if (lvl >= L_BASE) return lerp_neon;
#endif
    (void)lvl;
    return lerp_scalar;
}

// ---------------------------------------------------------------------------------------------------------------- convert
namespace {
inline uint32_t clamp_u8(float v) { return uint32_t(std::min(255.f, std::max(0.f, v + 0.5f))); }
void convert_scalar(const float* p, uint32_t* o, int n) {
    for (int x = 0; x < n; x++, p += 4, o++) {
        if (p[3] <= 0.f) { *o = 0; continue; }
        const uint32_t r = clamp_u8(p[0]), g = clamp_u8(p[1]), b = clamp_u8(p[2]);
        *o = r | g << 8 | b << 16 | uint32_t(std::min(255.f, p[3] * 255.f + 0.5f)) << 24;
    }
}
#if defined(PSP_SIMD_X86)
void convert_sse2(const float* p, uint32_t* o, int n) {
    const __m128 scale = _mm_setr_ps(1.f, 1.f, 1.f, 255.f), half = _mm_set1_ps(0.5f), zero = _mm_setzero_ps(), c255 = _mm_set1_ps(255.f);
    const __m128i nan_a = _mm_setr_epi32(0, 0, 0, 255);
    int x = 0;
    for (; x + 4 <= n; x += 4) {
        __m128i iv[4];
        for (int k = 0; k < 4; k++) {
            const __m128 v = _mm_loadu_ps(p + 4 * (x + k));
            const __m128 t = _mm_add_ps(_mm_mul_ps(v, scale), half);
            const __m128 pos = _mm_cmpgt_ps(t, zero);                         // NaN -> 0, like std::max(0.f, v)
            const __m128 lo = _mm_and_ps(pos, t);
            const __m128 lt = _mm_cmplt_ps(lo, c255);                         // x < 255 ? x : 255 (the std::min)
            const __m128 cl = _mm_or_ps(_mm_and_ps(lt, lo), _mm_andnot_ps(lt, c255));
            __m128i r = _mm_cvttps_epi32(cl);
            // a NaN alpha: the scalar clamp has no lower bound on alpha and std::min(255, NaN) = 255
            const __m128i un = _mm_castps_si128(_mm_shuffle_ps(_mm_cmpunord_ps(v, v), _mm_cmpunord_ps(v, v), 0xFF));
            r = _mm_or_si128(r, _mm_and_si128(un, nan_a));
            // alpha <= 0: the whole pixel is 0
            const __m128i dead = _mm_castps_si128(_mm_shuffle_ps(_mm_cmple_ps(v, zero), _mm_cmple_ps(v, zero), 0xFF));
            iv[k] = _mm_andnot_si128(dead, r);
        }
        const __m128i w01 = _mm_packs_epi32(iv[0], iv[1]), w23 = _mm_packs_epi32(iv[2], iv[3]);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(o + x), _mm_packus_epi16(w01, w23));
    }
    convert_scalar(p + 4 * x, o + x, n - x);
}
#elif defined(PSP_SIMD_NEON)
void convert_neon(const float* p, uint32_t* o, int n) {
    const float32x4_t half = vdupq_n_f32(0.5f), zero = vdupq_n_f32(0.f), c255 = vdupq_n_f32(255.f);
    const float scl[4] = {1.f, 1.f, 1.f, 255.f};
    const float32x4_t scale = vld1q_f32(scl);
    const uint32_t nanv[4] = {0, 0, 0, 255};
    const uint32x4_t nan_a = vld1q_u32(nanv);
    int x = 0;
    for (; x + 4 <= n; x += 4) {
        uint16x4_t w[4];
        for (int k = 0; k < 4; k++) {
            const float32x4_t v = vld1q_f32(p + 4 * (x + k));
            const float32x4_t t = vaddq_f32(vmulq_f32(v, scale), half);
            const float32x4_t lo = vreinterpretq_f32_u32(vandq_u32(vcgtq_f32(t, zero), vreinterpretq_u32_f32(t)));
            const uint32x4_t lt = vcltq_f32(lo, c255);
            const float32x4_t cl = vbslq_f32(lt, lo, c255);
            uint32x4_t r = vcvtq_u32_f32(cl);   // truncates toward zero
            const uint32x4_t un = vmvnq_u32(vceqq_f32(v, v));   // NaN lanes
            const uint32x4_t un3 = vdupq_laneq_u32(un, 3);
            r = vorrq_u32(r, vandq_u32(un3, nan_a));
            const uint32x4_t dead = vdupq_laneq_u32(vcleq_f32(v, zero), 3);
            r = vbicq_u32(r, dead);
            w[k] = vmovn_u32(r);
        }
        const uint8x8_t b01 = vmovn_u16(vcombine_u16(w[0], w[1])), b23 = vmovn_u16(vcombine_u16(w[2], w[3]));
        vst1q_u8(reinterpret_cast<uint8_t*>(o + x), vcombine_u8(b01, b23));
    }
    convert_scalar(p + 4 * x, o + x, n - x);
}
#endif
}  // namespace

ConvertFn convert_fn(int lvl) {
#if defined(PSP_SIMD_X86)
    if (lvl >= L_BASE) return convert_sse2;
#elif defined(PSP_SIMD_NEON)
    if (lvl >= L_BASE) return convert_neon;
#endif
    (void)lvl;
    return convert_scalar;
}

// ---------------------------------------------------------------------------------------------------------------- blend_row
namespace {
void blend_row_scalar(float* dst, const float* r, const float* g, const float* b, const float* ca, int n, float cov, float opacity, int* first, int* last) {
    int lo = -1, hi = -1;
    for (int x = 0; x < n; x++) {
        float a = ca[x] * cov; a *= opacity;
        if (a <= 0.f) continue;
        if (a > 1.f) a = 1.f;
        float* p = dst + 4 * x;
        if (p[3] <= 0.f || a >= 1.f) { p[0] = r[x]; p[1] = g[x]; p[2] = b[x]; p[3] = a; }
        else {
            const float da = p[3] * (1.f - a), oa = a + da, inv = 1.f / oa;
            p[0] = (r[x] * a + p[0] * da) * inv; p[1] = (g[x] * a + p[1] * da) * inv; p[2] = (b[x] * a + p[2] * da) * inv; p[3] = oa;
        }
        if (lo < 0) lo = x;
        hi = x;
    }
    *first = lo; *last = hi;
}
#if defined(PSP_SIMD_X86)
inline __m128 sel(__m128 m, __m128 a, __m128 b) { return _mm_or_ps(_mm_and_ps(m, a), _mm_andnot_ps(m, b)); }
void blend_row_sse2(float* dst, const float* r, const float* g, const float* b, const float* ca, int n, float cov, float opacity, int* first, int* last) {
    const __m128 covv = _mm_set1_ps(cov), opv = _mm_set1_ps(opacity), zero = _mm_setzero_ps(), one = _mm_set1_ps(1.f);
    int lo = -1, hi = -1, x = 0;
    for (; x + 4 <= n; x += 4) {
        __m128 a = _mm_mul_ps(_mm_loadu_ps(ca + x), covv);
        a = _mm_mul_ps(a, opv);
        const __m128 skip = _mm_cmple_ps(a, zero);
        const int live = ~_mm_movemask_ps(skip) & 0xF;
        if (!live) continue;
        a = sel(_mm_cmpgt_ps(a, one), one, a);
        __m128 p0 = _mm_loadu_ps(dst + 4 * x), p1 = _mm_loadu_ps(dst + 4 * x + 4), p2 = _mm_loadu_ps(dst + 4 * x + 8), p3 = _mm_loadu_ps(dst + 4 * x + 12);
        const __m128 o0 = p0, o1 = p1, o2 = p2, o3 = p3;
        _MM_TRANSPOSE4_PS(p0, p1, p2, p3);   // p0 = r of 4 px, p1 = g, p2 = b, p3 = alpha
        const __m128 cr = _mm_loadu_ps(r + x), cg = _mm_loadu_ps(g + x), cb = _mm_loadu_ps(b + x);
        const __m128 setm = _mm_or_ps(_mm_cmple_ps(p3, zero), _mm_cmpge_ps(a, one));
        const __m128 da = _mm_mul_ps(p3, _mm_sub_ps(one, a)), oa = _mm_add_ps(a, da), inv = _mm_div_ps(one, oa);
        __m128 q0 = _mm_mul_ps(_mm_add_ps(_mm_mul_ps(cr, a), _mm_mul_ps(p0, da)), inv);
        __m128 q1 = _mm_mul_ps(_mm_add_ps(_mm_mul_ps(cg, a), _mm_mul_ps(p1, da)), inv);
        __m128 q2 = _mm_mul_ps(_mm_add_ps(_mm_mul_ps(cb, a), _mm_mul_ps(p2, da)), inv);
        q0 = sel(setm, cr, q0); q1 = sel(setm, cg, q1); q2 = sel(setm, cb, q2);
        __m128 q3 = sel(setm, a, oa);
        q0 = sel(skip, p0, q0); q1 = sel(skip, p1, q1); q2 = sel(skip, p2, q2); q3 = sel(skip, p3, q3);
        _MM_TRANSPOSE4_PS(q0, q1, q2, q3);
        (void)o0; (void)o1; (void)o2; (void)o3;
        _mm_storeu_ps(dst + 4 * x, q0); _mm_storeu_ps(dst + 4 * x + 4, q1); _mm_storeu_ps(dst + 4 * x + 8, q2); _mm_storeu_ps(dst + 4 * x + 12, q3);
        if (lo < 0) lo = x + __builtin_ctz(unsigned(live));
        hi = x + 31 - __builtin_clz(unsigned(live));
    }
    if (x < n) {
        int f2, l2;
        blend_row_scalar(dst + 4 * x, r + x, g + x, b + x, ca + x, n - x, cov, opacity, &f2, &l2);
        if (f2 >= 0) { if (lo < 0) lo = x + f2; hi = x + l2; }
    }
    *first = lo; *last = hi;
}
#elif defined(PSP_SIMD_NEON)
void blend_row_neon(float* dst, const float* r, const float* g, const float* b, const float* ca, int n, float cov, float opacity, int* first, int* last) {
    const float32x4_t covv = vdupq_n_f32(cov), opv = vdupq_n_f32(opacity), zero = vdupq_n_f32(0.f), one = vdupq_n_f32(1.f);
    int lo = -1, hi = -1, x = 0;
    for (; x + 4 <= n; x += 4) {
        float32x4_t a = vmulq_f32(vld1q_f32(ca + x), covv);
        a = vmulq_f32(a, opv);
        const uint32x4_t skip = vcleq_f32(a, zero);
        uint32_t sk[4]; vst1q_u32(sk, skip);
        int live = 0; for (int k = 0; k < 4; k++) if (!sk[k]) live |= 1 << k;
        if (!live) continue;
        a = vbslq_f32(vcgtq_f32(a, one), one, a);
        float32x4x4_t p = vld4q_f32(dst + 4 * x);
        const float32x4_t cr = vld1q_f32(r + x), cg = vld1q_f32(g + x), cb = vld1q_f32(b + x);
        const uint32x4_t setm = vorrq_u32(vcleq_f32(p.val[3], zero), vcgeq_f32(a, one));
        const float32x4_t da = vmulq_f32(p.val[3], vsubq_f32(one, a)), oa = vaddq_f32(a, da), inv = vdivq_f32(one, oa);
        float32x4_t q0 = vmulq_f32(vaddq_f32(vmulq_f32(cr, a), vmulq_f32(p.val[0], da)), inv);
        float32x4_t q1 = vmulq_f32(vaddq_f32(vmulq_f32(cg, a), vmulq_f32(p.val[1], da)), inv);
        float32x4_t q2 = vmulq_f32(vaddq_f32(vmulq_f32(cb, a), vmulq_f32(p.val[2], da)), inv);
        q0 = vbslq_f32(setm, cr, q0); q1 = vbslq_f32(setm, cg, q1); q2 = vbslq_f32(setm, cb, q2);
        float32x4_t q3 = vbslq_f32(setm, a, oa);
        float32x4x4_t q;
        q.val[0] = vbslq_f32(skip, p.val[0], q0); q.val[1] = vbslq_f32(skip, p.val[1], q1);
        q.val[2] = vbslq_f32(skip, p.val[2], q2); q.val[3] = vbslq_f32(skip, p.val[3], q3);
        vst4q_f32(dst + 4 * x, q);
        if (lo < 0) lo = x + __builtin_ctz(unsigned(live));
        hi = x + 31 - __builtin_clz(unsigned(live));
    }
    if (x < n) {
        int f2, l2;
        blend_row_scalar(dst + 4 * x, r + x, g + x, b + x, ca + x, n - x, cov, opacity, &f2, &l2);
        if (f2 >= 0) { if (lo < 0) lo = x + f2; hi = x + l2; }
    }
    *first = lo; *last = hi;
}
#endif
}  // namespace

BlendRowFn blend_row_fn(int lvl) {
#if defined(PSP_SIMD_X86)
    if (lvl >= L_BASE) return blend_row_sse2;
#elif defined(PSP_SIMD_NEON)
    if (lvl >= L_BASE) return blend_row_neon;
#endif
    (void)lvl;
    return blend_row_scalar;
}

}  // namespace psp_simd

// ---------------------------------------------------------------------------------------------------------------- live verification
namespace psp_simd {
bool verify_on() {
    static const bool v = [] { const char* e = ENV_HOT("PSPRECOMP_SIMD_VERIFY"); return e && e[0] == '1'; }();
    return v;
}
void verify_note(const char* what, bool ok) {
    static std::atomic<unsigned long> calls{0}, bad{0};
    const unsigned long c = ++calls;
    if (!ok) { const unsigned long b = ++bad; if (b <= 5) std::fprintf(stderr, "[SIMD] VERIFY MISMATCH in %s (call %lu)\n", what, c); }
    if (c % 1000000 == 0) std::fprintf(stderr, "[SIMD] verify: %lu comparisons, %lu mismatches (level %s)\n", c, bad.load(), level_name());
}
namespace {
void lerp_verified(float* dst, const float* a, const float* b, float t, int n) {
    lerp_fn(level())(dst, a, b, t, n);
    std::vector<float> ref(size_t(n > 0 ? n : 0));
    lerp_scalar(ref.data(), a, b, t, n);
    verify_note("lerp", n <= 0 || !std::memcmp(ref.data(), dst, size_t(n) * 4));
}
void convert_verified(const float* p, uint32_t* o, int n) {
    convert_fn(level())(p, o, n);
    std::vector<uint32_t> ref(size_t(n > 0 ? n : 0));
    convert_scalar(p, ref.data(), n);
    verify_note("convert", n <= 0 || !std::memcmp(ref.data(), o, size_t(n) * 4));
}
void blend_verified(float* dst, const float* r, const float* g, const float* b, const float* ca, int n, float cov, float op, int* first, int* last) {
    std::vector<float> ref(dst, dst + size_t(n) * 4);
    int rf, rl;
    blend_row_scalar(ref.data(), r, g, b, ca, n, cov, op, &rf, &rl);
    blend_row_fn(level())(dst, r, g, b, ca, n, cov, op, first, last);
    verify_note("blend_row", !std::memcmp(ref.data(), dst, size_t(n) * 16) && rf == *first && rl == *last);
}
}  // namespace
LerpFn lerp_active() { return verify_on() ? lerp_verified : lerp_fn(level()); }
ConvertFn convert_active() { return verify_on() ? convert_verified : convert_fn(level()); }
BlendRowFn blend_row_active() { return verify_on() ? blend_verified : blend_row_fn(level()); }
}  // namespace psp_simd
