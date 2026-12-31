// DCAM LOOK moves what the game places in front of its own camera (a glow with a size of its own) along with the world, not to the stage's middle at full size.
#include "../src/psp_debug_cam.cpp"
#include <cstdlib>
bool ge_draw_hide_hud() { return true; }
void ge_draw_toast(const char*, uint32_t) {}
bool psp_adhoc_in_session() { return false; }
static void at(const float v[12], const double p[3], double o[3]) { for (int r = 0; r < 3; r++) o[r] = v[r] * p[0] + v[3 + r] * p[1] + v[6 + r] * p[2] + v[9 + r]; }
static void near(const double a[3], const double b[3], const char* what) {
    for (int i = 0; i < 3; i++) if (std::fabs(a[i] - b[i]) > 1e-4) { std::printf("FAIL %s: %g %g %g, not %g %g %g\n", what, a[0], a[1], a[2], b[0], b[1], b[2]); std::exit(1); }
}
int main() {
    const float game[12] = {0, 0.2085f, -0.97802f, 0, 0.97802f, 0.2085f, 1, 0, 0, -8, -0.1802f, -15.86f};   // the fight's camera, turned
    const double eye[3] = {0, 3.2, -8}, target[3] = {0, 0.6, 0}, world[3] = {-9, 1, 7}, o[3] = {0, 0, 0}, x[3] = {30, 0, 0};
    psp_debug_cam_set(true); psp_debug_cam_look(eye, target, 1.0);
    float cam[12]; std::copy(game, game + 12, cam); psp_debug_cam_view(cam);
    double a[3], b[3], c[3];
    at(cam, target, a); const double ahead[3] = {0, 0, -std::sqrt(2.6 * 2.6 + 64)}; near(a, ahead, "the target is straight ahead");
    // a glow of 30 units at 0.0028 each, placed by the game where `world` is for its camera
    double e[3]; at(game, world, e);
    float glow[12] = {0.0028f, 0, 0, 0, 0.0028f, 0, 0, 0, 0.0028f, float(e[0]), float(e[1]), float(e[2])}; psp_debug_cam_view(glow);
    at(glow, o, a); at(cam, world, b); near(a, b, "the glow is where it was in the world");
    at(glow, x, c); double d = 0; for (int i = 0; i < 3; i++) d += (c[i] - a[i]) * (c[i] - a[i]);
    if (std::fabs(std::sqrt(d) - 0.084) > 1e-4) { std::printf("FAIL the glow is %g m, not 0.084\n", std::sqrt(d)); return 1; }
    float none[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}; psp_debug_cam_view(none); at(none, e, a); near(a, b, "what has no view of its own goes along too");
    psp_debug_cam_set(false); float off[12]; std::copy(game, game + 12, off); psp_debug_cam_view(off);
    for (int i = 0; i < 12; i++) if (off[i] != game[i]) { std::printf("FAIL off, but the view changed\n"); return 1; }
    std::printf("debug_cam ok\n");
}
