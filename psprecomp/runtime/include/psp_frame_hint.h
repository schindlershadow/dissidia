// What Android's performance hint is told about a frame (psp_android_frame_hint).
#pragma once
#include <cstdint>
// interval: since the frame before; busy: the presenting thread's CPU time in it; target: the frame time in use (ns). 0 = nothing.
inline int64_t psp_frame_hint_ns(int64_t interval, int64_t busy, int64_t target) {
    if (interval < 3 * target / 2) return interval;
    // Twice the target or slower is a menu, a load, or a fight that missed the display's tick. The fight must be told: at half the rate the thread
    // sleeps half the time, so the clock stays down and the rate with it.
    return interval < 4 * target && busy > target * 6 / 10 ? interval : 0;
}
// A fight stuck at half the rate: the thread sleeps half the time, so the clock stays low, so the work misses the display's tick again (a phone kept
// 30 frames per second for good that way, whatever the hint said). Some frames of work without a pause bring the clock up.
struct PspFrameKick {
    int slow = 0, rounds = 0, good = 0, rest = 0;
    int64_t next(int64_t interval, int64_t busy, int64_t target) {   // like psp_frame_hint_ns; how long to stay busy now (ns)
        if (rest > 0) { rest--; return 0; }
        if (interval < 3 * target / 2 || interval > 5 * target / 2 || busy <= target * 6 / 10) { slow = 0; if (++good > 60) rounds = 0; return 0; }
        good = 0;
        if (++slow < 4) return 0;
        if (slow == 12) { slow = 0; if (++rounds == 4) { rounds = 0; rest = 300; } return 0; }   // let go: no frame is in time while it is kicked. No use four times: later again
        const int64_t idle = 2 * target - busy - 1500000; return idle > 0 ? idle : 0;
    }
};
