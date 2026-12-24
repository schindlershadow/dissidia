#include "psp_fg_pace.h"

#include <algorithm>

namespace {
constexpr double kGapMs = 100;    // a longer interval is a pause, a load or a hitch
constexpr double kNear = 0.15;    // periods: a grid time this close to a real frame shows that frame
constexpr double kMeets = 1.05;   // an interval this many periods long still meets the target (FgNeed's 95 %)
constexpr int kWarm = 5;          // intervals before the smoothed one can be trusted against +-1 ms jitter
}

void FgPace::reset() { n_ = -1; }

int FgPace::push(double t_ms, double period_ms, FgShow* out, int max) {
    if (max <= 0) return 0;
    const double prev = prev_, dt = t_ms - prev;
    prev_ = t_ms;
    if (n_ < 0 || dt <= 0 || dt > kGapMs) {
        n_ = 0;
        smooth_ = 0;
    } else {
        smooth_ += (dt - smooth_) * std::max(0.1, 1.0 / ++n_);   // the mean at first, then a moving average
    }
    // Real frames meet the target (or too few to tell): show the real one, and the grid starts over from it.
    if (n_ < kWarm || std::min(dt, smooth_) <= period_ms * kMeets) {
        next_ = t_ms + period_ms;
        out[0] = {FgShow::Cur, 1.0f, t_ms + smooth_};
        return 1;
    }
    int n = 0;
    for (; next_ <= t_ms + 1e-6 && n < max; next_ += period_ms) {
        FgShow s{FgShow::Gen, float((next_ - prev) / dt), next_ + smooth_};
        if (t_ms - next_ <= period_ms * kNear) s = {FgShow::Cur, 1.0f, s.due_ms};
        else if (next_ - prev <= period_ms * kNear) s = {FgShow::Prev, 0.0f, s.due_ms};
        out[n++] = s;
    }
    while (next_ <= t_ms) next_ += period_ms;   // out was too small
    return n;
}

void FgNeed::reset() {
    on_ = false;
    since_ = -1;
}

bool FgNeed::update(double real_fps, double target_fps, double now_ms) {
    const bool other = on_ ? real_fps >= target_fps * 0.99 : real_fps < target_fps * 0.95;
    if (!other) since_ = -1;
    else if (since_ < 0) since_ = now_ms;
    else if (now_ms - since_ >= (on_ ? 3000 : 500)) {
        on_ = !on_;
        since_ = -1;
    }
    return on_;
}
