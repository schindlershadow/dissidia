// Keeping the processor's clock up in a fight: what Android's performance hint is told about a frame (psp_android_frame_hint), and the render thread staying awake elsewhere.
#pragma once
#include <atomic>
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
// Steam Deck and the like (chips that share power and memory with the graphics): the render thread sleeps for moments between two pieces of work, the
// processor takes that for little to do and stays at a low clock for the whole fight. In a fight that misses its frame rate for two seconds the thread waits awake, until the fight is over.
// Not while the frame replay (psp_replay.h) shows the pictures: the thread then has a third of the work or less, and waiting awake took 3 W of the Deck's 8 for nothing.
struct PspStayAwake {
    int64_t from = 0; int n = 0, slow = 0; bool on = false;
    bool frame(int64_t now, bool fight, int64_t target, bool replay = false) {   // once per picture (ns)
        if (!fight || replay || target <= 0) { from = 0; slow = 0; return on = false; }
        if (!from) { from = now; n = 0; return on; }
        n++;
        if (now - from < 1000000000) return on;
        slow = n * target < (now - from) * 95 / 100 ? slow + 1 : 0;
        from = now; n = 0;
        return on = on || slow >= 2;
    }
};
inline std::atomic<bool> g_psp_battery_saver{false};
