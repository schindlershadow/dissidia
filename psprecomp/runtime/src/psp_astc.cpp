// ASTC texture files (ARM's .astc container: 16-byte header + 16-byte blocks) decoded to RGBA8 on the CPU with ARM's astc-encoder
// library (third_party/astcenc, Apache-2.0, built decompress-only). The phone texture pack is stored as ASTC to cut its size (issue #145).
#include "psp_tex_pack.h"

#include "../third_party/astcenc/astcenc.h"

#include <chrono>
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#endif
#include <cstring>
#include <algorithm>
#include <map>

namespace {
// One single-threaded context per (thread, block size): decodes of different textures run in parallel on the loader threads,
// and a context must not be used by two of them at once. Contexts are cheap to keep and costly to make.
struct Ctxs {
    std::map<int, astcenc_context*> by_block;
    ~Ctxs() { for (auto& kv : by_block) if (kv.second) astcenc_context_free(kv.second); }
};
astcenc_context* ctx_for(int bx, int by) {
    thread_local Ctxs t;
    astcenc_context*& c = t.by_block[bx * 100 + by];
    if (c) return c;
    astcenc_config cfg{};
    if (astcenc_config_init(ASTCENC_PRF_LDR, (unsigned)bx, (unsigned)by, 1, ASTCENC_PRE_FASTEST, ASTCENC_FLG_DECOMPRESS_ONLY, &cfg) != ASTCENC_SUCCESS) return nullptr;
    if (astcenc_context_alloc(&cfg, 1, &c, nullptr) != ASTCENC_SUCCESS) c = nullptr;
    return c;
}
}  // namespace

// The x86 decoder is built with SSE4.1 + POPCNT (runtime/CMakeLists.txt): a CPU without them must not run it.
bool psp_astc_cpu_ok() {
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
    // CPUID leaf 1, ECX: bit 19 SSE4.1, bit 23 POPCNT. (Not __builtin_cpu_supports: the Windows toolchain has no libgcc / compiler-rt
    // cpu model to link it against.)
    static const bool ok = [] {
        unsigned a = 0, b = 0, c = 0, d = 0;
        if (!__get_cpuid(1, &a, &b, &c, &d)) return false;
        return (c & (1u << 19)) != 0 && (c & (1u << 23)) != 0;
    }();
    return ok;
#else
    return true;
#endif
}

bool psp_astc_is(const uint8_t* d, size_t len) {
    return len >= 16 && d[0] == 0x13 && d[1] == 0xAB && d[2] == 0xA1 && d[3] == 0x5C;
}

bool psp_astc_decode_rgba(const uint8_t* d, size_t len, std::vector<uint8_t>& rgba, int& w, int& h, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    if (!psp_astc_is(d, len)) return fail("not an ASTC file");
    if (!psp_astc_cpu_ok()) return fail("this CPU lacks SSE4.1 / POPCNT (the ASTC decoder needs them)");
    const int bx = d[4], by = d[5], bz = d[6];
    w = d[7] | d[8] << 8 | d[9] << 16;
    h = d[10] | d[11] << 8 | d[12] << 16;
    const int z = d[13] | d[14] << 8 | d[15] << 16;
    if (bz != 1 || z != 1 || w <= 0 || h <= 0 || w > 16384 || h > 16384) return fail("unsupported ASTC size");
    const size_t blocks = (size_t)((w + bx - 1) / bx) * ((h + by - 1) / by);
    if (len < 16 + blocks * 16) return fail("ASTC file cut short");
    astcenc_context* c = ctx_for(bx, by);
    if (!c) return fail("ASTC block size not supported");
    rgba.resize((size_t)w * h * 4);
    void* slice = rgba.data();
    astcenc_image img{};
    img.dim_x = (unsigned)w; img.dim_y = (unsigned)h; img.dim_z = 1;
    img.data_type = ASTCENC_TYPE_U8;
    img.data = &slice;
    const astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    const astcenc_error e = astcenc_decompress_image(c, d + 16, blocks * 16, &img, &sw, 0);
    astcenc_decompress_reset(c);
    if (e != ASTCENC_SUCCESS) return fail(astcenc_get_error_string(e));
    return true;
}

// A 12x12 picture in 6x6 blocks (made with astcenc -thorough) and the fnv1a64 of its decoded RGBA (astcenc -dl).
namespace {
const uint8_t kTestAstc[80] = {
    0x13, 0xab, 0xa1, 0x5c, 0x06, 0x06, 0x01, 0x0c, 0x00, 0x00, 0x0c, 0x00, 0x00, 0x01, 0x00, 0x00, 0x1e, 0x88, 0x10, 0x18,
    0xb8, 0x19, 0xf8, 0x1a, 0xe0, 0x08, 0x01, 0x47, 0x24, 0x63, 0xc8, 0x18, 0x3e, 0xe8, 0xe3, 0xa7, 0x2a, 0xc3, 0xfa, 0x6b,
    0x08, 0xf6, 0x42, 0xc6, 0xdb, 0x3b, 0x2a, 0x01, 0xb2, 0x84, 0xb1, 0xb3, 0x01, 0x39, 0x0d, 0xd9, 0x70, 0x3a, 0x62, 0xb5,
    0x18, 0x88, 0x13, 0x04, 0xf1, 0x84, 0x35, 0x7f, 0xa8, 0xb9, 0x53, 0x19, 0x32, 0x23, 0x7a, 0x2b, 0x72, 0x05, 0xbb, 0x19};
constexpr uint64_t kTestFnv = 0x52a7e91f08ed1aefull;
uint64_t fnv(const std::vector<uint8_t>& v) { uint64_t h = 1469598103934665603ull; for (uint8_t b : v) h = (h ^ b) * 1099511628211ull; return h; }
}  // namespace

bool psp_astc_selftest(std::string* why, double* ms_per_mpx) {
    auto fail = [&](const std::string& m) { if (why) *why = m; return false; };
    if (!psp_astc_cpu_ok()) return fail("this CPU lacks SSE4.1 / POPCNT");
    std::vector<uint8_t> px; int w = 0, h = 0; std::string err;
    if (!psp_astc_decode_rgba(kTestAstc, sizeof kTestAstc, px, w, h, &err)) return fail("test picture: " + err);
    if (w != 12 || h != 12 || fnv(px) != kTestFnv) return fail("test picture decoded to the wrong pixels");
    // speed: a 1032x1032 picture of the test's blocks (172 x 172 blocks), decoded a few times; the best run counts
    const int bw = 172, n = bw * bw;
    std::vector<uint8_t> big(16 + (size_t)n * 16);
    std::memcpy(big.data(), kTestAstc, 16);
    const int dim = bw * 6;
    big[7] = dim & 0xFF; big[8] = (dim >> 8) & 0xFF; big[9] = 0; big[10] = dim & 0xFF; big[11] = (dim >> 8) & 0xFF; big[12] = 0;
    for (int i = 0; i < n; i++) std::memcpy(big.data() + 16 + (size_t)i * 16, kTestAstc + 16 + (i % 4) * 16, 16);
    double best = 1e9;
    for (int k = 0; k < 4; k++) {
        const auto t0 = std::chrono::steady_clock::now();
        if (!psp_astc_decode_rgba(big.data(), big.size(), px, w, h, &err)) return fail("speed test: " + err);
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    const double mpx = (double)dim * dim / 1e6;
    if (ms_per_mpx) *ms_per_mpx = best / mpx;
    if (best / mpx > 30.0) return fail("decoding is too slow on this PC (" + std::to_string((int)(best / mpx)) + " ms per megapixel; PNGs load faster here)");
    return true;
}
