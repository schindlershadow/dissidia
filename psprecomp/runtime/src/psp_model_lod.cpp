// psp_model_lod.cpp — far-distance stand-in models (see psp_model_lod.h; file format: games/dissidia/tools/model_lod.py).
#include "psp_model_lod.h"
#include "psp_env_hot.h"
#include "psp_memory.h"
#include "psp_ge.h"
#include "psp_ge_vertex.h"
#include "hle/psp_hle.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

constexpr int kKey = 64;
constexpr int kMaxBones = 128;
constexpr int kMaxParts = 32;

struct HdRow { uint16_t part, mesh; uint32_t vt, count, stride; uint8_t key[kKey]; int npal; uint8_t pal[8]; bool part_first; };
struct BoneRow { int src; float x[12]; };
struct DrawRow { uint16_t part, tex; uint32_t vt, count; int npal; uint8_t pal[8]; uint32_t off, len; };
struct TexRow { uint32_t fmt, w, h, px, clut, len; };

struct Model {
    std::string path;
    size_t size = 0;           // of the file
    uint32_t blob_guest = 0;   // guest address of the blob (vertex + texture data), once placed
    uint32_t hdr = 0;
    bool place_failed = false;
    bool usable = false;       // its tables were read
    std::vector<HdRow> hd;
    std::vector<BoneRow> bones;
    std::vector<DrawRow> draws;
    std::vector<TexRow> tex;
};

struct Inst {
    int model = -1;
    float m[kMaxBones][12];
    uint32_t stamp[kMaxBones];
    float was[kMaxBones][12];     // the matrices of the frame before (frame replay blends from them)
    bool far = false;
    bool full = false;            // drawn in full before
    bool held = false;            // this frame: the stand-in although near (another fighter's first full draw is in it)
    bool hidden = false;          // ... and its first frame: not drawn
    uint32_t far_frame = ~0u;     // frame the far decision was made for
    bool part_ok[kMaxParts];           // this frame: the part is drawn as the stand-in (near: the rays get the stand-in)
};

std::vector<Model> g_models;
size_t g_loaded = 0;                               // files whose rows are in g_rows
size_t g_read = 0;                                 // files read so far (g_read_mu)
std::mutex g_read_mu;                              // reading the files, adding one
std::atomic<int> g_preloads{0};                    // psp_model_lod_preload threads still reading
std::unordered_map<uint32_t, uint64_t> g_va_row;   // vertex address -> (model << 32 | row)
std::unordered_multimap<uint64_t, uint64_t> g_rows;   // (vertex type << 32 | count) -> (model << 32 | row), every loaded file
std::unordered_map<uint32_t, Inst> g_inst;         // vertex address of the instance's first row -> instance
Inst* g_cur = nullptr;
int g_mode = [] { const char* e = ENV_HOT("PSPRECOMP_MODEL_LOD"); return e ? std::atoi(e) : 1; }();
bool g_enabled = true, g_rays = true;
bool g_in_emit = false;
float g_was_bones[8 * 12];                         // emit_part: the stand-in draw's bones on the frame before
uint32_t g_full_frame = ~0u;                       // the last frame with a fighter's first full draw
const bool g_one_new = [] { const char* e = ENV_HOT("PSPRECOMP_MODEL_LOD_ONE_NEW"); return !(e && e[0] == '0'); }();   // 0: every new fighter in full at once (comparison)
const bool g_log = ENV_HOT("PSPRECOMP_MODEL_LOD_LOG") != nullptr;
const float g_near = ENV_HOT("PSPRECOMP_MODEL_LOD_SIZE") ? float(std::atof(ENV_HOT("PSPRECOMP_MODEL_LOD_SIZE"))) : 0.12f;

template <class T> bool rd(const std::vector<uint8_t>& f, size_t& o, T& v) {
    if (o + sizeof(T) > f.size()) return false;
    std::memcpy(&v, f.data() + o, sizeof(T)); o += sizeof(T); return true;
}

bool load(Model& md) {
    std::ifstream in(md.path, std::ios::binary | std::ios::ate);
    md.size = in ? size_t(in.tellg()) : 0;
    uint8_t head[8] = {};
    in.seekg(0); in.read(reinterpret_cast<char*>(head), 8);
    uint32_t tables = 0; std::memcpy(&tables, head + 4, 4);
    if (!in || tables > md.size) return false;
    std::vector<uint8_t> f(tables);   // the tables only: place() reads the rest once the fighter is in a battle (27 mods: 228 files, 43 MB)
    in.seekg(0); in.read(reinterpret_cast<char*>(f.data()), std::streamsize(tables));
    if (!in) return false;
    size_t o = 0; char magic[4]; uint32_t hdr = 0, ver = 0, nh = 0, nb = 0, nd = 0, nt = 0;
    if (f.size() < 28) return false;
    std::memcpy(magic, f.data(), 4); o = 4;
    if (std::memcmp(magic, "DLOD", 4) || !rd(f, o, hdr) || !rd(f, o, ver) || ver != 1 || !rd(f, o, nh) || !rd(f, o, nb) || !rd(f, o, nd) || !rd(f, o, nt)) return false;
    if (nb > kMaxBones) return false;
    for (uint32_t i = 0; i < nh; i++) {
        HdRow r{}; uint8_t np = 0, pad[3];
        if (!rd(f, o, r.part) || !rd(f, o, r.mesh) || !rd(f, o, r.vt) || !rd(f, o, r.count) || !rd(f, o, r.stride) || o + kKey + 12 > f.size()) return false;
        std::memcpy(r.key, f.data() + o, kKey); o += kKey;
        rd(f, o, np); std::memcpy(r.pal, f.data() + o, 8); o += 8; std::memcpy(pad, f.data() + o, 3); o += 3;
        r.npal = np;
        r.part_first = md.hd.empty() || md.hd.back().part != r.part;
        if (r.part >= kMaxParts) return false;
        md.hd.push_back(r);
    }
    for (uint32_t i = 0; i < nb; i++) { BoneRow b{}; if (!rd(f, o, b.src)) return false; for (float& x : b.x) if (!rd(f, o, x)) return false; md.bones.push_back(b); }
    for (uint32_t i = 0; i < nd; i++) {
        DrawRow d{}; uint8_t np = 0;
        if (!rd(f, o, d.part) || !rd(f, o, d.tex) || !rd(f, o, d.vt) || !rd(f, o, d.count) || !rd(f, o, np) || o + 11 > f.size()) return false;
        std::memcpy(d.pal, f.data() + o, 8); o += 11; d.npal = np;
        if (!rd(f, o, d.off) || !rd(f, o, d.len)) return false;
        md.draws.push_back(d);
    }
    for (uint32_t i = 0; i < nt; i++) { TexRow t{}; if (!rd(f, o, t.fmt) || !rd(f, o, t.w) || !rd(f, o, t.h) || !rd(f, o, t.px) || !rd(f, o, t.clut) || !rd(f, o, t.len)) return false; md.tex.push_back(t); }
    md.hdr = hdr;
    return true;
}

void read_new() {   // with g_read_mu
    for (; g_read < g_models.size(); g_read++) g_models[g_read].usable = load(g_models[g_read]);
}

// The stand-in's vertices and textures go into guest memory once one of its fighters is in a battle, and stay for the session. The
// extra region first: the host heap has room for two or three, so later matches drew every far fighter in full.
bool place(Model& md, uint8_t* rdram) {
    if (md.blob_guest || md.place_failed) return md.blob_guest != 0;
    const size_t blob = md.size - md.hdr;
    static const bool old_heap = ENV_HOT("PSPRECOMP_MODEL_LOD_HEAP_OLD") != nullptr;
    if (!old_heap) md.blob_guest = psp_kmem_bump_alloc_xhi(uint32_t(blob + 64), "MODEL_LOD", true);
    if (!md.blob_guest) md.blob_guest = psp_kmem_bump_alloc_named(uint32_t(blob + 64), "MODEL_LOD");
    if (!md.blob_guest) {
        md.place_failed = true;
        std::fprintf(stderr, "[MODEL_LOD] %s: no guest memory for %zu KB: the full model stays\n", md.path.c_str(), blob / 1024);
        return false;
    }
    md.blob_guest = (md.blob_guest + 15u) & ~15u;
    std::ifstream in(md.path, std::ios::binary);
    in.seekg(std::streamoff(md.hdr)); in.read(reinterpret_cast<char*>(rdram + psp_off(md.blob_guest)), std::streamsize(blob));
    if (!in) {
        md.blob_guest = 0; md.place_failed = true;
        std::fprintf(stderr, "[MODEL_LOD] %s: cannot be read: the full model stays\n", md.path.c_str());
        return false;
    }
    std::fprintf(stderr, "[MODEL_LOD] %s: %zu draws recognised, %zu stand-in draws, %zu textures, %zu KB at %08X\n", md.path.c_str(), md.hd.size(),
                 md.draws.size(), md.tex.size(), blob / 1024, md.blob_guest);
    return true;
}

// The row a draw belongs to, or -1. The vertex address alone is cached; the format, count and first vertices are checked every time.
long long match(uint8_t* rdram, const GeState& st, int count) {
    const uint32_t va = st.vertex_addr;
    auto check = [&](int mi, int ri) {
        const HdRow& r = g_models[size_t(mi)].hd[size_t(ri)];
        const uint32_t n = std::min<uint32_t>(2 * r.stride, kKey);
        return r.vt == (st.vertex_type & 0xFFFFFFu) && r.count == uint32_t(count) && std::memcmp(rdram + psp_off(va), r.key, n) == 0;
    };
    auto it = g_va_row.find(va);
    if (it != g_va_row.end()) {
        const int mi = int(it->second >> 32), ri = int(it->second & 0xFFFFFFFF);
        if (check(mi, ri)) return (long long)it->second;
    }
    // by format and count: this runs for every skinned draw that is no fighter's, and 27 mods hold ~4000 rows
    uint64_t best = ~0ull;
    const auto range = g_rows.equal_range((uint64_t(st.vertex_type & 0xFFFFFFu) << 32) | uint32_t(count));
    for (auto e = range.first; e != range.second; ++e)
        if (e->second < best && check(int(e->second >> 32), int(e->second & 0xFFFFFFFF))) best = e->second;   // (the first file wins)
    if (best == ~0ull) return -1;
    g_va_row[va] = best;
    return (long long)best;
}

// R = X * M (row vectors; both affine, stored as the GE's 4x3: rows 0-2 the axes, row 3 the translation)
void mul(const float* x, const float* m, float* r) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 3; j++)
            r[i * 3 + j] = x[i * 3 + 0] * m[0 * 3 + j] + x[i * 3 + 1] * m[1 * 3 + j] + x[i * 3 + 2] * m[2 * 3 + j] + (i == 3 ? m[3 * 3 + j] : 0.f);
}

int ilog2(uint32_t v) { int n = 0; while ((1u << n) < v) n++; return n; }

// Draw the stand-in's meshes of `part` with the instance's matrices; false (nothing drawn) when a bone has no fresh matrix.
bool emit_part(uint8_t* rdram, uint32_t frame, Inst& in, const Model& md, int part, void (*emit)(uint8_t*, int, int)) {
    for (const DrawRow& d : md.draws) {
        if (d.part != part) continue;
        for (int k = 0; k < d.npal; k++) {
            if (d.pal[k] >= md.bones.size()) return false;
            const BoneRow& b = md.bones[d.pal[k]];
            if (b.src < 0 || b.src >= kMaxBones || frame - in.stamp[b.src] > 2) return false;
        }
    }
    GeState& st = ge_get_state_mut();
    const GeState saved = st;
    g_in_emit = true;
    for (const DrawRow& d : md.draws) {
        if (d.part != part) continue;
        for (int k = 0; k < d.npal; k++) {
            const BoneRow& b = md.bones[d.pal[k]];
            mul(b.x, in.m[b.src], &st.bone_matrix[k * 12]);
            mul(b.x, in.was[b.src], &g_was_bones[k * 12]);
        }
        st.vertex_addr = md.blob_guest + d.off;
        st.index_addr = 0;
        st.vertex_type = d.vt;
        if (d.tex != 0xFFFF && d.tex < md.tex.size()) {
            const TexRow& t = md.tex[d.tex];
            const uint32_t a = md.blob_guest + t.px;
            st.tex_addr[0] = a & 0xFFFFFFu;
            st.tex_bufw[0] = t.w | (((a >> 24) & 0xFFu) << 16);
            st.tex_size[0] = uint32_t(ilog2(t.w)) | (uint32_t(ilog2(t.h)) << 8);
            st.tex_format = t.fmt;
            st.tex_mode = 0;
            if (t.fmt == 5 && t.clut != 0xFFFFFFFFu) {
                const uint32_t c = md.blob_guest + t.clut;
                st.clut_addr = c & 0xFFFFFFu;
                st.clut_addr_upper = (c >> 8) & 0x3F0000u;
                st.clut_format = 0xFF03u;
                st.clut_load_blocks = 32;
            }
        }
        g_ge_state_gen++;
        emit(rdram, 3, int(d.count));
    }
    st = saved;
    g_ge_state_gen++;
    g_in_emit = false;
    return true;
}

}  // namespace

void psp_model_lod_add(const std::string& path) {
    std::lock_guard<std::mutex> lk(g_read_mu);
    for (const Model& m : g_models) if (m.path == path) return;
    Model m; m.path = path; g_models.push_back(std::move(m));
    std::fprintf(stderr, "[MODEL_LOD] stand-in registered: %s\n", path.c_str());
}
void psp_model_lod_preload() {
    g_preloads++;
    std::thread([] { { std::lock_guard<std::mutex> lk(g_read_mu); read_new(); } g_preloads--; }).detach();
}
const float* psp_model_lod_prev_bones() { return g_in_emit ? g_was_bones : nullptr; }
bool psp_model_lod_any() { return !g_models.empty(); }
void psp_model_lod_set_enabled(bool on) { g_enabled = on; }
void psp_model_lod_set_rays(bool on) { g_rays = on; }
bool psp_model_lod_rays() {
    static const char* const env = ENV_HOT("PSPRECOMP_MODEL_LOD_RAYS");
    return env && env[0] ? env[0] != '0' : g_rays;
}

bool psp_model_lod_draw(uint8_t* rdram, uint32_t frame, int prim_type, int count, PspModelLodEmit emit, PspModelLodEmit rays, bool* rays_done) {
    *rays_done = false;
    if (g_in_emit || g_models.empty() || g_mode == 0) return false;
    if (g_loaded < g_models.size()) {
        if (g_preloads.load()) return false;   // still reading: the full model until then, no draw waits for the disk
        std::lock_guard<std::mutex> lk(g_read_mu); read_new();
    }
    for (size_t mi = g_loaded; mi < g_models.size(); mi++) {
        Model& m = g_models[mi];
        if (!m.usable) { std::fprintf(stderr, "[MODEL_LOD] %s: not a usable stand-in file (ignored)\n", m.path.c_str()); continue; }
        for (size_t ri = 0; ri < m.hd.size(); ri++) g_rows.emplace((uint64_t(m.hd[ri].vt) << 32) | m.hd[ri].count, (uint64_t(mi) << 32) | ri);
    }
    g_loaded = g_models.size();
    const GeState& st = ge_get_state();
    if (st.index_addr != 0 && ge_vtype_idx(st.vertex_type) != GE_VTYPE_IDX_NONE) return false;
    const long long k = match(rdram, st, count);
    if (k < 0) return false;
    const int mi = int(k >> 32), ri = int(k & 0xFFFFFFFF);
    Model& md = g_models[size_t(mi)];
    const HdRow& r = md.hd[size_t(ri)];
    if (!place(md, rdram)) return false;
    if (ri == 0) {   // a fighter's first draw: its instance, and near or far for this frame
        Inst& in = g_inst[st.vertex_addr];
        if (in.model != mi) { std::memset(&in, 0, sizeof in); in.model = mi; std::memset(in.stamp, 0xFF, sizeof in.stamp); in.far_frame = ~0u; }
        g_cur = &in;
        if (in.far_frame != frame) {
            const bool fresh = in.far_frame == ~0u || frame - in.far_frame > 2;   // no matrices from the frame before
            if (frame - in.far_frame > 600) in.full = false;   // away for long: its vertices and pictures may be gone from the graphics card
            in.far_frame = frame;
            const float* w = st.world_matrix; const float* v = st.view_matrix; const float* p = st.proj_matrix;
            const float vx = v[0] * w[9] + v[3] * w[10] + v[6] * w[11] + v[9], vy = v[1] * w[9] + v[4] * w[10] + v[7] * w[11] + v[10], vz = v[2] * w[9] + v[5] * w[10] + v[8] * w[11] + v[11];
            const float cw = p[3] * vx + p[7] * vy + p[11] * vz + p[15];
            const float size = cw > 1e-3f ? std::fabs(p[5]) / cw : 1.f;   // screen-height fraction of one unit (about a fighter's half height)
            const bool was = in.far;
            in.far = g_mode == 2 || (g_enabled && (in.far ? size < g_near * 1.15f : size < g_near));
            // A model's first full draw takes ~50 ms on a phone, and an intro brings four partners in at once: one new model per frame, the others
            // as their stand-in until it is their turn. In a fighter's very first frame the stand-in cannot be posed (its parts need bones that come with
            // later draws) and the full model was drawn after all: the fighter appears one frame later instead.
            in.held = in.hidden = false;
            if (!in.far && !in.full) {
                if (g_one_new && g_enabled && g_full_frame == frame) { in.held = true; in.hidden = fresh; }
                else { in.full = true; g_full_frame = frame; }
                if (g_log) std::fprintf(stderr, "[MODEL_LOD] fighter %08X new: %s (frame %u)\n", st.vertex_addr, in.hidden ? "not yet" : in.held ? "stand-in for now" : "full model", frame);
            }
            for (bool& b : in.part_ok) b = false;
            if (g_log && was != in.far) std::fprintf(stderr, "[MODEL_LOD] fighter %08X %s (size %.3f)\n", st.vertex_addr, in.far ? "far: stand-in" : "near: full model", size);
        }
    }
    if (!g_cur || g_cur->model != mi) return false;
    Inst& in = *g_cur;
    for (int s = 0; s < r.npal && s < 8; s++) {   // keep the matrices the full model's draws carry
        const int b = r.pal[s];
        if (b >= kMaxBones) continue;
        const float* now = &st.bone_matrix[s * 12];
        if (in.stamp[b] != frame) std::memcpy(in.was[b], frame - in.stamp[b] > 2 ? now : in.m[b], sizeof in.was[b]);
        std::memcpy(in.m[b], now, sizeof in.m[b]); in.stamp[b] = frame;
    }
    if (in.hidden) return true;
    const bool far = in.far || in.held;
    if (!far && !rays) return false;
    if (r.part_first) in.part_ok[r.part] = emit_part(rdram, frame, in, md, r.part, far ? emit : rays);
    if (!far) { *rays_done = in.part_ok[r.part]; return false; }
    (void)prim_type;
    return in.part_ok[r.part];
}
