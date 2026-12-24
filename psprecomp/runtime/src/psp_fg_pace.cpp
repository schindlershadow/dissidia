#include "psp_fg_pace.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kGapMs = 100;   // a longer interval is a pause, a load or a hitch
constexpr double kPull = 0.05;   // periods: how far one show may move the output clock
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
        if (period_ms != period_) {
            period_ = period_ms;
            anchor_ = prev;
            shown_ = 0;
        }
        const double due = std::round((t_ms - anchor_) / period_ms);   // shows the clock asks for since the anchor
        const double add = std::max(1.0, due - shown_);
        shown_ += add;
        if (shown_ - due > 1) {   // faster than the target: owe nothing later
            anchor_ = t_ms;
            shown_ = 0;
        }
        n = int(std::min(add, double(max)));
    }

    for (int k = 1; k <= n; k++) {
        double due_ms = t_ms + smooth_ * k / n;
        if (fixed_n <= 0) {   // even steps, pulled toward the real frame being due one real interval after it came
            const double want = t_ms + smooth_ - (n - k) * period_ms, step = clock_ + period_ms, off = want - step;
            const bool lost = !clocked_ || std::fabs(off) > 2 * period_ms + smooth_;
            clock_ = lost ? want : step + std::clamp(off, -kPull * period_ms, kPull * period_ms);
            clocked_ = true;
            due_ms = clock_;
        }
        out[k - 1] = {k < n ? FgShow::Gen : FgShow::Cur, float(k) / float(n), due_ms};
    }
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
