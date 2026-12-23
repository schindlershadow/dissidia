// Side-by-side stereo prototype (issue #132). See psp_vr.h and docs/VR.md.
#include "psp_vr.h"
#include "psp_env_hot.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace psp_vr {
namespace {
constexpr double kRad = 3.14159265358979323846 / 180.0;
void identity(double* m) { for (int i = 0; i < 16; i++) m[i] = i % 5 == 0 ? 1.0 : 0.0; }
void rot_x(double a, double* m) { identity(m); m[5] = m[10] = std::cos(a); m[6] = std::sin(a); m[9] = -m[6]; }
void rot_y(double a, double* m) { identity(m); m[0] = m[10] = std::cos(a); m[8] = std::sin(a); m[2] = -m[8]; }
void from43(const float* v, double* m) {
    for (int c = 0; c < 4; c++) { for (int r = 0; r < 3; r++) m[c * 4 + r] = v[c * 3 + r]; m[c * 4 + 3] = c == 3 ? 1.0 : 0.0; }
}
float env_f(const char* name, float def) { const char* e = std::getenv(name); return e && *e ? static_cast<float>(std::atof(e)) : def; }

double g_head[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
// Arena view: a viewer who follows the middle of the fight slowly and keeps one heading, whatever the game's camera does.
double g_stage[16]; bool g_stage_ok = false;                  // game camera space -> viewer space
float g_lo[3], g_hi[3]; bool g_box = false;                   // the fighters seen in the last frame
double g_anchor[3], g_dist = 12.0, g_yaw = 0.0; bool g_anchor_ok = false;
double g_cam_yaw = 0.0, g_near = 1.0;
std::chrono::steady_clock::time_point g_t, g_scene_t;
bool g_headset = false;
Eyes g_eyes, g_shown;
}  // namespace

static std::atomic<Mode>& mode_var() {
    static std::atomic<Mode> m{[] {
        const int v = std::atoi(std::getenv("PSPRECOMP_VR_SBS") ? std::getenv("PSPRECOMP_VR_SBS") : "0");
        const Mode r = v == 1 ? Mode::GameCamera : v == 2 ? Mode::Arena : Mode::Off;
        if (r != Mode::Off) std::fprintf(stderr, "[VR] side-by-side stereo prototype: %s\n", v == 1 ? "game camera" : "arena view");
        return r;
    }()};
    return m;
}
Mode mode() { return mode_var().load(std::memory_order_relaxed); }
bool headset() { return g_headset; }
void start_headset(Mode first) { g_headset = true; mode_var() = first; }
void toggle_view() {
    mode_var() = mode() == Mode::Arena ? Mode::GameCamera : Mode::Arena;
    g_stage_ok = g_anchor_ok = false;
}
void set_eyes(const Eyes& e) { g_eyes = e; }
const Eyes& eyes_now() { return g_eyes; }
void show(const Eyes& e) { g_shown = e.valid ? e : g_eyes; }
const Eyes& eyes_shown() { return g_shown; }
void orbit(float degrees, float distance) { g_yaw += degrees * kRad; g_near = std::clamp(g_near * distance, 0.25, 2.0); }
bool scene_drawn() { return std::chrono::steady_clock::now() - g_scene_t < std::chrono::milliseconds(500); }
void turn_stick(float* x, float* y) {
    if (mode() != Mode::Arena || !g_stage_ok || !scene_drawn()) return;
    const double d = g_yaw - g_cam_yaw, c = std::cos(d), s = std::sin(d), sx = *x, sz = -*y;   // y up on the stick = away = -z
    *x = static_cast<float>(c * sx + s * sz); *y = static_cast<float>(s * sx - c * sz);
}

const Config& config() {
    static const Config c = [] {
        Config k;
        k.ipd = env_f("PSPRECOMP_VR_IPD", k.ipd);
        k.screen_dist = env_f("PSPRECOMP_VR_SCREEN_DIST", k.screen_dist);
        k.panel_dist = std::max(0.5f, env_f("PSPRECOMP_VR_PANEL_DIST", k.panel_dist));
        k.world_scale = std::max(0.01f, env_f("PSPRECOMP_VR_WORLD_SCALE", k.world_scale));
        if (const char* e = std::getenv("PSPRECOMP_VR_HEAD"))
            std::sscanf(e, "%f,%f,%f,%f,%f", &k.head[0], &k.head[1], &k.head[2], &k.head[3], &k.head[4]);
        return k;
    }();
    return c;
}

void mul(const double a[16], const double b[16], double out[16]) {
    double r[16];
    for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) {
        r[c * 4 + i] = 0;
        for (int k = 0; k < 4; k++) r[c * 4 + i] += a[k * 4 + i] * b[c * 4 + k];
    }
    std::memcpy(out, r, sizeof r);
}

bool invert(const double m[16], double out[16]) {   // Gauss-Jordan with row pivoting
    double a[4][8];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { a[r][c] = m[c * 4 + r]; a[r][c + 4] = r == c ? 1.0 : 0.0; }
    for (int c = 0; c < 4; c++) {
        int p = c;
        for (int r = c + 1; r < 4; r++) if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
        if (!(std::fabs(a[p][c]) > 1e-12)) return false;
        std::swap_ranges(a[c], a[c] + 8, a[p]);
        const double d = a[c][c];
        for (double& v : a[c]) v /= d;
        for (int r = 0; r < 4; r++) if (r != c) { const double f = a[r][c]; for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k]; }
    }
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) out[c * 4 + r] = a[r][c + 4];
    return true;
}

void head_matrix(const float p[5], double out[16]) {
    double t[16], y[16], x[16];
    identity(t); t[12] = -p[2]; t[13] = -p[3]; t[14] = -p[4];
    rot_y(-p[0] * kRad, y); rot_x(-p[1] * kRad, x);   // yaw left and pitch up are positive
    mul(y, t, out); mul(x, out, out);
}

// proj, seen from an eye half an IPD to the side. On a monitor the two pictures are also shifted so that a point at
// screen_dist has no offset; a headset does not want that (its own projection replaces this one).
static void eye_projection(const Config& c, int eye, const double* proj, double scale, double* out) {
    const double h = (eye ? 0.5 : -0.5) * c.ipd / scale;
    double t[16]; identity(t); t[12] = -h;
    mul(proj, t, out);
    if (c.screen_dist > 0.f)
        for (int k = 0; k < 4; k++) out[k * 4] += proj[0] * h / c.screen_dist * proj[k * 4 + 3];
}

void headset_matrix(const Eye& e, double scale, const float proj[16], double out[16]) {
    const double x = e.quat[0], y = e.quat[1], z = e.quat[2], w = e.quat[3];
    const double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y),    // columns: the eye's axes in the room
                         2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x),
                         2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)};
    double v[16]; identity(v);
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) v[k * 4 + i] = r[i * 3 + k];   // inverse of a rotation: its transpose
        v[12 + i] = -(r[i * 3] * e.pos[0] + r[i * 3 + 1] * e.pos[1] + r[i * 3 + 2] * e.pos[2]) / scale;
    }
    const double l = std::tan(e.fov[0]), rr = std::tan(e.fov[1]), u = std::tan(e.fov[2]), d = std::tan(e.fov[3]);
    double p[16] = {};
    p[0] = 2 / (rr - l); p[8] = (rr + l) / (rr - l); p[5] = 2 / (u - d); p[9] = (u + d) / (u - d); p[11] = -1;
    for (int k = 2; k < 16; k += 4) p[k] = proj[k];   // depth as the game's own projection has it
    mul(p, v, out);
}

void overlay_rect(int eye, float out[4]) {
    const Eyes& s = g_shown.valid ? g_shown : g_eyes;
    const Eye& e = s.eye[eye];
    double ipd = 0; for (int i = 0; i < 3; i++) ipd += (s.eye[1].pos[i] - s.eye[0].pos[i]) * (s.eye[1].pos[i] - s.eye[0].pos[i]);
    const double d = config().panel_dist, off = (eye ? -0.5 : 0.5) * std::sqrt(ipd) / d;
    const double h = config().panel_fill * std::tan(22.5 * kRad), w = h * 480.0 / 272.0;
    const double l = std::tan(e.fov[0]), r = std::tan(e.fov[1]), u = std::tan(e.fov[2]), b = std::tan(e.fov[3]);
    out[0] = static_cast<float>((2 * (off - w) - l - r) / (r - l)); out[2] = static_cast<float>((2 * (off + w) - l - r) / (r - l));
    out[1] = static_cast<float>((-2 * h - u - b) / (u - b)); out[3] = static_cast<float>((2 * h - u - b) / (u - b));
}

void scene_matrix(const Config& c, int eye, const double head[16], const double* stage, const float proj[16], float out[16]) {
    double p[16], m[16];
    for (int i = 0; i < 16; i++) p[i] = proj[i];
    // (clip x, clip y, 1, clip w) -> view space. Not from clip z: z and w are nearly equal far away, and the lost digits
    // made ground shadows flicker through the floor.
    double inv[16] = {}; const double zw = 1.0 / p[11];
    inv[0] = 1.0 / p[0]; inv[5] = 1.0 / p[5]; inv[11] = 1.0;
    inv[12] = -p[8] * zw / p[0]; inv[13] = -p[9] * zw / p[5]; inv[14] = zw;
    double hd[16]; std::memcpy(hd, head, sizeof hd);
    const double scale = stage && mode() == Mode::Arena ? c.world_scale : 1.0;
    if (g_headset) headset_matrix(g_eyes.eye[eye], scale, proj, m);
    else {
        for (int i = 12; i < 15; i++) hd[i] /= scale;
        eye_projection(c, eye, p, scale, m);
        mul(m, hd, m);
    }
    if (stage) mul(m, stage, m);
    mul(m, inv, m);
    for (int i = 0; i < 16; i++) out[i] = static_cast<float>(m[i]);
}

void panel_matrix(const Config& c, int eye, const double head[16], const float vp[4], float out[16]) {
    // A fixed 45 degree projection, so the panel does not breathe when the game zooms. Only x, y and w matter.
    double p[16] = {}; p[5] = 1.0 / std::tan(22.5 * kRad); p[0] = p[5] * 272.0 / 480.0; p[10] = -1.0; p[11] = -1.0;
    const double d = c.panel_dist, f = c.panel_fill;
    double q[16] = {};   // the draw's clip space -> the panel in viewer space, homogeneous
    q[0] = f * d / p[0] * vp[0]; q[12] = f * d / p[0] * vp[1];
    q[5] = f * d / p[5] * vp[2]; q[13] = f * d / p[5] * vp[3];
    q[14] = -d; q[15] = 1.0;
    double m[16];
    if (g_headset) { const float none[16] = {}; headset_matrix(g_eyes.eye[eye], 1.0, none, m); }
    else { eye_projection(c, eye, p, 1.0, m); mul(m, head, m); }
    mul(m, q, m);
    // The draw keeps its own depth value (w is about d times what it was).
    m[2] = m[6] = m[14] = 0.0; m[10] = d;
    for (int i = 0; i < 16; i++) out[i] = static_cast<float>(m[i]);
}

void begin_list() {
    static const float sway = env_f("PSPRECOMP_VR_HEAD_SWAY", 0.f);   // test aid: the head turns by this many degrees each way
    static const auto t0 = std::chrono::steady_clock::now();
    float p[5]; std::memcpy(p, config().head, sizeof p);
    if (sway != 0.f) p[0] += sway * std::sin(std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() * 2.f);
    head_matrix(p, g_head);
}

void note_fighter(const float p[3]) {
    for (int i = 0; i < 3; i++) { g_lo[i] = g_box ? std::min(g_lo[i], p[i]) : p[i]; g_hi[i] = g_box ? std::max(g_hi[i], p[i]) : p[i]; }
    g_box = true;
}

void set_camera(const float view43[12]) {
    double v[16], inv[16], t[16], ry[16], rx[16];
    from43(view43, v);
    const auto now = std::chrono::steady_clock::now();
    g_scene_t = now;
    if (!invert(v, inv)) return;
    g_cam_yaw = std::atan2(inv[8], inv[10]);
    if (mode() == Mode::GameCamera) {   // headset: the camera's place and heading, but the horizon stays level (the head does the pitch)
        if (!g_headset) return;
        identity(t); for (int i = 0; i < 3; i++) t[12 + i] = -inv[12 + i];
        rot_y(-g_cam_yaw, ry); mul(ry, t, g_stage); mul(g_stage, inv, g_stage);
        g_stage_ok = true;
        return;
    }
    const double dt = std::min(0.1, std::chrono::duration<double>(now - g_t).count());
    g_t = now;
    if (g_box) {
        double c[3], ext = 0, jump = 0;
        for (int i = 0; i < 3; i++) { c[i] = 0.5 * (g_lo[i] + g_hi[i]); ext += (g_hi[i] - g_lo[i]) * (g_hi[i] - g_lo[i]); jump += (c[i] - g_anchor[i]) * (c[i] - g_anchor[i]); }
        c[1] += 1.0;
        const double want = std::clamp(8.0 + 1.1 * std::sqrt(ext), 10.0, 40.0);
        if (!g_anchor_ok || jump > 60.0 * 60.0) {   // a new fight: start behind the game's camera
            std::copy(c, c + 3, g_anchor); g_dist = want; g_yaw = g_cam_yaw; g_anchor_ok = true;
        }
        const double k = 1.0 - std::exp(-dt / 1.0);
        for (int i = 0; i < 3; i++) g_anchor[i] += (c[i] - g_anchor[i]) * k;
        g_dist += (want - g_dist) * k;
        g_box = false;
    }
    if (!g_anchor_ok) return;
    identity(t); for (int i = 0; i < 3; i++) t[12 + i] = -g_anchor[i];
    rot_y(-g_yaw, ry); rot_x(15.0 * kRad, rx);   // looking down on the fight a little
    mul(ry, t, g_stage);
    const double dist = g_dist * g_near;
    if (g_headset) { g_stage[13] -= dist * std::sin(15.0 * kRad); g_stage[14] -= dist * std::cos(15.0 * kRad); }   // the same place, floor level
    else { mul(rx, g_stage, g_stage); g_stage[14] -= dist; }
    mul(g_stage, inv, g_stage);
    g_stage_ok = true;
}

void eye_matrix(Kind kind, int eye, const float proj[16], const float vp[4], float out[16]) {
    if (kind == Kind::Scene) scene_matrix(config(), eye, g_head, g_stage_ok ? g_stage : nullptr, proj, out);
    else if (kind == Kind::Panel) panel_matrix(config(), eye, g_head, vp, out);
    else for (int i = 0; i < 16; i++) out[i] = i % 5 == 0 ? 1.f : 0.f;
}

}  // namespace psp_vr
