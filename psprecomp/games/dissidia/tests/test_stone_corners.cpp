// The rounded corners: cut back out of the walls (nothing bulges), no gaps between draws, sharp things stay sharp.
#include "../runtime/stone_corners.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

struct P { float x, y, z; };
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) bad++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
static GeGpuVertex vert(P p, uint8_t c, float u = 0, float v = 0) { GeGpuVertex g{}; g.pos[0] = p.x; g.pos[1] = p.y; g.pos[2] = p.z; g.uv[0] = u; g.uv[1] = v; for (int k = 0; k < 3; k++) g.color[k] = c; g.color[3] = 255; return g; }
// a flat face through these points (convex, counterclockwise from outside), as one draw
static StageDraw face(std::vector<P> p, bool solid = true, uint8_t c = 128) {
    StageDraw d; d.solid = solid;
    for (size_t i = 1; i + 1 < p.size(); i++) for (P q : {p[0], p[i], p[i + 1]}) d.v.push_back(vert(q, c, q.x + q.z, q.y));
    return d;
}
static std::vector<StageDraw> box(P a, P b, bool solid = true) {
    return {face({{a.x, a.y, b.z}, {b.x, a.y, b.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}}, solid), face({{b.x, a.y, a.z}, {a.x, a.y, a.z}, {a.x, b.y, a.z}, {b.x, b.y, a.z}}, solid),
            face({{b.x, a.y, b.z}, {b.x, a.y, a.z}, {b.x, b.y, a.z}, {b.x, b.y, b.z}}, solid), face({{a.x, a.y, a.z}, {a.x, a.y, b.z}, {a.x, b.y, b.z}, {a.x, b.y, a.z}}, solid),
            face({{a.x, b.y, b.z}, {b.x, b.y, b.z}, {b.x, b.y, a.z}, {a.x, b.y, a.z}}, solid), face({{a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, a.y, b.z}, {a.x, a.y, b.z}}, solid)};
}
static std::vector<GeGpuVertex> all(const std::vector<StageDraw>& in, const std::vector<std::vector<GeGpuVertex>>& out) {   // what is drawn
    std::vector<GeGpuVertex> r;
    for (size_t i = 0; i < in.size(); i++) { const auto& v = out[i].empty() ? in[i].v : out[i]; r.insert(r.end(), v.begin(), v.end()); }
    return r;
}
// Borders of the drawn surface: triangle edges with no other triangle's edge along them (3 mm). A vertex on the middle of a straight edge is no gap.
static int open_edges(const std::vector<GeGpuVertex>& v, float above = -1e9f) {   // above: leave out those lower down
    using K = std::array<int, 3>;
    const auto key = [](const GeGpuVertex& g) { return K{int(std::lround(g.pos[0] * 500)), int(std::lround(g.pos[1] * 500)), int(std::lround(g.pos[2] * 500))}; };
    std::map<std::pair<K, K>, int> e; std::vector<std::pair<K, K>> open; int n = 0;
    for (size_t i = 0; i < v.size(); i += 3) { const K k[3] = {key(v[i]), key(v[i + 1]), key(v[i + 2])}; if (k[0] == k[1] || k[1] == k[2] || k[0] == k[2]) continue; for (int j = 0; j < 3; j++) e[{k[j], k[(j + 1) % 3]}]++; }
    for (auto& [k, c] : e) if (const auto it = e.find({k.second, k.first}); it == e.end() || it->second < c) open.push_back(k);
    for (size_t i = 0; i < open.size(); i++) {
        const auto& [a, b] = open[i]; if (a[1] < above * 500 && b[1] < above * 500) continue;
        for (float f : {0.1f, 0.5f, 0.9f}) {
            float best = 1e9f; float p[3]; for (int k = 0; k < 3; k++) p[k] = float(a[size_t(k)]) + float(b[size_t(k)] - a[size_t(k)]) * f;
            for (size_t j = 0; j < open.size(); j++) if (j != i) {
                const auto& [c, d] = open[j]; float l = 0, t = 0, q = 0; for (size_t k = 0; k < 3; k++) { const float x = float(d[k] - c[k]); l += x * x; t += (p[k] - float(c[k])) * x; }
                t = std::clamp(t / l, 0.f, 1.f); for (size_t k = 0; k < 3; k++) { const float x = float(c[k]) + float(d[k] - c[k]) * t - p[k]; q += x * x; } best = std::min(best, std::sqrt(q));
            }
            if (best > 1.5f) { n++; break; }
        }
    }
    return n;
}
static float nearest(const std::vector<GeGpuVertex>& v, P p) { float d = 1e9f; for (auto& g : v) d = std::min(d, std::hypot(g.pos[0] - p.x, g.pos[1] - p.y, g.pos[2] - p.z)); return d; }

// how near the drawn triangles' own edges come to the upright line through (x, z), between two heights
static float line(const std::vector<GeGpuVertex>& v, float x, float z, float y0, float y1) {
    float d = 1e9f;
    for (size_t t = 0; t < v.size(); t += 3) for (size_t k = 0; k < 3; k++) for (int s = 0; s <= 40; s++) {
        const float *a = v[t + k].pos, *b = v[t + (k + 1) % 3].pos, f = float(s) / 40; const float y = a[1] + (b[1] - a[1]) * f; if (y < y0 || y > y1) continue;
        d = std::min(d, std::hypot(a[0] + (b[0] - a[0]) * f - x, a[2] + (b[2] - a[2]) * f - z));
    }
    return d;
}

int main() {
    {
        const auto in = box({0, 0, 0}, {2, 3, 2}); const auto v = all(in, round_corners(in));
        bool inside = true; int flat = 0;
        for (auto& g : v) { for (int k = 0; k < 3; k++) inside = inside && g.pos[k] > -1e-4f && g.pos[k] < (k == 1 ? 3.f : 2.f) + 1e-4f; }
        for (auto& g : v) flat += std::fabs(g.pos[2] - 2.f) < 1e-5f && g.pos[0] > 0.2f && g.pos[0] < 1.8f && g.pos[1] > 0.2f && g.pos[1] < 2.8f;
        check(v.size() > 200, "a box gets round edges");
        check(inside, "nothing sticks out of the box");
        check(nearest(v, {2, 3, 2}) > 0.1f, "the sharp tip is gone");
        check(std::fabs(line(v, 2, 2, 1, 2) - 0.0911f) < 0.002f, "the sharp edge is gone");
        check(flat >= 4, "the walls stay where they were");
        check(open_edges(v) == 0, "no gaps between the box's faces");
        float worst = 0;   // on the sphere / the cylinders: no lumps
        for (auto& g : v) if (g.pos[0] > 1.99f - 0.22f && g.pos[1] > 2.99f - 0.22f && g.pos[2] > 1.99f - 0.22f) worst = std::max(worst, std::fabs(std::hypot(g.pos[0] - 1.78f, g.pos[1] - 2.78f, g.pos[2] - 1.78f) - 0.22f));
        check(worst < 0.004f, "the tip is a piece of a ball");
        bool out = true;
        for (size_t i = 0; i < v.size(); i += 3) {
            const float *a = v[i].pos, *b = v[i + 1].pos, *c = v[i + 2].pos; const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
            out = out && (u[1] * w[2] - u[2] * w[1]) * (a[0] - 1) + (u[2] * w[0] - u[0] * w[2]) * (a[1] - 1.5f) + (u[0] * w[1] - u[1] * w[0]) * (a[2] - 1) > -1e-6f;
        }
        check(out, "every triangle still looks outwards");
    }
    {   // a pillar on a floor that has a hole for it, whose long edge has no vertex where the pillar's corner is
        auto in = box({1, 0, 0}, {2, 3, 1}); in.pop_back();   // no bottom
        in.push_back(face({{0, 0, 1}, {0, 0, 3}, {5, 0, 3}, {5, 0, 1}})); in.push_back(face({{0, 0, -2}, {0, 0, 0}, {5, 0, 0}, {5, 0, -2}}));
        in.push_back(face({{0, 0, 0}, {0, 0, 1}, {1, 0, 1}, {1, 0, 0}})); in.push_back(face({{2, 0, 0}, {2, 0, 1}, {5, 0, 1}, {5, 0, 0}}));
        const auto v = all(in, round_corners(in));
        const float foot = nearest(v, {2, 0, 1});
        check(foot > 0.05f, "a pillar's corner is round down to the floor");
        int open = 0;   // the floor's hole follows the pillar: only the floor's outer border is open
        // every point of the pillar's foot must lie on the floor's hole: the floor has a vertex there or its edge passes within 3 mm
        size_t from = 0, to = 0; { const auto out = round_corners(in); size_t at = 0; for (size_t i = 0; i < in.size(); i++) { const size_t n = (out[i].empty() ? in[i].v : out[i]).size(); if (i == 5) from = at; at += n; } to = at; }
        for (size_t i = 0; i < from; i++) if (std::fabs(v[i].pos[1]) < 1e-4f) {
            float d = 1e9f;
            for (size_t t = from; t < to; t += 3) for (size_t k = 0; k < 3; k++) {
                const float *a = v[t + k].pos, *b = v[t + (k + 1) % 3].pos; const float ex = b[0] - a[0], ez = b[2] - a[2], l = ex * ex + ez * ez; if (l < 1e-9f) continue;
                const float s = std::clamp(((v[i].pos[0] - a[0]) * ex + (v[i].pos[2] - a[2]) * ez) / l, 0.f, 1.f); d = std::min(d, std::hypot(a[0] + ex * s - v[i].pos[0], a[2] + ez * s - v[i].pos[2]));
            }
            open += d > 0.003f;
        }
        check(open == 0, "the floor's hole follows the pillar's round foot");
    }
    {   // an L shaped block: the edge around its top turns inwards once
        const float h = 1.5f; std::vector<P> o = {{0, 0, 0}, {0, 0, 4}, {2, 0, 4}, {2, 0, 2}, {4, 0, 2}, {4, 0, 0}};
        std::vector<StageDraw> in;
        for (size_t i = 0; i < 6; i++) { P a = o[i], b = o[(i + 1) % 6]; in.push_back(face({a, b, {b.x, h, b.z}, {a.x, h, a.z}})); }
        in.push_back(face({{0, h, 0}, {0, h, 2}, {2, h, 2}, {4, h, 2}, {4, h, 0}})); in.push_back(face({{0, h, 2}, {0, h, 4}, {2, h, 4}, {2, h, 2}}));
        const auto v = all(in, round_corners(in));
        check(open_edges(v, 0.05f) == 0, "an inner corner of a ledge has no gaps");
        check(nearest(v, {2, h, 2}) > 0.05f, "the edges are cut through the inner corner too");
    }
    {
        const auto in = box({0, 0, 0}, {2, 3, 2}, false); bool none = true; for (auto& o : round_corners(in)) none = none && o.empty();
        check(none, "glass, crystal and gears stay as they are");
        std::vector<StageDraw> flat = {face({{0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}}), face({{2, 0, 0}, {4, 0, -0.4f}, {4, 2, -0.4f}, {2, 2, 0}})};
        none = true; for (auto& o : round_corners(flat)) none = none && o.empty();
        check(none, "a slight bend is left alone");
        std::vector<StageDraw> room = {face({{0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}}), face({{2, 0, 0}, {2, 0, 2}, {2, 2, 2}, {2, 2, 0}})};
        none = true; for (auto& o : round_corners(room)) none = none && o.empty();
        check(none, "an inner corner stays");
    }
    {   // a beam that sticks into a block: two things, each with its own corners
        auto in = box({0, 0, 0}, {2, 3, 2}); const auto alone = round_corners(in); const auto beam = box({1.2f, 1, 1.9f}, {1.9f, 1.7f, 5}); in.insert(in.end(), beam.begin(), beam.end());
        const auto both = round_corners(in); bool same = true; for (size_t i = 0; i < 6; i++) same = same && alone[i].size() == both[i].size() && std::equal(alone[i].begin(), alone[i].end(), both[i].begin(), [](auto& a, auto& b) { return !std::memcmp(a.pos, b.pos, 12); });
        check(same, "things that only stick into each other do not bend each other");
    }
    {   // each wall keeps its picture; their light meets in the middle of the round
        std::vector<StageDraw> in = {face({{0, 0, 2}, {2, 0, 2}, {2, 3, 2}, {0, 3, 2}}, true, 200), face({{2, 0, 2}, {2, 0, 0}, {2, 3, 0}, {2, 3, 2}}, true, 80)};
        const auto out = round_corners(in); bool light = !out[0].empty() && !out[1].empty(), uv = light;
        for (auto& o : out) for (auto& g : o) { if (std::fabs(g.uv[0] - 4.f) < 1e-4f) light = light && std::abs(int(g.color[0]) - 140) <= 2; uv = uv && std::fabs(g.uv[1] - g.pos[1]) < 1e-3f; }
        check(light, "the light of the two walls meets in the middle"); check(uv, "the picture stays in place");
    }
    {   // the same box placed by a matrix (scale 0.5, moved): the pieces are in the draw's own numbers
        auto in = box({0, 0, 0}, {4, 6, 4}); for (auto& d : in) { const float w[12] = {0.5f, 0, 0, 0, 0.5f, 0, 0, 0, 0.5f, 10, 0, 0}; std::memcpy(d.world, w, 48); }
        const auto v = all(in, round_corners(in));
        check(std::fabs(line(v, 4, 4, 2, 4) - 2 * 0.0911f) < 0.004f, "a scaled draw gets the same round edge in the world");
    }
    {   // a plate attached to a part of the edge, seen from its other side (Sky Fortress' stairs on the deck): no groove between the two
        auto in = box({0, 0, 0}, {4, 6, 4}); in.push_back(face({{4, 2, 4}, {4, 4, 4}, {6, 4, 4}, {6, 2, 4}}));
        const auto v = all(in, round_corners(in));
        check(line(v, 4, 4, 2.7f, 3.3f) < 0.002f, "an edge stays where a plate is attached to it"); check(line(v, 4, 4, 0.8f, 1.2f) > 0.08f, "the rest of that edge is round");
    }
    {   // two pictures of water on top of each other round a leaning pillar (Order's Sanctuary), each triangle from another corner on: cut differently, one hid the other
        std::vector<StageDraw> in; const float lean = 0.3f; const P f[4] = {{0, 0, 2}, {2, 0, 2}, {2, 0, 0}, {0, 0, 0}}, o[4] = {{-3, 0, 5}, {5, 0, 5}, {5, 0, -3}, {-3, 0, -3}};
        for (int k = 0; k < 4; k++) { const P a = f[k], b = f[(k + 1) % 4]; in.push_back(face({a, b, {b.x + 6 * lean, 6, b.z + 6 * lean}, {a.x + 6 * lean, 6, a.z + 6 * lean}})); }
        for (int layer = 0; layer < 2; layer++) for (int k = 0; k < 4; k++) {
            const int n = (k + 1) % 4; in.push_back(face({o[k], o[n], f[n], f[k]}, false));
            if (layer) for (size_t t = 0; t < 6; t += 3) std::rotate(in.back().v.begin() + long(t), in.back().v.begin() + long(t) + 1, in.back().v.begin() + long(t) + 3);
        }
        const auto out = round_corners(in); bool same = true, cut = false;
        for (size_t d = 4; d < 8; d++) { cut = cut || !out[d].empty(); same = same && out[d].size() == out[d + 4].size(); for (size_t i = 0; same && i < out[d].size(); i++) same = !std::memcmp(out[d][i].pos, out[d + 4][i].pos, 12); }
        check(!out[0].empty() && cut, "a leaning pillar is round, and the water's hole follows it"); check(same, "two layers of the same triangles stay the same triangles");
    }
    {   // crystals keep their sharp edges (Crystal World: copper and grey crystals), the rock beside them does not
        bool sharp = true;
        for (uint64_t t : {0x4574e1d51bf48a33ull, 0x747433f4cfbe9101ull, 0x2110fd3b196474f6ull, 0x47f46b3791537dc5ull, 0x5de452fd6f2d3b30ull, 0xc74afdd6f9c00af4ull, 0xcf9651d651a01a2dull, 0xf9fbbcc3250c1bddull, 0x32369d8261fc3425ull}) sharp = sharp && !stone_solid(t);
        check(sharp, "crystals stay sharp"); check(stone_solid(0x7f50e139b1b59952ull), "the rock beside them is rounded");
    }
    std::printf("%d failed\n", bad);
    return bad != 0;
}
