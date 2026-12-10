// ASTC texture files (ARM's .astc container: 16-byte header + 16-byte blocks) decoded to RGBA8 on the CPU with ARM's astc-encoder
// library (third_party/astcenc, Apache-2.0, built decompress-only). The phone texture pack is stored as ASTC to cut its size (issue #145).
#include "psp_tex_pack.h"

#include "../third_party/astcenc/astcenc.h"

#include <cstring>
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

bool psp_astc_is(const uint8_t* d, size_t len) {
    return len >= 16 && d[0] == 0x13 && d[1] == 0xAB && d[2] == 0xA1 && d[3] == 0x5C;
}

bool psp_astc_decode_rgba(const uint8_t* d, size_t len, std::vector<uint8_t>& rgba, int& w, int& h, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    if (!psp_astc_is(d, len)) return fail("not an ASTC file");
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
