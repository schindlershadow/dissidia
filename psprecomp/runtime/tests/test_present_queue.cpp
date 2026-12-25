// The presenter thread's queue (src/vk/vkgl_present_queue.h), without a GPU: order kept, late frames skipped, a full
// queue waits at most its timeout, drop() empties it and returns while the presenter waits or works.
#include "vk/vkgl_present_queue.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

using namespace vkgl;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static void queue_one(PresentQueue& q, double due, int tag, double late = 1000, bool real = false) {
    PresentItem it;
    it.real = real;
    it.slot = q.acquire_slot(10000);
    CHECK(it.slot >= 0);
    it.due_ms = due; it.late_ms = late; it.w = tag;
    q.push(it);
}
static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main() {
    {   // order kept, each no earlier than due
        PresentQueue q;
        const double t0 = present_now_ms();
        for (int i = 0; i < 4; i++) queue_one(q, t0 + 200 * (i + 1), i);   // far apart: a busy host must not make the next one due
        PresentItem it;
        for (int i = 0; i < 4; i++) { CHECK(q.next(&it)); CHECK(it.w == i); CHECK(present_now_ms() >= it.due_ms - 0.01); q.done(it.slot, true); }
    }
    {   // a frame more than late_ms past due is skipped and its slot freed
        PresentQueue q;
        const double t0 = present_now_ms();
        queue_one(q, t0 - 20000, 1, 10000);   // wide margins: a loaded host delays this thread
        queue_one(q, t0, 2, 10000);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 2); q.done(it.slot, true);
        uint64_t shown, late, replaced, full;
        q.counts(&shown, &late, &replaced, &full);
        CHECK(shown == 1 && late == 1 && replaced == 0 && full == 0);
    }
    {   // newest wins: a frame whose successor is due already is skipped; the newest one never is for that reason
        PresentQueue q;
        const double t0 = present_now_ms();
        for (int i = 0; i < 4; i++) queue_one(q, t0 - 3 + i, i, 10000);
        PresentItem it;
        CHECK(q.next(&it)); CHECK(it.w == 3); q.done(it.slot, true);
        uint64_t shown, late, replaced, full;
        q.counts(&shown, &late, &replaced, &full);
        CHECK(shown == 1 && late == 0 && replaced == 3);
    }
    {   // 4 frames 1 ms apart, a slow consumer: order kept, the last one always shown
        PresentQueue q;
        const double t0 = present_now_ms();
        for (int i = 0; i < 4; i++) queue_one(q, t0 + 1 + i, i, 10000);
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
        queue_one(q, present_now_ms() - 5000, 5, 10000);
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
        CHECK(waited >= 99 && waited < 1000);
        // drop() empties it, also while the presenter sleeps towards a due time far away
        std::atomic<int> got{0};
        std::thread th([&] { PresentItem it; while (q.next(&it)) { got = it.w; q.done(it.slot, true); } });
        sleep_ms(20);
        const double b = present_now_ms();
        q.drop();
        CHECK(present_now_ms() - b < 1000);
        CHECK(got == 0);
        for (int i = 0; i < PresentQueue::kSlots; i++) CHECK(q.acquire_slot(0) >= 0);   // every slot free again
        q.stop();
        th.join();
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
        CHECK(q.acquire_slot(5000) == -1);
        q.drop();
        CHECK(q.dead());
        th.join();
    }
    {   // the producer and consumer together: order kept across many frames and drops
        PresentQueue q;
        std::vector<int> seen;
        std::thread th([&] { PresentItem it; while (q.next(&it)) { seen.push_back(it.w); q.done(it.slot, true); } });
        for (int i = 0; i < 3000; i++) { queue_one(q, present_now_ms(), i, 1e9); if (i % 97 == 0) q.drop(); }
        sleep_ms(50);
        q.stop();
        th.join();
        for (size_t i = 1; i < seen.size(); i++) CHECK(seen[i] > seen[i - 1]);
        CHECK(!seen.empty());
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
            it.due_ms = due; it.late_ms = 10000; it.real = real;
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

    std::puts("present queue: OK");
    return 0;
}
