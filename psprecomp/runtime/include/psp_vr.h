#pragma once
// Side-by-side stereo prototype (issue #132, docs/VR.md). Off unless PSPRECOMP_VR_SBS is set.
// Everything here is applied to clip-space positions at draw time: nothing is written back to guest memory.

namespace psp_vr {

enum class Mode { Off = 0, GameCamera = 1, Arena = 2 };   // PSPRECOMP_VR_SBS
enum class Kind {
    Screen,   // full-screen passes (glow, fades, blur chain): the same in each eye's own picture
    Panel,    // HUD, menus, videos: a flat panel in front of the viewer
    Scene,    // the 3D world
};

struct Config {
    float ipd = 0.064f;          // metres (the game's unit is about one metre: a fighter is ~1.7)
    float screen_dist = 6.0f;    // distance with no left / right offset; monitor viewing only, <= 0 = parallel (a headset)
    float panel_dist = 4.0f;     // distance of the flat panel
    float panel_fill = 0.85f;    // its size, as a part of the picture
    float world_scale = 1.0f;    // arena view: 0.1 = a tabletop
    float head[5] = {};          // test pose: yaw, pitch (degrees), x, y, z (metres)
};

Mode mode();                     // read once from the environment
const Config& config();
inline int eyes() { return mode() == Mode::Off ? 1 : 2; }

/// Head pose for the display list about to be drawn (PSPRECOMP_VR_HEAD, PSPRECOMP_VR_HEAD_SWAY).
void begin_list();

/// Arena view: the main camera of this frame and what the fighters cover, both in world space.
void set_camera(const float view43[12]);
void note_fighter(const float pos[3]);

/// Matrix that takes this draw's clip-space position to eye 0 (left) / 1 (right). proj: the draw's own projection
/// (Scene only). vp: where the draw's viewport lies in the picture, {scale x, offset x, scale y, offset y} (Panel only).
void eye_matrix(Kind kind, int eye, const float proj[16], const float vp[4], float out[16]);

// --- pure maths, column-major, for the tests ---
void mul(const double a[16], const double b[16], double out[16]);
bool invert(const double m[16], double out[16]);
// scene_matrix takes (clip x, clip y, 1, clip w), panel_matrix the draw's own clip position.
void scene_matrix(const Config& c, int eye, const double head[16], const double* stage_from_view, const float proj[16], float out[16]);
void panel_matrix(const Config& c, int eye, const double head[16], const float vp[4], float out[16]);
void head_matrix(const float pose[5], double out[16]);   // viewer space -> head space

}  // namespace psp_vr
