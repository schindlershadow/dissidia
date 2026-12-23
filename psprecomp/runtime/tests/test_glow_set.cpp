// Lights of the glowing stage pieces: one per object, kept off screen, gone when broken, the nearest ones first.
#include <cmath>
#include <cstdio>
#include "psp_glow_set.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

// a square of two triangles that share an edge, in the plane z, from (x, y), `s` wide
static std::vector<float> quad(float x, float y, float z, float s = 1.f) {
    return {x, y, z, x + s, y, z, x + s, y + s, z,  x, y, z, x + s, y + s, z, x, y + s, z};
}
static const float SPEC[5] = {1.f, .5f, .25f, 10.f, 1.5f};
// 90 degree projection; the camera at the origin looks along -z, or along +z when turned
static const float PROJ[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, -1, 0, 0, -.2f, 0};
static const float AHEAD[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}, TURNED[12] = {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0, 0};
static void put(PspGlowSet& g, uint64_t key, const std::vector<float>& t, uint64_t kind = 1) { g.draw(key, kind, SPEC, t.data(), t.size()); }

int main() {
    {   // faces that do not share a vertex but touch, in several draws: one crystal, one light in its middle
        PspGlowSet g;
        put(g, 1, quad(0, 0, -10)); put(g, 2, quad(1.05f, 0, -10)); put(g, 3, quad(2.1f, 0, -10));
        const auto l = g.end_scene(PROJ, AHEAD, nullptr, 12);
        CHECK(l.size() == 1);
        CHECK(l.size() == 1 && std::fabs(l[0].p[0] - 1.55f) < .01f && std::fabs(l[0].p[1] - .5f) < .01f && std::fabs(l[0].p[2] + 10.f) < .01f);
        CHECK(l.size() == 1 && std::fabs(l[0].clear - .5f * std::sqrt(3.1f * 3.1f + 1.f)) < .01f);
        CHECK(l.size() == 1 && l[0].spec[0] == 1.f && l[0].spec[3] == 10.f && l[0].spec[4] == 1.5f);
    }
    {   // two lamps in one draw are two lights; touching pieces with different marks stay apart
        PspGlowSet g;
        auto t = quad(0, 0, -10); const auto u = quad(5, 0, -10); t.insert(t.end(), u.begin(), u.end());
        put(g, 1, t); put(g, 2, quad(1, 0, -10), 2);
        CHECK(g.end_scene(PROJ, AHEAD, nullptr, 12).size() == 3);
    }
    {   // the camera turns away: the light stays; it turns back and the piece is not drawn: broken, the light goes
        PspGlowSet g;
        for (int i = 0; i < 10; ++i) { put(g, 1, quad(0, 0, -10)); g.end_scene(PROJ, AHEAD, nullptr, 12); }
        for (int i = 0; i < 1000; ++i) CHECK(g.end_scene(PROJ, TURNED, nullptr, 12).size() == 1);
        size_t n = 1; int scenes = 0;
        while (n && scenes < 20) { n = g.end_scene(PROJ, AHEAD, nullptr, 12).size(); ++scenes; }
        CHECK(n == 0 && scenes <= 6);
    }
    {   // a part of a crystal breaks off: the light moves to what is left
        PspGlowSet g;
        for (int i = 0; i < 10; ++i) { put(g, 1, quad(0, 0, -10)); put(g, 2, quad(1, 0, -10)); g.end_scene(PROJ, AHEAD, nullptr, 12); }
        std::vector<PspGlowSet::Light> l;
        for (int i = 0; i < 10; ++i) { put(g, 1, quad(0, 0, -10)); l = g.end_scene(PROJ, AHEAD, nullptr, 12); }
        CHECK(l.size() == 1 && std::fabs(l[0].p[0] - .5f) < .01f);
    }
    {   // a moving piece (another key every scene) leaves no trail of lights behind the camera
        PspGlowSet g;
        for (int i = 0; i < 50; ++i) { put(g, 100 + i, quad(float(i) * 3, 0, 10)); CHECK(g.end_scene(PROJ, AHEAD, nullptr, 12).size() <= 4); }
    }
    {   // more objects than lights: the nearest to the player, and no swapping back and forth between two at the same distance
        PspGlowSet g;
        const float at0[3] = {0, 0, -10};
        auto scene = [&](const float* p, size_t max) { for (int i = 0; i < 20; ++i) put(g, i + 1, quad(float(i) * 3, 0, -10)); return g.end_scene(PROJ, AHEAD, p, max); };
        auto l = scene(at0, 12);
        CHECK(l.size() == 12);
        for (const auto& x : l) CHECK(x.p[0] < 36.f);
        const float a[3] = {2.0f, .5f, -10}, b[3] = {2.1f, .5f, -10};   // the middle between objects 0 (0.5) and 1 (3.5) is 2.0
        const float first = scene(at0, 1)[0].p[0];
        for (int i = 0; i < 10; ++i) CHECK(scene(i & 1 ? a : b, 1)[0].p[0] == first);
        const float far_[3] = {9.5f, .5f, -10};
        CHECK(std::fabs(scene(far_, 1)[0].p[0] - 9.5f) < .01f);
    }
    {   // edited marks: a new colour shows at once
        PspGlowSet g;
        put(g, 1, quad(0, 0, -10)); g.end_scene(PROJ, AHEAD, nullptr, 12);
        const float red[5] = {1, 0, 0, 5, 1}; const auto t = quad(0, 0, -10);
        g.draw(1, 1, red, t.data(), t.size());
        const auto l = g.end_scene(PROJ, AHEAD, nullptr, 12);
        CHECK(l.size() == 1 && l[0].spec[1] == 0.f && l[0].spec[3] == 5.f);
    }
    {   // the lights file is edited: a piece off screen keeps its light with the new values, an unmarked one loses it
        PspGlowSet g;
        for (int i = 0; i < 10; ++i) { put(g, 1, quad(0, 0, -10)); put(g, 2, quad(5, 0, -10), 2); g.end_scene(PROJ, AHEAD, nullptr, 12); }
        CHECK(g.end_scene(PROJ, TURNED, nullptr, 12).size() == 2);
        g.remark([](uint64_t kind, float* spec) { if (kind != 1) return false; spec[4] = 3.f; return true; });
        const auto l = g.end_scene(PROJ, TURNED, nullptr, 12);
        CHECK(l.size() == 1 && l[0].p[0] < 1.f && l[0].spec[4] == 3.f);
    }
    if (!failures) std::printf("glow_set: ok\n");
    return failures != 0;
}
