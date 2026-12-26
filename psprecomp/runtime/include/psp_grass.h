#pragma once
// Grass blades on a stage's ground (docs/GRAPHICS.md "Grass"): the game module says where they stand, this draws them. Picture only.
// Render thread, except the level.
#include "psp_ge_shader.h"
#include <algorithm>
#include <cstdint>
#include <vector>

/// All corners of a blade carry its root; the shader adds `off` (world units), so it can shrink a blade and bend it in the wind.
struct GeGrassVertex { float root[3], uv[2]; uint8_t color[4]; float off[3], up, rank; };   // root: in the ground draw's own numbers; up: 0 at the root, 1 at the tip; rank: 0..1, the highest go first with distance
struct GeGrassCell { float mid[3], r; uint32_t first, count; };   // blades close together, by rank; mid, r: a ball around them in the world
struct GeGrass { std::vector<GeGrassVertex> v; std::vector<GeGrassCell> cells; int corners = 3; float far = 0; uint32_t id = 0; bool leaves = false; };   // corners: 3 or 5 a blade; far: no blade from here on (world units); leaves: a tree, psp_trees_level(): the branches as they are (no `off`) and sprigs on them, rank = how far the wind moves the branch (0..255) + the rank

/// 0 off, 1 low, 2 medium, 3 high. Until one is set (PSPRECOMP_GRASS or the settings row): as psp_relief_default().
int psp_grass_level();
void psp_grass_set_level(int level);
/// The same for the leaves of trees (PSPRECOMP_TREES).
int psp_trees_level();
void psp_trees_set_level(int level);
/// The share of a cell's blades, lowest rank first, that is drawn at distance `d` of `far` (0..1). The shader does the same for each blade.
inline float psp_grass_share(float d, float far) { return std::clamp((far - d) / (0.75f * far), 0.0f, 1.0f); }
/// While the picture is recorded for replay: the ground's transforms on the frame before (null: none), its projection's number for the late turn (-1:
/// none), and how much of the projection's width and height counts as seen (less than 1: more than the picture, for the turn).
struct GeGrassTake { const GeXform3D* was = nullptr; int late = -1; float seen[2] = {1, 1}; };
/// Draw blades with the state of the ground's batch, which is still set. Many draws of the ground name the same blades: `pass` (another picture or
/// target, another number) and the camera say whether they are drawn already. `fade` (leaves): 0..1, less than 1 shows what is behind.
void psp_grass_draw(const GeGrass& g, const GeState& state, const GeXform3D& x, bool alpha_double, float alpha_override, uint64_t pass, float fade = 1, const GeGrassTake& take = {});
/// Draw the blades of the last picture once more, exactly where they were, into the bound target. True if there were any; the caller sets depth test and
/// blending, and binds something harmless to texture unit 0. `view`: only those this camera saw.
bool psp_grass_draw_again(const float view[12]);
/// Where the fighters stand (x y z of their feet), at most `max`; returns how many. Grass bends away from them. Render thread, reads only.
void psp_grass_set_walkers(int (*fn)(float* xyz, int max));
void psp_grass_drop();   // another stage: the graphics card forgets them
