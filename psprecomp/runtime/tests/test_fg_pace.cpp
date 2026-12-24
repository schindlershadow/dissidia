// Frame generation pacing (psp_fg_pace.h): which frames are shown and when.
#include "psp_fg_pace.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c) && ++g_fail <= 20) std::printf("FAIL %s:%d: %s\n", __func__, __LINE__, #c); } while (0)

static constexpr double kP = 1000.0 / 120;

// FgPace with the rule every case must keep: due_ms never goes backwards, only a reset may start over.
struct Pace {
    FgPace p;
    double last = -std::numeric_limits<double>::infinity(), prev = 0;
    void reset() { p.reset(); last = -std::numeric_limits<double>::infinity(); }
};

static std::vector<FgShow> push(Pace& q, double t, double period, int fixed = 0, double lead = 0) {
    FgShow out[64];
    const int n = q.p.push(t, period, fixed, out, 64, lead);
    if (!(period > 0) || t <= q.prev || t - q.prev > 100) q.last = -std::numeric_limits<double>::infinity();
    q.prev = t;
    for (int k = 0; k < n; k++) {
        CHECK(out[k].due_ms >= q.last);
        q.last = out[k].due_ms;
    }
    return std::vector<FgShow>(out, out + n);
}

// Real frames at a steady rate, each timestamp off by up to +-jitter ms.
struct Source {
    double jitter, next = 0;
    unsigned seed = 1;
    double at(double fps) {
        seed = seed * 1103515245u + 12345u;
        const double t = next + jitter * (double((seed >> 16) % 2001) / 1000.0 - 1.0);
        next += 1000.0 / fps;
        return t;
    }
};

// Every group: the generated frames at k/n in order, then the real frame, once.
static void check_group(const std::vector<FgShow>& v) {
    CHECK(!v.empty());
    for (size_t k = 0; k < v.size(); k++) {
        CHECK(v[k].kind == (k + 1 < v.size() ? FgShow::Gen : FgShow::Cur));
        CHECK(std::fabs(v[k].t - float(k + 1) / float(v.size())) < 1e-5f);
    }
}

static void on_target_generates_nothing() {
    for (const double jitter : {0.0, 1.0}) {
        Pace p;
        Source src{jitter};
        for (int i = 0; i < 1000; i++) CHECK(push(p, src.at(120), kP).size() == 1);
        // the worst case: one frame early and the next late
        for (int i = 1000; i < 2000; i++) CHECK(push(p, i * kP + jitter * (i & 1 ? 1 : -1), kP).size() == 1);
    }
}

static void half_rate() {
    for (const double jitter : {0.0, 1.0}) {
        Pace p;
        Source src{jitter};
        for (int i = 0; i < 1800; i++) {
            const auto v = push(p, src.at(60), kP);
            check_group(v);
            if (i) CHECK(v.size() == 2);
        }
    }
}

// 30 s of fill: every real frame once, 120 shows a second, the missing ones generated, due times even.
static void fill_only_missing() {
    for (const double fps : {113.0, 100.0, 70.0, 60.0, 59.94})
        for (const double jitter : {0.0, 1.0}) {
            Pace p;
            Source src{jitter};
            const int window = int(std::lround(fps));   // real frames in about a second
            int shows = 0, gen = 0;
            double last = 0;
            for (int i = 0; i < 30 * window; i++) {
                const auto v = push(p, src.at(fps), kP);
                check_group(v);
                for (const FgShow& s : v) {
                    if (i >= window) CHECK(std::fabs(s.due_ms - last - kP) <= 0.1 * kP);
                    last = s.due_ms;
                }
                shows += int(v.size());
                gen += int(v.size()) - 1;
                if (i % window == window - 1) {
                    const double sec = window / fps;
                    if (i >= window) {
                        CHECK(std::fabs(shows / sec - 120) <= 1.0 + 1e-9);
                        CHECK(std::fabs(gen / sec - (120 - fps)) <= 1.0 + 1e-9);
                    }
                    shows = gen = 0;
                }
            }
        }
}

static void faster_than_target() {
    for (const double jitter : {0.0, 1.0}) {
        Pace p;
        Source src{jitter};
        for (int i = 0; i < 3750; i++) CHECK(push(p, src.at(125), kP).size() == 1);
        for (int i = 0; i < 1200; i++) CHECK(push(p, src.at(120), kP).size() == 1);
    }
}

static void fixed_multiples() {
    for (int n = 2; n <= 4; n++)
        for (const double off : {0.99, 1.01})
            for (const double jitter : {0.0, 1.0}) {
                Pace p;
                Source src{jitter};
                const double fps = 120.0 / n * off;
                double last = 0;
                for (int i = 0; i < 1000; i++) {
                    const auto v = push(p, src.at(fps), kP, n);
                    check_group(v);
                    if (i) CHECK(int(v.size()) == n);
                    for (const FgShow& s : v) {
                        if (i > 10 && !jitter) CHECK(std::fabs(s.due_ms - last - 1000.0 / fps / n) < 0.01);
                        last = s.due_ms;
                    }
                }
            }
}

static void steps_4x() {
    for (const double jitter : {0.0, 1.0}) {
        Pace p;
        Source src{jitter};
        for (int i = 0; i < 900; i++) {
            const auto v = push(p, src.at(30), kP);
            check_group(v);
            if (i) CHECK(v.size() == 4);
        }
    }
}

// A game faster than the target: the output clock must not run away from the real frames.
static void due_follows_a_fast_game() {
    for (const double fps : {130.0, 144.0, 240.0, 1000.0})
        for (const double jitter : {0.0, 1.0}) {
            if (jitter && fps > 240) continue;   // timestamps would go backwards
            Pace p;
            Source src{jitter};
            for (int i = 0; i < int(10 * fps); i++) {
                const double t = src.at(fps);
                const auto v = push(p, t, kP);
                check_group(v);
                for (const FgShow& s : v) CHECK(std::fabs(s.due_ms - t) < 50);
            }
        }
}

// Very uneven real frames: groups must not overlap.
static void rough_jitter() {
    for (const int fixed : {4, 0}) {
        Pace p;
        Source src{12.0};
        for (int i = 0; i < 1800; i++) {
            const double t = src.at(30);
            const auto v = push(p, t, kP, fixed);
            check_group(v);
            if (i && fixed) CHECK(v.size() == 4);
            for (const FgShow& s : v) CHECK(std::fabs(s.due_ms - t) < 100);
        }
    }
}

static void mode_switch() {
    Pace p;
    Source src{1.0};
    for (int i = 0; i < 1200; i++) check_group(push(p, src.at(60), kP, (i / 100) & 1 ? 3 : 0));
}

// A period that differs only by rounding is the same period.
static void period_wobble() {
    Pace p;
    int shows = 0;
    for (int i = 0; i < 2100; i++) {
        const int n = int(push(p, i * 1000.0 / 70, kP + (i & 1 ? 1e-9 : -1e-9)).size());
        if (i >= 70) shows += n;
    }
    CHECK(std::abs(shows - 29 * 120) <= 1);
}

static void period_change() {
    Pace p;
    for (int i = 0; i < 600; i++) push(p, i * 1000.0 / 60, kP);
    for (int i = 600; i < 700; i++) CHECK(push(p, i * 1000.0 / 60, kP / 2).size() == 4);
}

static bool only_cur_now(const std::vector<FgShow>& v, double now) {
    return v.size() == 1 && v[0].kind == FgShow::Cur && v[0].due_ms == now;
}

static void bad_period() {
    for (const double bad : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN()})
        for (const int fixed : {0, 2}) {
            Pace p;
            for (int i = 0; i < 20; i++) push(p, i * 1000.0 / 60, kP, fixed);
            for (int i = 20; i < 23; i++) CHECK(only_cur_now(push(p, i * 1000.0 / 60, bad, fixed), i * 1000.0 / 60));
        }
}

static void gap_resets() {
    Pace p;
    for (int i = 0; i < 20; i++) push(p, i * 1000.0 / 60, kP);
    const double t = 19 * 1000.0 / 60 + 150;
    CHECK(only_cur_now(push(p, t, kP), t));
    p.reset();
    CHECK(only_cur_now(push(p, 10000, kP), 10000));
}

static void need_hysteresis() {
    FgNeed n;
    double now = 0;
    const auto run = [&](double fps, double ms) {
        bool on = false;
        for (const double end = now + ms; now < end; now += 10) on = n.update(fps, 120, now);
        return on;
    };
    CHECK(!run(120, 1000));
    CHECK(!run(60, 300));     // one 0.3 s dip
    CHECK(!run(120, 1000));
    CHECK(!run(113, 500));    // 113 of 120: not yet at 0.5 s
    CHECK(run(113, 20));      // on at 0.5 s
    CHECK(run(119, 2900));    // back at 119: not off before 3 s
    CHECK(!run(119, 200));    // off after 3 s
    CHECK(run(60, 600));
    n.reset();
    CHECK(!run(120, 10));

    // jitter around the full rate must not hold it on: the 3 s mean decides
    CHECK(run(60, 600));
    int changes = 0;
    bool on = true;
    for (int i = 0; i < 1000; i++, now += 10) {
        const bool o = n.update(i % 2 ? 108 : 133, 120, now);
        changes += o != on;
        on = o;
    }
    CHECK(!on && changes == 1);
    // a steady 70 of 120 goes on once and stays on
    changes = 0;
    for (int i = 0; i < 1000; i++, now += 10) {
        const bool o = n.update(70, 120, now);
        changes += o != on;
        on = o;
    }
    CHECK(on && changes == 1);
}

// The host needs `host` ms for the first generated frame: after a few seconds (almost) no such slot is due sooner than that
// after its real frame, the shows stay evenly spaced, and the delay is no more than that asks for.
static void lead_covers_the_host() {
    for (const double fps : {40.0, 51.0, 53.0, 70.0, 90.0})
        for (const double host : {5.0, 8.0})
            for (const double jitter : {0.0, 0.5}) {
                Pace p;
                Source src{jitter};
                double last = 0, worst_step = 0, delay = 0;
                int shows = 0, frames = 0, gens = 0, soon = 0;
                for (int i = 0; i < int(30 * fps); i++) {
                    const double t = src.at(fps);
                    const auto v = push(p, t, kP, 0, host + 1);
                    check_group(v);
                    const bool warm = i > int(5 * fps);
                    if (warm && v.size() > 1) { gens++; soon += v[0].due_ms - t < host; }
                    for (const FgShow& s : v) {
                        if (warm) worst_step = std::max(worst_step, std::fabs(s.due_ms - last - kP));
                        last = s.due_ms;
                    }
                    if (warm) { shows += int(v.size()); frames++; delay += v.back().due_ms - t; }
                }
                const double sec = frames / fps;
                const bool ok = soon <= (jitter ? gens / 100 : 0) && worst_step <= 0.1 * kP && std::fabs(shows / sec - 120) <= 1 && delay / frames <= 1000.0 / fps + host + 2;
                if (!ok) std::printf("  fill %g host %g jitter %g: %d of %d too soon, step off by %.2f, shown %.1f, delay %.1f\n",
                                     fps, host, jitter, soon, gens, worst_step, shows / sec, delay / frames);
                CHECK(ok);
            }
}

// A fixed multiple whose lead is already enough is not delayed; one whose lead is too short is, by what is missing.
static void lead_adds_no_delay_where_enough() {
    for (const int n : {2, 3, 4}) {
        const double fps = 120.0 / n, step = 1000.0 / 120;
        for (const double lead : {0.0, 6.0, 11.0}) {
            Pace p;
            double delay = 0, got = 0;
            for (int i = 0; i < int(20 * fps); i++) {
                const double t = i * 1000.0 / fps;
                const auto v = push(p, t, kP, n, lead);
                if (i) { delay = v.back().due_ms - t; got = v[0].due_ms - t; }
            }
            CHECK(got >= lead);
            CHECK(std::fabs(delay - (1000.0 / fps + std::max(0.0, lead - step))) <= 0.6);
        }
    }
    Pace p;   // nothing missing: no delay, whatever the host takes
    for (int i = 0; i < 2000; i++) {
        const auto v = push(p, i * kP, kP, 0, 9);
        CHECK(v.size() == 1 && v[0].due_ms - i * kP <= kP + 0.6);
    }
    // the host getting fast again takes the shift back
    Pace q;
    double delay = 0;
    for (int i = 0; i < 40 * 60; i++) delay = push(q, i * 1000.0 / 60, kP, 0, i < 600 ? 12 : 0).back().due_ms - i * 1000.0 / 60;
    CHECK(std::fabs(delay - 1000.0 / 60) <= 0.6);
}

static void host_time_is_the_95th_percentile() {
    FgHostTime h;
    CHECK(h.lead() == 0);
    unsigned seed = 1;
    const auto next = [&] { seed = seed * 1103515245u + 12345u; return 3 + 4 * double((seed >> 16) % 1000) / 1000.0; };   // 3..7 ms
    // as psp_fg sees it: the wait ends at the frame's due time, `budget` after the arrival
    for (int i = 0; i < 20000; i++) {
        const double took = next(), budget = i % 3 ? 9 : 2;
        h.add(std::min(took, budget), took <= budget ? FgHostTime::Took : FgHostTime::Over);
    }
    CHECK(h.lead() > 6.8 + 1 - 0.6 && h.lead() < 7 + 1 + 0.6);
    for (int i = 0; i < 20000; i++) h.add(0.4, FgHostTime::Within);   // always there at once
    CHECK(h.lead() < 2);
    for (int i = 0; i < 200; i++) h.add(30, FgHostTime::Over);
    CHECK(h.lead() == 13);   // bounded
}

// A frame that is ready but looked at past its due time was too late all the same.
static void late_look_grows_the_lead() {
    FgHostTime h;
    for (int i = 0; i < 100; i++) h.first(true, false, true, 9, 9, 6);
    CHECK(h.lead() >= 9.5);
    FgHostTime w;   // there in time: says nothing about how long the host takes
    for (int i = 0; i < 100; i++) w.first(true, true, false, 9, 9, 20);
    CHECK(w.lead() == 0);
}

// 4x at 240 with a slow host: the shift never holds more frames back than the present queue has room for.
static void shift_leaves_queue_slots() {
    for (const int fixed : {4, 0}) {
        Pace p;
        std::vector<double> due;
        size_t most = 0;
        for (int i = 0; i < 2000; i++) {
            const double t = i * 1000.0 / 60;
            for (const FgShow& s : push(p, t, 1000.0 / 240, fixed, 12)) due.push_back(s.due_ms);
            due.erase(std::remove_if(due.begin(), due.end(), [&](double d) { return d <= t + 0.1; }), due.end());   // due now: on its way out
            if (i > 200) most = std::max(most, due.size());
        }
        if (most > 5) std::printf("  4x/240 fixed %d: %zu frames queued\n", fixed, most);
        CHECK(most <= 5);
    }
}

int main() {
    late_look_grows_the_lead();
    shift_leaves_queue_slots();
    lead_covers_the_host();
    lead_adds_no_delay_where_enough();
    host_time_is_the_95th_percentile();
    on_target_generates_nothing();
    half_rate();
    fill_only_missing();
    faster_than_target();
    fixed_multiples();
    steps_4x();
    due_follows_a_fast_game();
    rough_jitter();
    mode_switch();
    period_wobble();
    period_change();
    bad_period();
    gap_resets();
    need_hysteresis();
    if (!g_fail) std::printf("fg_pace: all checks passed\n");
    else std::printf("%d check(s) failed\n", g_fail);
    return g_fail != 0;
}
