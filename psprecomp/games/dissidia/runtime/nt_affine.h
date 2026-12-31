// games/dissidia/runtime/nt_affine.h: a bone's 3x4 matrix, for nt_poses.cpp and nt_cloth.cpp
#pragma once
#include <cmath>
#include <cstring>

namespace dissidia {
struct Affine { float r[3][3], t[3]; };   // r[row][column]

inline Affine load(const float* m) {
    Affine a;
    for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) a.r[r][c] = m[4 * c + r];
    for (int r = 0; r < 3; r++) a.t[r] = m[12 + r];
    return a;
}
inline void store(const Affine& a, float* m) {
    for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) m[4 * c + r] = a.r[r][c];
    for (int r = 0; r < 3; r++) m[12 + r] = a.t[r];
}
inline Affine mul(const Affine& a, const Affine& b) {
    Affine o;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) o.r[r][c] = a.r[r][0] * b.r[0][c] + a.r[r][1] * b.r[1][c] + a.r[r][2] * b.r[2][c];
        o.t[r] = a.r[r][0] * b.t[0] + a.r[r][1] * b.t[1] + a.r[r][2] * b.t[2] + a.t[r];
    }
    return o;
}
/// False: flat (the game hides a part by a size of 0).
inline bool invert(const Affine& a, Affine* o) {
    const auto& m = a.r;
    const float x = m[1][1] * m[2][2] - m[1][2] * m[2][1], y = m[1][2] * m[2][0] - m[1][0] * m[2][2], z = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const float det = m[0][0] * x + m[0][1] * y + m[0][2] * z;
    if (!(std::fabs(det) > 1e-9f)) return false;
    const float k = 1.f / det;
    const float r[3][3] = {{x * k, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * k, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * k},
                           {y * k, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * k, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * k},
                           {z * k, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * k, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * k}};
    std::memcpy(o->r, r, sizeof r);
    for (int i = 0; i < 3; i++) o->t[i] = -(r[i][0] * a.t[0] + r[i][1] * a.t[1] + r[i][2] * a.t[2]);
    return true;
}
}  // namespace dissidia
