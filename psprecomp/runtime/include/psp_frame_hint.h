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
