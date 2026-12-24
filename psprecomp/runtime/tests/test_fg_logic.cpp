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

    { FgHostBudget b; CHECK(b.left() == 100 && b.can_schedule()); }   // slow own work is never charged
    { FgHostBudget b; b.charge(40); CHECK(b.left() == 60 && b.can_schedule()); }
    { FgHostBudget b; b.charge(60); CHECK(b.left() == 40 && !b.can_schedule()); }   // slow first schedule: no second one
    { FgHostBudget b; b.charge(100.4); CHECK(b.left() == 0 && !b.can_schedule()); }   // hung: 100 ms and nothing more
    {   // every history reply takes 60 ms: one wait per 500 ms, and a hold between any two n = 0 batches
        FgHold hold;
        int waits = 0, generated = 0;
        double last = -1e18;
        for (double now = 0; now < 3000; now += 16.7) {
            if (!hold.ok(now)) continue;
            FgHostBudget b;
            b.charge(60);
            CHECK(now - last >= 500);
            last = now;
            waits++;
            if (b.can_schedule()) generated++;
            else hold.start(now);
        }
        CHECK(waits >= 5 && waits <= 6 && !generated);
        CHECK(hold.ok(last + 500));
        FgHostBudget fast;   // the host is quick again after the hold
        fast.charge(1);
        CHECK(fast.can_schedule());
    }
    { FgLosses l; CHECK(!l.add(0)); CHECK(!l.add(10000)); CHECK(l.add(59000)); }
    { FgLosses l; CHECK(!l.add(0)); CHECK(!l.add(10000)); CHECK(!l.add(61000)); CHECK(!l.add(75000)); CHECK(l.add(76000)); }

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
    std::printf(g_failed ? "fg_logic: %d check(s) failed\n" : "fg_logic: all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
