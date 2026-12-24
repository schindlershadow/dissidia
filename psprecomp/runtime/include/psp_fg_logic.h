// psp_fg_logic.h: frame generation's decisions as plain arithmetic (psp_fg.cpp uses them; tests/test_fg_logic.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// The size the host works at: the render target's, at most 2560x1440 pixels in total and never above the picture's size in
// the window.
inline void fg_scene_size(int w, int h, int pic_w, int pic_h, int* out_w, int* out_h) {
    double k = std::min(1.0, std::sqrt(2560.0 * 1440.0 / (double(w) * h)));
    k = std::min({k, double(pic_w) / w, double(pic_h) / h});
    *out_w = std::max(1, int(w * k + 1e-6));
    *out_h = std::max(1, int(h * k + 1e-6));
}

// A fixed multiple with vsync on: never more shows a second than the display has refreshes (hz 0: no limit).
inline int fg_fixed_n(int n, double real_ms, double hz) {
    if (hz <= 0 || real_ms <= 0) return n;
    return std::max(1, std::min(n, int(hz * real_ms / 1000.0 + 0.1)));
}

// What one real frame may wait for the host, in all. Only time spent waiting on it is charged, never our own work, and a
// schedule is not started on less than 50 ms: a healthy host is not lost to a budget that something else used up.
struct FgHostBudget {
    double used = 0;
    void charge(double ms) { used += ms; }
    int left() const { return int(std::max(0.0, 100.0 - used)); }
    bool can_schedule() const { return left() >= 50; }
};

// After a schedule was skipped for a slow history reply, nothing is sent for 500 ms: an n = 0 batch signals nothing, so a
// second one right behind it could overwrite a source the host still reads, and every frame would block on it again.
struct FgHold {
    double until = -1e18;
    bool ok(double now_ms) const { return now_ms >= until; }
    void start(double now_ms) { until = now_ms + 500; }
};

// Host losses: the third within 60 s turns frame generation off for the session.
struct FgLosses {
    double at[2] = {-1e18, -1e18};
    bool add(double now_ms) {
        const bool off = now_ms - at[1] < 60000;
        at[1] = at[0];
        at[0] = now_ms;
        return off;
    }
};

// The host's count of the timeline (psp_fg_protocol.h): the game signals v after writing a source (A, B, A, ...), the host
// signals the values after it, one per output; the next source is the value after those.
struct FgTimeline {
    uint64_t v = 0, owed = 0;   // owed: the last value the host still has to signal (or has): nothing higher before it is reached
    unsigned batches = 0;
    struct Batch { int src; uint64_t release, first_out; };
    Batch next(int n) {
        const Batch b{int(batches++ & 1u), v + 1, v + 2};
        v += 1 + uint64_t(n);
        if (n) owed = v;
        return b;
    }
};

// A generated frame that is already past due when its turn comes (after a hitch) is not shown.
inline bool fg_past_due(double due_ms, double now_ms) { return now_ms - due_ms > 2.0; }
