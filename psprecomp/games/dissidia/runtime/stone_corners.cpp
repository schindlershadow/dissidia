#include "stone_corners.h"
#include "psp_relief_height.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <sstream>
#include <unordered_set>

namespace {
constexpr float FAR = 45.f, FADE = 30.f;   // from FADE on a corner sinks into the wall, at FAR it is gone
struct V3 { float x, y, z; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 at(const float* m, const float* p) { return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]}; }

// One stone of the castle's brick picture (left, top, right, bottom of 512), one per corner stone
constexpr float k_bricks[][4] = {{104, 5, 232, 32}, {302, 5, 419, 32}, {117, 69, 216, 96}, {222, 69, 385, 96}, {171, 101, 255, 128}, {329, 101, 431, 128}, {61, 133, 185, 160}, {297, 133, 400, 160}};

uint64_t key_of(V3 a, V3 b) {   // the edge's ends to a centimetre, whichever comes first
    const auto one = [](V3 p) { uint64_t h = 1469598103934665603ull; for (float f : {p.x, p.y, p.z}) h = (h ^ uint64_t(int64_t(std::lround(f * 100.f)) + 0x40000000)) * 1099511628211ull; return h ^ h >> 29; };
    return one(a) + one(b);
}
uint64_t mix(uint64_t h, const void* p, size_t n) {   // n: a multiple of 4
    for (size_t i = 0; i < n; i += 4) { uint32_t w; std::memcpy(&w, static_cast<const char*>(p) + i, 4); h = (h ^ w) * 1099511628211ull; }
    return h ^ h >> 31;
}
}  // namespace

struct StoneCorners::Edge {
    V3 A, up, in, face, on, r0, r1, r2, org;      // A: the lower end; r0..r2, org: the way back from the world into the draw's own numbers
    float len, width, uv[2], du, dv, gu, gv, uvxf[4];
    Side me, other;
    GeGpuVertex base;
    int step = -1;                                 // the distance `made` is for
    std::vector<GeGpuVertex> made;
};
StoneCorners::StoneCorners() = default;
StoneCorners::~StoneCorners() = default;

StoneCorners::Style stone_style(uint64_t tex) {
    if (tex == 0x42f719eb86895a3bull) return StoneCorners::BRICKS;
    static const std::unordered_set<uint64_t> rules = [] {   // every solid material that surface relief knows
        std::unordered_set<uint64_t> s; std::istringstream in(psp_relief_builtin()); std::string l; uint64_t id; ReliefRule r;
        while (std::getline(in, l)) if (psp_relief_parse(l, &id, &r)) s.insert(id);
        return s;
    }();
    return rules.count(tex) ? StoneCorners::PLAIN : StoneCorners::NONE;
}

std::vector<StoneCorners::Edge> StoneCorners::scan(Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world) {
    std::vector<Edge> found;
    // the way back from the world into the draw's own numbers
    const V3 c0{world[0], world[1], world[2]}, c1{world[3], world[4], world[5]}, c2{world[6], world[7], world[8]};
    const float vol = dot(c0, cross(c1, c2));
    if (!(std::fabs(vol) > 1e-12f)) return found;
    const V3 r0 = cross(c1, c2) * (1.f / vol), r1 = cross(c2, c0) * (1.f / vol), r2 = cross(c0, c1) * (1.f / vol);

    for (int i = 0; i + 2 < n; i += strip ? 1 : 3) {
        const GeGpuVertex* t[3] = {&v[i], &v[i + 1], &v[i + 2]};
        if (strip && (i & 1)) std::swap(t[0], t[1]);
        const V3 p[3] = {at(world, t[0]->pos), at(world, t[1]->pos), at(world, t[2]->pos)};
        V3 face = cross(p[1] - p[0], p[2] - p[0]);
        const float size = std::sqrt(dot(face, face));
        if (size < 1e-6f) continue;
        face = face * (1.f / size);
        for (int e = 0; e < 3; e++) {
            int ia = e, ib = (e + 1) % 3; const int ic = (e + 2) % 3;
            if (p[ia].y > p[ib].y || (p[ia].y == p[ib].y && (p[ia].x > p[ib].x || (p[ia].x == p[ib].x && p[ia].z > p[ib].z)))) std::swap(ia, ib);   // a: the lower end
            const V3 A = p[ia], along = p[ib] - A; const float len = std::sqrt(dot(along, along));
            if (len < 0.4f) continue;
            const V3 up = along * (1.f / len); V3 in = p[ic] - A; const float hc = dot(in, up); in = in - up * hc;
            const float width = std::sqrt(dot(in, in));
            if (width < 0.2f) continue;
            in = in * (1.f / width);
            auto& sides = edges_[key_of(A, p[ib])];
            Side me{{face.x, face.y, face.z}, {in.x, in.y, in.z}, {}, style};
            std::memcpy(me.color[0], t[ia]->color, 4); std::memcpy(me.color[1], t[ib]->color, 4);
            const Side* match = nullptr; bool known = false;
            for (Side& s : sides) {
                const V3 m{s.n[0], s.n[1], s.n[2]}, w{s.in[0], s.in[1], s.in[2]};
                if (dot(m, face) > 0.98f) { if (dot(w, in) > 0.9f) { s = me; known = true; } continue; }
                if (std::fabs(dot(m, face)) < 0.6f && dot(w, face) < -0.3f && dot(in, m) < -0.3f) match = &s;   // each side runs away behind the other: an outward edge
            }
            const Side other = match ? *match : Side{};
            const bool outward = match != nullptr;
            if (!known && sides.size() < 6) { sides.push_back(me); version_++; }
            if (!outward) continue;
            // the wall's own picture, carried on: how it runs along the edge and away from it
            const float du = (t[ib]->uv[0] - t[ia]->uv[0]) / len, dv = (t[ib]->uv[1] - t[ia]->uv[1]) / len;
            const float gu = (t[ic]->uv[0] - t[ia]->uv[0] - hc * du) / width, gv = (t[ic]->uv[1] - t[ia]->uv[1] - hc * dv) / width;
            Edge g{A, up, in, face, {other.n[0], other.n[1], other.n[2]}, r0, r1, r2, {world[9], world[10], world[11]}, len, width, {t[ia]->uv[0], t[ia]->uv[1]}, du, dv, gu, gv, {uvxf[0], uvxf[1], uvxf[2], uvxf[3]}, me, other, *t[ia], -1, {}};
            found.push_back(std::move(g));
        }
    }
    return found;
}

std::vector<GeGpuVertex> StoneCorners::build(const Edge& e, float grow) {
    std::vector<GeGpuVertex> out;
    struct P3 { GeGpuVertex g; V3 w; };
    const V3 A = e.A, up = e.up, in = e.in, face = e.face, on = e.on, r0 = e.r0, r1 = e.r1, r2 = e.r2, top = A + up * e.len;
    const float len = e.len, width = e.width, du = e.du, dv = e.dv, gu = e.gu, gv = e.gv;
    const float* uvxf = e.uvxf;
    const Side &me = e.me, &other = e.other;
    const Style style = me.style;
    // h along the edge, x away from it on this wall, y off this wall; `mix` 0 = this wall's light, 0.5 = half the other's
    const auto pt = [&](float h, float x, float y, float o, float mix, float shade, const float* uv) {
        GeGpuVertex g = e.base;
        const V3 q = A + up * h + (x < 0.f ? on * -x : in * x) + face * y + on * o, d = q - e.org;
        g.pos[0] = dot(r0, d); g.pos[1] = dot(r1, d); g.pos[2] = dot(r2, d);
        const float k = h / len;
        for (int j = 0; j < 4; j++) {
            const float mine = float(me.color[0][j]) + (float(me.color[1][j]) - float(me.color[0][j])) * k, his = float(other.color[0][j]) + (float(other.color[1][j]) - float(other.color[0][j])) * k;
            const float c = mine + (his - mine) * mix;
            g.color[j] = uint8_t(std::clamp(j < 3 ? c * shade : mine, 0.f, 255.f));
        }
        if (uv) { g.uv[0] = (uv[0] - uvxf[2]) / uvxf[0]; g.uv[1] = (uv[1] - uvxf[3]) / uvxf[1]; }
        else { g.uv[0] = e.uv[0] + h * du + x * gu; g.uv[1] = e.uv[1] + h * dv + x * gv; }
        return P3{g, q};
    };
    const auto quad = [&](const P3& a, const P3& b, const P3& c, const P3& d, V3 look) {   // (a b / c d), seen from `look`
        const V3 f = cross(b.w - a.w, c.w - a.w);
        if (dot(f, look) >= 0.f) for (auto* q : {&a, &b, &c, &d}) out.push_back(q->g);
        else for (auto* q : {&b, &a, &d, &c}) out.push_back(q->g);
    };
    const V3 half = face + on;
    if (style == BRICKS && other.style == BRICKS && up.y > 0.95f) {
        // stones two courses high, by turns long on one wall and long on the other, both walls agreeing on whose turn it is
        const float H = 0.5f, off = 0.05f * grow, bev = 0.022f, gap = 0.008f;
        const bool first = std::fabs(face.x) > std::fabs(on.x);
        for (int k = int(std::floor(A.y / H)); float(k) * H < top.y; k++) {
            const float h0 = std::max(0.f, float(k) * H - A.y) + gap, h1 = std::min(len, float(k + 1) * H - A.y) - gap;
            if (h1 - h0 < 0.12f) continue;
            const float reach = std::min(width, ((k & 1) != 0) == first ? 0.95f : 0.52f);
            const float* b = k_bricks[size_t(k * 3 + (first ? 1 : 0)) & 7];
            const auto uv = [&](float x, float h, float* o) { o[0] = (b[0] + 5 + (b[2] - b[0] - 10) * std::clamp((x + off) / (reach + off), 0.f, 1.f)) / 512.f; o[1] = (b[3] - 4 - (b[3] - b[1] - 8) * (h - h0) / (h1 - h0)) / 512.f; };
            const auto P = [&](float h, float x, float y, float mix, float shade) { float w[2]; uv(x, h, w); return pt(h, x, y, 0.f, mix, shade, w); };
            const float l = h0 + bev, u = h1 - bev, r = reach - bev, c = off * 0.45f;   // c: half the cut corner
            const float z = -(off - c);
            quad(P(l, z, off, 0, 1), P(l, r, off, 0, 1), P(u, z, off, 0, 1), P(u, r, off, 0, 1), face);
            quad(P(l, z, off, 0.25f, 1), P(l, -(off - c / 2), off - c / 2, 0.5f, 1), P(u, z, off, 0.25f, 1), P(u, -(off - c / 2), off - c / 2, 0.5f, 1), half);
            quad(P(u, z, off, 0, 1.12f), P(u, r, off, 0, 1.12f), P(h1, 0, 0, 0, 0.9f), P(h1, reach, 0, 0, 0.9f), face + up);
            quad(P(l, z, off, 0, 0.75f), P(l, r, off, 0, 0.75f), P(h0, 0, 0, 0, 0.45f), P(h0, reach, 0, 0, 0.45f), face - up);
            quad(P(l, r, off, 0, 0.85f), P(u, r, off, 0, 0.85f), P(h0, reach, 0, 0, 0.5f), P(h1, reach, 0, 0, 0.5f), face + in);
            // the ends of the cut corner, so the stone is closed above and below
            quad(P(u, z, off, 0, 1.12f), P(u, -(off - c / 2), off - c / 2, 0.5f, 1.12f), P(h1, 0, 0, 0, 0.9f), P(h1, 0, 0, 0.5f, 0.9f), half + up);
            quad(P(l, z, off, 0, 0.75f), P(l, -(off - c / 2), off - c / 2, 0.5f, 0.75f), P(h0, 0, 0, 0, 0.45f), P(h0, 0, 0, 0.5f, 0.45f), half - up);
        }
    } else {
        // a round edge: it stands a little out of both walls and runs out on them
        const float r = 0.1f, d = 0.03f * grow, w = std::min(width * 0.45f, 0.32f);
        if (w < 0.12f) return out;
        struct { float x, y, mix; } s[4] = {{w, 0, 0}, {r - d, d, 0}, {0, 0, 0.25f}, {0, 0, 0.5f}};
        for (int k = 2; k < 4; k++) { const float a = (k == 2 ? 67.5f : 45.f) * 0.01745329f; s[k].x = (r - d) - r * std::cos(a); s[k].y = std::max(0.f, d - r + r * std::sin(a)); }
        for (int k = 0; k < 3; k++) quad(pt(0, s[k].x, s[k].y, 0, s[k].mix, 1, nullptr), pt(0, s[k + 1].x, s[k + 1].y, 0, s[k + 1].mix, 1, nullptr), pt(len, s[k].x, s[k].y, 0, s[k].mix, 1, nullptr), pt(len, s[k + 1].x, s[k + 1].y, 0, s[k + 1].mix, 1, nullptr), k < 1 ? face : half);
    }
    return out;
}

std::vector<GeGpuVertex> StoneCorners::add(uint64_t, Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world, const float* view) {
    std::vector<GeGpuVertex> out;
    if (style == NONE || n < 3) return out;
    if (edges_.size() > 60000 || draws_.size() > 6000) { edges_.clear(); draws_.clear(); version_++; }   // other stages' leftovers
    uint64_t key = 1469598103934665603ull ^ uint64_t(style) << 8 ^ uint64_t(strip) ^ uint64_t(n) << 16;
    key = mix(mix(key, uvxf, 16), world, 48);
    for (int i = 0; i < n; i++) key = mix(mix(key, v[i].pos, 12), v[i].uv, 12);   // uv and colour
    static_assert(offsetof(GeGpuVertex, color) == offsetof(GeGpuVertex, uv) + 8);
    Draw& d = draws_[key];
    if (d.version != version_) { d.edges = scan(style, v, n, strip, uvxf, world); d.version = version_; }
    for (Edge& e : d.edges) {
        float near = 1e9f, front = -1e9f;
        for (float k : {0.f, 0.5f, 1.f}) { const V3 q = e.A + e.up * (e.len * k); const float z = -(view[2] * q.x + view[5] * q.y + view[8] * q.z + view[11]); near = std::min(near, std::fabs(z)); front = std::max(front, z); }
        if (front < -1.f || near > FAR) continue;
        const int step = int(std::ceil(std::clamp((FAR - near) / (FAR - FADE), 0.f, 1.f) * 16.f));
        if (step != e.step) { e.made = build(e, float(step) / 16.f); e.step = step; }
        out.insert(out.end(), e.made.begin(), e.made.end());
    }
    return out;
}
