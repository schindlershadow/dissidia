// Host test of stone_corners.cpp (run_stone_corners_test.sh).
#include "../runtime/stone_corners.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %d %s\n", __LINE__, #x); fails++; } } while (0)
static GeGpuVertex vert(float x, float y, float z, float u, float v, int light) { GeGpuVertex g{}; g.pos[0] = x; g.pos[1] = y; g.pos[2] = z; g.uv[0] = u; g.uv[1] = v; for (int i = 0; i < 3; i++) g.color[i] = uint8_t(light); g.color[3] = 255; return g; }
int main() {
    const float uvxf[4] = {1, 1, 0, 0}, unit[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    const auto at = [&](float d) { std::vector<float> m(unit, unit + 12); m[11] = -d; return m; };   // the camera looks along -z
    const auto nearv = at(5), farv = at(90), behindv = at(-9);
    const float *near = nearv.data(), *far = farv.data(), *behind = behindv.data();
    // two walls of a building that fills x < 0, z < 0: one looks to +z, one to +x, and they meet in the upright edge x = z = 0
    const GeGpuVertex a[4] = {vert(-4, 0, 0, 0, 1, 200), vert(0, 0, 0, 1, 1, 200), vert(-4, 3, 0, 0, 0, 200), vert(0, 3, 0, 1, 0, 200)};
    const GeGpuVertex b[4] = {vert(0, 0, 0, 0, 1, 60), vert(0, 0, -4, 1, 1, 60), vert(0, 3, 0, 0, 0, 60), vert(0, 3, -4, 1, 0, 60)};
    for (const auto style : {StoneCorners::PLAIN, StoneCorners::BRICKS}) {
        StoneCorners s;
        CHECK(s.add(1, style, a, 4, true, uvxf, unit, near).empty());           // the other side is not known yet
        const auto qb = s.add(1, style, b, 4, true, uvxf, unit, near), qa = s.add(1, style, a, 4, true, uvxf, unit, near);
        CHECK(!qa.empty() && !qb.empty() && qa.size() % 4 == 0 && qa.size() == s.add(1, style, a, 4, true, uvxf, unit, near).size());
        float out = 0;
        int lo = 255, hi = 0;
        for (const auto* q : {&qa, &qb}) for (const auto& p : *q) {
            CHECK(p.pos[0] > -1.5f && p.pos[2] > -1.5f && p.pos[1] >= -0.001f && p.pos[1] <= 3.001f);
            CHECK(p.pos[0] >= -0.001f || p.pos[2] >= -0.001f);            // never inside the building
            out = std::max(out, std::max(p.pos[0], p.pos[2]));
        }
        CHECK(out > 0.01f && out < 0.08f);
        for (const auto& p : qa) if (p.pos[0] > -0.001f) { lo = std::min(lo, int(p.color[0])); hi = std::max(hi, int(p.color[0])); }
        CHECK(lo <= 135);                                                 // the light changes over the edge, not at once
        for (size_t i = 0; i + 3 < qa.size(); i += 4) {                   // seen from outside, like the wall it is on
            const float *p = qa[i].pos, *q = qa[i + 1].pos, *r = qa[i + 2].pos;
            const float e[3] = {q[0] - p[0], q[1] - p[1], q[2] - p[2]}, f[3] = {r[0] - p[0], r[1] - p[1], r[2] - p[2]};
            const float nx = e[1] * f[2] - e[2] * f[1], ny = e[2] * f[0] - e[0] * f[2], nz = e[0] * f[1] - e[1] * f[0];
            CHECK(nz > -1e-6f || std::fabs(ny) + std::fabs(nx) > std::fabs(nz));
        }
        CHECK(s.add(1, style, a, 4, true, uvxf, unit, far).empty());
        // pieces are kept between pictures: they still sink into the wall with the distance, come back, and follow a change of the wall's light
        const auto proud = [](const std::vector<GeGpuVertex>& q) { float o = 0; for (const auto& p : q) o = std::max(o, p.pos[2]); return o; };
        const auto edge = at(41);
        CHECK(proud(s.add(1, style, a, 4, true, uvxf, unit, edge.data())) < proud(qa) * 0.5f);
        CHECK(proud(s.add(1, style, a, 4, true, uvxf, unit, near)) == proud(qa));
        { GeGpuVertex l[4]; std::copy(a, a + 4, l); for (auto& p : l) p.color[0] = 255; int top = 0; for (const auto& p : s.add(1, style, l, 4, true, uvxf, unit, near)) top = std::max(top, int(p.color[0])); CHECK(top > hi); }
        CHECK(s.add(1, style, a, 4, true, uvxf, unit, behind).empty());
        const float inside[12] = {-1, 0, 0, 0, 1, 0, 0, 0, -1, -5, -1, -5}, side[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 5, -1, -5};   // from (-5, 1, -5) towards +z; from (-5, 1, 5) towards -z
        CHECK(s.add(1, style, a, 4, true, uvxf, unit, inside).empty());   // both walls look away and are not drawn: no hairline of a corner in the sky
        CHECK(s.add(1, style, b, 4, true, uvxf, unit, side).size() == qb.size());   // one of them is seen: the other's half of the corner is needed
        const float twice[12] = {2, 0, 0, 0, 2, 0, 0, 0, 2, 7, 0, 0};       // the file packs its numbers: sizes are in the world, not in the file
        { StoneCorners w; w.add(1, style, a, 4, true, uvxf, twice, near); w.add(1, style, b, 4, true, uvxf, twice, near); float o = 0; const auto q = w.add(1, style, a, 4, true, uvxf, twice, near); CHECK(!q.empty()); for (const auto& p : q) o = std::max(o, p.pos[2]); CHECK(o * 2 > 0.01f && o * 2 < 0.08f); }
        CHECK(s.add(1, StoneCorners::NONE, a, 4, true, uvxf, unit, near).empty());
        // the same corner seen from inside a room (walls the other way round) stays as it is
        GeGpuVertex c[4] = {a[1], a[0], a[3], a[2]}, d[4] = {b[1], b[0], b[3], b[2]};
        StoneCorners t; for (int i = 0; i < 2; i++) { CHECK(t.add(1, style, c, 4, true, uvxf, unit, near).empty()); CHECK(t.add(1, style, d, 4, true, uvxf, unit, near).empty()); }
    }
    // PLAIN edges: how far a point stands out of the wall that looks to +z, at a distance x from the edge
    const auto quadv = [](const float (&p)[4][3], int light) { std::vector<GeGpuVertex> v; for (const auto& q : p) v.push_back(vert(q[0], q[1], q[2], q[0] + q[2], q[1], light)); return v; };
    const auto pieces = [&](StoneCorners& c, const std::vector<std::vector<GeGpuVertex>>& walls, const float* w = nullptr) { std::vector<GeGpuVertex> q; for (int i = 0; i < 2; i++) { q.clear(); for (const auto& v : walls) { const auto o = c.add(1, StoneCorners::PLAIN, v.data(), 4, true, uvxf, w ? w : unit, near); q.insert(q.end(), o.begin(), o.end()); } } return q; };
    const auto most = [](const std::vector<GeGpuVertex>& q) { float o = 0; for (const auto& p : q) o = std::max(o, p.pos[2]); return o; };
    const auto wall_a = [&](float w, float h) { return quadv({{-w, 0, 0}, {0, 0, 0}, {-w, h, 0}, {0, h, 0}}, 200); };
    const auto wall_b = [&](float w, float h, float deg) { const float a = deg * 0.01745329f, x = -std::cos(a) * w, z = -std::sin(a) * w; return quadv({{0, 0, 0}, {x, 0, z}, {0, h, 0}, {x, h, z}}, 60); };   // deg: the angle inside the building
    { StoneCorners big, small; const float b = most(pieces(big, {wall_a(4, 4), wall_b(4, 4, 90)})), l = most(pieces(small, {wall_a(0.5f, 4), wall_b(4, 4, 90)})); CHECK(b > 0.045f); CHECK(l > 0.005f && l < b * 0.8f); }   // the size follows the object
    for (const float deg : {60.f, 120.f, 135.f}) { StoneCorners c; const auto q = pieces(c, {wall_a(4, 4), wall_b(4, 4, deg)}); CHECK(!q.empty()); CHECK(most(q) > 0.005f && most(q) < 0.2f); }
    for (const float deg : {20.f, 160.f, 180.f}) { StoneCorners c; CHECK(pieces(c, {wall_a(4, 4), wall_b(4, 4, deg)}).empty()); }   // a blade stays a blade, a bent wall a bent wall
    { StoneCorners c; auto b2 = wall_b(4, 4, 90); for (auto& p : b2) { p.pos[0] += 0.006f; p.pos[1] += 0.004f; } CHECK(!pieces(c, {wall_a(4, 4), b2}).empty()); }   // the file rounds the same point differently in two meshes
    {   // the tip of a box: the pieces of its three edges come down to it together, none ends in the air
        StoneCorners c; const auto roof = quadv({{-4, 4, 0}, {0, 4, 0}, {-4, 4, -4}, {0, 4, -4}}, 150);
        const auto q = pieces(c, {wall_a(4, 4), wall_b(4, 4, 90), roof});
        int up = 0; for (const auto& p : q) { if (p.pos[1] > 4.01f) up++; if (std::fabs(p.pos[1] - 4) < 0.001f && p.pos[0] < -0.4f && p.pos[2] > -0.001f) CHECK(p.pos[2] < 0.002f); }
        CHECK(up > 0);
        for (const auto& p : q) if (p.pos[0] > -1 && p.pos[2] > -1 && std::fabs(p.pos[1] - 4) < 0.001f) CHECK(std::max(p.pos[0], p.pos[2]) < 0.002f);
    }
    {   // a part that moves: its pieces move with it and nothing piles up
        StoneCorners c; const auto a2 = wall_a(4, 4), b2 = wall_b(4, 4, 90); size_t n = 0;
        for (int i = 0; i < 300; i++) { const float t = float(i) * 0.01f, w[12] = {std::cos(t), 0, -std::sin(t), 0, 1, 0, std::sin(t), 0, std::cos(t), t, 0, 0}; n = std::max(n, c.add(1, StoneCorners::PLAIN, a2.data(), 4, true, uvxf, w, near).size()); c.add(1, StoneCorners::PLAIN, b2.data(), 4, true, uvxf, w, near); }
        CHECK(n > 0); CHECK(c.kept() < 100);
    }
    {   // a wall that runs to a point: the pieces stay on it (its slanted side is x = -(4 - y) / 4)
        StoneCorners c; const std::vector<GeGpuVertex> spike = {vert(-1, 0, 0, 0, 0, 200), vert(0, 0, 0, 1, 0, 200), vert(0, 4, 0, 1, 4, 200)}, side = {vert(0, 0, 0, 0, 0, 60), vert(0, 0, -1, 1, 0, 60), vert(0, 4, 0, 0, 4, 60)};
        std::vector<GeGpuVertex> q; for (int i = 0; i < 2; i++) for (const auto* w : {&side, &spike}) q = c.add(1, StoneCorners::PLAIN, w->data(), 3, false, uvxf, unit, near);
        CHECK(!q.empty()); for (const auto& p : q) CHECK(p.pos[0] >= -(4 - p.pos[1]) / 4 - 0.004f);
    }
    for (const auto style : {StoneCorners::PLAIN, StoneCorners::BRICKS}) {   // a wall that gets lighter away from its edge: so do the pieces
        StoneCorners c; auto a2 = wall_a(2, 4), b2 = wall_b(2, 4, 90); for (auto& p : a2) for (int k = 0; k < 3; k++) p.color[k] = p.pos[0] < -1 ? 240 : 40;
        std::vector<GeGpuVertex> q; for (int i = 0; i < 2; i++) for (const auto* w : {&b2, &a2}) q = c.add(1, style, w->data(), 4, true, uvxf, unit, near);
        int seen = 0; for (const auto& p : q) if (p.pos[0] < -0.2f && p.pos[2] < 0.001f && style == StoneCorners::PLAIN) { seen++; CHECK(std::abs(int(p.color[0]) - int(40 - p.pos[0] * 100)) < 4); }
        int far_ = 0; for (const auto& p : q) if (p.pos[0] < -0.4f) far_ = std::max(far_, int(p.color[0]));
        CHECK(style == StoneCorners::BRICKS ? far_ > 80 : seen > 0);
    }
    std::printf(fails ? "stone_corners: %d FAILED\n" : "stone_corners: ok\n", fails);
    return fails != 0;
}
