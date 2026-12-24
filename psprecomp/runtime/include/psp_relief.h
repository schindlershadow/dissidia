#pragma once
// Surface relief: painted stage surfaces get real depth (docs/GRAPHICS.md "Surface relief"). Render thread, except the level.
#include "psp_ge_shader.h"

/// 0 off, 1 low, 2 medium, 3 high. Until one is set (PSPRECOMP_RELIEF or the settings row): by the GPU, psp_relief_default().
int psp_relief_level();
void psp_relief_set_level(int level);
/// Draw the current batch (a stage surface with a height map, uniforms set) with the relief program.
void psp_relief_batch(const GeState& state, const GeXform3D& x, bool alpha_double, float alpha_override);
