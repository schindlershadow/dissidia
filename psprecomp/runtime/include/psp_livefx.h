#pragma once
// Living stages (docs/GRAPHICS.md "Living stages"): the broken floor of a slam stays for a while, water answers the fighters, and every stage has something in its air. Picture only: nothing is written to the game.
// Render thread, except the levels.
#include "psp_ge_shader.h"
#include "psp_screenfx.h"
#include <cstdint>

struct GeGpuVertex;

/// 0 off, 1 low, 2 medium, 3 high. Until one is set (PSPRECOMP_MARKS or the settings row): as psp_relief_default().
int psp_marks_level();
void psp_marks_set_level(int level);
/// The same for the water (PSPRECOMP_WATER).
int psp_water_level();
void psp_water_set_level(int level);

/// The same for what is in the air (PSPRECOMP_AIR).
int psp_air_level();
void psp_air_set_level(int level);

/// A fighter as the drawing sees it. slam: 1 = down on the floor.
struct LiveFighter { float feet[3], hip[3]; int slam; };
void psp_livefx_set_fighters(int (*fn)(LiveFighter*, int max));
/// One kind of thing in the air. The specks fill a box in front of the camera that wraps, so there are always the same few; metres and seconds.
struct LiveAir {
    enum Shape { Dust, Glow, Glint, Thread, Cloud, Leaf, Petal, Paper, Seed, Light, Spark } shape;   // Light: with a tail of eight
    int count;                // on High
    float a[3], b[3];         // each speck's colour lies between the two
    float alpha, glow;        // glow: 1 adds light, 0 covers
    float size[2];            // half its width, from .. to; of a thread or cloud: half its height
    float move[3], sway;      // where it goes, and how far it strays from the straight way
    float wind = 0;           // metres per second along the wind
    float flicker = 0, rate = 1;   // 0 steady .. 1 only seen in short flashes, and how fast
    float stop = 0;           // it hangs still for this long, every 4 s
    float band[2] = {0, 0};   // only between these heights (the world's), when the second is higher
};
/// What the stage has. water: its floor at height water_y is water. air: a static list.
struct LiveStage { float age = 0; bool water = false; float water_y = 0; const LiveAir* air = nullptr; int n_air = 0; };
void psp_livefx_set_stage(LiveStage (*fn)());
/// The textures of the game's broken floors and walls, by texture-pack id. A static list.
void psp_marks_set_textures(const uint64_t* ids, int n);

/// Any level above 0. Each works without the others. When false nothing below needs to be called.
bool psp_livefx_on();
/// The picture was shown.
void psp_livefx_next();
void psp_livefx_again();   // the same picture is drawn a second time (PSPRECOMP_TAKE_CHECK)
/// Once per picture, with its camera (4x3, column-major), when its stage is drawn: the game's marks can come from here on.
void psp_marks_begin(const float* view);
/// The marks go where the game draws its own, after the stage and before the shadows and fighters: due until psp_marks_scene ran for this picture.
/// Clobbers the GL state as psp_screenfx_run does; so do the two below.
bool psp_marks_due();
void psp_marks_scene(GLuint fbo, int w, int h, const ScreenFxScene& sc);
/// The scene is complete: before the screen effects (the reflections bend with the rings), and after them.
void psp_livefx_under(GLuint fbo, int w, int h, const ScreenFxScene& sc);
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
