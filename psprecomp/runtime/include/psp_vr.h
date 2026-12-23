#pragma once
// Side-by-side stereo prototype (issue #132, docs/VR.md). Off unless PSPRECOMP_VR_SBS is set.
// Everything here is applied to clip-space positions at draw time: nothing is written back to guest memory.

namespace psp_vr {

enum class Mode { Off = 0, GameCamera = 1, Arena = 2 };   // PSPRECOMP_VR_SBS
enum class Kind {
    Screen,   // full-screen passes (glow, fades, blur chain): the same in each eye's own picture
    Panel,    // HUD, menus, videos: a flat panel in front of the viewer
    Scene,    // the 3D world
    Tag,      // 2D that belongs to a fighter (lock-on ring, damage numbers): stands in the world at that fighter, facing the viewer
    Skip,     // not drawn (lens flares: they only make sense on a flat picture)
};

struct Config {
    float ipd = 0.064f;          // metres (the game's unit is about one metre: a fighter is ~1.7)
    float screen_dist = 6.0f;    // distance with no left / right offset; monitor viewing only, <= 0 = parallel (a headset)
    float panel_dist = 4.0f;     // distance of the flat panel
    float panel_fill = 0.85f;    // its size, as a part of the picture
    float world_scale = 1.0f;    // arena view: 0.1 = a tabletop
    float head[5] = {};          // test pose: yaw, pitch (degrees), x, y, z (metres)
};

// One eye as OpenXR gives it: where it is in the player's room (metres, y up, -z ahead) and how far it sees.
struct Eye { float pos[3] = {0, 0, 0}, quat[4] = {0, 0, 0, 1}, fov[4] = {-0.8f, 0.8f, 0.8f, -0.8f}; };   // quat x y z w; angles left right up down
struct Eyes { Eye eye[2]; bool valid = false; };

Mode mode();                     // PSPRECOMP_VR_SBS, or the headset's view (toggle_view)
/// A headset is connected (psp_xr.cpp): its eyes replace the made-up ones and both views keep the horizon level.
void start_headset(Mode first);
bool headset();
void toggle_view();
void set_eyes(const Eyes& e);    // the poses for everything drawn from now on
const Eyes& eyes_now();
void show(const Eyes& e);        // the poses the picture being shown was drawn with (its layer is submitted with them)
const Eyes& eyes_shown();
void panel_metres(float* w, float* h);   // size of the flat panel in the player's room
/// Arena view: turn around the fight (degrees), move nearer (< 1) or further, and the left stick as the game's own camera needs it.
void orbit(float degrees, float distance);
void turn_stick(float* x, float* y);
void set_menu(bool open);         // the game module: a menu is open over the fight (pause)
void set_hud_split(bool on);      // the game module: only the normal fight HUD is up, so its parts may be placed on their own
bool hud_split();
/// Headset: a sphere in the game camera's space is seen by at least one eye.
bool sphere_visible(const float centre[3], float radius);
/// Kind::Tag: the fighter's place in the game's picture (-1..1) and its depth there (clip w).
void tag_matrix(int eye, const float proj[16], float x, float y, float w, float out[16]);
/// The fight HUD floats around the player and follows slowly when they turn: where a part at these angles (degrees, yaw
/// left and pitch up positive) and distance goes in the room.
void hud_place(float yaw, float pitch, float dist, float pos[3], float quat[4]);
constexpr int kTallness = 2;      // headset: rows per PSP row, as a multiple of the render scale (an eye's picture is nearly square)
inline int tallness();
bool menu_open();
bool scene_drawn();              // a fight was drawn in the last half second
const Config& config();
inline int eyes() { return mode() == Mode::Off ? 1 : 2; }
inline int tallness() { return headset() ? kTallness : 1; }
inline int window_eyes() { return headset() ? 1 : eyes(); }   // pictures in the window; with a headset the "window" is the flat panel

/// Head pose for the display list about to be drawn (PSPRECOMP_VR_HEAD, PSPRECOMP_VR_HEAD_SWAY).
void begin_list();

/// The main camera of this frame and what the fighters cover, both in world space.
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
void headset_matrix(const Eye& e, double scale, const float proj[16], double out[16]);   // room -> this eye's clip space

}  // namespace psp_vr
