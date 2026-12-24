// Frame generation's decisions (psp_fg_logic.h): sizes, the vsync limit, the loss window, what is sent with which value.
#include "psp_fg_logic.h"
#include <cstdio>

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_failed++; } } while (0)

int main() {
    int w, h;
    fg_scene_size(1920, 1088, 1920, 1088, &w, &h); CHECK(w == 1920 && h == 1088);
    fg_scene_size(1920, 1088, 960, 544, &w, &h); CHECK(w == 960 && h == 544);        // never above the picture in the window
    fg_scene_size(480, 272, 1920, 1088, &w, &h); CHECK(w == 480 && h == 272);        // never above the render target
    fg_scene_size(3840, 2176, 3840, 2176, &w, &h); CHECK(w * h <= 2560 * 1440 && w > 2500 && h > 1420);

    CHECK(fg_fixed_n(4, 1000.0 / 60, 0) == 4);         // vsync off
    CHECK(fg_fixed_n(4, 1000.0 / 60, 120) == 2);
    CHECK(fg_fixed_n(2, 1000.0 / 60, 60) == 1);
    CHECK(fg_fixed_n(2, 1000.0 / 59.9, 120) == 2);
    CHECK(fg_fixed_n(3, 1000.0 / 30, 144) == 3);
    CHECK(fg_fixed_n(2, 1000.0 / 60, 90) == 0);        // 90 at 2x: 60 real, filled up to 90 shown
    CHECK(fg_fixed_n(4, 1000.0 / 30, 60) == 2);        // 60 at 4x: 30 real, 60 shown
    CHECK(fg_fixed_n(2, 1000.0 / 60, 30) == 1);        // the game is faster than the limit

    CHECK(fg_real_cap(2, 90) == 60);                   // target / n rounded up to a multiple of 30
    CHECK(fg_real_cap(4, 60) == 30);
    CHECK(fg_real_cap(2, 60) == 30);
    CHECK(fg_real_cap(3, 120) == 60);
    CHECK(fg_real_cap(2, 120) == 60);
    CHECK(fg_real_cap(4, 240) == 60);
    CHECK(fg_real_cap(2, 175) == 90);
    CHECK(fg_real_cap(4, 30) == 30);                   // at least 30
    CHECK(fg_real_cap(0, 144) == 144 && fg_real_cap(1, 144) == 144);   // off / fill: the game draws as fast as it can

    {   // the limit changes its answer only after the new value has held for 30 real frames
        const double edge = 1.9 * 1000.0 / 60;         // 2x under 60: filled up below, 2 per real frame from here on
        FgFixed f;
        int changes = 0, last = f.update(2, edge * 0.95, 60);
        CHECK(last == 0);
        unsigned seed = 1;
        for (int i = 0; i < 3000; i++) {
            seed = seed * 1103515245u + 12345u;
            const double r = edge * (0.95 + 0.1 * ((seed >> 16) % 1001) / 1000.0);
            const int n = f.update(2, r, 60);
            changes += n != last;
            last = n;
        }
        CHECK(changes <= 1);
        f = FgFixed{};
        CHECK(f.update(2, edge * 0.8, 60) == 0);
        for (int i = 0; i < 29; i++) CHECK(f.update(2, edge * 1.2, 60) == 0);
        CHECK(f.update(2, edge * 0.8, 60) == 0);       // one frame back: the count starts again
        for (int i = 0; i < 29; i++) CHECK(f.update(2, edge * 1.2, 60) == 0);
        CHECK(f.update(2, edge * 1.2, 60) == 2);
        for (int i = 0; i < 29; i++) CHECK(f.update(2, edge * 0.8, 60) == 2);
        CHECK(f.update(2, edge * 0.8, 60) == 0);
        CHECK(f.update(4, edge * 0.8, 0) == 4);        // another mode or refresh rate counts at once
        CHECK(f.update(4, 0, 144) == 4);               // no frame time: keep
        FgFixed g;
        CHECK(g.update(2, 0, 60) == 2 && g.update(2, 1000.0 / 60, 60) == 1);   // the first measured frame counts at once
    }

    { FgHostBudget b; CHECK(b.left() == 100); }        // slow own work is never charged
    { FgHostBudget b; b.charge(40); CHECK(b.left() == 60); }
    { FgHostBudget b; b.charge(100.4); CHECK(b.left() == 0); }

    CHECK(fg_send(false, true, true, false, true) == FgSend::Frames);
    CHECK(fg_send(true, true, true, false, true) == FgSend::Nothing);    // a reply is late
    CHECK(fg_send(false, false, true, false, true) == FgSend::Nothing);  // the host still owes a value
    CHECK(fg_send(false, true, false, false, true) == FgSend::Both);
    CHECK(fg_send(false, true, false, false, false) == FgSend::Nothing);
    CHECK(fg_send(false, true, false, true, true) == FgSend::Unshown);   // a history-only batch is out already
    CHECK(fg_send(false, true, false, true, false) == FgSend::Unshown);
    {   // every reply is late in turn: never two history-only batches without a generating one between them
        bool fed = false, history = false;
        int unsignalled = 0, unshown = 0;
        for (int i = 0; i < 100; i++) {
            const FgSend s = fg_send(false, true, fed, history, true);
            const bool late = i % 2 == 0;
            if (s == FgSend::Both) {
                CHECK(++unsignalled == 1);
                history = true;
                if (late) { fed = false; continue; }   // the history reply is late: nothing more this frame
            }
            unsignalled = 0;
            history = false;
            unshown += s == FgSend::Unshown;
            fed = !late;
        }
        CHECK(unshown > 0);
    }
    { FgLosses l; CHECK(!l.add(0)); CHECK(!l.add(10000)); CHECK(l.add(59000)); }
    { FgLosses l; CHECK(!l.add(0)); CHECK(!l.add(10000)); CHECK(!l.add(61000)); CHECK(!l.add(75000)); CHECK(l.add(76000)); }

    {   // FgBackoff at 2x, `real` frames a second, each asking one generated frame, `share` of 10 shown
        auto run = [](FgBackoff& b, double& now, double seconds, int share, double real = 20) {
            const double dt = 1000.0 / real;
            int steps = 0;
            for (const double end = now + seconds * 1000; now < end; now += dt) {
                if (b.off(now)) continue;
                steps += b.add(now, dt, 10, share);
            }
            return steps;
        };
        { FgBackoff b; double now = 0; CHECK(run(b, now, 120, 10) == 0); }   // healthy
        { FgBackoff b; double now = 0; CHECK(run(b, now, 120, 5) == 0); }    // half is enough: no flapping on the line
        { FgBackoff b; double now = 0; CHECK(run(b, now, 2.9, 0) == 0); CHECK(run(b, now, 0.2, 0) == 1); }   // saturated: after 3 s
        {   // 30 s, then 60, 120, 240, 300, 300
            FgBackoff b;
            double now = 0;
            for (double want : {30.0, 60.0, 120.0, 240.0, 300.0, 300.0}) {
                double pause = 0;
                while (!b.add(now, 50, 10, 4, &pause)) now += 50;
                CHECK(pause == want * 1000);
                bool retry = false;
                CHECK(b.off(now + pause - 1, &retry) && !retry);
                CHECK(!b.off(now += pause, &retry) && retry);
                CHECK(!b.off(now, &retry) && !retry);
            }
            // a try that holds 30 s of wanted generation starts over; a shorter one does not
            CHECK(run(b, now, 20, 10) == 0 && b.pause == 300000);
            CHECK(run(b, now, 11, 10) == 0 && b.pause == 30000);
        }
        {   // time without wanted generation is not added: it neither counts nor resets
            FgBackoff b;
            for (int i = 0; i < 40; i++) CHECK(!b.add(i * 50, 50, 1, 0));
            double now = 500000;
            int frames = 0;
            while (!b.add(now += 50, 50, 1, 0)) frames++;
            CHECK(frames >= 18 && frames <= 20);
        }
        { FgBackoff b; CHECK(!b.add(0, 5000, 1, 0)); }   // a hitch counts as 250 ms
    }

    FgTimeline t;
    FgTimeline::Batch b = t.next(0);                   // history only: nothing is owed
    CHECK(b.src == 0 && b.release == 1 && t.owed == 0);
    b = t.next(1);
    CHECK(b.src == 1 && b.release == 2 && b.first_out == 3 && t.owed == 3);
    b = t.next(3);
    CHECK(b.src == 0 && b.release == 4 && b.first_out == 5 && t.owed == 7);
    b = t.next(0);
    CHECK(b.src == 1 && b.release == 8 && t.owed == 7);   // at most this one value above what the host signals
    b = t.next(1);
    CHECK(b.src == 0 && b.release == 9 && b.first_out == 10 && t.owed == 10);

    CHECK(!fg_past_due(100, 90));
    CHECK(!fg_past_due(100, 101));
    CHECK(fg_past_due(100, 105));
    // a signalled value that comes 300 ms late: no loss, nothing sent until it is there, then generation goes on
    for (double arrives : {300.0, 1e18}) {
        double lost_at = -1, resumed_at = -1;
        for (double t = 1000.0 / 60; t < 3000 && lost_at < 0; t += 1000.0 / 60) {
            const bool reached = t >= arrives;
            if (fg_owed_lost(reached, t)) lost_at = t;
            const FgSend send = fg_send(false, reached, false, false, true);
            CHECK(reached == (send != FgSend::Nothing));
            if (send != FgSend::Nothing && resumed_at < 0) resumed_at = t;
        }
        if (arrives == 300.0) CHECK(lost_at < 0 && resumed_at >= 300 && resumed_at < 320);
        else CHECK(resumed_at < 0 && lost_at > 2000 && lost_at < 2020);
    }

    std::printf(g_failed ? "fg_logic: %d check(s) failed\n" : "fg_logic: all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
