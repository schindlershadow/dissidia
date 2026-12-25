#pragma once
// F2 (pad: SELECT + X) "something looks wrong here": saves a picture of the window and a text file with where the player is and what is on screen
// (docs/GRAPHICS.md "Marking a spot"). The surfaces come from the draws of one frame.
#include <cstdint>
#include <string>
#include <vector>

/// Everything one texture covers on screen. Places are 0..1 of the picture, from the top left.
struct MarkSurface {
    uint64_t id = 0;
    int triangles = 0;
    float x0 = 1, y0 = 1, x1 = 0, y1 = 0;
    bool solid = false;        // at least one draw writes depth
    float centre_w = 1e30f;    // distance along the view of the nearest triangle in the middle of the screen (1e30: none)
    float centre[3] = {};      // that point in the world
};
/// Adds triangles (3 corners each: clip x y z w, then world x y z) of one draw.
void psp_mark_add(std::vector<MarkSurface>* list, uint64_t id, bool solid, const float* corners, int triangles);
/// The surface the middle of the screen shows (the nearest solid one), -1 = none.
int psp_mark_centre(const std::vector<MarkSurface>& list);

/// Any thread: mark the next frame.
void psp_mark_request();
/// More lines for the text file (the game module: stage, fighters). Called on the render thread.
void psp_mark_set_info(std::string (*fn)());

// render thread (psp_ge_draw.cpp)
/// Where the draws of the marked frame go, null = nothing to collect.
std::vector<MarkSurface>* psp_mark_list();
void psp_mark_scene_begin();   // the 3D scene of the displayed picture starts (its depth clear)
bool psp_mark_due();           // at a present: the scene is collected (or there is none), psp_mark_save wants the window's picture
void psp_mark_save(std::vector<uint8_t> rgba, int w, int h);
