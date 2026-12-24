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

// How a fixed multiple n is paced under `limit` shows a second (the player's frame rate, with vsync on also the
// display's refresh; 0 = none): n or the whole number below it = that many shows per real frame, 1 = no room for a
// generated one, 0 = fill up to the limit.
inline int fg_fixed_n(int n, double real_ms, double limit) {
    if (limit <= 0 || real_ms <= 0) return n;
    const double fit = limit * real_ms / 1000.0;
    if (fit >= n - 0.1) return n;
    const int whole = int(fit + 0.1);
    if (std::fabs(fit - whole) <= 0.1) return std::max(1, whole);
    return fit < 1 ? 1 : 0;
}

// The game's frame rate for a fixed multiple n: rate / n rounded up to a multiple of 30, at least 30, never above rate.
inline int fg_real_cap(int n, int rate) {
    if (n < 2) return rate;
    return std::min(rate, std::max(30, (rate + 30 * n - 1) / (30 * n) * 30));
}

// fg_fixed_n without flapping: a changed answer counts only once it has held for 30 real frames. Another mode or limit
// counts at once.
struct FgFixed {
    int n = 0, mode = 0, want = 0, held = 0;   // mode 0: no answer yet
    double limit = 0;
    int update(int mode_n, double real_ms, double shows) {
        if (real_ms <= 0) return mode_n == mode ? n : mode_n;
        const int w = fg_fixed_n(mode_n, real_ms, shows);
        if (mode_n != mode || shows != limit) { n = w; mode = mode_n; limit = shows; held = 0; }
        else if (w == n) held = 0;
        else {
            if (w != want) held = 0;
            want = w;
            if (++held >= 30) { n = w; held = 0; }
        }
        return n;
    }
};

// Generation must be better than Off, or it steps back. `base` is the rate the game reaches with real frames only under
// the player's full target: measured (0.5 s to settle, then 2 s) before generation starts, at every retry, after 10 s
// without wanted generation, and once more when the real rate moves by a quarter (another scene).
// 3 s of real frames that wanted generated ones are judged: shown under min(1.15 x base, 0.95 x target), or under half of
// the wanted generated frames in time, and it is off for 30 s, doubled on every further failure up to 5 min.
struct FgBackoff {
    double base = 0;                                                     // 0: being measured
    double settle = 0, ms = 0, wanted = 0, held = 0, pause = 30000, until = 0, ref = 0, last = 0;   // until 0: not stepped back
    double saw_shown = 0, saw_wanted = 0;                                // the judged window that stepped back: fps, frames
    int frames = 0, shown = 0, saw_in_time = 0;
    bool rechecked = false;                                              // the one new baseline for a moved rate is used up
    void measure_again() { base = settle = ms = wanted = ref = 0; frames = shown = 0; }
    // True while stepped back. *retry: it ends with this call.
    bool off(double now_ms, bool* retry = nullptr) {
        const bool over = until > 0 && now_ms >= until;
        if (over) { until = 0; rechecked = false; measure_again(); }
        if (retry) *retry = over;
        return until > 0;
    }
    // Every real frame that wants generation, measured or generated: after a long break the baseline is another fight's.
    void seen(double now_ms) {
        if (last > 0 && now_ms - last > 10000) measure_again();
        last = now_ms;
    }
    // A real frame presented as with Off while base is 0. True: the baseline is there now.
    bool measure(double dt_ms) {
        const double dt = std::clamp(dt_ms, 0.0, 250.0);
        if (settle < 500) { settle += dt; return false; }
        ms += dt;
        frames++;
        if (ms < 2000) return false;
        base = frames * 1000.0 / ms;
        ms = 0;
        frames = 0;
        return true;
    }
    // A real frame of generation, dt_ms after the one before: the generated frames the mode wanted of it (filling: the
    // frames missing against the target, below 0 for an early one, so that jitter cancels) and those shown. True: it
    // steps back now.
    bool add(double now_ms, double dt_ms, double wanted_n, int shown_n, double target, double* pause_ms = nullptr) {
        ms += std::clamp(dt_ms, 0.0, 250.0);   // a hitch is not 3 s of evidence
        frames++;
        wanted += wanted_n;
        shown += shown_n;
        if (ms < 3000) return false;
        const double real = frames * 1000.0 / ms, out = (frames + shown) * 1000.0 / ms;
        const bool worse = out < std::min(1.15 * base, 0.95 * target) || (wanted >= 6 && 2 * shown < wanted);
        if (ref <= 0) ref = real;   // the first window after a baseline
        if (!rechecked && (real > 1.25 * ref || real < 0.75 * ref)) {   // another scene, or ours slowed it: ask Off again
            rechecked = true;
            measure_again();
            return false;
        }
        if (worse) {
            saw_shown = out;
            saw_wanted = wanted;
            saw_in_time = shown;
            if (pause_ms) *pause_ms = pause;
            until = now_ms + pause;
            pause = std::min(2 * pause, 300000.0);
            held = 0;
        } else if ((held += ms) >= 30000) {
            pause = 30000;
            rechecked = false;
            held = 0;
        }
        ms = wanted = 0;
        frames = shown = 0;
        return worse;
    }
};

// What one real frame may wait for the host, in all. Only time spent waiting on it is charged, never our own work.
struct FgHostBudget {
    double used = 0;
    void charge(double ms) { used += ms; }
    int left() const { return int(std::max(0.0, 100.0 - used)); }
};

// What to send the host for a real frame that wants generated ones. Nothing while a reply is late or the host still owes a
// value: it may still read the source the next batch would overwrite. A history-only batch signals nothing, so a second one
// never follows without a generating batch between: after a late history reply that one goes alone and is not shown (the
// host's history is old by then).
//   fed: the host's last source is the previous real frame; history: the last batch sent was history only.
enum class FgSend { Nothing, Both /* history, then frames */, Frames, Unshown };
inline FgSend fg_send(bool pending, bool owed_reached, bool fed, bool history, bool have_prev) {
    if (pending || !owed_reached) return FgSend::Nothing;
    if (fed) return FgSend::Frames;
    if (history) return FgSend::Unshown;
    return have_prev ? FgSend::Both : FgSend::Nothing;
}

// An output not reached in time is late, not lost (that frame stays real and fg_send sends nothing until the value comes):
// the host is lost only when the value has not come 2 s after its batch was sent.
inline bool fg_owed_lost(bool reached, double since_sent_ms) { return !reached && since_sent_ms > 2000; }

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
