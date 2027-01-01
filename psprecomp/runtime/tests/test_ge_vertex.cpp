// Unit tests for ge_transform_vertices through-mode UV normalization (dothack-L6c fix). PSP through-mode (sprite/2D)
// texture coordinates arrive in TEXEL units; GL samples in normalized [0,1] coords, so the runtime must divide each
// textured through-mode UV by the texture dimensions.
//
// Standalone executable (test_vfpu convention): links psp_ge_vertex.cpp
// and calls the real ge_transform_vertices — no SDL/GL/scheduler deps.

#include "psp_ge_vertex.h"
#include "psp_ge.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "psp_memory.h"

// psp_ge_vertex.cpp asks the draw module whether a frame trace is armed; the test links only the vertex decoder.
bool ge_draw_frame_trace_on() { return false; }
bool ge_draw_follow_mark(const GeState&, const DecodedVertex*, size_t) { return false; }
float ge_draw_hud_follow_scale() { return 1.0f; }
bool ge_draw_through_ip(float, float, float*, float*) { return false; }

static int failures = 0;
static int tests_run = 0;

#define ASSERT_NEAR(actual, expected, msg) \
    do { \
        tests_run++; \
        const float a_ = static_cast<float>(actual); \
        const float e_ = static_cast<float>(expected); \
        if (std::fabs(a_ - e_) > 1e-4f) { \
            std::fprintf(stderr, \
                "FAIL: %s: got %g, expected %g\n", msg, a_, e_); \
            failures++; \
        } \
    } while (0)

// Build a through-mode GeState with identity tex scale/offset and a
// 128x128 base texture (log2 = 7 -> tex_size[0] = 7 | (7<<8) = 0x0707).
static GeState make_through_state(bool texture_enable) {
    GeState s;
    s.reset();
    s.vertex_type = 0x00800000u;  // bit 23 = through-mode
    s.tex_scale_u = 1.0f;
    s.tex_scale_v = 1.0f;
    s.tex_offset_u = 0.0f;
    s.tex_offset_v = 0.0f;
    s.tex_size[0] = 7u | (7u << 8);  // 128 x 128
    s.texture_enable = texture_enable;
    return s;
}

static DecodedVertex make_vertex(float u, float v) {
    DecodedVertex vtx;
    vtx.pos[0] = 100.0f;
    vtx.pos[1] = 100.0f;
    vtx.pos[2] = 0.0f;
    vtx.uv[0] = u;
    vtx.uv[1] = v;
    vtx.has_uv = true;
    vtx.has_color = false;
    vtx.has_normal = false;
    return vtx;
}

// Texturing enabled: texel-unit UVs are normalized by texW/texH.
static void test_through_textured_normalizes() {
    GeState s = make_through_state(true);
    std::vector<DecodedVertex> verts = {make_vertex(64.0f, 128.0f)};
    ge_transform_vertices(verts, s);
    ASSERT_NEAR(verts[0].uv[0], 0.5f,
        "through textured u: 64/128 -> 0.5");
    ASSERT_NEAR(verts[0].uv[1], 1.0f,
        "through textured v: 128/128 -> 1.0");
}

// Texturing disabled: a non-textured through quad must NOT be divided.
static void test_through_untextured_unchanged() {
    GeState s = make_through_state(false);
    std::vector<DecodedVertex> verts = {make_vertex(64.0f, 128.0f)};
    ge_transform_vertices(verts, s);
    ASSERT_NEAR(verts[0].uv[0], 64.0f,
        "through untextured u: scale/offset only, no divide");
    ASSERT_NEAR(verts[0].uv[1], 128.0f,
        "through untextured v: scale/offset only, no divide");
}

// Normalization is applied AFTER tex_scale/offset (matches the measured
// poke that divided the post-scale UV).
static void test_through_scale_offset_then_normalize() {
    GeState s = make_through_state(true);
    s.tex_scale_u = 2.0f;
    s.tex_offset_u = 0.0f;
    std::vector<DecodedVertex> verts = {make_vertex(32.0f, 64.0f)};
    ge_transform_vertices(verts, s);
    // u: 32*2 = 64, then /128 = 0.5
    ASSERT_NEAR(verts[0].uv[0], 0.5f,
        "through textured u: (32*2)/128 -> 0.5");
    ASSERT_NEAR(verts[0].uv[1], 0.5f,
        "through textured v: 64/128 -> 0.5");
}

// ---- Collapsed-MVP degeneracy detection (Patapon-restore fix) ----
//
// The guest uploads matrices that are non-zero and non-singular but compose into an MVP that maps a whole primitive
// onto a sub-pixel cluster (#27 dataflow family). ge_transform_vertices must detect this generically and route to the
// installed degenerate fallback.

static bool g_fallback_fired = false;
static void sentinel_fallback(const float wpos[3], float out[3]) {
    g_fallback_fired = true;
    // Map to a recognizable NDC so we can also assert the values.
    out[0] = wpos[0] / 240.0f - 1.0f;
    out[1] = wpos[1] / 136.0f + 1.0f;
    out[2] = 0.0f;
}

// Build a transform-mode state with the exact broken Patapon title matrices
// (col-major) recorded in .planning/research/patapon-visible-output.md.
static GeState make_broken_title_state() {
    GeState s;
    s.reset();
    s.vertex_type = 0x000183u;  // transform mode (bit 23 clear)
    const float world[12] = {
        1, 0, 0,   0, 0, 1,   0, -1, 0,   240, -136, 0};
    const float view[12] = {
        -0.006f, 0, 0,   0, -0.006f, 0,   0, 0, 1,   1.502f, -0.851f, 1.0f};
    const float proj[16] = {
        0.007f, 0, 0, 0,   0, 0.012f, 0, 0,
        0, 0, -0.002f, 0,  0, 0, -1.0f, 1.0f};
    for (int i = 0; i < 12; i++) { s.world_matrix[i] = world[i];
                                   s.view_matrix[i] = view[i]; }
    for (int i = 0; i < 16; i++) s.proj_matrix[i] = proj[i];
    return s;
}

static DecodedVertex make_pos_vertex(float x, float y, float z) {
    DecodedVertex v;
    v.pos[0] = x; v.pos[1] = y; v.pos[2] = z;
    v.uv[0] = 0.0f; v.uv[1] = 0.0f;
    v.has_uv = false; v.has_color = false; v.has_normal = false;
    return v;
}

// The broken title matrices must be detected as collapsed and routed to the
// fallback (which stamps the marker).
static void test_collapsed_mvp_routes_to_fallback() {
    g_fallback_fired = false;
    ge_vertex_set_degenerate_fallback(sentinel_fallback);
    GeState s = make_broken_title_state();
    // A title glyph quad spanning a non-trivial model extent.
    std::vector<DecodedVertex> verts = {
        make_pos_vertex(0.0f, 0.0f, 0.0f),
        make_pos_vertex(40.0f, 0.0f, 0.0f),
        make_pos_vertex(40.0f, 24.0f, 0.0f),
        make_pos_vertex(0.0f, 24.0f, 0.0f),
    };
    ge_transform_vertices(verts, s);
    tests_run++;
    if (!g_fallback_fired) {
        std::fprintf(stderr,
            "FAIL: collapsed MVP did not route to fallback\n");
        failures++;
    }
    ge_vertex_set_degenerate_fallback(nullptr);
}

// A healthy, full-screen ortho MVP must NOT be flagged as collapsed: the
// fallback must stay silent and the real transform path must run.
static void test_healthy_mvp_no_fallback() {
    g_fallback_fired = false;
    ge_vertex_set_degenerate_fallback(sentinel_fallback);
    GeState s;
    s.reset();
    s.vertex_type = 0x000183u;
    // Identity world & view; ortho proj mapping x in [0,480]/y in [0,272]
    // to NDC [-1,1] (col-major 4x4). m0 = 2/480, m5 = 2/272.
    s.world_matrix[0] = 1; s.world_matrix[4] = 1; s.world_matrix[8] = 1;
    s.view_matrix[0] = 1; s.view_matrix[4] = 1; s.view_matrix[8] = 1;
    s.proj_matrix[0]  = 2.0f / 480.0f;
    s.proj_matrix[5]  = 2.0f / 272.0f;
    s.proj_matrix[10] = -1.0f;
    s.proj_matrix[12] = -1.0f;  // x offset
    s.proj_matrix[13] = -1.0f;  // y offset
    s.proj_matrix[15] = 1.0f;
    std::vector<DecodedVertex> verts = {
        make_pos_vertex(0.0f, 0.0f, 0.0f),
        make_pos_vertex(480.0f, 0.0f, 0.0f),
        make_pos_vertex(480.0f, 272.0f, 0.0f),
        make_pos_vertex(0.0f, 272.0f, 0.0f),
    };
    ge_transform_vertices(verts, s);
    tests_run++;
    if (g_fallback_fired) {
        std::fprintf(stderr,
            "FAIL: healthy MVP wrongly routed to degenerate fallback\n");
        failures++;
    }
    ge_vertex_set_degenerate_fallback(nullptr);
}

// A legitimately tiny prim (small model extent) under the SAME broken matrices must NOT trigger the collapse detector:
// its small NDC image is consistent with its small input, so we cannot prove the MVP is broken from it.
static void test_tiny_prim_no_overtrigger() {
    g_fallback_fired = false;
    ge_vertex_set_degenerate_fallback(sentinel_fallback);
    GeState s = make_broken_title_state();
    // Sub-unit model spread: below MODEL_SPREAD_MIN.
    std::vector<DecodedVertex> verts = {
        make_pos_vertex(0.0f, 0.0f, 0.0f),
        make_pos_vertex(0.2f, 0.2f, 0.0f),
    };
    ge_transform_vertices(verts, s);
    tests_run++;
    if (g_fallback_fired) {
        std::fprintf(stderr,
            "FAIL: tiny prim over-triggered the collapse detector\n");
        failures++;
    }
    ge_vertex_set_degenerate_fallback(nullptr);
}

// ---- Stale clip w in a reused vertex vector (HUD smear, DEBUGGING.md) ----
//
// The batched fast path reuses one thread_local std::vector<DecodedVertex> and resize() keeps old elements, so a 3D
// sprite corner behind the eye leaves w = 0 in its slot (the "skip" marker). The next through-mode (HUD) PRIM must not
// inherit it: decode + transform must leave w = 1, or HUD sprites smear to the screen edges and through-mode RECTANGLES
// are dropped.
static void put_u16(std::vector<uint8_t>& m, uint32_t off, uint16_t v) {
    m[off] = static_cast<uint8_t>(v & 0xFF);
    m[off + 1] = static_cast<uint8_t>(v >> 8);
}

static void test_reused_vector_through_w_reset() {
    // vtype 0x800102: through | 16-bit texcoords | 16-bit position
    // (stride 10: u16 u, u16 v, s16 x, s16 y, u16 z) -- the layout of
    // Dissidia's 2D rectangles.
    std::vector<uint8_t> mem(0x10100, 0);
    const uint32_t va = 0x00010000u;   // >= 0x10000: below that reads as 0
    const uint16_t vtx[2][5] = {{0, 0, 10, 20, 0}, {16, 16, 26, 36, 0}};
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < 5; k++)
            put_u16(mem, va + i * 10 + k * 2, vtx[i][k]);
    GeState s = make_through_state(true);
    s.vertex_type = 0x00800102u;
    s.vertex_addr = va;
    std::vector<DecodedVertex> verts(4);
    for (auto& v : verts) v.w = 0.0f;   // left behind by a 3D sprite draw
    ge_decode_vertices(mem.data(), s, 6 /* RECTANGLES */, 2, verts);
    ge_transform_vertices(verts, s);
    ASSERT_NEAR(verts.size(), 2, "reused vector resized to the PRIM's count");
    ASSERT_NEAR(verts[0].w, 1.0f, "through vertex 0 in a reused slot: w reset to 1");
    ASSERT_NEAR(verts[1].w, 1.0f, "through vertex 1 in a reused slot: w reset to 1");
    ASSERT_NEAR(verts[0].pos[0], 10.0f / 240.0f - 1.0f, "through x -> NDC");
    ASSERT_NEAR(verts[1].pos[1], 1.0f - 36.0f / 136.0f, "through y -> NDC");
}

// NDC-direct (degenerate-matrix) vertices are not divided either: w = 1 even
// when the slot held a stale value.
static void test_ndc_direct_w_reset() {
    ge_vertex_set_degenerate_fallback(nullptr);
    GeState s;
    s.reset();
    s.vertex_type = 0x000183u;          // transform mode
    s.world_matrix[0] = 1; s.world_matrix[4] = 1; s.world_matrix[8] = 1;
    // view stays all-zero -> NDC-direct world-space passthrough
    s.proj_matrix[0] = 1; s.proj_matrix[5] = 1; s.proj_matrix[10] = 1; s.proj_matrix[15] = 1;
    std::vector<DecodedVertex> verts = {make_pos_vertex(0.25f, 0.5f, 0.0f)};
    verts[0].w = 0.0f;
    ge_transform_vertices(verts, s);
    ASSERT_NEAR(verts[0].w, 1.0f, "NDC-direct vertex: w = 1 (no divide)");
    ASSERT_NEAR(verts[0].pos[0], 0.25f, "NDC-direct x passthrough");
}

// ---- Spline patches (ge_spline_tessellate) ----
// A Dissidia locus trail row: 4 control points (P, P, Q, Q) across, n rows along.
static std::vector<DecodedVertex> trail_cps(int n) {
    std::vector<DecodedVertex> c(static_cast<size_t>(4 * n));
    for (int v = 0; v < n; v++)
        for (int u = 0; u < 4; u++) {
            DecodedVertex& d = c[static_cast<size_t>(v * 4 + u)];
            d = DecodedVertex{};
            d.pos[0] = u < 2 ? 0.0f : 1.0f;            // P at x 0, Q at x 1
            d.pos[1] = static_cast<float>(v * v);      // rows bunch up: the curve is not just linear in v
            d.pos[2] = 0.0f;
            d.uv[0] = u < 2 ? 0.0f : 1.0f;
            d.uv[1] = static_cast<float>(v) / (n - 1);
            d.color[0] = d.color[1] = d.color[2] = 255;
            d.color[3] = static_cast<uint8_t>(255 - 25 * v);
            d.has_uv = d.has_color = true;
        }
    return c;
}

static void test_spline_open_edges_reach_end_rows() {
    const int n = 10, div = 4;
    std::vector<DecodedVertex> g;
    int nu = 0, nv = 0;
    tests_run++;
    if (!ge_spline_tessellate(trail_cps(n), 4, n, 3, 3, 1, div, g, &nu, &nv)) { failures++; std::fprintf(stderr, "FAIL: spline tessellate refused\n"); return; }
    ASSERT_NEAR(nu, 2, "spline: (4 - 3) * 1 + 1 points across");
    ASSERT_NEAR(nv, (n - 3) * div + 1, "spline: (n - 3) * div + 1 rows");
    ASSERT_NEAR(g[0].pos[0], 0.0f, "spline: first row starts at P");
    ASSERT_NEAR(g[1].pos[0], 1.0f, "spline: first row ends at Q");
    ASSERT_NEAR(g[0].pos[1], 0.0f, "spline: open first edge reaches row 0");
    ASSERT_NEAR(g[static_cast<size_t>((nv - 1) * nu)].pos[1], 81.0f, "spline: open last edge reaches row n-1");
    ASSERT_NEAR(g[static_cast<size_t>((nv - 1) * nu)].color[3], 255 - 25 * 9, "spline: colour reaches the last row");
    ASSERT_NEAR(g[static_cast<size_t>((nv - 1) * nu + 1)].uv[1], 1.0f, "spline: uv reaches the last row");
    for (int v = 0; v < nv; v++) {                      // every row is the straight segment P -> Q
        ASSERT_NEAR(g[static_cast<size_t>(v * nu)].pos[0], 0.0f, "spline: row starts at x 0");
        ASSERT_NEAR(g[static_cast<size_t>(v * nu + 1)].pos[0], 1.0f, "spline: row ends at x 1");
    }
}

static void test_spline_uniform_edge_and_partition() {
    const int n = 6;
    std::vector<DecodedVertex> g;
    int nu = 0, nv = 0;
    ge_spline_tessellate(trail_cps(n), 4, n, 0, 0, 1, 2, g, &nu, &nv);
    // uniform start: (P0 + 4 P1 + P2) / 6 of y = v^2 -> (0 + 4 + 4) / 6
    ASSERT_NEAR(g[0].pos[1], 8.0f / 6.0f, "spline: uniform first edge = (P0 + 4P1 + P2) / 6");
    // uniform end: (P3 + 4 P4 + P5) / 6 -> (9 + 64 + 25) / 6
    ASSERT_NEAR(g[static_cast<size_t>((nv - 1) * nu)].pos[1], 98.0f / 6.0f, "spline: uniform last edge = (Pn-3 + 4Pn-2 + Pn-1) / 6");
    // the weights sum to one everywhere (affine): a constant attribute stays constant
    for (int v = 0; v < nv; v++) ASSERT_NEAR(g[static_cast<size_t>(v * nu)].color[0], 255.0f, "spline: weights sum to 1");
}

static void test_spline_bezier_case() {
    // n = 4, both edges open: one cubic Bezier span; at t = 0.5 -> (P0 + 3P1 + 3P2 + P3) / 8 of y = v^2 -> (0+3+12+9)/8
    std::vector<DecodedVertex> g;
    int nu = 0, nv = 0;
    ge_spline_tessellate(trail_cps(4), 4, 4, 3, 3, 1, 2, g, &nu, &nv);
    ASSERT_NEAR(nv, 3, "spline n=4: 3 rows at div 2");
    ASSERT_NEAR(g[static_cast<size_t>(1 * nu)].pos[1], 24.0f / 8.0f, "spline n=4 open/open = cubic Bezier at 0.5");
}

static void test_spline_rejects_bad_counts() {
    std::vector<DecodedVertex> g;
    int nu = 0, nv = 0;
    tests_run++;
    if (ge_spline_tessellate(trail_cps(3), 4, 3, 3, 3, 1, 4, g, &nu, &nv)) { failures++; std::fprintf(stderr, "FAIL: spline with 3 rows accepted\n"); }
}

// A display list left over from an undone frame can point the indices at anything. A 32-bit index of 0xFFFFFFFF wrapped the
// vertex count to 0, passed the RAM check and the decoder read 60 GB past RAM. PSPRECOMP_GE_IDXWRAP_OLD=1 brings the crash back.
static void test_wild_index_is_refused() {
    uint8_t* ram = static_cast<uint8_t*>(std::calloc(PSP_MEM_SIZE, 1));
    if (!ram) { std::fprintf(stderr, "FAIL: no memory for the test RAM\n"); failures++; return; }
    GeState s;
    s.reset();
    s.vertex_type = (3u << 7) | (3u << 9) | (3u << 11);   // float position, one float weight, 32-bit indices
    s.vertex_addr = 0x08900000u;
    s.index_addr = 0x08A00000u;
    for (int count : {3, 600}) {   // 600: also the decode cache's path
        std::vector<GeGpuVertex> out((size_t)count);
        std::memset(ram + psp_off(s.index_addr), 0, (size_t)count * 4);
        ASSERT_NEAR(ge_decode_vertices_gpu(ram, s, count, out.data()), 1, "good indices are drawn");
        const uint32_t bad = 0xFFFFFFFFu;
        std::memcpy(ram + psp_off(s.index_addr) + 4, &bad, 4);
        ASSERT_NEAR(ge_decode_vertices_gpu(ram, s, count, out.data()), 0, "a wild index is refused");
    }
    std::free(ram);
}

// A big draw is decoded in pieces by several threads: the same vertices as in one go, for each index size and without indices.
static void test_shared_decode() {
    uint8_t* ram = static_cast<uint8_t*>(std::calloc(PSP_MEM_SIZE, 1));
    if (!ram) { std::fprintf(stderr, "FAIL: no memory for the test RAM\n"); failures++; return; }
    GeState s;
    s.reset();
    const int count = 30001;
    const uint32_t stride = 12;   // vertex type 0x11A
    uint32_t r = 1;
    auto rnd = [&] { r = r * 1664525u + 1013904223u; return r >> 8; };
    s.vertex_addr = 0x08900000u;
    s.index_addr = 0x08C00000u;
    for (uint32_t i = 0; i < count * stride; i++) ram[psp_off(s.vertex_addr) + i] = uint8_t(rnd());
    for (uint32_t isz : {0u, 1u, 2u, 4u}) {
        s.vertex_type = 0x11Au | (isz == 4 ? 3u : isz) << 11;
        for (int i = 0; isz && i < count; i++) { const uint32_t v = rnd() % (isz == 1 ? 256u : uint32_t(count)); std::memcpy(ram + psp_off(s.index_addr) + size_t(i) * isz, &v, isz); }
        uint64_t id = 0;
        const GeGpuVertex* a = ge_decode_vertices_gpu_cached(ram, s, count, &id);
        ASSERT_NEAR(a != nullptr, 1, "a big draw is decoded");
        int bad = 0;
        std::vector<GeGpuVertex> one(256);   // under the cache's size: decoded in one go
        for (int at = 0; a && at < count; at += 256) {
            const int n = std::min(256, count - at);
            GeState t = s;
            if (isz) t.index_addr += uint32_t(at) * isz; else t.vertex_addr += uint32_t(at) * stride;
            ge_decode_vertices_gpu(ram, t, n, one.data());
            for (int i = 0; i < n; i++) bad += std::memcmp(&one[size_t(i)], &a[at + i], offsetof(GeGpuVertex, weights)) != 0;
        }
        ASSERT_NEAR(bad, 0, "the pieces hold the same vertices");
    }
    std::free(ram);
}

// The decode cache: a frame's draws beyond the budget stay cached while they are drawn, unused ones are dropped, and a
// change of a source that was steady for long is seen within 8 draws, wherever it is.
static void test_decode_cache() {
    uint8_t* ram = static_cast<uint8_t*>(std::calloc(PSP_MEM_SIZE, 1));
    if (!ram) { std::fprintf(stderr, "FAIL: no memory for the test RAM\n"); failures++; return; }
    GeState s;
    s.reset();
    s.vertex_type = 3u << 7;   // float position
    const int count = 10000, models = 120;   // 78 MB decoded, over the 64 MB budget
    const uint32_t bytes = count * 12;
    std::vector<uint64_t> first(models), dropped, all;
    auto draw = [&](int m) {
        uint64_t id = 0;
        s.vertex_addr = 0x08900000u + uint32_t(m) * bytes;
        const GeGpuVertex* v = ge_decode_vertices_gpu_cached(ram, s, count, &id);
        ASSERT_NEAR(v != nullptr, 1, "the draw is cached");
        return id;
    };
    ge_decode_cache_take_dropped(dropped);
    int changed = 0;
    for (int f = 0; f < 40; f++) {
        ge_decode_cache_new_frame();
        for (int m = 0; m < models; m++) { const uint64_t id = draw(m); if (f == 0) first[m] = id; else changed += id != first[m]; }
    }
    ASSERT_NEAR(changed, 0, "draws of every frame stay cached over the budget");
    ge_decode_cache_take_dropped(dropped);
    ASSERT_NEAR(dropped.size(), 0, "nothing in use is dropped");
    for (int at : {0, count / 2, count - 1}) {
        const uint64_t before = draw(0);
        const float x = 1.f + at;
        std::memcpy(ram + psp_off(0x08900000u) + at * 12, &x, 4);
        int n = 1;
        while (n < 20 && draw(0) == before) n++;
        ASSERT_NEAR(n <= 8, 1, "a change is seen within 8 draws");
        uint64_t id = 0;
        s.vertex_addr = 0x08900000u;
        ASSERT_NEAR(ge_decode_vertices_gpu_cached(ram, s, count, &id)[at].pos[0], x, "and the new vertices are drawn");
        for (int k = 0; k < 40; k++) draw(0);
    }
    for (int f = 0; f < 40; f++) { ge_decode_cache_new_frame(); draw(0); }
    draw(models);   // over the budget: the models not drawn for 30 frames go
    ge_decode_cache_take_dropped(dropped);
    ASSERT_NEAR(dropped.size() >= size_t(models - 1), 1, "unused entries are dropped");
    std::free(ram);
}

// Each different vertex once: the same positions as the full decode, and a triangle list without joins and back faces; new vertices at
// the same place give a new map.
static void test_unique_vertices() {
    uint8_t* ram = static_cast<uint8_t*>(std::calloc(PSP_MEM_SIZE, 1));
    if (!ram) { std::fprintf(stderr, "FAIL: no memory for the test RAM\n"); failures++; return; }
    GeState s;
    s.reset();
    s.vertex_type = (3u << 7) | (3u << 9);   // float position, one float weight
    s.vertex_addr = 0x08900000u;
    for (int k = 0; k < 3; k++) s.bone_matrix[k * 4] = 2.f;
    // 40 quads as one strip: 0 1 2 3, joined by 3 4 (zero-area), then the last quad again from behind
    std::vector<float> v;
    auto put = [&](float x, float y) { v.insert(v.end(), {1.f, x, y, 0.f}); };
    auto quad = [&](float x, bool back) { if (back) { put(x, 0); put(x + 1, 0); put(x, 1); put(x + 1, 1); } else { put(x, 0); put(x, 1); put(x + 1, 0); put(x + 1, 1); } };
    for (int q = 0; q <= 40; q++) {
        const float x = 2.f * float(std::min(q, 39));
        if (q) { const std::vector<float> last(v.end() - 4, v.end()); v.insert(v.end(), last.begin(), last.end()); put(x, 0); }
        quad(x, q == 40);
    }
    const int count = int(v.size() / 4);
    for (int round = 0; round < 2; round++) {
        if (round) for (size_t i = 1; i < v.size(); i += 4) v[i] += 5.f;
        std::memcpy(ram + psp_off(s.vertex_addr), v.data(), v.size() * 4);
        std::vector<DecodedVertex> full, own;
        std::shared_ptr<const GeVertexUniq> u;
        ge_decode_vertices(ram, s, GE_PRIM_TRIANGLE_STRIP, count, full, true);
        if (!ge_decode_vertices_unique(ram, s, GE_PRIM_TRIANGLE_STRIP, count, own, u)) break;   // (no fast decoder on this machine)
        int bad = 0;
        for (int i = 0; i < count; i++) bad += std::memcmp(full[i].pos, own[u->ix[i]].pos, 12) != 0;
        ASSERT_NEAR(bad, 0, "same positions as the full decode");
        ASSERT_NEAR(own.size(), 160, "each vertex once");
        ASSERT_NEAR(u->tri_src.size(), 80, "no joins, no back faces");
    }
    std::free(ram);
}

// 2D depth: the buffer must hold z / 65535 like 3D draws and clears do, so clip space runs from -1 (z 0) to 1 (z 65535)
static void test_through_depth() {
    GeState s = make_through_state(false);
    std::vector<DecodedVertex> v(4, make_vertex(0, 0));
    v[1].pos[2] = 65535.0f; v[2].pos[2] = 16383.75f; v[3].pos[2] = 70000.0f;
    ge_transform_vertices(v, s);
    ASSERT_NEAR(v[0].pos[2], -1.0f, "through z 0");
    ASSERT_NEAR(v[1].pos[2], 1.0f, "through z 65535");
    ASSERT_NEAR(v[2].pos[2], -0.5f, "through z a quarter");
    ASSERT_NEAR(v[3].pos[2], 1.0f, "through z past the end is not clipped away");
}

int main() {
    test_through_depth();
    test_wild_index_is_refused();
    test_decode_cache();
    test_shared_decode();
    test_unique_vertices();
    test_through_textured_normalizes();
    test_through_untextured_unchanged();
    test_through_scale_offset_then_normalize();
    test_collapsed_mvp_routes_to_fallback();
    test_healthy_mvp_no_fallback();
    test_tiny_prim_no_overtrigger();
    test_reused_vector_through_w_reset();
    test_ndc_direct_w_reset();
    test_spline_open_edges_reach_end_rows();
    test_spline_uniform_edge_and_partition();
    test_spline_bezier_case();
    test_spline_rejects_bad_counts();

    if (failures == 0) {
        std::printf("test_ge_vertex: %d/%d PASS\n", tests_run, tests_run);
        return 0;
    }
    std::fprintf(stderr, "test_ge_vertex: %d/%d FAIL\n",
        tests_run - failures, tests_run);
    return 1;
}
