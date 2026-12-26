#pragma once
#include "psp_gl.h"
namespace psp_vr { struct Room; }
GLuint vr_program(const char* vs, const char* fs);   // compiled and linked, 0: failed (said in the log). Inputs a_pos and a_col are 0 and 1
/// The place around the player (psp_vr::Room) for both eyes side by side, w x h, as psp_vr::eyes_shown() sees it: its texture, 0: none. Render thread, in a
/// present; leaves its own program and drawing state behind.
GLuint vr_room_draw(const psp_vr::Room& r, int w, int h);
