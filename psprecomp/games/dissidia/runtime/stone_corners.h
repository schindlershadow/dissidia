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

    size_t kept() const { return draws_.size(); }   // draws remembered (a moving part must not add one per picture)

private:
    struct V3 { float x, y, z; };
    struct Side { V3 n, in; float width; uint8_t color[2][4]; Style style; uint64_t draw; };   // in: away from the edge on the wall; color: at the first and the second end
    struct Edge;
    struct Draw { bool stale = true; std::vector<Edge> edges; };   // the outward edges of one draw, their pieces kept: a stage's vertices stay the same
    struct Shape { float world[12]; int worlds = 0; };             // the same vertices, where they were first seen and in how many places since
    struct Tip { V3 dir; uint64_t draw; };
    std::vector<Edge> scan(uint64_t key, Style style, const GeGpuVertex* v, int n, bool strip, const float* uvxf, const float* world);
    static std::vector<GeGpuVertex> build(const Edge& e, float grow);
    uint32_t weld(V3 p);
    std::unordered_map<uint64_t, std::vector<Side>> edges_;                       // by the ids of the two ends
    std::unordered_map<uint32_t, std::vector<Tip>> tips_;                         // the outward edges that leave a point
    std::unordered_map<uint64_t, std::vector<std::pair<V3, uint32_t>>> points_;   // by 4 cm cell
    std::unordered_map<uint64_t, Draw> draws_;
    std::unordered_map<uint64_t, Shape> shapes_;
    uint32_t next_ = 0;
};
StoneCorners::Style stone_style(uint64_t tex);
