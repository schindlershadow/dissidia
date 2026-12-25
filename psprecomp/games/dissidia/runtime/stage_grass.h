// games/dissidia/runtime/stage_grass.h - where grass blades stand on the stages (docs/GRAPHICS.md, "Grass"). Picture only.
#pragma once
#include "psp_ge_vertex.h"
#include "psp_grass.h"
#include <cstdint>
#include <memory>
#include <vector>

struct StageGrassPart {
    uint64_t tex = 0;                                // the texture's pack id
    const std::vector<GeGpuVertex>* tris = nullptr;  // 3 vertices each, in the draw's own numbers
    const float* world = nullptr;                    // x' = m0 x + m3 y + m6 z + m9 ...
    const float* uvxf = nullptr;                     // picture coordinate = uv * uvxf[0..1] + uvxf[2..3]
    bool solid = false;                              // no blade grows through it
};
/// The blades that stand on every part (null: none grow there). Neighbouring parts with the same picture and matrix share one mesh: a stage's
/// ground comes in hundreds of draws. Depends only on the parts and the level: a blade's place, height and lean come from a hash of where
/// it stands, so the order of parts and triangles does not matter and no random numbers are used.
std::vector<std::shared_ptr<GeGrass>> stage_grass(const std::vector<StageGrassPart>& parts, int level);
/// Trees: the branches of a part and leafy sprigs on them, in one mesh that is drawn in place of the part. Depends only on the part and the level.
std::vector<std::shared_ptr<GeGrass>> stage_leaves(const std::vector<StageGrassPart>& parts, int level);
int stage_grass_cap(int level);                      // blades of a whole stage, at most
/// Grass and branch textures: only where their picture is green, or has leaves, does something grow, nothing before it is known. Any thread.
bool stage_grass_wants(uint64_t tex);
void stage_grass_picture(uint64_t tex, const uint8_t* rgba, int w, int h);
