#pragma once
// Living stages (docs/GRAPHICS.md "Living stages"): the broken floor of a slam stays for a while. Picture only: nothing is written to the game.
// Render thread, except the levels.
#include "psp_ge_shader.h"
#include "psp_screenfx.h"
#include <cstdint>

struct GeGpuVertex;

/// 0 off, 1 low, 2 medium, 3 high. Until one is set (PSPRECOMP_MARKS or the settings row): as psp_relief_default().
int psp_marks_level();
void psp_marks_set_level(int level);
/// The textures of the game's broken floors and walls, by texture-pack id. A static list.
void psp_marks_set_textures(const uint64_t* ids, int n);

/// Any level above 0. When false nothing below needs to be called.
bool psp_livefx_on();
/// The picture was shown.
void psp_livefx_next();
/// Once per picture, with its camera (4x3, column-major), when its stage is drawn: the game's marks can come from here on.
void psp_marks_begin(const float* view);
/// The marks go where the game draws its own, after the stage and before the shadows and fighters: due until psp_marks_scene ran for this picture.
/// Clobbers the GL state as psp_screenfx_run does; so does the one below.
bool psp_marks_due();
void psp_marks_scene(GLuint fbo, int w, int h, const ScreenFxScene& sc);
/// The scene is complete, after the screen effects.
void psp_livefx_over(GLuint fbo, int w, int h, const ScreenFxScene& sc);

/// A blended draw of the game. `x`: its matrices and light; v: its n vertices, the model's own numbers; look: the same for the same piece; strength: how opaque it is.
struct LiveDraw { const GeState& state; const GeXform3D& x; const GeGpuVertex* v; int n; GLenum mode; GLenum cull; bool alpha_double; uint64_t look; float strength; };
/// Could it be a mark? Cheap; false for most draws, and always at level 0.
bool psp_marks_wants(const GeState& state, int n);
bool psp_marks_texture(uint64_t id);   // one of psp_marks_set_textures
/// Is it drawn by us already? Then the caller leaves it out. Only worth asking while there are any with n vertices.
bool psp_marks_any(int n);
bool psp_marks_take(const LiveDraw& d);
/// It is not, and has one of those textures: note it. n: the vertices of the game's own draw; name: its GL texture, avg: its mean colour.
void psp_marks_note(const LiveDraw& d, int n, uint64_t tex, GLuint name, uint32_t avg);
