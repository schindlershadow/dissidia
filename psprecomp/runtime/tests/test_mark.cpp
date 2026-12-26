// The picking behind the F2 mark: which surface is in the middle of the screen, and where each one is.
#include "psp_mark.h"
#include <cmath>
#include <cstdio>
static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static bool eq(float a, float b) { return std::fabs(a - b) < 1e-3f; }
// a triangle from clip positions; its world position is the clip x y w
struct T { float v[21]; T(float ax, float ay, float aw, float bx, float by, float bw, float cx, float cy, float cw) {
    const float p[9] = {ax, ay, aw, bx, by, bw, cx, cy, cw};
    for (int i = 0; i < 3; i++) { float* o = v + i * 7; o[0] = p[i * 3]; o[1] = p[i * 3 + 1]; o[2] = 0; o[3] = p[i * 3 + 2]; o[4] = o[0]; o[5] = o[1]; o[6] = o[3]; } } };
int main() {
    std::vector<MarkSurface> l;
    CHECK(psp_mark_centre(l) == -1);
    psp_mark_add(&l, 1, true, T(-10, -10, 10, 10, -10, 10, 0, 10, 10).v, 1);       // far, fills the middle
    psp_mark_add(&l, 2, true, T(-1, -1, 2, 1, -1, 2, 0, 1, 2).v, 1);               // near, in front of it
    psp_mark_add(&l, 3, true, T(1, 1, 2, 2, 1, 2, 2, 2, 2).v, 1);                  // the top right corner
    psp_mark_add(&l, 4, false, T(-1, -1, 1, 1, -1, 1, 0, 1, 1).v, 1);              // nearest, but a glow
    CHECK(l.size() == 4 && psp_mark_centre(l) == 1);
    CHECK(eq(l[1].centre_w, 2) && eq(l[1].centre[0], 0) && eq(l[1].centre[1], 0) && eq(l[1].centre[2], 2));
    CHECK(eq(l[2].x0, 0.75f) && eq(l[2].x1, 1) && eq(l[2].y0, 0) && eq(l[2].y1, 0.25f) && l[2].centre_w > 1e29f);
    psp_mark_add(&l, 1, true, T(-1, -1, 1, 1, -1, 1, 0, 1, 1).v, 1);               // the first texture again, now in front
    CHECK(l.size() == 4 && l[0].triangles == 2 && psp_mark_centre(l) == 0);
    std::vector<MarkSurface> b;
    psp_mark_add(&b, 5, true, T(-1, -1, -3, 1, -1, -3, 0, 1, -3).v, 1);            // behind the camera: not on screen
    CHECK(b.empty());
    psp_mark_add(&b, 6, true, T(-5, -1, 4, 5, -1, 4, 0, 5, -4).v, 1);              // a floor that runs under and behind the camera
    CHECK(b.size() == 1 && psp_mark_centre(b) == 0 && b[0].centre_w > 0);
    psp_mark_add(&b, 7, true, T(8, 8, 2, 9, 8, 2, 9, 9, 2).v, 1);                  // beside the picture
    CHECK(b.size() == 1);
    T cut(-1, -1, 1, 1, -1, 1, 0, 1, 1);                                          // in front of the near plane (z < -w): the GPU does not draw it
    for (int i = 0; i < 3; i++) cut.v[i * 7 + 2] = -1.5f;
    std::vector<MarkSurface> n;
    psp_mark_add(&n, 8, true, cut.v, 1);
    CHECK(n.empty());
    psp_mark_add(&n, 9, true, T(-50, -60, -4, 50, -60, -4, 0, 20, 8).v, 1);     // only its far corner is in front, above the picture
    CHECK(n.size() == 1 && n[0].centre_w > 0 && n[0].x0 <= 0.5f && n[0].x1 >= 0.5f && n[0].y0 <= 0.5f && n[0].y1 >= 0.5f);
    std::puts(bad ? "FAILED" : "mark: ok");
    return bad != 0;
}
