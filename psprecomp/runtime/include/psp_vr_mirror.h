#pragma once
#include "psp_gl.h"
/// The pictures the headset is about to get (textures; 0: not in this one).
struct VrMirror {
    GLuint scene = 0;                                            // both eyes side by side
    GLuint hud = 0; int hud_w = 0, hud_h = 0; unsigned parts = 0;   // the game's 2D, its size, a bit for each part with something in it
    GLuint panel = 0;                                            // the flat panel
};
/// What the left eye sees (psp_vr::eyes_shown), w x h, for the window on the monitor: its texture, 0: none. Render thread, in a present; leaves its own program and drawing state behind.
GLuint vr_mirror_draw(const VrMirror& s, int w, int h);
