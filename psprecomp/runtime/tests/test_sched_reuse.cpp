// The scheduler's thread slots and the guest stacks of deleted threads: used again once they run out, never before the thread has ended.
#include "../src/psp_scheduler.cpp"

std::atomic<bool> g_should_exit{false};
std::atomic<int> g_alive_threads{0};
void vfpu_init_context(recomp_context*) {}
static std::atomic<int> g_ran{0};
static std::atomic<bool> g_hold{false};
static void guest(uint8_t*, recomp_context*) { while (g_hold.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1)); ++g_ran; }
FuncPtr RECOMP_LOOKUP(uint32_t) { return guest; }

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool ended(int t) {
    for (int i = 0; i < 2000; i++) {
        { std::unique_lock<std::mutex> lk(g_sched_mutex); if (g_threads[t].status == DEAD) return true; }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

int main() {
    psp_scheduler_init();
    // 300 threads one after the other, each deleted when it is done
    for (int i = 0; i < 300; i++) {
        const int t = psp_thread_create("t", 0x08804000, 32, 0x0BFF0000, 0);
        CHECK(t >= 0);
        if (t < 0) break;
        CHECK(psp_thread_start(t) == 0);
        CHECK(ended(t));
        psp_thread_deleted(t, 0x0B000000 + uint32_t(i) * 0x1000, 0x1000);
    }
    CHECK(g_ran.load() == 300);
    uint32_t base = 0;
    CHECK(psp_thread_reuse_stack(0x800, &base) && base >= 0x0B000000);
    uint32_t second = 0;
    CHECK(psp_thread_reuse_stack(0x1000, &second) && second != base);
    CHECK(!psp_thread_reuse_stack(0x100000, &second));

    // a thread that still runs keeps its slot and its stack, deleted or not
    g_hold = true;
    const int live = psp_thread_create("live", 0x08804000, 32, 0x0BFF0000, 0);
    CHECK(live >= 0 && psp_thread_start(live) == 0);
    psp_thread_deleted(live, 0x0A000000, 0x200000);
    CHECK(!psp_thread_reuse_stack(0x200000, &base));
    int n = 0;
    for (int t; n < 100 && (t = psp_thread_create("x", 0x08804000, 32, 0x0BFF0000, 0)) >= 0; n++) CHECK(t != live);
    CHECK(n == MAX_THREADS - 1);
    g_hold = false;
    CHECK(ended(live));
    CHECK(psp_thread_reuse_stack(0x200000, &base) && base == 0x0A000000);
    CHECK(psp_thread_create("y", 0x08804000, 32, 0x0BFF0000, 0) == live);
    psp_scheduler_shutdown();
    std::printf(g_fail ? "test_sched_reuse: %d FAILURES\n" : "test_sched_reuse: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
