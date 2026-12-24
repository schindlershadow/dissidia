// games/dissidia/runtime/mesh_extra.cpp - the shapes added to the stages' pictures while surface relief is on (ge_draw_set_mesh_extra): the castle's
// gear teeth and the buildings' corners. Render thread.
#include "gear_teeth.h"
#include "psp_ge_draw.h"
#include "stone_corners.h"

static std::vector<GeGpuVertex> mesh_extra(uint64_t tex, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world, const float* view) {
    static StoneCorners corners;
    if (const auto s = stone_style(tex)) return corners.add(tex, s, v, n, strip, uvxf, world, view);
    return gear_teeth(tex, v, n, strip, uvxf);
}
void dissidia_register_mesh_extra() { ge_draw_set_mesh_extra(mesh_extra); }
