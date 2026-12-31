// The stages' better shapes: made once per draw, all in use from the same picture on, gone with the stage; a part that moves does not pile up.
#include "../runtime/stage_meshes.h"
#include "psp_grass.h"
#include <cstdio>
#include <cstring>
#include <set>
#include <thread>
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) bad++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
void ge_draw_set_stage_meshes(const GeStageMeshes*) {}
static int g_level = 3; int psp_relief_level() { return g_level; }
static int g_grass = 0; int psp_grass_level() { return g_grass; }
static int g_trees = 0; int psp_trees_level() { return g_trees; }
int main() {
    const uint64_t stone = 0x87217f0cfc828aa6ull; const float uvxf[4] = {1, 1, 0, 0};
    // the two walls of a corner, each a strip of four
    const auto wall = [](int side) { std::vector<GeGpuVertex> v(4); for (int i = 0; i < 4; i++) { const float a = side ? float(i & 1) * -2 : float(i & 1) * 2 - 2, y = i & 2 ? 3.f : 0.f; float* p = v[size_t(i)].pos; p[0] = side ? 0 : a; p[1] = y; p[2] = side ? a : 0; for (auto& c : v[size_t(i)].color) c = 200; } return v; };
    const auto a = wall(0), b = wall(1); float w[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}; bool known;
    // a mesh that is the game's own shape: its triangles, corner by corner
    const auto same = [](const GeStageMesh* q, const std::vector<GeGpuVertex>& s) {
        const int tri[6] = {0, 1, 2, 2, 1, 3}; if (!q || !q->own || q->idx.size() != 6 || q->v.size() != 4) return false;
        for (int t = 0; t < 2; t++) { bool any = false; for (int r = 0; r < 3; r++) { bool all = true; for (int k = 0; k < 3; k++) all = all && !std::memcmp(&q->v[q->idx[size_t(t * 3 + (k + r) % 3)]], &s[size_t(tri[t * 3 + k])], sizeof(GeGpuVertex)); any = any || all; } if (!any) return false; }
        return true;
    };
    StageMeshes m;
    check(!m.find(1, w, &known) && !known, "a new draw is not known");
    m.add(1, w, stone, true, a.data(), 4, true, uvxf); m.next(true);
    check(same(m.find(1, w, &known), a) && known, "one wall alone keeps its shape, each point once, and is not asked for again");
    m.add(2, w, stone, true, b.data(), 4, true, uvxf);
    check(same(m.find(1, w, &known), a), "nothing changes within a picture");
    m.next(true);
    const GeStageMesh *x = m.find(1, w, &known), *y = m.find(2, w, &known);
    check(x && y && !x->own && !y->own && x->idx.size() % 3 == 0 && x->v.size() < x->idx.size() && x->moved.size() == x->v.size() && x->id != y->id, "both walls of the corner change together");
    const uint32_t id = x ? x->id : 0;
    float far[12]; std::memcpy(far, w, 48); far[9] = 50; m.add(1, far, stone, true, a.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known);
    check(x && x->id == id, "a mesh that did not change keeps its id");
    for (int k = 0; k < 60; k++) for (int s = 0; s < 2; s++) { float p[12]; std::memcpy(p, w, 48); p[10] = 0.1f * float(k); if (!m.find(uint64_t(11 + s), p, &known) && !known) m.add(uint64_t(11 + s), p, stone, true, (s ? b : a).data(), 4, true, uvxf); }
    m.next(true); float p[12]; std::memcpy(p, w, 48); p[10] = 77;
    x = m.find(11, p, &known); y = m.find(12, p, &known);
    check(x && y && !x->own && !y->own && known, "a part that moves has its corners wherever it is");
    x = m.find(1, w, &known); const size_t fine = x ? x->idx.size() : 0; g_level = 1; m.next(true); x = m.find(1, w, &known); check(x && !x->own && x->idx.size() == fine, "Low has the same round corners"); g_level = 3; m.next(true);
    m.clear(); check(!m.find(1, w, &known) && !known, "another stage starts empty");
    auto ga = a, gb = b; for (auto* g : {&ga, &gb}) for (auto& q : *g) q.color[3] = 120;
    m.add(1, w, stone, true, ga.data(), 4, true, uvxf); m.add(2, w, stone, true, gb.data(), 4, true, uvxf); m.next(true);
    check(same(m.find(1, w, &known), ga) && known, "glass with a stone's picture stays as it is");
    const uint8_t px[4 * 4 * 4] = {};
    check(!m.picture(stone, nullptr, 0, 0) && !m.picture(stone, px, 4, 4), "a picture nobody needs is not taken");
    check(m.picture(0xb4356540bd29669dull, nullptr, 0, 0) && m.picture(0xb4356540bd29669dull, px, 4, 4), "a statue's picture is wanted and taken");
    // grass: on its ground's mesh, with raised surfaces and without
    const uint64_t lawn = 0xeeff11e537eb4687ull; std::vector<uint8_t> green(16 * 16 * 4); for (size_t i = 0; i < green.size(); i++) green[i] = "\x55\x6f\x3f\xff"[i & 3];
    std::vector<GeGpuVertex> f(4); for (int i = 0; i < 4; i++) { auto& q = f[size_t(i)]; q.pos[0] = i & 2 ? 6.f : 0.f; q.pos[2] = i & 1 ? 6.f : 0.f; for (auto& c : q.color) c = 200; }
    m.clear(); g_grass = 2; check(m.picture(lawn, green.data(), 16, 16), "a lawn's picture is taken");
    m.add(1, w, lawn, true, f.data(), 4, true, uvxf); m.add(2, w, stone, true, b.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known); y = m.find(2, w, &known);
    check(x && same(x, f) && x->grass && y && !y->grass, "a lawn keeps its shape and has blades, a wall has none");
    const auto keep = x ? x->grass : nullptr; m.add(3, far, stone, true, b.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known); check(x && keep && x->grass == keep, "grass that did not change stays where the card has it");
    g_level = 0; m.next(true); x = m.find(1, w, &known); y = m.find(2, w, &known); check(x && same(x, f) && x->grass == keep && !y && known, "raised surfaces off: the grass stays, the rest is drawn by the game's own draw");
    g_grass = 0; m.next(true); check(!m.find(1, w, &known) && known, "both off: no mesh at all"); g_level = 3; m.next(true); x = m.find(1, w, &known); check(x && !x->grass, "grass off: the ground without blades");
    // trees: with grass and raised surfaces off too; the game's mesh stays, for the ray-traced scene
    const uint64_t branch = 0x31f1d162daa56583ull; std::vector<uint8_t> leaf(16 * 16 * 4, 200); for (auto& q : f) q.uv[0] = q.pos[0] / 12, q.uv[1] = q.pos[2] / 12;
    m.clear(); g_level = 0; g_trees = 3; check(m.picture(branch, leaf.data(), 16, 16), "a tree's picture is taken"); m.add(1, w, branch, false, f.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known);
    check(x && x->hidden && x->grass && x->grass->leaves && x->idx.size() == 6, "a tree has sprigs in place of its branches, its shape is kept"); const auto tree = x ? x->grass : nullptr;
    g_level = 3; m.add(3, far, stone, true, b.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known); check(x && tree && x->grass == tree && x->hidden, "sprigs that did not change stay where the card has them");
    g_trees = 0; g_grass = 3; m.next(true); x = m.find(1, w, &known); check(x && !x->hidden && !x->grass && same(x, f), "trees off: the game's branches"); g_level = g_grass = 0; m.next(true); check(!m.find(1, w, &known), "all off: no mesh");
    // what is made quickly (a statue) does not wait for the corners, which take long; they follow by themselves
    std::vector<GeGpuVertex> st(6); for (int i = 0; i < 6; i++) { auto& q = st[size_t(i)]; q.pos[0] = i / 2 == 1 ? -17.6f : -18.f; q.pos[1] = i & 1 ? 26.5f : 25.f; q.pos[2] = float(i / 2 - 1); for (auto& c : q.color) c = 200; }
    m.clear(); g_level = 3; m.add(1, w, stone, true, a.data(), 4, true, uvxf); m.add(2, w, stone, true, b.data(), 4, true, uvxf); m.add(3, w, 0xb4356540bd29669dull, true, st.data(), 6, true, uvxf);
    const auto until = [&](uint64_t shape) { const GeStageMesh* q = nullptr; for (int k = 0; k < 5000 && !(q = m.find(shape, w, &known)); k++) { m.next(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return q; };
    x = until(3); check(x && !x->own && x->idx.size() > 12 && !m.find(1, w, &known) && known, "a statue is there before the corners are");
    const uint32_t statue = x ? x->id : 0; x = until(1); y = m.find(3, w, &known); check(x && !x->own && y && y->id == statue, "the corners follow, the statue stays as it was");
    // a second fight in the same stage: everything again at another address. The copy that is drawn has the whole mesh, as if the first were not there
    m.clear(); g_level = 3; m.add(1, w, stone, true, a.data(), 4, true, uvxf); m.add(2, w, stone, true, b.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known); y = m.find(2, w, &known);
    const GeStageMesh one = x ? *x : GeStageMesh{}, two = y ? *y : GeStageMesh{};
    auto a2 = a, b2 = b; for (auto* g : {&a2, &b2}) for (auto& q : *g) q.weights[5] = 3e-44f;   // what the buffer held, and a texture that has moved on
    const float later[4] = {1, 1, 0.25f, 0}; m.add(101, w, stone, true, a2.data(), 4, true, later); m.add(102, w, stone, true, b2.data(), 4, true, later); m.next(true);
    for (const uint64_t s : {1, 101}) { x = m.find(s, w, &known); y = m.find(s + 1, w, &known); check(x && y && !x->own && !y->own && x->idx == one.idx && y->idx == two.idx && x->v.size() == one.v.size() && x->id == one.id && y->id == two.id, s == 1 ? "the stage loaded again: the first copy keeps its shapes" : "and the second has the same ones"); }
    std::printf("%d failed\n", bad); return bad != 0;
}
