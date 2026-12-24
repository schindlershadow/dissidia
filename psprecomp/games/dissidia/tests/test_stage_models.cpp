// Host test for stage_models.cpp: a finer model keeps the game's points, stays closed, stays inside its limits and leaves the rest alone.
#include "../runtime/stage_models.h"
#include <cmath>
#include <cstdio>
#include <cstring>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct P3 { float x, y, z; };
static P3 sub(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static P3 cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float dist(P3 a, P3 b) { return std::sqrt(dot(sub(a, b), sub(a, b))); }
static P3 world(const StageModelDraw& d, const GeGpuVertex& v) { const float* m = d.world; const float* p = v.pos; return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]}; }
static float seg_dist(P3 q, P3 a, P3 b) { const P3 d = sub(b, a); float t = dot(sub(q, a), d) / dot(d, d); t = t < 0 ? 0 : t > 1 ? 1 : t; return dist(q, {a.x + d.x * t, a.y + d.y * t, a.z + d.z * t}); }
static float tri_dist(P3 q, P3 a, P3 b, P3 c) {
    const P3 n = cross(sub(b, a), sub(c, a)); const float l = std::sqrt(dot(n, n)), h = dot(sub(q, a), n) / l;
    const P3 p = {q.x - n.x * h / l, q.y - n.y * h / l, q.z - n.z * h / l};
    if (dot(cross(sub(b, a), sub(p, a)), n) >= 0 && dot(cross(sub(c, b), sub(p, b)), n) >= 0 && dot(cross(sub(a, c), sub(p, c)), n) >= 0) return std::fabs(h);
    return std::fmin(seg_dist(q, a, b), std::fmin(seg_dist(q, b, c), seg_dist(q, c, a)));
}

static StageModelDraw draw(uint64_t tex) { StageModelDraw d; d.tex = tex; d.world[0] = d.world[4] = d.world[8] = 1; d.uvxf[0] = d.uvxf[1] = 1; return d; }
static void tri(StageModelDraw& d, P3 a, P3 b, P3 c) {
    for (const P3 p : {a, b, c}) { GeGpuVertex v{}; v.pos[0] = p.x; v.pos[1] = p.y; v.pos[2] = p.z; v.uv[0] = p.x; v.uv[1] = p.y; v.color[0] = uint8_t(100 + 100 * p.y); v.color[3] = 255; d.tris.push_back(v); }
}
// An 8-sided tower of radius 1 from y 0 to 1, facing out; with `caps` it is closed.
static P3 ring(int k, float y) { const float a = float(k) * 0.785398163f; return {std::cos(a), y, std::sin(a)}; }
static StageModelDraw tower(bool caps) {
    StageModelDraw d = draw(1);
    for (int k = 0; k < 8; k++) {
        const P3 a = ring(k, 0), b = ring(k + 1, 0), c = ring(k + 1, 1), e = ring(k, 1);
        tri(d, a, c, b); tri(d, a, e, c);
        if (caps) { tri(d, {0, 1, 0}, c, e); tri(d, {0, 0, 0}, a, b); }
    }
    return d;
}
static std::vector<P3> points(const StageModelDraw& d) { std::vector<P3> r; for (const auto& v : d.out) r.push_back(world(d, v)); return r; }
// Every edge of a closed surface is used once in each direction.
static bool closed(const std::vector<P3>& p) {
    std::vector<int> id(p.size());
    for (size_t i = 0; i < p.size(); i++) { id[i] = int(i); for (size_t j = 0; j < i; j++) if (dist(p[i], p[j]) < 1e-4f) { id[i] = id[j]; break; } }
    for (size_t i = 0; i < p.size(); i++) {
        const int a = id[i], b = id[i - i % 3 + (i + 1) % 3]; int same = 0, back = 0;
        for (size_t j = 0; j < p.size(); j++) { const int c = id[j], e = id[j - j % 3 + (j + 1) % 3]; same += c == a && e == b; back += c == b && e == a; }
        if (same != 1 || back != 1) return false;
    }
    return true;
}
static bool has(const std::vector<P3>& p, P3 q) { for (const P3 x : p) if (dist(x, q) < 1e-5f) return true; return false; }

int main() {
    {   // a closed model: stays closed, keeps the game's points, becomes round, faces out, stays in its budget
        std::vector<StageModelDraw> d = {tower(true)}; StageModelStyle st; st.max_out = 0.2f;
        const int made = stage_model_refine(d, st); const auto p = points(d[0]);
        CHECK(made > 32 && size_t(made) == p.size() / 3 && made <= st.budget);
        CHECK(closed(p));
        for (const auto& v : d[0].tris) CHECK(has(p, world(d[0], v)));
        float rmin = 9, rmax = 0, ymin = 9, ymax = -9;
        for (const P3 q : p) { if (q.y < 1e-4f || q.y > 1 - 1e-4f) { const float r = std::hypot(q.x, q.z); rmax = std::fmax(rmax, r); float e = 9; for (int k = 0; k < 8; k++) e = std::fmin(e, seg_dist({q.x, 0, q.z}, ring(k, 0), ring(k + 1, 0))); if (r > 0.9f && e > 1e-3f) rmin = std::fmin(rmin, r); } ymin = std::fmin(ymin, q.y); ymax = std::fmax(ymax, q.y); }
        CHECK(rmin > 0.99f && rmin < 2 && rmax < 1.01f);   // the rims are the circle through the game's eight points (flat sides: 0.924)
        CHECK(ymin > -1e-4f && ymax < 1 + 1e-4f);       // the flat top and bottom stay at their height
        for (size_t i = 0; i < p.size(); i += 3) { const P3 n = cross(sub(p[i + 1], p[i]), sub(p[i + 2], p[i])), c = {p[i].x + p[i + 1].x + p[i + 2].x, 0, p[i].z + p[i + 1].z + p[i + 2].z}; if (std::fabs(n.y) < 0.5f * std::sqrt(dot(n, n))) CHECK(dot(n, c) > 0); }
        for (size_t i = 0; i < d[0].out.size(); i++) { CHECK(std::fabs(d[0].out[i].uv[0] - p[i].x) < 0.1f); CHECK(std::fabs(d[0].out[i].uv[1] - p[i].y) < 0.1f); CHECK(std::abs(int(d[0].out[i].color[0]) - int(100 + 100 * p[i].y)) <= 1); CHECK(d[0].out[i].color[3] == 255); }

        std::vector<StageModelDraw> again = {tower(true)}; stage_model_refine(again, st);   // the same draws give the same mesh
        CHECK(again[0].out.size() == d[0].out.size() && !std::memcmp(again[0].out.data(), d[0].out.data(), d[0].out.size() * sizeof(GeGpuVertex)));

        std::vector<StageModelDraw> small = {tower(true)}; st.budget = 150;                 // fewer pieces rather than more triangles than allowed
        const int few = stage_model_refine(small, st); CHECK(few > 32 && few <= 150 && closed(points(small[0])));
    }
    {   // the limit on how far a point may leave the game's surface
        std::vector<StageModelDraw> d = {tower(true)}; StageModelStyle st; st.max_out = 0.02f;
        stage_model_refine(d, st); float far = 0;
        for (const P3 q : points(d[0])) { float best = 9; for (size_t i = 0; i < d[0].tris.size(); i += 3) best = std::fmin(best, tri_dist(q, world(d[0], d[0].tris[i]), world(d[0], d[0].tris[i + 1]), world(d[0], d[0].tris[i + 2]))); far = std::fmax(far, best); }
        CHECK(far > 0.01f && far < 0.0201f);
    }
    {   // a floor that is not part of the model lies along the tower's foot: the foot stays the lines it was, the open top rim is rounded
        std::vector<StageModelDraw> d = {tower(false), draw(2)};
        for (int k = 0; k < 8; k++) tri(d[1], {0, 0, 0}, ring(k + 1, 0), ring(k, 0));
        StageModelStyle st; st.max_out = 0.2f;
        CHECK(stage_model_refine(d, st, [](const StageModelDraw& x, size_t, const float*) { return x.tex == 1; }) > 0);
        CHECK(d[1].out.empty());
        int foot = 0, top = 0;
        for (const P3 q : points(d[0])) { float e = 9; for (int k = 0; k < 8; k++) e = std::fmin(e, std::fmin(seg_dist(q, ring(k, 0), ring(k + 1, 0)), seg_dist(q, ring(k, 1), ring(k + 1, 1)))); if (q.y < 1e-4f) { CHECK(e < 1e-4f); foot++; } if (q.y > 1 - 1e-4f && e > 0.01f) top++; }
        CHECK(foot > 0 && top > 0);
        for (const P3 q : points(d[0])) if (q.y < 1e-4f) { bool corner = false; for (int k = 0; k < 8; k++) corner = corner || dist(q, ring(k, 0)) < 1e-4f; CHECK(corner); }   // no point of its own on a kept line
    }
    {   // the draw's own matrix: the same model, twice as large and moved, in halved numbers
        std::vector<StageModelDraw> a = {tower(true)}, b = {tower(true)}; StageModelStyle st;
        for (auto& v : a[0].tris) for (float& x : v.pos) x = x * 2 + 3;   // a: the same world points without a matrix
        b[0].world[0] = b[0].world[4] = b[0].world[8] = 2; b[0].world[9] = b[0].world[10] = b[0].world[11] = 3;
        stage_model_refine(a, st); stage_model_refine(b, st); const auto pa = points(a[0]), pb = points(b[0]);
        CHECK(pa.size() == pb.size() && !pa.empty()); for (size_t i = 0; i < pa.size() && i < pb.size(); i++) CHECK(dist(pa[i], pb[i]) < 1e-4f);
    }
    {   // `level`: a rising, turning strip (stairs with a rail) is swept round but every point keeps the height the flat triangle had there
        std::vector<StageModelDraw> d = {draw(1)}; StageModelStyle st; st.level = true; st.max_out = 0.2f;
        const auto at = [](int k, float r) { const float a = float(k) * 0.5f; return P3{r * std::cos(a), float(k) * 0.3f, r * std::sin(a)}; };
        for (int k = 0; k < 6; k++) { tri(d[0], at(k, 2), at(k + 1, 3), at(k + 1, 2)); tri(d[0], at(k, 2), at(k, 3), at(k + 1, 3)); }
        CHECK(stage_model_refine(d, st) > 12); const auto p = points(d[0]); float rmax = 0;
        for (size_t i = 0; i < p.size(); i++) { CHECK(std::fabs(p[i].y - d[0].out[i].uv[1]) < 1e-4f); rmax = std::fmax(rmax, std::hypot(p[i].x, p[i].z)); }
        CHECK(rmax > 3.0f * std::cos(0.25f) + 0.05f && rmax < 3.02f);
    }
    {   // the stage's rules: a stage without a known model is left alone, and so is everything that is not a model
        std::vector<StageModelDraw> d = {tower(true), tower(false)}; d[1].tex = 0;
        d[0].out = d[0].tris; stage_models(d);
        CHECK(d[0].out.empty() && d[1].out.empty());
    }
    std::printf(fails ? "%d checks failed\n" : "stage_models: ok\n", fails);
    return fails != 0;
}
