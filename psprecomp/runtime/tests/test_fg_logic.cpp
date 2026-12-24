// Frame generation's decisions (psp_fg_logic.h): sizes, the vsync limit, the loss window, what is sent with which value.
#include "psp_fg_logic.h"
#include <cstdio>
#include <utility>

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

    {   // FgBackoff
        struct Rig {
            FgBackoff b;
            double now = 1000, due = 0;
            // `seconds` of real frames at `real` fps; `shown` fps reach the screen; `want` generated frames wanted of each.
            // Returns how often it stepped back.
            int run(double seconds, double real, double shown, double want, double target, double off_fps) {
                int steps = 0;
                for (const double end = now + seconds * 1000; now < end;) {
                    if (b.off(now)) { now += 100; continue; }
                    b.seen(now);
                    if (b.base <= 0) { b.measure(1000.0 / off_fps); now += 1000.0 / off_fps; continue; }
                    due += shown / real - 1;
                    const int n = int(due + 1e-9);
                    due -= n;
                    now += 1000.0 / real;
                    steps += b.add(now, 1000.0 / real, want, n, target);
                }
                return steps;
            }
        };
        {   // the baseline: 0.5 s to settle, then 2 s of real frames
            FgBackoff b;
            int n = 0;
            while (!b.measure(20)) n++;
            CHECK(n >= 123 && n <= 126 && std::fabs(b.base - 50) < 0.5);
        }
        // Steam Deck, heavy fight on auto clocks (task-11-deck-report.md): every row is worse than Off
        for (const auto& r : {std::pair{22.0, 53.0}, {20.0, 40.0}}) { Rig g; CHECK(g.run(6, r.first, r.second, (60 - r.first) / r.first, 60, 58) == 1); }   // Fill 60
        { Rig g; CHECK(g.run(6, 20, 40, 1, 60, 58) == 1); }                                                                                     // 2x 60
        for (const auto& r : {std::pair{27.0, 64.0}, {27.0, 62.0}}) { Rig g; CHECK(g.run(6, r.first, r.second, (90 - r.first) / r.first, 90, 65.4) == 1); }  // Fill 90
        for (const auto& r : {std::pair{23.0, 47.0}, {23.0, 46.0}}) { Rig g; CHECK(g.run(6, r.first, r.second, 1, 90, 67.9) == 1); }             // 2x 90
        // clock forced high: Fill 41 / 81 against 60 helps and stays; 2x 30 / 60 against 57 at 60 too; 2x against 60 at 90 does not
        { Rig g; CHECK(g.run(120, 41, 81, 49.0 / 41, 90, 60) == 0); }
        { Rig g; CHECK(g.run(120, 30, 60, 1, 60, 57) == 0); }
        { Rig g; CHECK(g.run(6, 30, 60, 1, 90, 60) == 1); }
        { Rig g; CHECK(g.run(6, 36, 73, 1, 90, 89) == 1); }     // light load, 2x shows less than Off
        { Rig g; CHECK(g.run(60, 30, 60, 1, 60, 40) == 0); }    // 2x picked where the game reaches 40 of 60: 60 shown is 1.5 x
        { Rig g; CHECK(g.run(60, 60, 120, 1, 120, 120) == 0); }  // healthy at the target
        { Rig g; CHECK(g.run(6, 50, 60, 10.0 / 50, 60, 45) == 0); }   // better than Off
        { Rig g; CHECK(g.run(6, 20, 30, 1, 60, 20) == 0); }               // 1.5 x Off with half of the wanted frames: on
        { Rig g; CHECK(g.run(6, 20, 29, 1, 60, 20) == 1); }               // 1.45 x Off, but under half of them
        {   // 30 s, then 60, 120, 240, 300, 300, a new baseline each time
            Rig g;
            for (double want : {30.0, 60.0, 120.0, 240.0, 300.0, 300.0}) {
                while (g.run(0.02, 20, 20, 1, 60, 20) == 0) {}
                CHECK(std::fabs(g.b.until - g.now - want * 1000) < 1);
                bool retry = false;
                CHECK(g.b.off(g.b.until - 1, &retry) && !retry);
                CHECK(!g.b.off(g.now = g.b.until, &retry) && retry && g.b.base == 0);
                CHECK(!g.b.off(g.now, &retry) && !retry);
            }
            // 30 s of generation that holds start over at 30 s
            CHECK(g.run(20, 30, 60, 1, 60, 40) == 0 && g.b.pause == 300000);
            CHECK(g.run(20, 30, 60, 1, 60, 40) == 0 && g.b.pause == 30000);
        }
        {   // a heavier scene: the old baseline would fail it, a new one does not, and there is no step back
            Rig g;
            CHECK(g.run(12, 30, 60, 1, 60, 58) == 0);
            CHECK(g.run(30, 20, 40, 1, 60, 25) == 0 && std::fabs(g.b.base - 25) < 0.5);
        }
        {   // the same drop with Off as fast as before: generation's own doing, so it steps back after the new baseline
            Rig g;
            CHECK(g.run(12, 30, 60, 1, 60, 58) == 0);
            CHECK(g.run(12, 20, 40, 1, 60, 58) == 1);
        }
        {   // a lighter scene: asked again, and 2x no longer pays against it
            Rig g;
            CHECK(g.run(12, 30, 60, 1, 90, 40) == 0);
            CHECK(g.run(12, 45, 90, 1, 90, 88) == 0);   // still at the target
            Rig h;
            CHECK(h.run(12, 20, 40, 1, 90, 30) == 0);
            CHECK(h.run(12, 30, 60, 1, 90, 88) == 1);
        }
        {   // no wanted generation: nothing is counted or reset; after 10 s of it the baseline is measured again
            Rig g;
            CHECK(g.run(6, 30, 60, 1, 60, 58) == 0 && g.b.base > 0);
            const double base = g.b.base, ms = g.b.ms;
            g.b.seen(g.now += 9000);
            CHECK(g.b.base == base && g.b.ms == ms);
            g.b.seen(g.now += 11000);
            CHECK(g.b.base == 0 && g.b.pause == 30000);
        }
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
