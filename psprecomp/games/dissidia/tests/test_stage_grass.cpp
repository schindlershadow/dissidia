// Where grass blades stand: only on level ground whose picture is green, never through another surface, always the same, never too many.
#include "../runtime/stage_grass.h"
#include "psp_wind.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) bad++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
using Tris = std::vector<GeGpuVertex>;
static const uint64_t LAWN = 0xeeff11e537eb4687ull, STONE = 0x87217f0cfc828aa6ull;
static GeGpuVertex vtx(float x, float y, float z) { GeGpuVertex v{}; v.pos[0] = x; v.pos[1] = y; v.pos[2] = z; v.uv[0] = x / 4; v.uv[1] = z / 4; for (auto& c : v.color) c = 100; v.color[3] = 255; return v; }
static Tris quad(GeGpuVertex a, GeGpuVertex b, GeGpuVertex c, GeGpuVertex d) { return {a, b, c, a, c, d}; }
static Tris floor_at(float x0, float z0, float x1, float z1, float y = 0) { return quad(vtx(x0, y, z0), vtx(x0, y, z1), vtx(x1, y, z1), vtx(x1, y, z0)); }   // faces up
static const float ONE[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}, UV[4] = {1, 1, 0, 0};
static StageGrassPart part(uint64_t tex, const Tris& t, bool solid = true) { return {tex, &t, ONE, UV, solid}; }
static size_t blades(const std::shared_ptr<GeGrass>& g) { return g ? g->v.size() / size_t(g->corners) : 0; }
static std::vector<std::array<float, 3>> roots(const std::shared_ptr<GeGrass>& g) { std::vector<std::array<float, 3>> r; for (size_t i = 0; g && i < g->v.size(); i += size_t(g->corners)) r.push_back({g->v[i].root[0], g->v[i].root[1], g->v[i].root[2]}); std::sort(r.begin(), r.end()); return r; }
static void picture(uint64_t tex, bool half) {
    std::vector<uint8_t> px(64 * 64 * 4);
    for (int i = 0; i < 64 * 64; i++) { const bool green = !half || i % 64 < 32; const uint8_t c[4] = {uint8_t(green ? 85 : 130), uint8_t(green ? 111 : 130), uint8_t(green ? 63 : 125), 255}; std::memcpy(&px[size_t(i) * 4], c, 4); }
    stage_grass_picture(tex, px.data(), 64, 64);
}
int main() {
    const Tris lawn = floor_at(-10, -10, 10, 10);
    check(stage_grass_wants(LAWN) && !stage_grass_wants(STONE), "only grass pictures are wanted");
    check(!stage_grass({part(LAWN, lawn)}, 3)[0], "nothing grows before the picture is known");
    picture(LAWN, false);
    const auto g = stage_grass({part(LAWN, lawn)}, 3)[0];
    check(blades(g) > 400, "a lawn grows blades");
    if (!g) { std::printf("%d failed\n", ++bad); return 1; }

    bool on = true, one = true, up = true, high = true;
    for (size_t i = 0; i < g->v.size(); i += size_t(g->corners)) for (int k = 0; k < g->corners; k++) {
        const GeGrassVertex &a = g->v[i], &q = g->v[i + size_t(k)];
        on = on && std::fabs(q.root[0]) <= 10.001f && std::fabs(q.root[2]) <= 10.001f && std::fabs(q.root[1]) < 1e-4f;
        one = one && !std::memcmp(a.root, q.root, 12) && !std::memcmp(a.uv, q.uv, 8) && a.rank == q.rank && std::fabs(q.uv[0] - q.root[0] / 4) < 1e-3f && std::fabs(q.uv[1] - q.root[2] / 4) < 1e-3f;
        up = up && q.up >= 0 && q.up <= 1 && (q.up == 0 ? std::fabs(q.off[1]) < 1e-4f : q.off[1] > 0.02f); high = high && q.off[1] < 0.8f;
    }
    check(on, "every root is on the ground"); check(one, "a blade has one root and the ground's colour there"); check(up, "blades point up"); check(high, "blades are short");
    size_t n = 0; bool sorted = true, inside = true;
    for (const auto& c : g->cells) {
        check(c.first == n, "cells follow each other"); n += c.count; if (bad) break;
        for (uint32_t b = c.first; b < c.first + c.count; b++) { const auto& q = g->v[size_t(b) * size_t(g->corners)]; if (b > c.first) sorted = sorted && q.rank >= g->v[size_t(b - 1) * size_t(g->corners)].rank; inside = inside && std::hypot(q.root[0] - c.mid[0], q.root[1] - c.mid[1], q.root[2] - c.mid[2]) <= c.r && q.rank >= 0 && q.rank <= 1; }
    }
    check(n == blades(g) && sorted && inside, "cells hold every blade, by rank, inside their ball");

    const auto again = stage_grass({part(LAWN, lawn)}, 3)[0];
    check(again && again->v.size() == g->v.size() && !std::memcmp(again->v.data(), g->v.data(), g->v.size() * sizeof(GeGrassVertex)), "the same ground gives the same blades");
    Tris turned(lawn.begin() + 3, lawn.end()); turned.insert(turned.end(), lawn.begin(), lawn.begin() + 3);
    check(roots(stage_grass({part(LAWN, turned)}, 3)[0]) == roots(g), "the order of the triangles does not matter");
    Tris twice = lawn; twice.insert(twice.end(), lawn.begin(), lawn.end());
    check(blades(stage_grass({part(LAWN, twice)}, 3)[0]) == blades(g), "ground that lies there twice has its blades once");
    Tris big = lawn; for (auto& q : big) for (float& p : q.pos) p *= 16;   // the game's packed numbers
    const float w16[12] = {1 / 16.f, 0, 0, 0, 1 / 16.f, 0, 0, 0, 1 / 16.f, 0, 0, 0};
    const auto pk = stage_grass({{LAWN, &big, w16, UV, true}}, 3)[0];
    check(blades(pk) == blades(g) && pk && std::fabs(pk->v[0].root[0] / 16 - g->v[0].root[0]) < 1e-3f && std::fabs(pk->v[2].off[1] - g->v[2].off[1]) < 1e-3f, "packed numbers: the same blades");

    const Tris wall = quad(vtx(-10, 0, 0), vtx(10, 0, 0), vtx(10, 8, 0), vtx(-10, 8, 0)), steep = quad(vtx(-5, 0, 5), vtx(5, 0, 5), vtx(5, 15, -5), vtx(-5, 15, -5));
    Tris ceiling = lawn; for (size_t i = 0; i < ceiling.size(); i += 3) std::swap(ceiling[i], ceiling[i + 1]);
    check(!stage_grass({part(LAWN, wall)}, 3)[0] && !stage_grass({part(LAWN, steep)}, 3)[0], "none on walls and steep slopes");
    check(!stage_grass({part(LAWN, ceiling)}, 3)[0], "none under a ceiling");
    check(!stage_grass({part(STONE, lawn)}, 3)[0] && !stage_grass({part(LAWN, lawn)}, 0)[0], "none on other pictures, none at Off");
    const auto split = stage_grass({part(LAWN, lawn), part(STONE, wall)}, 3)[0]; bool cross = false;
    for (size_t i = 0; split && i < split->v.size(); i++) cross = cross || (split->v[i].root[2] > 0) != (split->v[i].root[2] + split->v[i].off[2] > 0);
    check(split && !cross && blades(split) > blades(g) * 8 / 10, "no blade goes through a wall, the rest stay");
    bool blown = false; for (size_t i = 0; split && i < split->v.size(); i++) if (const auto& q = split->v[i]; q.up == 1) blown = blown || (q.root[2] > 0) != (q.root[2] + q.off[2] + PSP_WIND_Z * q.off[1] > 0);
    check(split && !blown, "nor in a gust");
    for (float y : {0.f, 0.1f}) {
        const Tris slab = floor_at(0, -10, 10, 10, y); const auto s = stage_grass({part(LAWN, lawn), part(STONE, slab)}, 3)[0]; bool under = false;
        for (const auto& r : roots(s)) under = under || r[0] > 0.01f;
        check(s && !under, "none through paving that lies on the lawn");
        check(blades(stage_grass({part(LAWN, lawn), part(STONE, slab, false)}, 3)[0]) == blades(g), "a light or a shadow over the lawn stops nothing");
    }

    picture(LAWN, true); const auto h = stage_grass({part(LAWN, lawn)}, 3)[0]; bool stone = false;
    for (const auto& r : roots(h)) { const float u = r[0] / 4 - std::floor(r[0] / 4); stone = stone || (u > 0.54f && u < 0.96f); }
    check(h && !stone && blades(h) > blades(g) / 3 && blades(h) < blades(g) * 2 / 3, "only where the picture is green");
    picture(LAWN, false);

    const Tris west = floor_at(2, 2, 8, 8), east = floor_at(8, 2, 14, 8), away = floor_at(50, 2, 56, 8); const auto near = stage_grass({part(LAWN, west), part(LAWN, east), part(LAWN, away)}, 3);
    check(near[0] && near[0] == near[1] && near[2] && near[2] != near[0], "neighbouring draws share a mesh, far ones do not");
    const Tris huge = floor_at(-2000, -2000, 2000, 2000), terrace = floor_at(-10, -10, 10, 10, 5); size_t before = 0;
    for (int l = 1; l <= 3; l++) {
        const auto a = stage_grass({part(LAWN, huge), part(LAWN, terrace)}, l); const size_t c = blades(a[0]) + (a[1] == a[0] ? 0 : blades(a[1]));
        std::printf("     level %d: %zu blades of %d corners\n", l, c, a[0] ? a[0]->corners : 0);
        check(c > before && c <= size_t(stage_grass_cap(l)), "never more than the level's limit"); before = c;
    }
    check(psp_grass_share(0, 40) == 1 && psp_grass_share(40, 40) == 0 && psp_grass_share(20, 40) > psp_grass_share(30, 40), "fewer blades with distance, none at the end");

    // trees: sprigs on the flat branches
    const uint64_t BRANCH = 0x31f1d162daa56583ull; std::vector<uint8_t> px(64 * 64 * 4, 60); for (int i = 0; i < 64 * 64; i++) px[size_t(i) * 4 + 3] = i % 64 < 20 && i / 64 < 20 ? 255 : 0;   // leaves only in this corner
    Tris crown = quad(vtx(-4, 4, 0), vtx(4, 4, 0), vtx(4, 10, 0), vtx(-4, 10, 0)); crown[0].uv[0] = crown[3].uv[0] = crown[5].uv[0] = 0; crown[1].uv[0] = crown[2].uv[0] = crown[4].uv[0] = 0.5f; for (size_t i = 0; i < 6; i++) crown[i].uv[1] = (crown[i].pos[1] - 4) / 12;
    check(stage_grass_wants(BRANCH) && !stage_leaves({part(BRANCH, crown, false)}, 3)[0], "no sprigs before the picture is known"); stage_grass_picture(BRANCH, px.data(), 64, 64);
    const auto l3 = stage_leaves({part(BRANCH, crown, false)}, 3)[0]; check(l3 && l3->leaves && l3->corners == 5 && blades(l3) > 40 && !stage_leaves({part(BRANCH, crown, false)}, 0)[0] && !stage_leaves({part(LAWN, lawn)}, 3)[0], "sprigs on branches alone, none at Off");
    if (!l3) { std::printf("%d failed\n", ++bad); return 1; }
    check(!stage_grass({part(BRANCH, crown, false)}, 3)[0], "grass does not grow on trees");
    bool cards = true; for (size_t i = 0; i < 2; i++) for (size_t k = 0; k < 3; k++) cards = cards && !std::memcmp(l3->v[i * 5 + k].root, crown[i * 3 + k].pos, 12) && !std::memcmp(l3->v[i * 5 + k].uv, crown[i * 3 + k].uv, 8) && !std::memcmp(l3->v[i * 5 + k].color, crown[i * 3 + k].color, 4) && l3->v[i * 5 + k].off[0] == 0;
    check(cards, "the game's branches are there too, first");
    bool held = true, rising = true, bends = true; float was = 0; for (size_t i = 10; i < l3->v.size(); i += 5) { const auto& q = l3->v[i]; const float u = q.root[0] / 16 + 0.25f, v = (q.root[1] - 4) / 12, own = q.rank - std::floor(q.rank); held = held && u < 0.33f && v < 0.33f; rising = rising && own >= was; was = own; }
    for (const auto& q : l3->v) bends = bends && q.rank >= 0 && q.rank < 256; check(held, "a sprig sits where the branch has leaves"); check(rising && bends, "sorted for the distance");
    const Tris other = floor_at(-3, -3, 3, 3, 8); const auto both = stage_leaves({part(LAWN, lawn), part(BRANCH, other, false), part(BRANCH, crown, false)}, 3)[2];
    check(both && both->v.size() == l3->v.size() && !std::memcmp(both->v.data(), l3->v.data(), l3->v.size() * sizeof(GeGrassVertex)), "the same tree has the same sprigs, whatever else is in view");
    const auto l1 = stage_leaves({part(BRANCH, crown, false)}, 1)[0], l2 = stage_leaves({part(BRANCH, crown, false)}, 2)[0]; check(blades(l1) < blades(l2) && blades(l2) < blades(l3), "fewer on Low");
    std::printf("%d failed\n", bad); return bad != 0;
}
