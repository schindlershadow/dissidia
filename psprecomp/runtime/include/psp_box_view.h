// Is a box outside the picture? For scenery the game draws although the camera does not show it (ge_draw_prim_one).
#pragma once
#include <cmath>
inline void psp_box_in_world(const float lo[3], const float hi[3], const float* world, float mid[3], float half[3]) {   // the box round it in the world: its middle and half its size
    for (int k = 0; k < 3; k++) {
        mid[k] = world[9 + k]; half[k] = 0;
        for (int a = 0; a < 3; a++) { mid[k] += (lo[a] + hi[a]) * .5f * world[a * 3 + k]; half[k] += (hi[a] - lo[a]) * .5f * std::fabs(world[a * 3 + k]); }
    }
}
// lo, hi: the box in the model's numbers. world, view: 12 numbers, proj: 16, in the GE's order, as the picture is drawn (wider or taller
// than the PSP's: with that in it). A box less than 1 unit away from an edge counts as seen.
inline bool psp_box_off_screen(const float lo[3], const float hi[3], const float* world, const float* view, const float* proj) {
    float mid[3], half[3]; psp_box_in_world(lo, hi, world, mid, half);
    for (float& h : half) h += 1.f;
    int out[5] = {};
    for (int c = 0; c < 8; c++) {
        const float w[3] = {mid[0] + (c & 1 ? half[0] : -half[0]), mid[1] + (c & 2 ? half[1] : -half[1]), mid[2] + (c & 4 ? half[2] : -half[2])};
        float v[3], p[4];
        for (int k = 0; k < 3; k++) v[k] = w[0] * view[k] + w[1] * view[3 + k] + w[2] * view[6 + k] + view[9 + k];
        for (int k = 0; k < 4; k++) p[k] = v[0] * proj[k] + v[1] * proj[4 + k] + v[2] * proj[8 + k] + proj[12 + k];
        out[0] += p[0] < -p[3]; out[1] += p[0] > p[3]; out[2] += p[1] < -p[3]; out[3] += p[1] > p[3]; out[4] += p[3] <= 0;
    }
    for (int n : out) if (n == 8) return true;
    return false;
}
