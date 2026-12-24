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
    const uint8_t* luma = nullptr; int luma_w = 0, luma_h = 0;   // the texture's brightness, one byte a texel, any size (only `relief` needs it)
    std::vector<GeGpuVertex> out;     // result: the triangles to draw in place of `tris` (same numbers and winding); empty = draw `tris`
    bool plain = false;               // result: `out` holds built parts, whose shape is real: no painted relief belongs on top
};

/// All draws of a stage together (a model is spread over several draws and materials, and its neighbours decide which of its borders must stay
/// straight). Fills `out` of the draws that hold a part of a known model and clears the others'. Pure: the same draws in the same order give
/// the same result, so it can run on a worker thread and the result can be kept. A draw that is missing costs smoothness, never a gap, as
/// long as it is not part of a model itself: an edge that a triangle outside the model touches stays the straight line it was.
///
/// What a model keeps: every vertex of the game's mesh unless its style says `relax` or `relief` (only the inside of an edge or of a triangle moves, by at most the model's limit), the
/// baked colours and picture coordinates (interpolated; on a flat face that stays in its plane the picture stays where it was in the world),
/// and every edge shared with a triangle that is not part of the model. A point of the model that lies on another of its triangles goes
/// where that triangle goes (planks that end on the side of a rail).
/// `coarse` (phones, relief on Low): fewer pieces.
void stage_models(std::vector<StageModelDraw>& draws, bool coarse = false);
/// Some models take shape from their own picture (the statues: knuckles, brow and muscles are only painted). stage_models_wants: such a
/// texture; stage_models_picture: its picture, RGBA, whenever it is known or becomes sharper (any thread). Without a picture those models
/// are made rounder and nothing else.
bool stage_models_wants(uint64_t tex);
void stage_models_picture(uint64_t tex, const uint8_t* rgba, int w, int h);

/// The general step (stage_models calls it with one style per model; also for tests). The chosen triangles become curved pieces:
/// - faces that meet flatter than `smooth_deg` are one curved surface; a sharper edge stays an edge and is rounded along its own line, unless
///   that line turns more than `corner_deg` at a point (a corner stays a corner);
/// - `n` pieces per edge, lowered until the model has at most `budget` triangles; a triangle with three straight edges stays one triangle;
/// - `strength` 0..1 scales how far a point leaves the flat triangle, `max_out` (world units) limits it; `level`: heights do not change.
/// - `flat_tops`: a level face never blends into a side (a cap keeps its rim); `relax` 0..1: the game's own points inside a smooth surface move
///   toward their neighbours, by at most 10 cm; `relief` (world units): the picture's light and dark as shape, at most this far along the normal.
struct StageModelStyle { float smooth_deg = 50, corner_deg = 50; int n = 4; float strength = 1, max_out = 0.06f; bool level = false; int budget = 20000; bool flat_tops = false; float relax = 0, relief = 0; };
/// `pick`: the style (index) of a triangle, by its draw, the index of its first vertex and its middle in the world; below 0 = not chosen.
/// Returns the number of triangles the curved ones became (0: nothing changed). An edge between two styles stays a line.
using StageModelPick = std::function<int(const StageModelDraw& d, size_t first, const float mid[3])>;
int stage_model_refine(std::vector<StageModelDraw>& draws, const StageModelStyle* styles, int nstyles, const StageModelPick& pick);
/// One style; `pick` null = every triangle.
int stage_model_refine(std::vector<StageModelDraw>& draws, const StageModelStyle& style, const std::function<bool(const StageModelDraw&, size_t, const float*)>& pick = nullptr);

/// Parts that are built anew instead of bent: among the chosen triangles (`pick` null = all), every connected part that is a pole (a
/// prism or a point around one axis) or a flat crescent is measured (axis, rings, radii; tips, the two arcs, thickness) and replaced by
/// a round, fluted shaft with a stepped foot and a collar, a round cap or needle, or a crescent with a lens for a cross-section. Height,
/// place and the crescent's outline stay; a shaft may get up to 1.5 times as thick. Picture coordinates and colours are those of the
/// nearest triangle of the part, never from beyond it. Fills `out` of the draws that held such a part (what else they held comes first,
/// `kept[draw]` vertices of it) and sets `plain`; any other part is left for stage_model_refine. Returns the triangles built.
int stage_model_build(std::vector<StageModelDraw>& draws, const std::function<bool(const StageModelDraw&, size_t, const float*)>& pick = nullptr, bool coarse = false, std::vector<size_t>* kept = nullptr);
