// Side-by-side stereo prototype (issue #132). See psp_vr.h and docs/VR.md.
#include "psp_vr.h"
#include "psp_env_hot.h"
#include <algorithm>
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
std::chrono::steady_clock::time_point g_t;
}  // namespace

Mode mode() {
    static const Mode m = [] {
        const int v = std::atoi(std::getenv("PSPRECOMP_VR_SBS") ? std::getenv("PSPRECOMP_VR_SBS") : "0");
        const Mode r = v == 1 ? Mode::GameCamera : v == 2 ? Mode::Arena : Mode::Off;
        if (r != Mode::Off) std::fprintf(stderr, "[VR] side-by-side stereo prototype: %s\n", v == 1 ? "game camera" : "arena view");
        return r;
    }();
    return m;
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

void scene_matrix(const Config& c, int eye, const double head[16], const double* stage, const float proj[16], float out[16]) {
    double p[16], m[16];
    for (int i = 0; i < 16; i++) p[i] = proj[i];
    // (clip x, clip y, 1, clip w) -> view space. Not from clip z: z and w are nearly equal far away, and the lost digits
    // made ground shadows flicker through the floor.
    double inv[16] = {}; const double zw = 1.0 / p[11];
    inv[0] = 1.0 / p[0]; inv[5] = 1.0 / p[5]; inv[11] = 1.0;
    inv[12] = -p[8] * zw / p[0]; inv[13] = -p[9] * zw / p[5]; inv[14] = zw;
    double hd[16]; std::memcpy(hd, head, sizeof hd);
    const double scale = stage ? c.world_scale : 1.0;
    for (int i = 12; i < 15; i++) hd[i] /= scale;
    eye_projection(c, eye, p, scale, m);
    mul(m, hd, m);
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
    eye_projection(c, eye, p, 1.0, m);
    mul(m, head, m);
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
    double v[16], inv[16];
    from43(view43, v);
    if (mode() != Mode::Arena || !invert(v, inv)) return;
    const auto now = std::chrono::steady_clock::now();
    const double dt = std::min(0.1, std::chrono::duration<double>(now - g_t).count());
    g_t = now;
    if (g_box) {
        double c[3], ext = 0, jump = 0;
        for (int i = 0; i < 3; i++) { c[i] = 0.5 * (g_lo[i] + g_hi[i]); ext += (g_hi[i] - g_lo[i]) * (g_hi[i] - g_lo[i]); jump += (c[i] - g_anchor[i]) * (c[i] - g_anchor[i]); }
        c[1] += 1.0;
        const double want = std::clamp(8.0 + 1.1 * std::sqrt(ext), 10.0, 40.0);
        if (!g_anchor_ok || jump > 60.0 * 60.0) {   // a new fight: start behind the game's camera
            std::copy(c, c + 3, g_anchor); g_dist = want; g_yaw = std::atan2(inv[8], inv[10]); g_anchor_ok = true;
        }
        const double k = 1.0 - std::exp(-dt / 1.0);
        for (int i = 0; i < 3; i++) g_anchor[i] += (c[i] - g_anchor[i]) * k;
        g_dist += (want - g_dist) * k;
        g_box = false;
    }
    if (!g_anchor_ok) return;
    double t[16], ry[16], rx[16];
    identity(t); for (int i = 0; i < 3; i++) t[12 + i] = -g_anchor[i];
    rot_y(-g_yaw, ry); rot_x(15.0 * kRad, rx);   // looking down on the fight a little
    mul(ry, t, g_stage); mul(rx, g_stage, g_stage);
    g_stage[14] -= g_dist;
    mul(g_stage, inv, g_stage);
    g_stage_ok = true;
}

void eye_matrix(Kind kind, int eye, const float proj[16], const float vp[4], float out[16]) {
    if (kind == Kind::Scene) scene_matrix(config(), eye, g_head, mode() == Mode::Arena && g_stage_ok ? g_stage : nullptr, proj, out);
    else if (kind == Kind::Panel) panel_matrix(config(), eye, g_head, vp, out);
    else for (int i = 0; i < 16; i++) out[i] = i % 5 == 0 ? 1.f : 0.f;
}

}  // namespace psp_vr
