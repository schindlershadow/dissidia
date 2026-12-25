// The presenter thread's queue (src/vk/vkgl_present_queue.h), without a GPU: order kept, late frames skipped, a full
// queue waits at most its timeout, drop() empties it and returns while the presenter waits or works.
#include "vk/vkgl_present_queue.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <thread>
#include <vector>

using namespace vkgl;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

// The host may be busy and stall this thread anywhere for any time, so: no frame goes late unless the test means it to,
// and what depends on the time is checked against the time measured.
constexpr double kNever = 1e12;
static void queue_one(PresentQueue& q, double due, int tag, double late = kNever, bool real = false) {
    PresentItem it;
    it.real = real;
    it.slot = q.acquire_slot(10000);
    CHECK(it.slot >= 0);
    it.due_ms = due; it.late_ms = late; it.w = tag;
    q.push(it);
}
static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main() {
    {   // order kept, each no earlier than due; one is skipped only when the next was due (newest wins)
        PresentQueue q;
        const double t0 = present_now_ms();
        const auto due = [&](int i) { return t0 + 200 * (i + 1); };
        for (int i = 0; i < 4; i++) queue_one(q, due(i), i);
        PresentItem it;
        for (int last = -1; last < 3; last = it.w) {
            CHECK(q.next(&it));
            const double now = present_now_ms();
            CHECK(it.w > last);
            CHECK(now >= due(it.w) - 0.01);
            for (int skipped = last + 1; skipped < it.w; skipped++) CHECK(now >= due(skipped + 1));
            q.done(it.slot, true);
        }
    }
    {   // a frame more than late_ms past due is skipped and its slot freed
        PresentQueue q;
        const double t0 = present_now_ms();
        queue_one(q, t0 - 20000, 1, 10000);
        queue_one(q, t0, 2);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 2); q.done(it.slot, true);
        uint64_t shown, late, replaced, full;
        q.counts(&shown, &late, &replaced, &full);
        CHECK(shown == 1 && late == 1 && replaced == 0 && full == 0);
    }
    {   // newest wins: a frame whose successor is due already is skipped; the newest one never is for that reason
        PresentQueue q;
        const double t0 = present_now_ms();
        for (int i = 0; i < 4; i++) queue_one(q, t0 - 3 + i, i);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 3); q.done(it.slot, true);
        uint64_t shown, late, replaced, full;
        q.counts(&shown, &late, &replaced, &full);
        CHECK(shown == 1 && late == 0 && replaced == 3);
    }
    {   // and not before its successor is due, were that 1 ms away (on a clock of the test.s own)
        PresentQueue q;
        q.now_ms = [] { static double t = 1000; return t += 0.01; };   // creeps: a queue that waits still ends
        queue_one(q, 1000, 0);
        queue_one(q, 1001, 1);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 0); q.done(it.slot, true);
    }
    {   // 4 frames 1 ms apart, a slow consumer: order kept, the last one always shown
        PresentQueue q;
        const double t0 = present_now_ms();
        for (int i = 0; i < 4; i++) queue_one(q, t0 + 1 + i, i);
        std::vector<int> seen;
        std::atomic<int> last{-1};
        std::thread th([&] { PresentItem it; while (q.next(&it)) { seen.push_back(it.w); sleep_ms(5); last = it.w; q.done(it.slot, true); } });
        for (int i = 0; i < 10000 && last != 3; i++) sleep_ms(1);
        q.stop();
        th.join();
        CHECK(!seen.empty() && seen.back() == 3);
        for (size_t i = 1; i < seen.size(); i++) CHECK(seen[i] > seen[i - 1]);
    }
    {   // under one period late with nothing behind it: shown
        PresentQueue q;
        queue_one(q, present_now_ms() - 5000, 5);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 5); q.done(it.slot, true);
    }
    {   // full queue: waits its timeout and gives up; a freed slot ends the wait early
        PresentQueue q;
        const double t0 = present_now_ms();
        for (int i = 0; i < PresentQueue::kSlots; i++) queue_one(q, t0 + 60000, i);
        const double a = present_now_ms();
        CHECK(q.acquire_slot(100) == -1);
        const double waited = present_now_ms() - a;
        std::printf("full queue waited %.1f ms\n", waited);
        CHECK(waited >= 99 && present_now_ms() < t0 + 60000);   // gave up, long before a slot came free
        // drop() empties it, also while the presenter sleeps towards a due time far away
        std::atomic<int> got{0};
        std::thread th([&] { PresentItem it; while (q.next(&it)) { got = it.w; q.done(it.slot, true); } });
        sleep_ms(20);
        q.drop();
        CHECK(present_now_ms() < t0 + 60000);   // did not wait for the due time
        CHECK(got == 0);
        for (int i = 0; i < PresentQueue::kSlots; i++) CHECK(q.acquire_slot(0) >= 0);   // every slot free again
        q.stop();
        th.join();
    }
    {   // a slot not taken for a while is idle; one in use never is
        PresentQueue q;
        const double t0 = present_now_ms();
        const int a = q.acquire_slot(0);
        CHECK(a == 0 && !q.idle(a, 0) && !q.idle(1, 1e12));
        CHECK(q.idle(1, 20));
        q.done(a, true);
        CHECK(!q.idle(a, 1000) || present_now_ms() - t0 > 1000);
        sleep_ms(30);
        CHECK(q.idle(a, 20));
    }
    {   // drop() waits for the frame in hand, which sees that it was dropped
        PresentQueue q;
        queue_one(q, present_now_ms(), 7);
        std::atomic<bool> in_hand{false}, finished{false};
        std::thread th([&] {
            PresentItem it;
            CHECK(q.next(&it));
            CHECK(!q.dropped());
            in_hand = true;
            while (!q.dropped()) sleep_ms(1);   // like the acquire loop
            sleep_ms(10);
            finished = true;
            q.done(it.slot, false);
            CHECK(!q.next(&it));
        });
        while (!in_hand) sleep_ms(1);
        q.drop();
        CHECK(finished);
        q.stop();
        th.join();
    }
    {   // a failed presenter blocks nobody
        PresentQueue q;
        for (int i = 0; i < PresentQueue::kSlots; i++) queue_one(q, present_now_ms() + 60000, i);
        std::thread th([&] { sleep_ms(20); q.fail(); });
        const double a = present_now_ms();
        CHECK(q.acquire_slot(60000) == -1);
        CHECK(present_now_ms() - a < 60000);   // woken by fail(), not by the timeout
        q.drop();
        CHECK(q.dead());
        th.join();
    }
    {   // the producer and consumer together: order kept across many frames and drops
        PresentQueue q;
        std::vector<int> seen;
        std::atomic<int> last{-1};
        std::thread th([&] { PresentItem it; while (q.next(&it)) { seen.push_back(it.w); last = it.w; q.done(it.slot, true); } });
        for (int i = 0; i < 3000; i++) { queue_one(q, present_now_ms(), i); if (i % 97 == 0) q.drop(); }
        while (last != 2999) sleep_ms(1);   // the newest is never skipped (a hang here: ctest's timeout)
        q.stop();
        th.join();
        for (size_t i = 1; i < seen.size(); i++) CHECK(seen[i] > seen[i - 1]);
        CHECK(!seen.empty() && seen.back() == 2999);
    }
    {   // queued out of order (a generated frame the host finished after a later real frame was queued): shown in due order
        PresentQueue q;
        const double t0 = present_now_ms();
        queue_one(q, t0 + 400, 2, 10000, true);
        queue_one(q, t0 + 200, 1);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 1); q.done(it.slot, true);
        CHECK(q.next(&it)); CHECK(it.w == 2); q.done(it.slot, true);
    }
    {   // a generated frame queued after the later real frame it leads up to was shown: skipped, the picture never steps back
        PresentQueue q;
        const double t0 = present_now_ms();
        queue_one(q, t0 - 2, 1, kNever, true);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 1); q.done(it.slot, true);
        queue_one(q, t0 - 6, 2);
        queue_one(q, t0, 3);
        CHECK(q.next(&it)); CHECK(it.w == 3); q.done(it.slot, true);
        uint64_t shown, late, replaced, full;
        q.counts(&shown, &late, &replaced, &full);
        CHECK(shown == 2 && late == 1);
    }
    // grid due times
    CHECK(present_grid_due(1000, 0, 1005, 10) == 1005);      // first frame: the next boundary
    CHECK(present_grid_due(1001, 1005, 1010, 10) == 1015);   // on time: one period after the last
    CHECK(present_grid_due(1016, 1005, 1020, 10) == 1020);   // late: the grid again
    CHECK(present_grid_due(1000, 1015, 1010, 10) == 1010);   // too far ahead: the grid again
    CHECK(present_grid_due(1000, 900, 0, 0) == 1000);        // no display grid: due now
    {   // the game's own frames that never reach the screen are counted: late, replaced, dropped, no slot; generated ones not
        PresentQueue q;
        const double t0 = present_now_ms();
        auto put = [&](double due, bool real) {
            PresentItem it;
            it.slot = q.acquire_slot(10000, real);
            it.due_ms = due; it.late_ms = due < t0 - 10000 ? 10000 : kNever; it.real = real;
            q.push(it);
        };
        uint64_t shown, late, replaced, full, lost;
        PresentItem it;
        put(t0 - 20000, true);     // late, but the game's own: shown all the same
        put(t0 - 2, true);         // its successors are due too: shown all the same
        put(t0 - 1, false);        // replaced by the next, generated
        put(t0, true);             // shown
        for (int i = 0; i < 3; i++) { CHECK(q.next(&it)); CHECK(it.real); q.done(it.slot, true); }
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(shown == 3 && replaced == 1 && late == 0 && lost == 0);
        put(t0 + 60000, true); put(t0 + 60001, false);
        q.drop();
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(lost == 1);
        put(t0, true);
        CHECK(q.next(&it)); q.done(it.slot, false);   // taken, then not shown (dropped during the acquire, stale swapchain)
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(lost == 2);
        for (int i = 0; i < PresentQueue::kSlots; i++) put(t0 + 60000 + i, false);
        CHECK(q.acquire_slot(1, true) == -1 && q.acquire_slot(1) == -1);
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(lost == 3);
    }

    {   // a drop (cut, rollback, a HUD the layer cannot hold) takes the generated frames only: the game's own stay queued
        PresentQueue q;
        const double t0 = present_now_ms();
        queue_one(q, t0 + 15, 1);
        queue_one(q, t0 + 30, 2, kNever, true);
        q.drop_generated();
        CHECK(!q.drained());   // (and next() below would wait for ever)
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 2); q.done(it.slot, true);
        uint64_t shown, late, replaced, full, lost;
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(shown == 1 && lost == 0 && q.drained());
    }
    {   // drop() (the presenter has to be idle) returns with them shown
        PresentQueue q;
        const double t0 = present_now_ms();
        queue_one(q, t0 + 15, 1);
        queue_one(q, t0 + 30, 2, kNever, true);
        std::vector<int> seen;
        std::thread th([&] { PresentItem it; while (q.next(&it)) { seen.push_back(it.w); q.done(it.slot, true); } });
        q.drop();
        uint64_t shown, late, replaced, full, lost;
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(shown == 1 && lost == 0 && q.drained());
        q.stop();
        th.join();
        CHECK(seen.size() == 1 && seen[0] == 2);
    }
    {   // ... and the picture that follows it directly waits a refresh from then, or it would replace it before it is seen
        PresentQueue q;
        queue_one(q, present_now_ms() + 15, 1, kNever, true);
        std::atomic<double> at{0};
        std::thread th([&] { PresentItem it; while (q.next(&it)) { at = present_now_ms(); q.done(it.slot, true); } });
        q.drop(40);
        CHECK(at > 0 && present_now_ms() - at >= 39);
        q.stop();
        th.join();
    }
    {   // a presenter that shows nothing: drop() gives the game's own up after 500 ms and counts them
        PresentQueue q;
        queue_one(q, present_now_ms() + 60000, 1, kNever, true);
        const double a = present_now_ms();
        q.drop();
        CHECK(present_now_ms() - a >= 499 && present_now_ms() - a < 60000);
        uint64_t shown, late, replaced, full, lost;
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(lost == 1 && q.drained());
    }
    {   // discard() (a stale swapchain shows nothing any more): no waiting, everything goes and is counted
        PresentQueue q;
        queue_one(q, present_now_ms() + 60000, 1, kNever, true);
        const double a = present_now_ms();
        q.discard();
        CHECK(present_now_ms() - a < 400 && q.drained());
        uint64_t shown, late, replaced, full, lost;
        q.counts(&shown, &late, &replaced, &full, &lost);
        CHECK(lost == 1);
    }
    {   // drained only once the last frame is on screen, not merely past its due time
        PresentQueue q;
        CHECK(q.drained());
        queue_one(q, present_now_ms() - 1, 1, kNever, true);
        CHECK(!q.drained());   // due, not taken yet
        PresentItem it;
        CHECK(q.next(&it)); CHECK(!q.drained());   // on its way
        q.done(it.slot, true); CHECK(q.drained());
    }

    {   // a presenter slower than the game: the queue only grows while frames are added; once that stops, every frame of the
        // game's own reaches the screen
        PresentQueue q;
        std::atomic<int> shown{0};
        std::thread presenter([&] {
            PresentItem it;
            while (q.next(&it)) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); shown++; q.done(it.slot, true); }
        });
        int added = 0;
        for (; added < 8; added++) queue_one(q, present_now_ms(), added, kNever, true);
        CHECK(!q.drained());
        CHECK(!q.wait_drained(1));
        CHECK(q.wait_drained(60000));
        CHECK(q.drained() && shown == added);
        uint64_t sh, late, replaced, full, lost;
        q.counts(&sh, &late, &replaced, &full, &lost);
        CHECK(lost == 0);
        q.stop();
        presenter.join();
    }
    {   // present_hold: a free runner is held to the period, a slower one never waits, a late frame is made up
        double next = 0, now = 1000;
        for (int i = 0; i < 100; i++) now = std::max(now, present_hold(&next, now, 10));
        CHECK(now >= 1000 + 980 && now <= 1000 + 1000);
        next = 0; now = 1000;
        for (int i = 0; i < 10; i++, now += 25) CHECK(present_hold(&next, now, 10) <= now);
        next = 0; now = 1000; present_hold(&next, now, 10); present_hold(&next, now + 10, 10);
        CHECK(present_hold(&next, now + 28, 10) <= now + 28);   // 8 ms late
        CHECK(present_hold(&next, now + 30, 10) <= now + 30);   // the next one on time does not wait
    }

    std::puts("present queue: OK");
    return 0;
}
