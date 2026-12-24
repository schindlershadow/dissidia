// Frame generation pacing (psp_fg_pace.h): which frames are shown and when.
#include "psp_fg_pace.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)

static constexpr int kSettle = 10;   // the first real frames: the rate is not known yet

static std::vector<FgShow> push(FgPace& p, double t, double period) {
    FgShow out[64];
    const int n = p.push(t, period, out, 64);
    return std::vector<FgShow>(out, out + n);
}

static void on_target_generates_nothing() {
    for (const double jitter : {0.0, 1.0}) {
        FgPace p;
        unsigned seed = 1;
        int gen = 0;
        for (int i = 0; i < 1000; i++) {
            seed = seed * 1103515245u + 12345u;
            const double j = jitter * (double((seed >> 16) % 2001) / 1000.0 - 1.0);
            const auto v = push(p, i * 1000.0 / 120 + j, 1000.0 / 120);
            CHECK(v.size() == 1 && v[0].kind == FgShow::Cur);
            for (const FgShow& s : v) gen += s.kind == FgShow::Gen;
        }
        CHECK(gen == 0);
        // the same with the worst case, one frame early and the next late
        for (int i = 1000; i < 2000; i++) {
            const auto v = push(p, i * 1000.0 / 120 + jitter * (i & 1 ? 1 : -1), 1000.0 / 120);
            CHECK(v.size() == 1 && v[0].kind == FgShow::Cur);
        }
    }
}

static void half_rate() {
    FgPace p;
    for (int i = 0; i < 300; i++) {
        const auto v = push(p, i * 1000.0 / 60, 1000.0 / 120);
        if (i < kSettle) continue;
        CHECK(v.size() == 2);
        if (v.size() != 2) return;
        CHECK(v[0].kind == FgShow::Gen && std::fabs(v[0].t - 0.5f) < 0.01f);
        CHECK(v[1].kind == FgShow::Cur);
    }
}

static void uneven() {
    FgPace p;
    int shows = 0;
    for (int i = 0; i < 70 * 11; i++) {
        const auto v = push(p, i * 1000.0 / 70, 1000.0 / 120);
        float last = -1;
        for (const FgShow& s : v) {
            CHECK(s.t > last);
            last = s.t;
            if (s.kind == FgShow::Gen) CHECK(s.t > 0 && s.t < 1);
        }
        if (i >= 70) shows += int(v.size());
        if (i >= 70 && i % 70 == 69) { CHECK(shows >= 119 && shows <= 121); shows = 0; }
    }
}

static void steps_4x() {
    FgPace p;
    for (int i = 0; i < 100; i++) {
        const auto v = push(p, i * 1000.0 / 30, 1000.0 / 120);
        if (i < kSettle) continue;
        CHECK(v.size() == 4);
        if (v.size() != 4) return;
        for (int k = 0; k < 3; k++) CHECK(v[k].kind == FgShow::Gen && std::fabs(v[k].t - 0.25f * (k + 1)) < 0.01f);
        CHECK(v[3].kind == FgShow::Cur);
    }
}

static void due_is_even() {
    for (const double fps : {30.0, 60.0, 70.0}) {
        FgPace p;
        double last = -1;
        for (int i = 0; i < 300; i++) {
            const auto v = push(p, i * 1000.0 / fps, 1000.0 / 120);
            for (const FgShow& s : v) {
                if (i >= kSettle) {
                    CHECK(std::fabs(s.due_ms - last - 1000.0 / 120) < 1.0);
                    CHECK(s.due_ms >= i * 1000.0 / fps - 1000.0 / 120);   // never due long before it was made
                }
                last = s.due_ms;
            }
        }
    }
}

static void gap_resets() {
    FgPace p;
    for (int i = 0; i < 20; i++) push(p, i * 1000.0 / 60, 1000.0 / 120);
    const auto v = push(p, 19 * 1000.0 / 60 + 150, 1000.0 / 120);
    CHECK(v.size() == 1 && v[0].kind == FgShow::Cur);
    p.reset();
    const auto w = push(p, 10000, 1000.0 / 120);
    CHECK(w.size() == 1 && w[0].kind == FgShow::Cur);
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
    CHECK(run(119, 3000));    // back at 119: not off before 3 s
    CHECK(!run(119, 20));     // off after 3 s
    CHECK(run(60, 600));
    n.reset();
    CHECK(!run(120, 10));
}

int main() {
    on_target_generates_nothing();
    half_rate();
    uneven();
    steps_4x();
    due_is_even();
    gap_resets();
    need_hysteresis();
    if (!g_fail) std::printf("fg_pace: all checks passed\n");
    return g_fail != 0;
}
