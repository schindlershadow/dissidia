#pragma once
// Real teeth for the gears of Ultimecia's Castle, whose rim is a flat band with the teeth painted on (docs/GRAPHICS.md "Surface relief").
#include <cstdint>
#include <vector>
struct GeGpuVertex;
// One draw's vertices as the stage file packs them (triangles or a strip; picture coordinate = uv * uvxf[0..1] + uvxf[2..3]): for the sides
// of a gear's rim (the file draws each side alone) their teeth as quads (4 vertices each, drawn as the strip 0 1 2 3, facing out).
// Empty for any other part of the texture.
std::vector<GeGpuVertex> gear_teeth(uint64_t tex, const GeGpuVertex* v, int n, bool strip, const float* uvxf);
constexpr float k_gear_axis[2] = {-0.0039f, -0.0039f};   // x and z of the axis in packed positions: a gear fills -1 .. 0.992 (8 bit) both ways; the axis is y
void dissidia_register_gear_teeth();
