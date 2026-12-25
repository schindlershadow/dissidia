// The vertical sync wait's rule for a frame that ran just past its vblank (psp_hle_display.cpp).
#pragma once
#include <cstdlib>

// env = PSPRECOMP_VBLANK_LATE (null or "" = not set). clock_fight = a fight whose logic is paced by the clock: a frame
// let through at once cannot change the game's speed there. The result is the fraction of a vblank period a frame may be
// late and still go at once (0 = never); outside such a fight only above 60 Hz or while frames are generated.
inline double psp_vblank_late_fraction(const char* env, bool clock_fight, int hz, bool generating) {
    const double f = env && env[0] ? std::atof(env) : clock_fight ? 1.0 : 0.5;
    return f > 0 && (clock_fight || hz > 60 || generating) ? f : 0.0;
}
