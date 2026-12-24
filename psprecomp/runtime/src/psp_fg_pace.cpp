#include "psp_fg_pace.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kGapMs = 100;   // a longer interval is a pause, a load or a hitch
constexpr double kPull = 0.05;   // periods: how far one show may move the output clock
constexpr double kBack = 0.9;    // periods: the same when the clock is far ahead; under 1, so it still advances
constexpr double kSame = 1e-6;   // relative: periods this close are one period (rounding)
}

void FgPace::reset() { n_ = -1; }

int FgPace::push(double t_ms, double period_ms, int fixed_n, FgShow* out, int max) {
    if (max <= 0) return 0;
    const double prev = prev_, dt = t_ms - prev;
    prev_ = t_ms;
    if (n_ < 0 || !(period_ms > 0) || dt <= 0 || dt > kGapMs) {
        n_ = 0;
        smooth_ = shown_ = 0;
        anchor_ = t_ms;
        period_ = period_ms;
        clocked_ = false;
        clock_ = t_ms;
        out[0] = {FgShow::Cur, 1.0f, t_ms};
        return 1;
    }
    smooth_ += (dt - smooth_) * std::max(0.1, 1.0 / ++n_);   // the mean at first, then a moving average

    int n;
    if (fixed_n > 0) {
        n = std::min(fixed_n, max);
        anchor_ = t_ms;   // a switch to fill starts here
        shown_ = 0;
        clocked_ = false;
    } else {
        if (!(std::fabs(period_ms - period_) <= kSame * period_)) {
            period_ = period_ms;
            anchor_ = prev;
            shown_ = 0;
        }
        const double due = std::round((t_ms - anchor_) / period_);   // shows the clock asks for since the anchor
        const double add = std::max(1.0, due - shown_);
        shown_ += add;
        if (shown_ - due > 1) {   // faster than the target: owe nothing later
            anchor_ = t_ms;
            shown_ = 0;
        }
        n = int(std::min(add, double(max)));
    }

    // Due times never go backwards: clock_ is the last one handed out, in either mode.
    // Fixed: from then (or now, if later) to one interval from now, never squeezed under half an interval.
    const double from = std::max(t_ms, clock_), to = std::max(t_ms + smooth_, from + smooth_ / 2);
    for (int k = 1; k <= n; k++) {
        if (fixed_n > 0) {
            clock_ = from + (to - from) * k / n;
        } else {   // even steps, pulled toward the real frame being due one real interval after it came
            const double want = t_ms + smooth_ - (n - k) * period_ms, step = clock_ + period_ms, off = want - step;
            const double far = 2 * period_ms + smooth_;
            if (!clocked_ || off > far) clock_ = std::max(want, clock_ + (1 - kBack) * period_ms);   // jump forward only
            else clock_ = step + std::clamp(off, -(off < -far ? kBack : kPull) * period_ms, kPull * period_ms);
            clocked_ = true;
        }
        out[k - 1] = {k < n ? FgShow::Gen : FgShow::Cur, float(k) / float(n), clock_};
    }
    return n;
}

void FgNeed::reset() {
    on_ = false;
    since_ = -1;
}

bool FgNeed::update(double real_fps, double target_fps, double now_ms) {
    if (on_) {   // off when no frame was missing over 3 s: by the mean rate, which jitter does not move
        if (since_ < 0) { since_ = now_ms; sum_ = 0; count_ = 0; }
        sum_ += real_fps;
        count_++;
        if (now_ms - since_ >= 3000) {
            on_ = sum_ < target_fps * 0.99 * count_;
            since_ = -1;
        }
    } else if (real_fps >= target_fps * 0.95) since_ = -1;
    else if (since_ < 0) since_ = now_ms;
    else if (now_ms - since_ >= 500) {
        on_ = true;
        since_ = -1;
    }
    return on_;
}
