// which boxes are outside the picture (psp_box_view.h)
#include "psp_box_view.h"
#include <algorithm>
#include <random>
#include <cstdio>
#include <initializer_list>
static int bad = 0;
static void check(const char* what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main() {
    const float one[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};   // the camera at 0, looking along -z
    float proj[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, -1, 0, 0, -1, 0};   // 90 degrees both ways
    const auto off = [&](float x, float y, float z, float r, const float* world = nullptr) { const float lo[3] = {x - r, y - r, z - r}, hi[3] = {x + r, y + r, z + r}; return psp_box_off_screen(lo, hi, world ? world : one, psp_view_edges(one, proj)); };
    check("in the middle: seen", !off(0, 0, -10, 1));
    check("behind the camera: not", off(0, 0, 10, 1));
    check("to every side: not", off(30, 0, -10, 1) && off(-30, 0, -10, 1) && off(0, 30, -10, 1) && off(0, -30, -10, 1));
    check("across an edge: seen", !off(10, 0, -10, 1) && !off(0, -10, -10, 1));
    check("just outside: kept, for what moves a little", !off(11.2f, 0, -10, 1));
    check("round the camera: seen", !off(0, 0, 0, 5));
    check("bigger than the picture, no corner in it: seen", !off(0, 0, -30, 100));
    check("widescreen shows more", off(16, 0, -10, 1) && (proj[0] = .6f, !off(16, 0, -10, 1)) && (proj[0] = 1, true));
    const float turned[12] = {0, 0, -2, 0, 1, 0, 2, 0, 0, 0, 0, -10};   // its place and size count, not the numbers in the model
    check("a model that is placed elsewhere", !off(0, 0, 0, 1, turned) && off(0, 0, 20, 1, turned) && !off(0, 0, 4, 1, turned));
    std::printf("%d failed\n", bad);
    // against the plain way: all eight corners through the matrices
    std::mt19937 rng(7); const auto u = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    int hidden = 0, wrong = 0;
    for (int n = 0; n < 200000; n++) {
        const float a = u(-3.14f, 3.14f), b = u(-1.f, 1.f), ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        const float view[12] = {ca, sa * sb, sa * cb, 0, cb, -sb, -sa, ca * sb, ca * cb, u(-20, 20), u(-5, 5), u(-20, 20)};
        float world[12]; for (float& w : world) w = u(-1.5f, 1.5f);
        for (int k = 9; k < 12; k++) world[k] = u(-20, 20);
        const float p2[16] = {u(.5f, 2.f), 0, 0, 0, 0, u(.5f, 2.f), 0, 0, 0, u(-.2f, .2f), -1.1f, -1, 0, 0, -.5f, 0};
        float lo[3], hi[3]; for (int k = 0; k < 3; k++) { lo[k] = u(-5, 5); hi[k] = lo[k] + u(0, 6); }
        float mid[3], half[3]; psp_box_in_world(lo, hi, world, mid, half);
        float best[5] = {-1e30f, -1e30f, -1e30f, -1e30f, -1e30f};   // how far the corner furthest inside is inside each edge
        for (int c = 0; c < 8; c++) {
            const float w[3] = {mid[0] + (c & 1 ? 1 : -1) * (half[0] + 1), mid[1] + (c & 2 ? 1 : -1) * (half[1] + 1), mid[2] + (c & 4 ? 1 : -1) * (half[2] + 1)};
            float v[3], q[4];
            for (int k = 0; k < 3; k++) v[k] = w[0] * view[k] + w[1] * view[3 + k] + w[2] * view[6 + k] + view[9 + k];
            for (int k = 0; k < 4; k++) q[k] = v[0] * p2[k] + v[1] * p2[4 + k] + v[2] * p2[8 + k] + p2[12 + k];
            const float in[5] = {q[3] + q[0], q[3] - q[0], q[3] + q[1], q[3] - q[1], q[3]};
            for (int k = 0; k < 5; k++) best[k] = std::max(best[k], in[k]);
        }
        const float least = *std::min_element(best, best + 5); if (std::fabs(least) < 1e-3f) continue;   // on the edge: rounding decides
        const bool off2 = psp_box_off_screen(lo, hi, world, psp_view_edges(view, p2)); hidden += off2; wrong += off2 != (least < 0);
    }
    if (wrong || hidden < 20000 || hidden > 180000) { std::printf("FAIL random boxes: %d wrong, %d hidden\n", wrong, hidden); return 1; }
    return bad != 0;
}
