#pragma once
// The one wind of a stage: grass and trees ask for it at their place in the world, so a gust that crosses the meadow bends the tree it passes. The functions
// are C++ and GLSL at once: PSP_WIND_GLSL is the text of what the tests run. Every wave turns a whole number of times in PSP_WIND_WRAP seconds.
#include <algorithm>
#include <cmath>

#define PSP_WIND_X 0.87f
#define PSP_WIND_Z 0.49f
#define PSP_WIND_WRAP 125.66370614359172   // 20 turns: every rate below is a multiple of 0.05

#define PSP_WIND_GUST float wind_gust(float x, float z, float t) { \
    float s = x * 0.87f + z * 0.49f, c = z * 0.87f - x * 0.49f; \
    float a = 0.5f + 0.5f * sin(0.45f * s - 2.0f * t + 0.8f * sin(0.21f * c + 0.25f * t)); \
    float b = 0.5f + 0.5f * sin(0.13f * s + 0.17f * c - 0.55f * t); \
    return a * a * (0.45f + 0.55f * b); }
#define PSP_WIND_RUSTLE float wind_rustle(float x, float z, float t, float phase) { \
    return 0.6f * sin(3.1f * t + phase + 0.5f * x) + 0.4f * sin(4.3f * t + 1.7f * phase + 0.6f * z); }
#define PSP_WIND_STR2(...) #__VA_ARGS__
#define PSP_WIND_STR(...) PSP_WIND_STR2(__VA_ARGS__)
/// wind_gust: 0 calm .. 1 full, towards (PSP_WIND_X, PSP_WIND_Z). wind_rustle: -1 .. 1.
#define PSP_WIND_GLSL "\n" PSP_WIND_STR(PSP_WIND_GUST) "\n" PSP_WIND_STR(PSP_WIND_RUSTLE) "\nconst vec2 WIND = vec2(" PSP_WIND_STR(PSP_WIND_X) ", " PSP_WIND_STR(PSP_WIND_Z) ");\n"

namespace psp_wind_detail { using std::sin; inline PSP_WIND_GUST inline PSP_WIND_RUSTLE }
using psp_wind_detail::wind_gust;
using psp_wind_detail::wind_rustle;

/// The wind's seconds for a picture. The time between two pictures as measured jumps about; moved by it, leaves tremble. So it goes on in even steps that
/// follow the real time.
struct WindClock {
    double last = -1, real = 0, t = 0, step = 0;
    float advance(double now, float fixed = 0) {   // fixed: seconds a picture, for films and measurements
        const double dt = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.1); last = now;
        if (fixed > 0) { t += fixed; real = t; }
        else { real += dt; step += (dt - step) * (step > 0 ? 0.05 : 1); t += std::max(step + (real - t - step) * 0.01, 0.0); }
        return float(std::fmod(t, PSP_WIND_WRAP));
    }
    double behind(double) const { return real - t; }
};
/// The wind's seconds of this picture, for everything drawn in it (not wrapped). psp_wind_next: the picture was shown. psp_grass.cpp.
double psp_wind_now();
void psp_wind_next();
