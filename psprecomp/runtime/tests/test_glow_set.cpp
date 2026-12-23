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
static double now = 0;   // seconds; scene() runs 30 a second
static std::vector<PspGlowSet::Light> scene(PspGlowSet& g, const float* view, const float* player, size_t max, double dt = 1. / 30) { now += dt; return g.end_scene(PROJ, view, player, max, now); }
static void put(PspGlowSet& g, uint64_t key, const std::vector<float>& t, uint64_t kind = 1) { g.draw(key, kind, SPEC, t.data(), t.size()); }

// the same pieces in 20 scenes (2/3 s): settled
template <class F> static std::vector<PspGlowSet::Light> settle(PspGlowSet& g, F puts, const float* player = nullptr, size_t max = 12) {
    std::vector<PspGlowSet::Light> l;
    for (int i = 0; i < 20; ++i) { puts(); l = scene(g, AHEAD, player, max); }
    return l;
}

int main() {
    {   // faces that do not share a vertex but touch, in several draws: one crystal, one light in its middle
        PspGlowSet g;
        const auto l = settle(g, [&] { put(g, 1, quad(0, 0, -10)); put(g, 2, quad(1.05f, 0, -10)); put(g, 3, quad(2.1f, 0, -10)); });
        CHECK(l.size() == 1);
        CHECK(l.size() == 1 && std::fabs(l[0].p[0] - 1.55f) < .01f && std::fabs(l[0].p[1] - .5f) < .01f && std::fabs(l[0].p[2] + 10.f) < .01f);
        CHECK(l.size() == 1 && std::fabs(l[0].clear - .5f * std::sqrt(3.1f * 3.1f + 1.f)) < .01f);
        CHECK(l.size() == 1 && l[0].spec[0] == 1.f && l[0].spec[3] == 10.f && l[0].spec[4] == 1.5f);
    }
    {   // two lamps in one draw are two lights; touching pieces with different marks stay apart
        PspGlowSet g;
        auto t = quad(0, 0, -10); const auto u = quad(5, 0, -10); t.insert(t.end(), u.begin(), u.end());
        CHECK(settle(g, [&] { put(g, 1, t); put(g, 2, quad(1, 0, -10), 2); }).size() == 3);
    }
    {   // the camera turns away: the light stays; it turns back and the piece is not drawn: broken, the light goes
        PspGlowSet g;
        for (int i = 0; i < 20; ++i) { put(g, 1, quad(0, 0, -10)); scene(g, AHEAD, nullptr, 12); }
        for (int i = 0; i < 1000; ++i) CHECK(scene(g, TURNED, nullptr, 12).size() == 1);
        size_t n = 1; int scenes = 0;
        while (n && scenes < 30) { n = scene(g, AHEAD, nullptr, 12).size(); ++scenes; }
        CHECK(n == 0);
    }
    {   // a part of a crystal breaks off: the light moves to what is left
        PspGlowSet g;
        for (int i = 0; i < 20; ++i) { put(g, 1, quad(0, 0, -10)); put(g, 2, quad(1, 0, -10)); scene(g, AHEAD, nullptr, 12); }
        std::vector<PspGlowSet::Light> l;
        for (int i = 0; i < 40; ++i) { put(g, 1, quad(0, 0, -10)); l = scene(g, AHEAD, nullptr, 12); }
        CHECK(l.size() == 1 && std::fabs(l[0].p[0] - .5f) < .01f);
    }
    {   // a moving piece (another key every scene; at 240 fps every eighth) has no light and leaves no trail
        PspGlowSet g;
        for (int i = 0; i < 50; ++i) { put(g, 100 + i, quad(float(i) * 3, 0, -90)); CHECK(scene(g, AHEAD, nullptr, 12).empty()); }
        for (int i = 0; i < 400; ++i) { put(g, 200 + i / 8, quad(float(i / 8) * 3, 0, -90)); CHECK(scene(g, AHEAD, nullptr, 12, 1. / 240).empty()); }
    }
    {   // more objects than lights: the nearest to the player, and no swapping back and forth between two at the same distance
        PspGlowSet g;
        const float at0[3] = {0, 0, -10};
        auto at = [&](const float* p, size_t max) { for (int i = 0; i < 20; ++i) put(g, i + 1, quad(float(i) * 3, 0, -10)); return scene(g, AHEAD, p, max); };
        for (int i = 0; i < 20; ++i) at(at0, 12);
        auto l = at(at0, 12);
        CHECK(l.size() == 12);
        for (const auto& x : l) CHECK(x.p[0] < 36.f);
        const float a[3] = {2.0f, .5f, -10}, b[3] = {2.1f, .5f, -10};   // the middle between objects 0 (0.5) and 1 (3.5) is 2.0
        for (int i = 0; i < 40; ++i) at(at0, 1);
        const float first = at(at0, 1)[0].p[0];
        for (int i = 0; i < 10; ++i) CHECK(at(i & 1 ? a : b, 1)[0].p[0] == first);
        const float far_[3] = {9.5f, .5f, -10};
        for (int i = 0; i < 40; ++i) at(far_, 1);
        CHECK(std::fabs(at(far_, 1)[0].p[0] - 9.5f) < .01f);
    }
    {   // edited marks: a new colour shows at once
        PspGlowSet g;
        settle(g, [&] { put(g, 1, quad(0, 0, -10)); });
        const float red[5] = {1, 0, 0, 5, 1}; const auto t = quad(0, 0, -10);
        g.draw(1, 1, red, t.data(), t.size());
        const auto l = scene(g, AHEAD, nullptr, 12);
        CHECK(l.size() == 1 && l[0].spec[1] == 0.f && l[0].spec[3] == 5.f);
    }
    {   // the lights file is edited: a piece off screen keeps its light with the new values, an unmarked one loses it
        PspGlowSet g;
        for (int i = 0; i < 20; ++i) { put(g, 1, quad(0, 0, -10)); put(g, 2, quad(5, 0, -10), 2); scene(g, AHEAD, nullptr, 12); }
        CHECK(scene(g, TURNED, nullptr, 12).size() == 2);
        g.remark([](uint64_t kind, float* spec) { if (kind != 1) return false; spec[4] = 3.f; return true; });
        for (int i = 0; i < 20; ++i) scene(g, TURNED, nullptr, 12);
        const auto l = scene(g, TURNED, nullptr, 12);
        CHECK(l.size() == 1 && l[0].p[0] < 1.f && l[0].spec[4] == 3.f);
    }
    for (double fps : {30., 60., 120., 240., 480.}) {   // the game culls at its 30 Hz camera, the scenes in between use a blended one: up to fps / 30 scenes "in view" and not drawn
        PspGlowSet g;
        for (int i = 0; i < 100; ++i) { put(g, 1, quad(0, 0, -10)); scene(g, AHEAD, nullptr, 12, 1 / fps); }
        for (int i = 0; i < int(fps / 30) + 1; ++i) CHECK(scene(g, AHEAD, nullptr, 12, 1 / fps).size() == 1);
        for (int i = 0; i < 500; ++i) CHECK(scene(g, TURNED, nullptr, 12, 1 / fps).size() == 1);
        std::vector<PspGlowSet::Light> l;
        for (int i = 0; i < int(fps); ++i) l = scene(g, AHEAD, nullptr, 12, 1 / fps);   // in view for a second and not drawn: broken
        CHECK(l.empty());
    }
    {   // the player walks past more objects than lights: no light jumps, and never more than the limit
        PspGlowSet g;
        std::vector<PspGlowSet::Light> last;
        for (int k = 0; k < 600; ++k) {
            for (int i = 0; i < 20; ++i) put(g, i + 1, quad(float(i) * 3, 0, -10));
            const float p[3] = {k * .1f, 0, -10};
            const auto l = scene(g, AHEAD, p, 4, 1. / 60);
            CHECK(l.size() <= 4);
            auto level = [](const std::vector<PspGlowSet::Light>& v, float x) { for (const auto& q : v) if (q.p[0] == x) return q.spec[4]; return 0.f; };
            if (k > 20) for (const auto& v : {l, last}) for (const auto& q : v) CHECK(std::fabs(level(l, q.p[0]) - level(last, q.p[0])) < .15f);
            last = l;
        }
        CHECK(!last.empty() && last[0].p[0] > 40.f);
    }
    {   // crystals side by side whose boxes overlap a little: one light each; shards stuck in each other: one light
        auto box = [](float x, float y, float z, float w, float h) {
            std::vector<float> t;
            for (int a = 0; a < 2; ++a) for (const auto& q : {quad(0, 0, 0)}) for (size_t i = 0; i < q.size(); i += 3) {
                const float u = q[i] * w, v = q[i + 1] * h;
                if (a) { t.insert(t.end(), {x, y + v, z + u}); } else { t.insert(t.end(), {x + u, y + v, z}); }
            }
            return t;
        };
        PspGlowSet g;
        CHECK(settle(g, [&] { put(g, 1, box(0, 0, -20, 2.8f, 12)); put(g, 2, box(1.5f, 3, -18, 2.8f, 12)); put(g, 3, box(3.5f, 6, -16.3f, 2.8f, 12)); }).size() == 3);
        PspGlowSet h;
        CHECK(settle(h, [&] { put(h, 1, box(0, 0, -20, 1.2f, 4)); put(h, 2, box(.3f, .5f, -19.8f, 1.2f, 4)); }).size() == 1);
    }
    {   // a tall object: it still throws shadows in the outer half of its light's reach
        PspGlowSet g;
        const auto l = settle(g, [&] { put(g, 1, quad(-10, -10, -30, 20)); });
        CHECK(l.size() == 1 && l[0].clear == 5.f);
    }
    if (!failures) std::printf("glow_set: ok\n");
    return failures != 0;
}
