// The picking of the F2 mark (psp_mark.h), apart from the rest for its unit test.
#include "psp_mark.h"

#include <algorithm>

void psp_mark_add(std::vector<MarkSurface>* list, uint64_t id, bool solid, const float* v, int triangles) {
    size_t at = 0;
    while (at < list->size() && (*list)[at].id != id) ++at;
    for (int t = 0; t < triangles; ++t, v += 21) {
        // inside test in clip space (no divide, so a triangle that runs behind the camera is right too)
        const float *a = v, *b = v + 7, *c = v + 14;
        const float l[3] = {b[0] * c[1] - b[1] * c[0], c[0] * a[1] - c[1] * a[0], a[0] * b[1] - a[1] * b[0]};
        const float sum = l[0] + l[1] + l[2];
        const bool centre = sum != 0 && ((l[0] >= 0 && l[1] >= 0 && l[2] >= 0) || (l[0] <= 0 && l[1] <= 0 && l[2] <= 0));
        const float w = centre ? (l[0] * a[3] + l[1] * b[3] + l[2] * c[3]) / sum : 0.f;
        const float z = centre ? (l[0] * a[2] + l[1] * b[2] + l[2] * c[2]) / sum : 0.f;
        const bool hit = w > 0.01f && z >= -w;   // not cut off by the near plane
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (const float* p : {a, b, c}) {
            if (p[3] <= 0.01f || p[2] < -p[3]) continue;   // the box only knows the corners the near plane leaves
            const float x = 0.5f + 0.5f * p[0] / p[3], y = 0.5f - 0.5f * p[1] / p[3];
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        if (hit) { x0 = std::min(x0, 0.5f); x1 = std::max(x1, 0.5f); y0 = std::min(y0, 0.5f); y1 = std::max(y1, 0.5f); }
        const bool seen = x0 < 1 && x1 > 0 && y0 < 1 && y1 > 0;
        if (!seen) continue;
        if (at == list->size()) { list->emplace_back(); list->back().id = id; }
        MarkSurface& s = (*list)[at];
        s.triangles++;
        s.solid |= solid;
        s.x0 = std::min(s.x0, std::max(0.f, x0)); s.x1 = std::max(s.x1, std::min(1.f, x1));
        s.y0 = std::min(s.y0, std::max(0.f, y0)); s.y1 = std::max(s.y1, std::min(1.f, y1));
        if (hit && w < s.centre_w) {
            s.centre_w = w;
            for (int k = 0; k < 3; ++k) s.centre[k] = (l[0] * a[4 + k] + l[1] * b[4 + k] + l[2] * c[4 + k]) / sum;
        }
    }
}

int psp_mark_centre(const std::vector<MarkSurface>& list) {
    int best = -1;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].solid && list[i].centre_w < 1e29f && (best < 0 || list[i].centre_w < list[size_t(best)].centre_w)) best = int(i);
    return best;
}
