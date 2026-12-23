// Eye matrices of the stereo prototype (psp_vr.h).
#undef NDEBUG
#include "psp_vr.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace psp_vr;

static void apply(const float* m, const double* v, double* o) {
    for (int r = 0; r < 4; r++) { o[r] = 0; for (int c = 0; c < 4; c++) o[r] += m[c * 4 + r] * v[c]; }
}

int main() {
    // 45 degrees, near 0.5, far 500
    float P[16] = {}; P[5] = 2.4142f; P[0] = P[5] * 272.f / 480.f; P[10] = -1.002f; P[11] = -1.f; P[14] = -1.001f;
    double I[16]; const float zero[5] = {}; head_matrix(zero, I);
    auto ndc_x = [&](const float* m, double x, double z) {
        const double clip[4] = {P[0] * x, 0, 1, -z}; double o[4]; apply(m, clip, o); return o[0] / o[3];
    };
    Config c; float L[16], R[16];
    scene_matrix(c, 0, I, nullptr, P, L); scene_matrix(c, 1, I, nullptr, P, R);
    // same place in both eyes at the screen distance, crossed in front of it, uncrossed behind it
    assert(std::fabs(ndc_x(L, 0.5, -c.screen_dist) - ndc_x(R, 0.5, -c.screen_dist)) < 1e-5);
    assert(ndc_x(L, 0, -2) > ndc_x(R, 0, -2));
    assert(ndc_x(L, 0, -50) < ndc_x(R, 0, -50));
    // a headset (no shift): the offset of a point is IPD * focal length / distance
    c.screen_dist = 0;
    scene_matrix(c, 0, I, nullptr, P, L); scene_matrix(c, 1, I, nullptr, P, R);
    assert(std::fabs((ndc_x(L, 0, -4) - ndc_x(R, 0, -4)) - 0.064 * P[0] / 4) < 1e-5);
    // no eye distance and no head turn: the picture the game drew
    c.ipd = 0;
    scene_matrix(c, 0, I, nullptr, P, L);
    for (double d : {0.6, 5.0, 400.0}) {
        const double in[4] = {0.3 * d, -0.2 * d, 1, d}; double q[4]; apply(L, in, q);
        assert(std::fabs(q[0] - in[0]) < 1e-4 && std::fabs(q[1] - in[1]) < 1e-4 && std::fabs(q[2] - (-P[10] * d + P[14])) < 1e-4 && std::fabs(q[3] - d) < 1e-4);
    }
    // head turned left: what was straight ahead moves right
    const float left[5] = {10, 0, 0, 0, 0}; double H[16]; head_matrix(left, H);
    scene_matrix(c, 0, H, nullptr, P, L);
    assert(ndc_x(L, 0, -10) > 0.1);
    // panel: centred, panel_fill wide, and a right-half viewport lands on its right half
    const float full[4] = {1, 0, 1, 0}, half[4] = {0.5f, 0.5f, 1, 0};
    double o[4]; const double corner[4] = {1, 1, 0.25, 1}, mid[4] = {-1, 0, 0, 1};
    panel_matrix(c, 0, I, full, L); apply(L, corner, o);
    assert(std::fabs(o[0] / o[3] - c.panel_fill) < 1e-5 && std::fabs(o[1] / o[3] - c.panel_fill) < 1e-5 && std::fabs(o[2] / o[3] - 0.25) < 1e-5);
    panel_matrix(c, 0, I, half, L); apply(L, mid, o);
    assert(std::fabs(o[0] / o[3]) < 1e-5);
    // a singular matrix is refused
    double z[16] = {}, inv[16]; assert(!invert(z, inv));
    std::puts("vr matrices ok");
}
