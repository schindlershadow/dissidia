// games/dissidia/runtime/stone_corners.h - corner stones and worn edges for the stages' buildings (docs/GRAPHICS.md, "Surface relief").
// Picture only: extra triangles for a draw, made from the vertices that are being drawn; the game's memory and its collision never see them.
#pragma once
#include "psp_ge_vertex.h"
#include <cstdint>
#include <unordered_map>
#include <vector>

class StoneCorners {
public:
    StoneCorners();
    ~StoneCorners();
    enum Style { NONE, BRICKS, PLAIN };   // BRICKS: upright edges get stones that reach around the corner; anything else gets a rounded edge
    /// The extra pieces of one stage draw, quads as (0 1 2 3) strips. An edge is known as outward once both of its sides have been drawn, so the first
    /// picture of a stage has none. `world`, `view`: the draw's matrices (12 numbers, x' = m0 x + m3 y + m6 z + m9); far corners are left out.
    std::vector<GeGpuVertex> add(uint64_t tex, Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world, const float* view);

private:
    struct Side { float n[3]; float in[3]; uint8_t color[2][4]; Style style; };   // color: at the lower and the upper end
    struct Edge;
    struct Draw { unsigned version = ~0u; std::vector<Edge> edges; };   // the outward edges of one draw, their pieces kept: a stage's vertices stay the same
    std::vector<Edge> scan(Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world);
    static std::vector<GeGpuVertex> build(const Edge& e, float grow);
    std::unordered_map<uint64_t, std::vector<Side>> edges_;
    std::unordered_map<uint64_t, Draw> draws_;
    unsigned version_ = 0;   // goes up with every new side: an edge may have become an outward one
};
StoneCorners::Style stone_style(uint64_t tex);
