// The start-up splash's timeline (include/psp_splash.h). No GL.
#include "psp_splash.h"

#include <cmath>
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main() {
    const SplashPose p = psp_splash_pose(0, -1);   // the still picture that is already on screen
    CHECK(p.motes == 0 && p.glow == 0 && p.sweep == -1 && p.zoom == 1 && p.alpha == 1);
    CHECK(psp_splash_pose(0.6, -1).motes == 1);
    // the exit is over before the publisher logo can be read: it reaches 16 % brightness 50 ms after its first pixel
    CHECK(psp_splash_pose(5, 0).alpha == 1);
    CHECK(psp_splash_pose(5, 0.05).alpha <= 0.1f);
    CHECK(kSplashFadeS <= 0.1 && psp_splash_pose(5, kSplashFadeS).alpha == 0 && psp_splash_pose(5, 1).alpha == 0);
    CHECK(std::abs(psp_splash_pose(5, kSplashFadeS * 0.9999).zoom - 1.06f) < 0.001f);
    int sweeps = 0; bool in = false;
    for (int i = 0; i < 60 * 60; i++) {            // a minute at 60 Hz: no jumps, no flashing
        const SplashPose a = psp_splash_pose(i / 60.0, -1), b = psp_splash_pose((i + 1) / 60.0, -1);
        CHECK(std::abs(b.glow - a.glow) < 0.02f && std::abs(b.motes - a.motes) < 0.06f);
        CHECK(a.glow >= 0 && a.glow <= 1 && a.alpha == 1 && a.zoom == 1);
        if (b.sweep >= 0 && !in) sweeps++;
        in = b.sweep >= 0;
    }
    CHECK(sweeps >= 19 && sweeps <= 20);           // every 3 s
    if (!fails) std::printf("splash: all passed\n");
    return fails != 0;
}
