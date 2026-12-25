// Frame generation's decisions (psp_fg_logic.h): sizes, the vsync limit, the loss window, what is sent with which value.
#include "psp_fg_logic.h"
#include "psp_vblank_late.h"
#include <vector>
#include <cstdio>

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_failed++; } } while (0)

int main() {
    int w, h;
    fg_scene_size(1920, 1088, 1920, 1088, &w, &h); CHECK(w == 1920 && h == 1088);
    fg_scene_size(1920, 1088, 960, 544, &w, &h); CHECK(w == 960 && h == 544);        // never above the picture in the window
    fg_scene_size(480, 272, 1920, 1088, &w, &h); CHECK(w == 480 && h == 272);        // never above the render target
    fg_scene_size(3840, 2176, 3840, 2176, &w, &h); CHECK(w * h <= 2560 * 1440 && w > 2500 && h > 1420);

    CHECK(fg_screen_limited(true, "FIFO") && fg_screen_limited(true, "MAILBOX"));
    CHECK(fg_screen_limited(false, "MAILBOX"));        // gamescope with vsync off: the frames above the refresh rate are dropped
    CHECK(!fg_screen_limited(false, "IMMEDIATE") && !fg_screen_limited(false, "?"));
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

    {   // pending generated frames: taken as the host finishes them, given up once past due, gone with the host or the size
        std::vector<int> shown;
        uint64_t done = 0;   // the timeline
        FgHostTime ht;
        FgPending p;
        ht.first(false, false, false, 0, 0, 0);   // the cold batch
        auto batch = [&] { p = FgPending{}; p.b = {0, 1, 2}; p.gens = 3; p.arrived = 0; p.due[0] = 10; p.due[1] = 15; p.due[2] = 20; shown.clear(); };
        auto take = [&](double now) { return fg_collect(p, ht, now, [&](uint64_t v) { return v <= done; }, [&](int k) { shown.push_back(k); return true; }); };
        batch(); done = 1;
        CHECK(take(1) == 0 && shown.empty() && p.next == 0 && p.unready);
        done = 3;   // two finished, long before they are due
        CHECK(take(4) == 0 && shown == (std::vector<int>{0, 1}) && p.next == 2 && !p.empty());
        CHECK(ht.lead() > 0);
        CHECK(take(30) == 1 && shown.size() == 2 && p.empty());   // the third never came: late
        batch(); done = 0;
        CHECK(take(13) == 1 && p.next == 1);   // the first past due, the others still have time
        batch(); done = 4;
        CHECK(take(100) == 3 && shown.empty() && p.empty());   // all late
        batch(); done = 0; p.slack[0] = 4;
        CHECK(take(13) == 0 && p.next == 0);   // past due, but not yet half way to the next one
        done = 2;
        CHECK(take(15) == 0 && p.next == 1);
        batch(); done = 2; p.slack[0] = 4;   // first looked at after its due time: not known to be late, the lead stays
        double lead = ht.lead();
        CHECK(take(13) == 0 && p.next == 1 && ht.lead() == lead);
        batch(); done = 0;   // given up unfinished: the host takes at least until now, which the schedule is told at once
        CHECK(take(30) == 3 && ht.floor() > 13 - 1e-9);
        batch(); done = 1; p.slack[0] = 4;   // seen unfinished, then finished after its due time: late, the lead grows
        take(9);
        lead = ht.lead();
        done = 2;
        CHECK(take(13) == 0 && p.next == 1 && ht.lead() > lead);
        batch(); done = 2;
        CHECK(take(1) == 0 && p.next == 1);
        p = FgPending{};   // host lost, resize, cut, quit: with two still pending
        done = 4;
        CHECK(take(1) == 0 && shown.size() == 1 && p.empty());
        batch(); done = 4;   // one that cannot be taken over is dropped, the rest follow
        CHECK(fg_collect(p, ht, 1, [&](uint64_t) { return true; }, [&](int k) { return k != 1; }) == 1 && p.empty());
    }
    // The vertical sync wait (psp_vblank_late.h), not frame generation's own
    for (int hz : {60, 90, 120})
        for (bool fg : {false, true}) CHECK(psp_vblank_late_fraction(nullptr, true, hz, fg) == 1.0);   // a clock-paced fight, Off or FG
    CHECK(psp_vblank_late_fraction(nullptr, false, 90, false) == 0.5 && psp_vblank_late_fraction("", false, 120, false) == 0.5);   // menu, pause, a fight not clock-paced
    CHECK(psp_vblank_late_fraction(nullptr, false, 60, false) == 0 && psp_vblank_late_fraction(nullptr, false, 60, true) == 0.5);
    CHECK(psp_vblank_late_fraction("0.3", true, 90, false) == 0.3 && psp_vblank_late_fraction("0.3", false, 90, false) == 0.3);
    CHECK(psp_vblank_late_fraction("0", true, 90, false) == 0 && psp_vblank_late_fraction("0", false, 90, true) == 0);
    // why a host did not come up
    CHECK(fg_glibc_old("2.31") && fg_glibc_old("2.34") && !fg_glibc_old("2.35") && !fg_glibc_old("2.39") && !fg_glibc_old("3.0") && !fg_glibc_old(nullptr));
    const std::string silent = "the frame generation host does not answer";
    CHECK(fg_start_fail(false, true, false, silent, "2.31") == FgFail::Damaged);
    CHECK(fg_start_fail(true, false, false, "cannot start /x/y: No such file or directory", nullptr) == FgFail::Missing);
    // a downloaded host that is gone: the files fail their check too
    CHECK(fg_start_fail(false, false, true, "cannot start /x/y: No such file or directory", "2.39") == FgFail::Removed);
    CHECK(fg_start_fail(true, true, false, silent, "2.31") == FgFail::TooOld);
    CHECK(fg_start_fail(true, true, false, silent, "2.39") == FgFail::NoStart);
    CHECK(fg_start_fail(true, true, false, "cannot start /x/y: Permission denied", nullptr) == FgFail::NoStart);
    CHECK(fg_start_fail(true, true, false, "the host speaks protocol 2 with 8 byte requests, not protocol 3", nullptr) == FgFail::WrongVersion);
    CHECK(fg_start_fail(true, true, false, "the host does not see the game's GPU", "2.31") == FgFail::Refused);
    // every message: two short lines, the first ends the Result row's part at ':', no path
    for (const FgFail f : {FgFail::Damaged, FgFail::Missing, FgFail::TooOld, FgFail::NoStart, FgFail::WrongVersion, FgFail::Refused, FgFail::Stopped, FgFail::Removed, FgFail::Queue, FgFail(99)}) {
        const std::string t = f == FgFail(99) ? fg_refused_text(5120, 1440) : fg_fail_text("MAKO FG", f, "psprecomp-fg-mako.exe");
        const size_t nl = t.find('\n');
        CHECK(nl != std::string::npos && t.find('\n', nl + 1) == std::string::npos);
        CHECK(nl <= 100 && t.size() - nl - 1 <= 100);
        CHECK(t.find(':') < nl && t.find('/') == std::string::npos);
    }
    CHECK(fg_fail_text("MAKO FG", FgFail::Missing, "a.exe") == "MAKO FG could not start: a.exe is missing, so it is off.\nInstall the game again, then pick it again in Settings.");

    std::printf(g_failed ? "fg_logic: %d check(s) failed\n" : "fg_logic: all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
