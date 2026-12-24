#include "../runtime/gear_teeth.h"
#include "psp_ge_vertex.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)
void ge_draw_set_mesh_extra(std::vector<GeGpuVertex> (*)(uint64_t, const GeGpuVertex*, int, bool, const float*)) {}

int main() {
    // a 24-sided rim, radius 4, one thick, as the disc has it: packed positions and picture coordinates, one strip of four per side
    const float sx = 1 / 4.0f, sy = 1 / 0.7f, sz = 1 / 4.4f, ox = k_gear_axis[0], oy = 0.1f, oz = k_gear_axis[1], uvxf[4] = {10, 8, -4, -9}; const uint64_t big = 0x0ce5c861f1199404ull;
    auto at = [&](int k, float y, float u, float vv) { GeGpuVertex p{}; const float a = k * 6.2831853f / 24; p.pos[0] = 4 * std::cos(a) * sx + ox; p.pos[1] = y * sy + oy; p.pos[2] = 4 * std::sin(a) * sz + oz; p.uv[0] = (u + 4) / 10; p.uv[1] = (vv + 9) / 8; for (auto& c : p.color) c = 200; return p; };
    std::vector<GeGpuVertex> v;
    for (int k = 0; k < 24; k++) for (const auto& p : {at(k, -.5f, .982f, .267f), at(k + 1, -.5f, .982f, .032f), at(k, .5f, .732f, .267f), at(k + 1, .5f, .732f, .032f)}) v.push_back(p);
    auto world = [&](const GeGpuVertex& p, float* w) { w[0] = (p.pos[0] - ox) / sx; w[1] = (p.pos[1] - oy) / sy; w[2] = (p.pos[2] - oz) / sz; };
    auto face = [&](const GeGpuVertex* p, float* nrm) { float a[3], b[3], c[3]; world(p[0], a); world(p[1], b); world(p[2], c); float e[3], f[3]; for (int i = 0; i < 3; i++) { e[i] = b[i] - a[i]; f[i] = c[i] - a[i]; } for (int i = 0; i < 3; i++) nrm[i] = e[(i + 1) % 3] * f[(i + 2) % 3] - e[(i + 2) % 3] * f[(i + 1) % 3]; };
    float n0[3], p0[3]; face(v.data(), n0); world(v[0], p0); const float out = n0[0] * p0[0] + n0[2] * p0[2] > 0 ? 1.f : -1.f;   // which way round this rim faces out

    std::vector<GeGpuVertex> q; for (size_t k = 0; k < v.size(); k += 4) for (auto p : gear_teeth(big, &v[k], 4, true, uvxf)) { p.uv[0] = p.uv[0] * 10 - 4; p.uv[1] = p.uv[1] * 8 - 9; q.push_back(p); }
    CHECK(!q.empty() && q.size() % 4 == 0);
    float hi = 0, lo = 9, ymax = 0; int tips = 0;
    for (size_t i = 0; i + 3 < q.size(); i += 4) {
        float r[4], w[4][3], mid[3] = {}; for (int k = 0; k < 4; k++) { world(q[i + k], w[k]); r[k] = std::hypot(w[k][0], w[k][2]); hi = std::max(hi, r[k]); lo = std::min(lo, r[k]); ymax = std::max(ymax, std::fabs(w[k][1])); for (int c = 0; c < 3; c++) mid[c] += w[k][c] / 4; CHECK(q[i + k].uv[0] > .6f && q[i + k].uv[0] < .73f && q[i + k].uv[1] < .25f); }
        float n[3]; face(&q[i], n); const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); CHECK(len > 1e-4f);
        const float up = (n[0] * mid[0] + n[2] * mid[2]) / (len * std::hypot(mid[0], mid[2])) * out;
        CHECK(up > -0.05f);   // nothing faces the middle
        if (std::min({r[0], r[1], r[2], r[3]}) > 4.15f) { tips++; CHECK(up > .9f); }
        if (std::fabs(n[1]) > .9f * len) CHECK(n[1] * mid[1] * out > 0);   // the ends face away from the middle too
    }
    CHECK(tips == 48); CHECK(hi > 4.2f && hi < 4.5f); CHECK(lo > 3.9f); CHECK(ymax < .501f);

    for (auto& p : v) p.uv[1] += .4f / 8;   // the disc's face, another part of the same picture
    CHECK(gear_teeth(big, v.data(), 4, true, uvxf).empty());
    for (auto& p : v) p.uv[1] -= .4f / 8;
    CHECK(gear_teeth(0x1234, v.data(), 4, true, uvxf).empty()); CHECK(gear_teeth(big, v.data(), 2, true, uvxf).empty()); CHECK(gear_teeth(big, nullptr, 0, true, uvxf).empty());
    if (!bad) std::puts("gear_teeth: ok");
    return bad != 0;
}
