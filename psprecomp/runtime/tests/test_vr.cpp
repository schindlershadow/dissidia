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
    // headset: an off-centre view, the head 1 m up and turned 90 degrees left; a point 5 m to the left is straight ahead
    Eye e; e.pos[1] = 1; e.quat[1] = std::sqrt(0.5f); e.quat[3] = std::sqrt(0.5f);
    e.fov[0] = std::atan(-1.4f); e.fov[1] = std::atan(0.8f); e.fov[2] = std::atan(0.9f); e.fov[3] = std::atan(-1.3f);
    double M[16]; headset_matrix(e, 1.0, P, M);
    auto at = [&](double x, double y, double z2) { const double v[4] = {x, y, z2, 1}; for (int r = 0; r < 4; r++) { o[r] = 0; for (int k = 0; k < 4; k++) o[r] += M[k * 4 + r] * v[k]; } };
    at(-5, 1, 0);
    assert(std::fabs(o[3] - 5) < 1e-5 && std::fabs(o[0] / o[3] - 0.6 / 2.2) < 1e-5 && std::fabs(o[1] / o[3] - 0.4 / 2.2) < 1e-5);
    assert(std::fabs(o[2] - (-P[10] * 5 + P[14])) < 1e-4);
    at(-5, 1 + 0.9 * 5, 0); assert(std::fabs(o[1] / o[3] - 1) < 1e-5);            // the top edge of the view
    at(-5, 1, 1.4 * 5); assert(std::fabs(o[0] / o[3] + 1) < 1e-5);                // the left edge (left is +z now)
    // both views in the headset: a level horizon, and the stick follows the viewer
    start_headset(Mode::GameCamera);
    Eyes two; two.valid = true; two.eye[0].pos[0] = two.eye[1].pos[0] = 0; set_eyes(two);
    const double a = 0.35, ca = std::cos(a), sa = std::sin(a);                     // the game's camera looks down by a, from 3 m up
    const float down[12] = {1, 0, 0, 0, float(ca), float(sa), 0, float(-sa), float(ca), 0, float(-3 * ca), float(-3 * sa)};
    set_camera(down);
    eye_matrix(Kind::Scene, 0, P, full, L);
    // world point (0, 3, -10): on the horizon 10 m ahead; the game's camera has it above the middle of its view
    const double vy = ca * 3 + sa * 10 - 3 * ca, vz = sa * 3 - ca * 10 - 3 * sa, in2[4] = {0, P[5] * vy, 1, -vz};
    apply(L, in2, o);
    assert(vy > 1 && std::fabs(o[1] / o[3]) < 1e-5 && std::fabs(o[3] - 10) < 1e-4);
    // 2D next to a fighter at that point lands on the fighter, and only what an eye can see is drawn
    const float ty = float(P[5] * vy / -vz), here[3] = {0, float(vy), float(vz)}, behind[3] = {0, 0, 20}, below[3] = {0, -60, -5};
    tag_matrix(0, P, 0, ty, float(-vz), L);
    const double on[4] = {0, ty, 0, 1}, beside[4] = {0.1, ty, 0, 1}; apply(L, on, o);
    assert(std::fabs(o[1] / o[3]) < 1e-5 && std::fabs(o[3] - 10) < 1e-4);
    apply(L, beside, o); assert(o[0] / o[3] > 0.02);
    assert(sphere_visible(here, 0.1f) && !sphere_visible(behind, 1.f) && sphere_visible(behind, 40.f) && !sphere_visible(below, 1.f));
    toggle_view();
    // two fighters in line with the view, 40 m apart: the viewer stands behind the nearer one
    const float near0[3] = {0, 0, 0}, far0[3] = {0, 0, -40}; note_fighter(near0); note_fighter(far0); set_camera(down);
    const float nv[3] = {0, float(-3 * ca), float(-3 * sa)};   // the nearer one in the game camera's space
    assert(sphere_visible(nv, 0.5f));
    toggle_view(); toggle_view();
    const float pos0[3] = {0, 0, -10}; note_fighter(pos0); set_camera(down);
    float sx = 0.3f, sy = 0.9f; turn_stick(&sx, &sy); assert(std::fabs(sx - 0.3f) < 1e-6 && std::fabs(sy - 0.9f) < 1e-6);
    orbit(90, 1);                                                                  // the viewer turns left: pushing away is now the camera's left
    sx = 0; sy = 1; turn_stick(&sx, &sy); assert(std::fabs(sx + 1) < 1e-6 && std::fabs(sy) < 1e-6);
    // the floating HUD: 10 degrees left and 20 down of where the player faces, turned towards them
    float hp[3], hq[4]; hud_place(10, -20, 2, hp, hq);
    assert(hp[0] < -0.3f && hp[1] < -0.6f && hp[2] < -1.8f && std::fabs(std::hypot(hp[0], hp[1], hp[2]) - 2) < 1e-5);
    // its face (+z of its own axes) points back at the player
    const double fz[3] = {2.0 * (hq[0] * hq[2] + hq[3] * hq[1]), 2.0 * (hq[1] * hq[2] - hq[3] * hq[0]), 1 - 2.0 * (hq[0] * hq[0] + hq[1] * hq[1])};
    for (int i = 0; i < 3; i++) assert(std::fabs(fz[i] + hp[i] / 2) < 1e-5);
    // a singular matrix is refused
    double z[16] = {}, inv[16]; assert(!invert(z, inv));
    std::puts("vr matrices ok");
}
