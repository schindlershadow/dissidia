#include "stone_corners.h"
#include "psp_relief_height.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace {
constexpr float FAR_ = 45.f;           // the largest corners are gone here, small ones sooner
constexpr float ROUND = 0.22f;         // the largest radius of a rounded edge
constexpr float BLADE = -0.75f, BENT = 0.75f;   // the cosine between the two walls' normals: below it is a blade and stays sharp, above only a bend
constexpr int MOVING = 24;             // the same vertices in more places than this: a part that moves
constexpr size_t MOST = 10000;         // of one draw (the renderer leaves room for 16384 after making triangles of them)

// One stone of the castle's brick picture (left, top, right, bottom of 512), one per corner stone
constexpr float k_bricks[][4] = {{104, 5, 232, 32}, {302, 5, 419, 32}, {117, 69, 216, 96}, {222, 69, 385, 96}, {171, 101, 255, 128}, {329, 101, 431, 128}, {61, 133, 185, 160}, {297, 133, 400, 160}};

uint64_t mix(uint64_t h, const void* p, size_t n) {   // n: a multiple of 4
    for (size_t i = 0; i < n; i += 4) { uint32_t w; std::memcpy(&w, static_cast<const char*>(p) + i, 4); h = (h ^ w) * 1099511628211ull; }
    return h ^ h >> 31;
}

// Solid materials without a relief rule whose edges are rounded too. Left out on purpose: crystal, water, lava, sky, light, leaves.
constexpr uint64_t k_solid[] = {
    /* fiv00 */ 0xeeff11e537eb4687ull,
    /* nin00 */ 0x7f50e139b1b59952ull, 0x47f46b3791537dc5ull, 0xcf9651d651a01a2dull, 0xe094a5d34ca38f3full, 0xc74afdd6f9c00af4ull, 0x32369d8261fc3425ull, 0xf9fbbcc3250c1bddull, 0x5de452fd6f2d3b30ull,
    /* org00 */ 0xc91aaa1105377589ull, 0x3e66fe86c09168e7ull,
    /* org50 */ 0xa86f83e7d6190d72ull,
    /* sev00 */ 0x9c705770a6832f7aull, 0x87217f0cfc828aa6ull,
    /* ten00 */ 0x0ccb68e1810e9493ull, 0x953fcce62635ceaaull, 0xbeae3b3cdc33c754ull, 0xdff743919d026b6full, 0x74afdd2ab8d2a713ull,
    /* thn00 */ 0x909afd982a3176f8ull, 0x44548d3da6c87a2cull, 0xc501c4506f713d48ull, 0x1a40f7c3d1db3062ull, 0x5e3d837a9cda26fbull, 0x1f1409c5a01e7011ull, 0xa7b9494721f4ab4eull, 0x151b684600b04351ull, 0xd23b6ed37300e7faull, 0x6abe6c46ece1c303ull, 0x4d3a9cd7b21284caull, 0xbcd2789458ed0783ull,
    /* thr00 */ 0x31bea33f782a8f19ull, 0x1478272058b7beffull, 0x7154b99d598003b0ull, 0x25333767961fb9baull,
    /* twe00 */ 0xb3b0cb4878cd5ed4ull, 0x6d9eb3eac9a5a738ull,
    /* vsi00 */ 0x5e4792db728955adull,
};
// Materials with a relief rule that stay sharp: crystal
constexpr uint64_t k_sharp[] = {/* vtw00 */ 0x42f11048c387c48eull};
}  // namespace

static StoneCorners::Style find_style(uint64_t tex) {
    static const std::unordered_set<uint64_t> solid = [] {   // every solid material that surface relief knows, and k_solid
        std::unordered_set<uint64_t> s(std::begin(k_solid), std::end(k_solid)); std::istringstream in(psp_relief_builtin()); std::string l; uint64_t id; ReliefRule r;
        while (std::getline(in, l)) if (psp_relief_parse(l, &id, &r)) s.insert(id);
        for (uint64_t t : k_sharp) s.erase(t);
        return s;
    }();
    return solid.count(tex) ? StoneCorners::PLAIN : StoneCorners::NONE;
}
StoneCorners::Style stone_style(uint64_t tex) { return tex == 0x42f719eb86895a3bull ? StoneCorners::BRICKS : find_style(tex); }

// (templates: V3 is private to the class)
template <class V> static V add(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
template <class V> static V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
template <class V> static V mul(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
template <class V> static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
template <class V> static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
template <class V> static V place(const float* m, const float* p) { return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]}; }

struct StoneCorners::Edge {
    V3 A, up, in, face, on, r0, r1, r2, org;      // A: the first end; r0..r2, org: the way back from the world into the draw's own numbers
    float a[3], b[3];                              // both ends in the draw's own numbers
    float len, width, uv[2], du, dv, gu, gv, uvxf[4], radius, far;
    float light[4];                                // how the wall's light changes away from the edge, per unit
    float cot[2], sin[2];                          // of the wall's own corner at each end: a wall that narrows takes its pieces with it
    bool ends[2];                                  // no outward edge goes on there: the pieces run out
    uint32_t ids[2];
    Side me, other;
    GeGpuVertex base;
    int step = -1;                                 // the distance `made` is for
    std::vector<GeGpuVertex> made;
};
StoneCorners::StoneCorners() = default;
StoneCorners::~StoneCorners() = default;


// The point's id: the file rounds the same point a little differently in every mesh, so a point within 1.5 cm is the same one.
uint32_t StoneCorners::weld(V3 p) {
    constexpr float CELL = 0.04f, NEAR = 0.015f;
    const auto cell = [](float f) { return int64_t(std::floor(f / CELL)); };
    const auto key = [](int64_t x, int64_t y, int64_t z) { return uint64_t(x & 0x1FFFFF) << 42 | uint64_t(y & 0x1FFFFF) << 21 | uint64_t(z & 0x1FFFFF); };
    for (int64_t x = cell(p.x - NEAR); x <= cell(p.x + NEAR); x++) for (int64_t y = cell(p.y - NEAR); y <= cell(p.y + NEAR); y++) for (int64_t z = cell(p.z - NEAR); z <= cell(p.z + NEAR); z++) {
        const auto it = points_.find(key(x, y, z));
        if (it != points_.end()) for (const auto& [q, id] : it->second) { const V3 d = sub(p, q); if (dot(d, d) < NEAR * NEAR) return id; }
    }
    points_[key(cell(p.x), cell(p.y), cell(p.z))].push_back({p, next_});
    return next_++;
}

std::vector<StoneCorners::Edge> StoneCorners::scan(uint64_t key, Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world) {
    std::vector<Edge> found;
    const V3 c0{world[0], world[1], world[2]}, c1{world[3], world[4], world[5]}, c2{world[6], world[7], world[8]};
    const float vol = dot(c0, cross(c1, c2));
    if (!(std::fabs(vol) > 1e-12f)) return found;
    const V3 r0 = mul(cross(c1, c2), 1.f / vol), r1 = mul(cross(c2, c0), 1.f / vol), r2 = mul(cross(c0, c1), 1.f / vol);
    const auto redo = [&](uint64_t draw) { if (draw != key) if (const auto it = draws_.find(draw); it != draws_.end()) it->second.stale = true; };

    struct Tri { const GeGpuVertex* t[3]; V3 p[3], face; };
    std::vector<Tri> tris;
    std::unordered_map<uint32_t, std::vector<std::pair<V3, float>>> fans;   // the triangles' angles at each point
    for (int i = 0; i + 2 < n; i += strip ? 1 : 3) {
        Tri q{{&v[i], &v[i + 1], &v[i + 2]}, {}, {}};
        if (strip && (i & 1)) std::swap(q.t[0], q.t[1]);
        for (int k = 0; k < 3; k++) q.p[k] = place<V3>(world, q.t[k]->pos);
        q.face = cross(sub(q.p[1], q.p[0]), sub(q.p[2], q.p[0]));
        const float size = std::sqrt(dot(q.face, q.face));
        if (!(size > 1e-6f)) continue;
        q.face = mul(q.face, 1.f / size);
        for (int k = 0; k < 3; k++) fans[weld(q.p[k])].push_back({q.face, std::atan2(size, dot(sub(q.p[(k + 1) % 3], q.p[k]), sub(q.p[(k + 2) % 3], q.p[k])))});
        tris.push_back(q);
    }
    for (const Tri& tri : tris) {
        const auto& t = tri.t; const auto& p = tri.p; const V3 face = tri.face;
        for (int e = 0; e < 3; e++) {
            int ia = e, ib = (e + 1) % 3; const int ic = (e + 2) % 3;
            if (p[ia].y > p[ib].y || (p[ia].y == p[ib].y && (p[ia].x > p[ib].x || (p[ia].x == p[ib].x && p[ia].z > p[ib].z)))) std::swap(ia, ib);   // a: the lower end
            const V3 A = p[ia], along = sub(p[ib], A); const float len = std::sqrt(dot(along, along));
            if (len < 0.25f) continue;
            const V3 up = mul(along, 1.f / len); V3 in = sub(p[ic], A); const float hc = dot(in, up); in = sub(in, mul(up, hc));
            const float width = std::sqrt(dot(in, in));
            if (width < 0.07f) continue;
            in = mul(in, 1.f / width);
            const uint32_t ids[2] = {weld(A), weld(p[ib])};
            const bool turned = ids[0] > ids[1];   // the two walls may have the ends the other way round: colours are kept by id
            auto& sides = edges_[uint64_t(std::min(ids[0], ids[1])) << 32 | std::max(ids[0], ids[1])];
            Side me{face, in, width, {}, style, key};
            std::memcpy(me.color[turned], t[ia]->color, 4); std::memcpy(me.color[!turned], t[ib]->color, 4);
            Side other{}; bool outward = false, known = false, runs_on = false;
            for (Side& s : sides) {
                const float c = dot(s.n, face);
                if (c > 0.98f) { if (dot(s.in, in) > 0.9f) { s = me; known = true; } else if (dot(s.in, in) < -0.9f) runs_on = true; continue; }
                if (!outward && c > BLADE && c < BENT && dot(s.in, face) < -0.3f && dot(in, s.n) < -0.3f) { other = s; outward = true; }   // each side runs away behind the other
            }
            if (!known && sides.size() < 8) { for (const Side& s : sides) redo(s.draw); sides.push_back(me); }
            if (outward) for (const Side& s : sides) if (dot(s.n, other.n) > 0.98f && dot(s.in, other.in) < -0.9f) runs_on = true;
            if (!outward || runs_on) continue;   // runs_on: a wall that goes on past the other one
            const float du = (t[ib]->uv[0] - t[ia]->uv[0]) / len, dv = (t[ib]->uv[1] - t[ia]->uv[1]) / len;   // the wall's own picture, carried on
            const float gu = (t[ic]->uv[0] - t[ia]->uv[0] - hc * du) / width, gv = (t[ic]->uv[1] - t[ia]->uv[1] - hc * dv) / width;
            Edge g{A, up, in, face, other.n, r0, r1, r2, {world[9], world[10], world[11]}, {}, {}, len, width, {t[ia]->uv[0], t[ia]->uv[1]}, du, dv, gu, gv, {uvxf[0], uvxf[1], uvxf[2], uvxf[3]}, 0, FAR_, {}, {}, {1, 1}, {true, true}, {ids[0], ids[1]}, me, other, *t[ia], -1, {}};
            if (turned) for (Side* s : {&g.me, &g.other}) for (int k = 0; k < 4; k++) std::swap(s->color[0][k], s->color[1][k]);
            std::memcpy(g.a, t[ia]->pos, 12); std::memcpy(g.b, t[ib]->pos, 12);
            for (int k = 0; k < 4; k++) g.light[k] = (float(t[ic]->color[k]) - float(t[ia]->color[k]) - (float(t[ib]->color[k]) - float(t[ia]->color[k])) * hc / len) / width;
            for (int k = 0; k < 2; k++) { float turn = 0; for (const auto& [f, angle] : fans[ids[k]]) if (dot(f, face) > 0.98f) turn += angle; if (turn < 1.55f) { g.cot[k] = 1.f / std::tan(turn); g.sin[k] = std::sin(turn); } }
            const bool stones = style == BRICKS && other.style == BRICKS && up.y > 0.95f && std::fabs(dot(face, other.n)) < 0.3f;
            if (!stones) {
                g.radius = std::min({ROUND, 0.3f * std::min(width, other.width), 0.3f * len});
                if (g.radius < 0.02f) continue;
                g.far = std::clamp(g.radius * 160.f, 10.f, FAR_);
            }
            for (int k = 0; k < 2; k++) {
                auto& tips = tips_[ids[k]]; const V3 dir = mul(up, k ? -1.f : 1.f);
                bool have = false; for (const Tip& q : tips) have = have || (q.draw == key && dot(q.dir, dir) > 0.98f);
                if (!have && tips.size() < 24) { for (const Tip& q : tips) redo(q.draw); tips.push_back({dir, key}); }
            }
            found.push_back(std::move(g));
        }
    }
    for (Edge& e : found) for (int k = 0; k < 2; k++) for (const Tip& q : tips_[e.ids[k]]) if (dot(q.dir, mul(e.up, k ? -1.f : 1.f)) < -0.7f) e.ends[k] = false;
    return found;
}

std::vector<GeGpuVertex> StoneCorners::build(const Edge& e, float grow) {
    std::vector<GeGpuVertex> out;
    struct P3 { GeGpuVertex g; V3 w; };
    const V3 A = e.A, up = e.up, in = e.in, face = e.face, on = e.on, top = ::add(A, mul(up, e.len)), half = ::add(face, on);
    const float len = e.len, width = e.width;
    const Side &me = e.me, &other = e.other;
    // h along the edge, x away from it on this wall, y off this wall; `blend` 0 = this wall's light, 0.5 = half the other's
    const auto pt = [&](float h, float x, float y, float blend, float shade, const float* uv) {
        GeGpuVertex g = e.base;
        const V3 q = ::add(::add(A, mul(up, h)), ::add(mul(in, x), mul(face, y))), d = sub(q, e.org);
        g.pos[0] = dot(e.r0, d); g.pos[1] = dot(e.r1, d); g.pos[2] = dot(e.r2, d);
        const float k = h / len;
        for (int j = 0; j < 4; j++) {
            const float mine = float(me.color[0][j]) + (float(me.color[1][j]) - float(me.color[0][j])) * k + e.light[j] * std::fabs(x), his = float(other.color[0][j]) + (float(other.color[1][j]) - float(other.color[0][j])) * k;
            g.color[j] = uint8_t(std::clamp(j < 3 ? (mine + (his - mine) * blend) * shade : mine, 0.f, 255.f));
        }
        if (uv) { g.uv[0] = (uv[0] - e.uvxf[2]) / e.uvxf[0]; g.uv[1] = (uv[1] - e.uvxf[3]) / e.uvxf[1]; }
        else { const float f = std::fabs(x); g.uv[0] = e.uv[0] + h * e.du + f * e.gu; g.uv[1] = e.uv[1] + h * e.dv + f * e.gv; }   // never past the edge: another picture may start there
        return P3{g, q};
    };
    const auto quad = [&](const P3& a, const P3& b, const P3& c, const P3& d, V3 look) {   // (a b / c d), seen from `look`
        const V3 f = cross(sub(d.w, a.w), sub(c.w, b.w));
        if (dot(f, look) >= 0.f) for (auto* q : {&a, &b, &c, &d}) out.push_back(q->g);
        else for (auto* q : {&b, &a, &d, &c}) out.push_back(q->g);
    };
    if (e.radius <= 0.f) {
        // stones two courses high, by turns long on one wall and long on the other, both walls agreeing on whose turn it is
        const float H = 0.5f, off = 0.05f * grow, bev = 0.022f, gap = 0.008f;
        const bool first = std::fabs(face.x) > std::fabs(on.x);
        for (int k = int(std::floor(A.y / H)); float(k) * H < top.y; k++) {
            const float h0 = std::max(0.f, float(k) * H - A.y) + gap, h1 = std::min(len, float(k + 1) * H - A.y) - gap;
            if (h1 - h0 < 0.12f) continue;
            const float reach = std::min(width, ((k & 1) != 0) == first ? 0.95f : 0.52f);
            const float* b = k_bricks[size_t(k * 3 + (first ? 1 : 0)) & 7];
            const auto uv = [&](float x, float h, float* o) { o[0] = (b[0] + 5 + (b[2] - b[0] - 10) * std::clamp((x + off) / (reach + off), 0.f, 1.f)) / 512.f; o[1] = (b[3] - 4 - (b[3] - b[1] - 8) * (h - h0) / (h1 - h0)) / 512.f; };
            const auto P = [&](float h, float x, float y, float blend, float shade) { float w[2]; uv(x, h, w); return pt(h, x, y, blend, shade, w); };
            const float l = h0 + bev, u = h1 - bev, r = reach - bev, c = off * 0.45f;   // c: half the cut corner
            const float z = -(off - c);
            quad(P(l, z, off, 0, 1), P(l, r, off, 0, 1), P(u, z, off, 0, 1), P(u, r, off, 0, 1), face);
            quad(P(l, z, off, 0.25f, 1), P(l, -(off - c / 2), off - c / 2, 0.5f, 1), P(u, z, off, 0.25f, 1), P(u, -(off - c / 2), off - c / 2, 0.5f, 1), half);
            quad(P(u, z, off, 0, 1.12f), P(u, r, off, 0, 1.12f), P(h1, 0, 0, 0, 0.9f), P(h1, reach, 0, 0, 0.9f), ::add(face, up));
            quad(P(l, z, off, 0, 0.75f), P(l, r, off, 0, 0.75f), P(h0, 0, 0, 0, 0.45f), P(h0, reach, 0, 0, 0.45f), sub(face, up));
            quad(P(l, r, off, 0, 0.85f), P(u, r, off, 0, 0.85f), P(h0, reach, 0, 0, 0.5f), P(h1, reach, 0, 0, 0.5f), ::add(face, in));
            // the ends of the cut corner, so the stone is closed above and below
            quad(P(u, z, off, 0, 1.12f), P(u, -(off - c / 2), off - c / 2, 0.5f, 1.12f), P(h1, 0, 0, 0, 0.9f), P(h1, 0, 0, 0.5f, 0.9f), ::add(half, up));
            quad(P(l, z, off, 0, 0.75f), P(l, -(off - c / 2), off - c / 2, 0.5f, 0.75f), P(h0, 0, 0, 0, 0.45f), P(h0, 0, 0, 0.5f, 0.45f), sub(half, up));
        }
        return out;
    }
    // A round edge. The model's own corner cannot be cut off, so the walls are raised towards it: a circle through the corner that touches both raised
    // walls, then a slope down to the wall.
    const float c = dot(face, on), turn = std::acos(std::clamp(c, -1.f, 1.f)) * 0.5f;
    float r = e.radius, d = r * (1.f - std::cos(turn)), x0 = (r - d) * std::tan(turn), w = std::min(0.48f * width, x0 + std::max(4.f * d, 0.5f * r));
    const float slant = e.cot[0] + e.cot[1];
    if (w * slant > 0.45f * len) { const float f = 0.45f * len / (w * slant); r *= f; d *= f; x0 *= f; w *= f; }   // a wall that runs to a point
    struct { float x, y, blend; } s[4] = {{w, 0, 0}, {x0, d, 0}, {x0 - r * std::sin(turn * 0.5f), d - r + r * std::cos(turn * 0.5f), 0.25f}, {0, 0, 0.5f}};
    // where no other outward edge goes on, this one is rounded off lengthwise too: at the tip of a box the three meet
    struct { float h, most; } at[6]; int m = 0;
    const auto reach = [&](int k) { return std::min(x0 / e.sin[k], len * (slant > 0.f ? 0.25f : 0.4f)); };
    const float r0 = reach(0), r1 = reach(1), mid = s[2].x / x0;
    if (e.ends[0]) { at[m++] = {0, 0}; at[m++] = {r0 * mid, s[2].y}; at[m++] = {r0, d}; } else at[m++] = {0, d};
    const int low = m;
    if (e.ends[1]) { at[m++] = {len - r1, d}; at[m++] = {len - r1 * mid, s[2].y}; at[m++] = {len, 0}; } else at[m++] = {len, d};
    for (int j = 0; j + 1 < m; j++) for (int k = 0; k < 3; k++) {
        const auto P = [&](int jj, int kk) { return pt(at[jj].h + s[kk].x * (jj < low ? e.cot[0] : -e.cot[1]), s[kk].x, std::min(s[kk].y, at[jj].most) * grow, s[kk].blend, 1, nullptr); };
        quad(P(j, k), P(j, k + 1), P(j + 1, k), P(j + 1, k + 1), k < 1 ? face : half);
    }
    return out;
}

std::vector<GeGpuVertex> StoneCorners::add(uint64_t, Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world, const float* view) {
    std::vector<GeGpuVertex> out;
    if (style == NONE || n < 3) return out;
    if (edges_.size() > 60000 || draws_.size() > 8000) { edges_.clear(); tips_.clear(); points_.clear(); draws_.clear(); shapes_.clear(); next_ = 0; }   // other stages' leftovers
    uint64_t key = 1469598103934665603ull ^ uint64_t(style) << 8 ^ uint64_t(strip) ^ uint64_t(n) << 16;
    if (style == BRICKS) key = mix(key, uvxf, 16);
    static_assert(offsetof(GeGpuVertex, color) == offsetof(GeGpuVertex, uv) + 8);
    for (int i = 0; i < n; i++) key = mix(mix(key, v[i].pos, 12), v[i].uv, 12);   // uv and colour
    Shape& shape = shapes_[key];
    if (!shape.worlds) { std::memcpy(shape.world, world, 48); shape.worlds = 1; }
    const float* home = world;
    if (shape.worlds <= MOVING) key = mix(key, world, 48);
    else home = shape.world;   // moves: its edges are the ones it had where it was first seen, and the pieces are in its own numbers
    const auto [it, fresh] = draws_.try_emplace(key);
    if (fresh && shape.worlds <= MOVING) shape.worlds++;
    Draw& d = it->second;
    if (d.stale) { d.stale = false; d.edges = scan(key, style, v, n, strip, uvxf, home); }
    // the eye where the edges are: in the world, or for a part that moves in the place it was first seen
    V3 eye{-(view[0] * view[9] + view[1] * view[10] + view[2] * view[11]), -(view[3] * view[9] + view[4] * view[10] + view[5] * view[11]), -(view[6] * view[9] + view[7] * view[10] + view[8] * view[11])};
    if (home != world) {
        const V3 c0{world[0], world[1], world[2]}, c1{world[3], world[4], world[5]}, c2{world[6], world[7], world[8]}, q = sub(eye, V3{world[9], world[10], world[11]});
        const float vol = dot(c0, cross(c1, c2)), own[3] = {dot(cross(c1, c2), q) / vol, dot(cross(c2, c0), q) / vol, dot(cross(c0, c1), q) / vol};
        eye = place<V3>(home, own);
    }
    for (Edge& e : d.edges) {
        if (const V3 q = sub(eye, e.A); dot(q, e.face) <= 0.f && dot(q, e.on) <= 0.f) continue;   // both walls look away: they are not drawn, and the corner would be a hairline in the sky
        const V3 a = place<V3>(world, e.a), b = place<V3>(world, e.b);
        float near = 1e9f, front = -1e9f;
        for (float k : {0.f, 0.5f, 1.f}) { const V3 q = ::add(a, mul(sub(b, a), k)); const float z = -(view[2] * q.x + view[5] * q.y + view[8] * q.z + view[11]); near = std::min(near, std::fabs(z)); front = std::max(front, z); }
        if (front < -1.f || near > e.far) continue;
        const int step = int(std::ceil(std::clamp((e.far - near) / (e.far * 0.35f), 0.f, 1.f) * 16.f));
        if (step != e.step) { e.made = build(e, float(step) / 16.f); e.step = step; }
        if (out.size() + e.made.size() > MOST) break;
        out.insert(out.end(), e.made.begin(), e.made.end());
    }
    return out;
}
