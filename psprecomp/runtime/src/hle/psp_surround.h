// Where a sound with a direction goes on 5.1 speakers.
#pragma once
#include <cmath>

/// Channel order of SDL (and WAVE): front left, front right, centre, bass, rear left, rear right.
enum { SPK_FL, SPK_FR, SPK_FC, SPK_LFE, SPK_BL, SPK_BR, SPK_COUNT };

/// Gains for a sound at `angle` radians: 0 ahead, +pi/2 right, pi behind. The two speakers next to it share it at constant power.
inline void psp_surround_gains(float angle, float g[SPK_COUNT]) {
    static const struct { float deg; int ch; } ring[] = {{0, SPK_FC}, {30, SPK_FR}, {110, SPK_BR}, {250, SPK_BL}, {330, SPK_FL}, {360, SPK_FC}};
    for (int i = 0; i < SPK_COUNT; i++) g[i] = 0;
    float d = std::fmod(angle * 57.29578f, 360.f);
    if (d < 0) d += 360.f;
    int i = 0;
    while (i < 4 && d >= ring[i + 1].deg) i++;
    const float t = (d - ring[i].deg) / (ring[i + 1].deg - ring[i].deg) * 1.5707963f;
    g[ring[i].ch] = std::cos(t);
    g[ring[i + 1].ch] = std::sin(t);
}

/// The bass speaker's signal: both channels mixed, one low pass at 80 Hz (44100 Hz samples), at half level. `state` carries between samples.
inline float psp_surround_bass(float& state, int l, int r) {
    state += (0.5f * float(l + r) - state) * 0.0113f;
    return state * 0.5f;
}
