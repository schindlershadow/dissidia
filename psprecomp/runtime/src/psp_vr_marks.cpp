// VR: marks that stand in the world as solid shapes (psp_vr.h WorldMark): damage numbers and the lock-on ring. The game's own are flat
// pictures at a place of its picture, which is not where they belong when the player looks from somewhere else.
#include "psp_vr.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>

namespace psp_vr {
#include "psp_vr_digits.inc"
namespace {
std::mutex g_mu; struct Told { std::vector<WorldMark> marks; uint32_t seq = 0; std::chrono::steady_clock::time_point t; } g_told[4]; int g_new = 0;   // the last pictures': a list is drawn after the next ones are built

struct Corner { float x, y, f; int step; };   // f: a wall's shade; step: of its depth, 0 = the front
struct Shape { std::vector<std::vector<std::pair<float, float>>> loops; std::vector<Corner> walls, face; };   // even-odd filled; walls, face: filled()
uint32_t rgba(float r, float g, float b, float a) {
    const auto c = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    return c(r) | c(g) << 8 | c(b) << 16 | c(a) << 24;
}
// No depth test (a number stays readable), so the order counts: walls from back to front, then the face. The viewer sees it from the front.
constexpr int kSteps = 3;
Shape filled(Shape s) {   // its triangles, once: fights show dozens of digits in every picture
    for (int layer = 0; layer < kSteps; layer++)
        for (const auto& l : s.loops)
            for (size_t i = 0; i < l.size(); i++) {
                const auto &p = l[i], &q = l[(i + 1) % l.size()];
                const float len = std::hypot(q.first - p.first, q.second - p.second), up = len > 0 ? std::fabs(q.first - p.first) / len : 0;
                const float f = 0.22f + 0.18f * up;   // walls: a darker shade, by their slope
                const Corner a{p.first, p.second, f, kSteps - layer}, b{q.first, q.second, f, kSteps - layer}, d{b.x, b.y, f, kSteps - layer - 1}, e{a.x, a.y, f, kSteps - layer - 1};
                s.walls.insert(s.walls.end(), {a, b, d, a, d, e});
            }
    std::vector<float> ys; for (const auto& l : s.loops) for (const auto& p : l) ys.push_back(p.second);
    std::sort(ys.begin(), ys.end()); ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
    for (size_t n = 0; n + 1 < ys.size(); n++) {   // the face, in strips between the heights of its corners
        const float a = ys[n], b = ys[n + 1], m = 0.5f * (a + b);
        std::vector<std::array<float, 3>> cuts;   // x in the middle, at a, at b
        for (const auto& l : s.loops) for (size_t i = 0; i < l.size(); i++) {
            const auto &p = l[i], &q = l[(i + 1) % l.size()];
            if ((p.second <= m) == (q.second <= m)) continue;
            const auto at = [&](float y) { return p.first + (q.first - p.first) * (y - p.second) / (q.second - p.second); };
            cuts.push_back({at(m), at(a), at(b)});
        }
        std::sort(cuts.begin(), cuts.end());
        for (size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const Corner v[4] = {{cuts[i][1], a, 0, 0}, {cuts[i + 1][1], a, 0, 0}, {cuts[i + 1][2], b, 0, 0}, {cuts[i][2], b, 0, 0}};
            s.face.insert(s.face.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
        }
    }
    return s;
}
void solid(const Shape& s, float dx, float dy, float k, float depth, const float top[3], const float low[3], float alpha, float y0, float y1, std::vector<MarkVertex>& out) {
    out.reserve(out.size() + (depth > 0 ? s.walls.size() : 0) + s.face.size());
    float f = -1.f, y = NAN; uint32_t c = 0;   // neighbours mostly share their colour
    if (depth > 0) for (const Corner& v : s.walls) {
        if (v.f != f) { f = v.f; c = rgba(top[0] * f, top[1] * f, top[2] * f, alpha); }
        out.push_back({dx + v.x * k, dy + v.y * k, -depth * float(v.step) / kSteps, c});
    }
    for (const Corner& v : s.face) {
        if (v.y != y) { y = v.y; const float t = std::clamp((y - y0) / (y1 - y0), 0.f, 1.f); c = rgba(low[0] + (top[0] - low[0]) * t, low[1] + (top[1] - low[1]) * t, low[2] + (top[2] - low[2]) * t, alpha); }
        out.push_back({dx + v.x * k, dy + v.y * k, 0, c});
    }
}
Shape fatter(const Shape& s, float by) {   // the outline moved outwards; the font winds outer loops clockwise and holes the other way, so one side of the line is always outside
    Shape r;
    for (const auto& l : s.loops) {
        auto& o = r.loops.emplace_back();
        for (size_t i = 0, n = l.size(); i < n; i++) {
            const auto &a = l[(i + n - 1) % n], &p = l[i], &b = l[(i + 1) % n];
            float ux = p.first - a.first, uy = p.second - a.second, vx = b.first - p.first, vy = b.second - p.second;
            const float lu = std::max(1e-6f, std::hypot(ux, uy)), lv = std::max(1e-6f, std::hypot(vx, vy));
            const float nx = -uy / lu - vy / lv, ny = ux / lu + vx / lv, k = 2.f * by / std::max(1.f, nx * nx + ny * ny);
            o.push_back({p.first + nx * k, p.second + ny * k});
        }
    }
    return r;
}
// The outline without the corners that move it by less than `by` (Douglas-Peucker): a digit is some 40 pixels high, the font's curves have a corner per pixel.
void thin(std::vector<std::pair<float, float>>& l, float by) {
    if (l.size() < 5) return;
    std::vector<char> keep(l.size() + 1, 0); l.push_back(l[0]);
    const size_t far = [&] { size_t f = 0; float m = 0; for (size_t i = 0; i < l.size(); i++) if (const float d = std::hypot(l[i].first - l[0].first, l[i].second - l[0].second); d > m) { m = d; f = i; } return f; }();
    keep[0] = keep[far] = 1;
    std::vector<std::pair<size_t, size_t>> todo{{0, far}, {far, l.size() - 1}};
    while (!todo.empty()) {
        const auto [a, b] = todo.back(); todo.pop_back();
        const float x = l[b].first - l[a].first, y = l[b].second - l[a].second, n = std::max(1e-6f, std::hypot(x, y)); float m = by; size_t at = 0;
        for (size_t i = a + 1; i < b; i++) if (const float d = std::fabs((l[i].first - l[a].first) * y - (l[i].second - l[a].second) * x) / n; d > m) { m = d; at = i; }
        if (at) { keep[at] = 1; todo.push_back({a, at}); todo.push_back({at, b}); }
    }
    l.pop_back(); size_t n = 0; for (size_t i = 0; i < l.size(); i++) if (keep[i]) l[n++] = l[i];
    l.resize(n);
}
struct Digits { std::array<Shape, 10> face, edge; };
const Digits& digits() {   // a little bolder than the font, on a dark edge: readable over bright effects
    static const Digits all = [] {
        std::array<Shape, 10> d; int n = 0; d[0].loops.emplace_back();
        for (size_t i = 0; i < sizeof kDigits / sizeof *kDigits;) {
            if (kDigits[i] == kLast) { d[n].loops.pop_back(); if (++n < 10) d[n].loops.emplace_back(); i++; }
            else if (kDigits[i] == kEnd) { d[n].loops.emplace_back(); i++; }
            else { d[n].loops.back().push_back({kDigits[i] * 0.001f, kDigits[i + 1] * 0.001f}); i += 2; }
        }
        Digits r; for (int i = 0; i < 10; i++) { for (auto& l : d[i].loops) thin(l, 0.004f); r.face[i] = filled(fatter(d[i], 0.014f)); r.edge[i] = filled(fatter(d[i], 0.05f)); }
        return r;
    }();
    return all;
}
const Shape& ring() {   // four arcs with a point outwards between them
    static const Shape s = [] {
        Shape r; const float deg = std::acos(-1.f) / 180.f;
        for (int q = 0; q < 4; q++) {
            std::vector<std::pair<float, float>> arc;
            for (int i = 0; i <= 8; i++) { const float a = (q * 90.f + 12.f + 66.f * i / 8) * deg; arc.push_back({0.5f * std::cos(a), 0.5f * std::sin(a)}); }
            for (int i = 8; i >= 0; i--) { const float a = (q * 90.f + 12.f + 66.f * i / 8) * deg; arc.push_back({0.43f * std::cos(a), 0.43f * std::sin(a)}); }
            r.loops.push_back(arc);
            const float a = q * 90.f * deg, c = std::cos(a), n = std::sin(a);
            const auto at = [&](float x, float y) { return std::pair<float, float>{x * c - y * n, x * n + y * c}; };
            r.loops.push_back({at(0.36f, 0.f), at(0.56f, 0.07f), at(0.56f, -0.07f)});
        }
        return filled(r);
    }();
    return s;
}
}  // namespace

void set_world_marks(const WorldMark* m, int n, uint32_t seq) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!seq || g_told[g_new].seq != seq) g_new = (g_new + 1) % 4;   // (a picture can have two lists)
    g_told[g_new].marks.assign(m, m + n); g_told[g_new].seq = seq; g_told[g_new].t = clock_now();
}
std::vector<WorldMark> world_marks(uint32_t seq) {
    std::lock_guard<std::mutex> lk(g_mu);
    const Told* r = &g_told[g_new];
    if (seq) for (const Told& t : g_told) if (t.seq == seq) r = &t;
    return clock_now() - r->t < std::chrono::milliseconds(250) ? r->marks : std::vector<WorldMark>();
}
// One unit high (the ring: across), x and y centred, z towards the viewer.
static void digits_mesh(int number, float x0, float y, float high, float depth, const float top[3], const float low[3], float alpha, std::vector<MarkVertex>& out) {
    const float k = high / 0.68f;   // the font's highest digit
    const std::string t = std::to_string(number);
    float w = 0; for (char c : t) w += kDigitWidth[c - '0'] * 0.001f * k;
    static const float dark[3] = {0.12f, 0.f, 0.02f};
    for (const bool edge : {true, false}) {
        float x = x0 - 0.5f * w;
        for (char c : t) {
            solid((edge ? digits().edge : digits().face)[c - '0'], x, y, k, edge ? 0.f : depth, edge ? dark : top, edge ? dark : low, alpha, 0.f, 0.68f, out);
            x += kDigitWidth[c - '0'] * 0.001f * k;
        }
    }
}
void mark_number(int number, float x, float y, float high, const float top[3], const float low[3], float alpha, std::vector<MarkVertex>& out) {
    digits_mesh(std::max(0, number), x, y, high, 0.f, top, low, alpha, out);
}
void mark_mesh(const WorldMark& m, std::vector<MarkVertex>& out) {
    if (!m.mesh.empty()) { out = m.mesh; return; }
    if (m.number < 0) {
        static const float top[3] = {0.55f, 1.f, 1.f}, low[3] = {0.1f, 0.65f, 1.f};
        solid(ring(), 0, 0, 1, 0.07f, top, low, m.alpha, -0.5f, 0.5f, out);
        return;
    }
    static const float top[3][3] = {{1.f, 1.f, 1.f}, {1.f, 0.42f, 0.38f}, {0.45f, 1.f, 0.65f}}, low[3][3] = {{0.72f, 0.76f, 0.86f}, {0.9f, 0.08f, 0.08f}, {0.12f, 0.7f, 0.35f}};
    const int c = std::clamp(m.tone, 0, 2);
    digits_mesh(m.number, 0.f, -0.5f, 1.f, 0.2f, top[c], low[c], m.alpha, out);
}
}  // namespace psp_vr
