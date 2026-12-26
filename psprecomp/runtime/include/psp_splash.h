// The animated start-up splash: drifting motes, a breathing glow, a light sweep over the icon and an open-ended line under
// "LOADING...". Time 0 looks exactly like the still picture that is on screen before the renderer runs (psp_splash_rgba).
#pragma once
#include <algorithm>
#include <cmath>

// Length of the exit. It starts at the first pixel the game draws; the publisher logo fades in over 0.33 s and is readable after ~0.1 s.
constexpr double kSplashFadeS = 0.09;

struct SplashPose { float motes, glow, sweep, zoom, alpha; };   // sweep: 0..1 across the icon, -1 = none

// t_s: seconds since the first splash frame; fade_s: seconds since the exit began, < 0 = not leaving.
inline SplashPose psp_splash_pose(double t_s, double fade_s) {
    auto ease = [](double x) { x = std::clamp(x, 0.0, 1.0); return x * x * (3 - 2 * x); };
    SplashPose p{};
    p.motes = float(ease(t_s / 0.6));
    p.glow = float(ease(t_s / 1.2) * (0.75 - 0.25 * std::cos((t_s - 0.6) * 2 * 3.14159265358979 / 4)));   // breathes over 4 s
    const double s = std::fmod(t_s - 0.6, 3.0);
    p.sweep = t_s >= 0.6 && s < 0.9 ? float(s / 0.9) : -1.f;
    const double f = fade_s < 0 ? 0 : std::min(1.0, fade_s / kSplashFadeS);
    p.zoom = float(1 + 0.06 * f);
    p.alpha = float((1 - f) * (1 - f) * (1 - f));
    return p;
}

// GL thread: the program that draws `p` over a w x h window, uniforms set (attributes 0 = position, 1 = texture coordinate; texture
// unit 0 = psp_splash_rgba's picture with icon_alpha). 0 = it does not work on this device: show the still picture.
unsigned psp_splash_program(int w, int h, double t_s, const SplashPose& p);
