// games/dissidia/runtime/stage_models.h - finer versions of a few stage models, made from the game's own mesh while it is drawn
// (docs/GRAPHICS.md, "Surface relief"). Picture only: the game's memory and its collision never see them.
#pragma once
#include "psp_ge_vertex.h"
#include <cstdint>
#include <functional>
#include <vector>

struct StageModelDraw {
    uint64_t tex = 0;                 // the texture's pack id
    std::vector<GeGpuVertex> tris;    // the draw's triangles, 3 vertices each, in the draw's own packed numbers, facing out
    float world[12] = {};             // x' = m0 x + m3 y + m6 z + m9 ...
    float uvxf[4] = {};               // picture coordinate = uv * uvxf[0..1] + uvxf[2..3]
    std::vector<GeGpuVertex> out;     // result: the triangles to draw in place of `tris` (same numbers and winding); empty = draw `tris`
};

/// All draws of a stage together (a model is spread over several draws and materials, and its neighbours decide which of its borders must stay
/// straight). Fills `out` of the draws that hold a part of a known model and clears the others'. Pure: the same draws in the same order give
/// the same result, so it can run on a worker thread and the result can be kept. A draw that is missing costs smoothness, never a gap, as
/// long as it is not part of a model itself: an edge that a triangle outside the model touches stays the straight line it was.
///
/// What a model keeps: every vertex of the game's mesh (only the inside of an edge or of a triangle moves, by at most the model's limit), the
/// picture coordinates and baked colours (interpolated), and every edge shared with a triangle that is not part of the model.
void stage_models(std::vector<StageModelDraw>& draws);

/// The general step (stage_models calls it with one style per model; also for tests). The chosen triangles become curved pieces:
/// - faces that meet flatter than `smooth_deg` are one curved surface; a sharper edge stays an edge and is rounded along its own line, unless
///   that line turns more than `corner_deg` at a point (a corner stays a corner);
/// - `n` pieces per edge, lowered until the model has at most `budget` triangles; a triangle with three straight edges stays one triangle;
/// - `strength` 0..1 scales how far a point leaves the flat triangle, `max_out` (world units) limits it; `level`: heights do not change.
struct StageModelStyle { float smooth_deg = 50, corner_deg = 50; int n = 4; float strength = 1, max_out = 0.06f; bool level = false; int budget = 20000; };
/// `pick`: the style (index) of a triangle, by its draw, the index of its first vertex and its middle in the world; below 0 = not chosen.
/// Returns the number of triangles the curved ones became (0: nothing changed). An edge between two styles stays a line.
using StageModelPick = std::function<int(const StageModelDraw& d, size_t first, const float mid[3])>;
int stage_model_refine(std::vector<StageModelDraw>& draws, const StageModelStyle* styles, int nstyles, const StageModelPick& pick);
/// One style; `pick` null = every triangle.
int stage_model_refine(std::vector<StageModelDraw>& draws, const StageModelStyle& style, const std::function<bool(const StageModelDraw&, size_t, const float*)>& pick = nullptr);
