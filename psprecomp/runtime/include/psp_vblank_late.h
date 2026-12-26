// The vertical sync wait's rule for a frame that ran just past its vblank (psp_hle_display.cpp).
#pragma once
#include <bitset>
#include <cstdlib>

// The fraction of a vblank period a frame may be late and still go at once (0 = never): 0 at 60 Hz and below unless frames
// are generated. A frame let through at once adds one picture to a FIFO queue that never drains again while the game holds
// its target, so any-late-frame-goes (1.0) is kept for a clock-paced fight (where it cannot change the game's speed) that
// generates frames or does not reach its target: 4 of the last 64 frames late. One hitch is not that.
struct PspVblankLate {
    std::bitset<64> recent;   // per frame of a clock-paced fight: it ran past a vblank
    // env = PSPRECOMP_VBLANK_LATE (null or "" = not set). past = a vblank passed while this frame ran.
    double fraction(const char* env, bool clock_fight, int hz, bool generating, bool past) {
        recent <<= 1;
        recent[0] = clock_fight && past;
        if (!clock_fight) recent.reset();
        const double f = env && env[0] ? std::atof(env) : clock_fight && (generating || recent.count() >= 4) ? 1.0 : 0.5;
        return f > 0 && (hz > 60 || generating) ? f : 0.0;
    }
};
