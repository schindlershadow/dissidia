// The stages' better shapes: made once per draw, all in use from the same picture on, gone with the stage; a part that moves does not pile up.
#include "../runtime/stage_meshes.h"
#include <cstdio>
#include <cstring>
#include <set>
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) bad++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
void ge_draw_set_stage_meshes(const GeStageMeshes*) {}
static int g_level = 3; int psp_relief_level() { return g_level; }
int main() {
    const uint64_t stone = 0x87217f0cfc828aa6ull; const float uvxf[4] = {1, 1, 0, 0};
    // the two walls of a corner, each a strip of four
    const auto wall = [](int side) { std::vector<GeGpuVertex> v(4); for (int i = 0; i < 4; i++) { const float a = side ? float(i & 1) * -2 : float(i & 1) * 2 - 2, y = i & 2 ? 3.f : 0.f; float* p = v[size_t(i)].pos; p[0] = side ? 0 : a; p[1] = y; p[2] = side ? a : 0; for (auto& c : v[size_t(i)].color) c = 200; } return v; };
    const auto a = wall(0), b = wall(1); float w[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}; bool known;
    StageMeshes m;
    check(!m.find(1, w, &known) && !known, "a new draw is not known");
    m.add(1, w, stone, true, a.data(), 4, true, uvxf); m.next(true);
    check(!m.find(1, w, &known) && known, "one wall alone stays as it is, and is not asked for again");
    m.add(2, w, stone, true, b.data(), 4, true, uvxf);
    check(!m.find(1, w, &known), "nothing changes within a picture");
    m.next(true);
    const GeStageMesh *x = m.find(1, w, &known), *y = m.find(2, w, &known);
    check(x && y && x->v.size() % 3 == 0 && x->moved.size() == x->v.size() && x->id != y->id, "both walls of the corner change together");
    const uint32_t id = x ? x->id : 0;
    float far[12]; std::memcpy(far, w, 48); far[9] = 50; m.add(1, far, stone, true, a.data(), 4, true, uvxf); m.next(true); x = m.find(1, w, &known);
    check(x && x->id == id, "a mesh that did not change keeps its id");
    for (int k = 0; k < 60; k++) for (int s = 0; s < 2; s++) { float p[12]; std::memcpy(p, w, 48); p[10] = 0.1f * float(k); if (!m.find(uint64_t(11 + s), p, &known) && !known) m.add(uint64_t(11 + s), p, stone, true, (s ? b : a).data(), 4, true, uvxf); }
    m.next(true); float p[12]; std::memcpy(p, w, 48); p[10] = 77;
    x = m.find(11, p, &known); y = m.find(12, p, &known);
    check(x && y && known, "a part that moves has its corners wherever it is");
    g_level = 1; m.next(true); check(!m.find(1, w, &known) && known, "Low has no round corners"); g_level = 3; m.next(true); check(m.find(1, w, &known), "they are back on a higher level");
    m.clear(); check(!m.find(1, w, &known) && !known, "another stage starts empty");
    auto ga = a, gb = b; for (auto* g : {&ga, &gb}) for (auto& q : *g) q.color[3] = 120;
    m.add(1, w, stone, true, ga.data(), 4, true, uvxf); m.add(2, w, stone, true, gb.data(), 4, true, uvxf); m.next(true);
    check(!m.find(1, w, &known) && known, "glass with a stone's picture stays as it is");
    const uint8_t px[4 * 4 * 4] = {};
    check(!m.picture(stone, nullptr, 0, 0) && !m.picture(stone, px, 4, 4), "a picture nobody needs is not taken");
    check(m.picture(0xb4356540bd29669dull, nullptr, 0, 0) && m.picture(0xb4356540bd29669dull, px, 4, 4), "a statue's picture is wanted and taken");
    std::printf("%d failed\n", bad); return bad != 0;
}
