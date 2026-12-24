#include "gear_teeth.h"
#include "psp_ge_draw.h"
#include "psp_ge_vertex.h"
#include <algorithm>
#include <cmath>

// The rim is the picture's striped block (u across the rim, v along it), one flat piece per side of the disc. Each piece gets two teeth.
std::vector<GeGpuVertex> gear_teeth(uint64_t tex, const GeGpuVertex* v, int n, bool strip, const float* uvxf) {
    std::vector<GeGpuVertex> out;
    if ((tex != 0x0ce5c861f1199404ull && tex != 0x4a60a4266ad85fd4ull) || n < 4) return out;
    float u0 = 9, u1 = -9, v0 = 9, v1 = -9; auto U = [&](const GeGpuVertex& p) { return p.uv[0] * uvxf[0] + uvxf[2]; }; auto V = [&](const GeGpuVertex& p) { return p.uv[1] * uvxf[1] + uvxf[3]; };
    for (int i = 0; i < n; i++) { u0 = std::min(u0, U(v[i])); u1 = std::max(u1, U(v[i])); v0 = std::min(v0, V(v[i])); v1 = std::max(v1, V(v[i])); }
    const bool large = u0 > 0.70f && u1 < 1.0f && v1 < 0.29f, small = u0 > 0.36f && u1 < 0.64f && v1 < 0.21f;
    if (!(large || small) || v0 < 0 || u1 - u0 < 0.1f) return out;
    const float um = (u0 + u1) / 2, tall = large ? 1.075f : 1.11f;   // about 0.3 and 0.2 units
    float c[2][3] = {{k_gear_axis[0], 0, k_gear_axis[1]}, {k_gear_axis[0], 0, k_gear_axis[1]}};   // the axis at the front and at the back edge
    for (int i = 0; i < n; i++) c[U(v[i]) > um][1] = v[i].pos[1];
    auto det = [](const float* a, const float* b, const float* d, const float* o) {   // (b - a) x (d - a) . o
        const float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3] = {d[0] - a[0], d[1] - a[1], d[2] - a[2]};
        return (e[1] * f[2] - e[2] * f[1]) * o[0] + (e[2] * f[0] - e[0] * f[2]) * o[1] + (e[0] * f[1] - e[1] * f[0]) * o[2];
    };
    for (int i = 0; i + 2 < n; i += strip ? 1 : 3) {
        const GeGpuVertex* t[3] = {&v[i], &v[i + 1], &v[i + 2]}; if (strip && (i & 1)) std::swap(t[0], t[1]);
        const GeGpuVertex *a = nullptr, *b = nullptr; for (const auto* p : t) if (U(*p) < um) (a ? b : a) = p;
        if (!a || !b || std::fabs(V(*a) - V(*b)) < 0.1f) continue;   // the other half of the piece has only one corner in front
        float o[3]; for (int k = 0; k < 3; k++) o[k] = (a->pos[k] + b->pos[k]) / 2 - c[0][k];
        const float turn = det(t[0]->pos, t[1]->pos, t[2]->pos, o); if (turn == 0) continue;
        auto pt = [&](float along, float r, int side) {   // along the piece 0..1, how far from the axis (1 = the rim), front or back edge
            GeGpuVertex p = *a;
            for (int k = 0; k < 3; k++) p.pos[k] = c[side][k] + (a->pos[k] + (b->pos[k] - a->pos[k]) * along - c[0][k]) * r;
            for (int k = 0; k < 4; k++) p.color[k] = uint8_t(std::lround(a->color[k] + (float(b->color[k]) - a->color[k]) * along));
            p.uv[0] = (0.665f + 0.045f * std::fabs(std::fmod(along * 4, 2.0f) - 1) - uvxf[2]) / uvxf[0]; p.uv[1] = ((side ? 0.19f : 0.03f) - uvxf[3]) / uvxf[1];   // plain metal, between the drawings
            return p;
        };
        auto quad = [&](GeGpuVertex p, GeGpuVertex q, GeGpuVertex r, GeGpuVertex s, const float* dir, float lit) {
            for (auto* x : {&p, &q, &r, &s}) for (int k = 0; k < 3; k++) x->color[k] = uint8_t(std::min(255.0f, x->color[k] * lit));
            if ((det(p.pos, q.pos, r.pos, dir) > 0) != (turn > 0)) { std::swap(p, q); std::swap(r, s); }
            out.push_back(p); out.push_back(q); out.push_back(r); out.push_back(s);
        };
        float fore[3], front[3], rear[3]; for (int k = 0; k < 3; k++) { fore[k] = b->pos[k] - a->pos[k]; front[k] = c[0][k] - c[1][k]; rear[k] = -front[k]; }
        const float aft[3] = {-fore[0], -fore[1], -fore[2]};
        quad(pt(0, 1.004f, 0), pt(1, 1.004f, 0), pt(0, 1.004f, 1), pt(1, 1.004f, 1), o, 0.45f);   // over the painted stripes: the ground between the teeth
        for (const float s : {0.08f, 0.58f}) {
            const float e = s + 0.34f, s2 = s + 0.07f, e2 = e - 0.07f;
            quad(pt(s2, tall, 0), pt(e2, tall, 0), pt(s2, tall, 1), pt(e2, tall, 1), o, 1.0f);
            quad(pt(s, 1, 0), pt(s2, tall, 0), pt(s, 1, 1), pt(s2, tall, 1), aft, 0.72f);
            quad(pt(e, 1, 0), pt(e2, tall, 0), pt(e, 1, 1), pt(e2, tall, 1), fore, 0.72f);
            quad(pt(s, 1, 0), pt(e, 1, 0), pt(s2, tall, 0), pt(e2, tall, 0), front, 0.9f);
            quad(pt(s, 1, 1), pt(e, 1, 1), pt(s2, tall, 1), pt(e2, tall, 1), rear, 0.9f);
        }
    }
    return out;
}
void dissidia_register_gear_teeth() { ge_draw_set_mesh_extra(gear_teeth); }
