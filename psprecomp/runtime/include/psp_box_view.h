// Is a box outside the picture? For scenery the game draws although the camera does not show it (ge_draw_prim_one).
#pragma once
#include <cmath>
inline void psp_box_in_world(const float lo[3], const float hi[3], const float* world, float mid[3], float half[3]) {   // the box round it in the world: its middle and half its size
    for (int k = 0; k < 3; k++) {
        mid[k] = world[9 + k]; half[k] = 0;
        for (int a = 0; a < 3; a++) { mid[k] += (lo[a] + hi[a]) * .5f * world[a * 3 + k]; half[k] += (hi[a] - lo[a]) * .5f * std::fabs(world[a * 3 + k]); }
    }
}
// The picture's four edges and the plane of the eye: n * p + d < 0 = outside. view: 12 numbers, proj: 16, in the GE's order, as the picture is
// drawn (wider or taller than the PSP's: with that in it). Once per camera, for all its boxes.
struct PspViewEdges { float n[5][3], d[5]; };
inline PspViewEdges psp_view_edges(const float* view, const float* proj) {
    float m[4][4];   // m[r]: x, y, z or w in the picture, from a place in the world
    for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) m[r][c] = view[c * 3] * proj[r] + view[c * 3 + 1] * proj[4 + r] + view[c * 3 + 2] * proj[8 + r] + (c == 3 ? proj[12 + r] : 0.f);
    PspViewEdges e;
    for (int i = 0; i < 5; i++) for (int c = 0; c < 4; c++) (c < 3 ? e.n[i][c] : e.d[i]) = m[3][c] + (i == 4 ? 0.f : i & 1 ? -m[i / 2][c] : m[i / 2][c]);
    return e;
}
// lo, hi: the box in the model's numbers. A box less than 1 unit away from an edge counts as seen.
inline bool psp_box_off_screen(const float lo[3], const float hi[3], const float* world, const PspViewEdges& e) {
    float mid[3], half[3]; psp_box_in_world(lo, hi, world, mid, half);
    for (int i = 0; i < 5; i++) {   // its corner furthest inside this edge
        float in = e.d[i]; for (int k = 0; k < 3; k++) in += mid[k] * e.n[i][k] + (half[k] + 1.f) * std::fabs(e.n[i][k]);
        if (in < 0) return true;
    }
    return false;
}
