// psp_model_lod.h — far-distance stand-in models for high-detail replacement models (format: games/dissidia/tools/model_lod.py).
//
// A .lod file pairs a replacement model with the model it replaced (draw recognition, bone mapping, original meshes and
// textures). While such a fighter is small on screen, the original is drawn instead, posed by the same matrices.
// Ray-traced shadows and reflections use it at any distance. Files live in guest memory the game never sees (psp_kmem). Drawing only.
#pragma once
#include <cstdint>
#include <string>

/// Register a .lod file (loaded on first use). Called by the game module for every replacement model that has one.
void psp_model_lod_add(const std::string& path);
/// Read the added files on a thread: 228 small files on a phone's storage held up the first fight frame.
/// Fighters are drawn in full until it is done; no draw waits for it.
void psp_model_lod_preload();
/// Any registered at all (the game module shows its settings row only then).
bool psp_model_lod_any();
/// On / off (default on; PSPRECOMP_MODEL_LOD=0 forces off, =2 forces every matched fighter to the stand-in: testing).
void psp_model_lod_set_enabled(bool on);
/// Ray-traced shadows and reflections see the stand-in of a near fighter too (default on; PSPRECOMP_MODEL_LOD_RAYS=0|1 forces it).
void psp_model_lod_set_rays(bool on);
bool psp_model_lod_rays();

/// Called by the GE draw path for every skinned, non-through draw before it is drawn. Returns true when the draw is to
/// be skipped (its fighter is far: the stand-in was, or will be, drawn through `emit`, which draws with the current GE
/// state).
/// rays (or nullptr): a near fighter is drawn in full, but the ray-traced scene gets its stand-in, through this. *rays_done: it did, so this
/// draw is not captured for the rays.
using PspModelLodEmit = void (*)(uint8_t* rdram, int prim_type, int count);
bool psp_model_lod_draw(uint8_t* rdram, uint32_t frame, int prim_type, int count, PspModelLodEmit emit, PspModelLodEmit rays, bool* rays_done);
/// While a stand-in is being drawn: its bone matrices (8 x 4x3) on the frame before; else nullptr.
const float* psp_model_lod_prev_bones();
