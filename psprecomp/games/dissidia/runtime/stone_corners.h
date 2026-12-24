// games/dissidia/runtime/stone_corners.h - round edges for the stages' buildings (docs/GRAPHICS.md, "Surface relief").
// Picture only: other triangles for a draw, made from the vertices the game draws; its memory and its collision never see them.
#pragma once
#include "psp_ge_vertex.h"
#include <cstdint>
#include <vector>

struct StageDraw {
    std::vector<GeGpuVertex> v;                                   // triangles, facing out, in the draw's own numbers
    float world[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};       // x' = m0 x + m3 y + m6 z + m9
    bool solid = false;                                           // its sharp edges are rounded; other draws only follow what they touch
};
/// The new triangles of every draw (empty: it stays as it is). A sharp outward edge is cut back into the building: nothing ever stands out of the
/// model's own walls. Where a point goes depends only on where it is, so draws that touch still touch.
/// `moved`: for each draw, one byte per new vertex: 1 = not where the model had it (test aid). `coarse`: only the large corners, with fewer steps (phones).
std::vector<std::vector<GeGpuVertex>> round_corners(const std::vector<StageDraw>& draws, std::vector<std::vector<uint8_t>>* moved = nullptr, bool coarse = false);
bool stone_solid(uint64_t tex);   // a building material (not glass, crystal, water, light, leaves, gears)
