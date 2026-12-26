// which boxes are outside the picture (psp_box_view.h)
#include "psp_box_view.h"
#include <cstdio>
#include <initializer_list>
static int bad = 0;
static void check(const char* what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main() {
    const float one[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};   // the camera at 0, looking along -z
    float proj[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, -1, 0, 0, -1, 0};   // 90 degrees both ways
    const auto off = [&](float x, float y, float z, float r, const float* world = nullptr) { const float lo[3] = {x - r, y - r, z - r}, hi[3] = {x + r, y + r, z + r}; return psp_box_off_screen(lo, hi, world ? world : one, one, proj); };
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
    return bad != 0;
}
