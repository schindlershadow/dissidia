// The kernel object tables (event flags, semaphores, mutexes, threads, UIDs, guest stacks) with guest threads that really run at
// the same time, and a delete while another thread waits on the object. Run it under -fsanitize=thread after a change here.
#include "../src/hle/psp_hle_kernel_eventflag.cpp"
#include "../src/hle/psp_hle_kernel_sema.cpp"
#include "../src/hle/psp_hle_kernel_mutex.cpp"
#include "../src/hle/psp_hle_kernel_thread.cpp"

#include <atomic>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/mman.h>

// ---- what the four files need from the rest of the runtime ----
thread_local uint32_t g_last_func_addr = 0;
std::atomic<uint64_t> g_vclock_us{0};
bool g_vclock_on = false;
std::atomic<int64_t> g_clock_skew_us{0};
std::atomic<bool> g_should_exit{false};
static std::map<std::string, HleFunc> g_fn;
static thread_local PspThread t_self;
static std::atomic<int> g_next_thid{1};
void psp_hle_register(const char* n, HleFunc f) { g_fn[n] = f; }
void sched_yield_point() {}
FuncPtr RECOMP_LOOKUP(uint32_t) { return nullptr; }
void psp_adhoc_pump(uint8_t*, recomp_context*) {}
bool psp_adhoc_connected() { return false; }
PspThread* psp_get_thread(int) { return nullptr; }
PspThread* psp_get_current_thread() { return &t_self; }
int psp_thread_create(const char*, uint32_t, int, uint32_t, uint32_t) { return g_next_thid++; }
int psp_thread_start(int) { return 0; }
void psp_thread_deleted(int, uint32_t, uint32_t) {}
bool psp_thread_reuse_stack(uint32_t, uint32_t*) { return false; }
int psp_thread_wakeup(int) { return 0; }
int psp_thread_wait_end(int, int) { return 0; }
int psp_thread_sleep_current() { return 0; }
void psp_thread_note_wait(const char*) {}
void psp_thread_clear_wait() {}
uint32_t psp_kmem_host_top() { return 0; }
uint32_t psp_get_boot_module_gp() { return 0; }
uint32_t psp_alloc_kernel_memory(uint32_t) { return 0x08900000; }
uint32_t psp_kernel_compiled_sdk_version() { return 0; }
void psp_sleep_until(std::chrono::steady_clock::time_point) {}
const PspGameModule* psp_game_module() { return nullptr; }

static std::atomic<int> g_fail{0};
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
static uint8_t* R;
static const uint32_t NAME = 0x09000000;

static int32_t call(const char* n, int32_t a0 = 0, int32_t a1 = 0, int32_t a2 = 0, int32_t a3 = 0, int32_t a4 = 0) {
    static thread_local recomp_context c;
    c.r[4] = a0; c.r[5] = a1; c.r[6] = a2; c.r[7] = a3; c.r[8] = a4;
    g_fn.find(n)->second(R, &c);
    return c.r[2];
}
template <class F> static double seconds(F f) {
    const auto t = std::chrono::steady_clock::now(); f();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}

int main() {
    R = static_cast<uint8_t*>(mmap(nullptr, PSP_MEM_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    if (R == MAP_FAILED) return 2;
    std::strcpy(reinterpret_cast<char*>(R + psp_off(NAME)), "obj");
    psp_hle_register_kernel_eventflag();
    psp_hle_register_kernel_sema();
    psp_hle_register_kernel_mutex();
    psp_hle_register_kernel_thread();
    t_self.id = 1;

    // --- an object deleted while a thread waits on it: the waiter returns at once, with the PSP's "deleted" error ---
    {
        const int ef = call("sceKernelCreateEventFlag", NAME, 0, 0);
        const int mx = call("sceKernelCreateMutex", NAME, 0, 0);
        CHECK(call("sceKernelLockMutex", mx, 1) == SCE_OK);
        int32_t r1 = 0, r2 = 0; double s1 = 0, s2 = 0;
        std::thread w1([&] { t_self.id = 2; s1 = seconds([&] { r1 = call("sceKernelWaitEventFlag", ef, 1, PSP_EVENT_WAITOR); }); });
        std::thread w2([&] { t_self.id = 3; s2 = seconds([&] { r2 = call("sceKernelLockMutex", mx, 1); }); });
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        call("sceKernelDeleteEventFlag", ef);
        call("sceKernelDeleteMutex", mx);
        w1.join(); w2.join();
        CHECK(r1 == SCE_KERNEL_ERROR_WAIT_DELETE && s1 < 3.0);
        CHECK(r2 == SCE_KERNEL_ERROR_WAIT_DELETE && s2 < 3.0);
        CHECK(call("sceKernelSetEventFlag", ef, 1) == SCE_KERNEL_ERROR_EVF_NOT_FOUND);
        CHECK(call("sceKernelTryLockMutex", mx, 1) == SCE_KERNEL_ERROR_MUTEX_NOT_FOUND);
    }

    // --- the wait's own timeout (5th argument, microseconds) ---
    {
        const int ef = call("sceKernelCreateEventFlag", NAME, 0, 0);
        const uint32_t T = 0x09000100;
        psp_mem_write<uint32_t>(R, T, 50000);
        int32_t r = 0;
        const double s = seconds([&] { r = call("sceKernelWaitEventFlag", ef, 1, PSP_EVENT_WAITOR, 0, int32_t(T)); });
        CHECK(r == SCE_KERNEL_ERROR_WAIT_TIMEOUT && s > 0.04 && s < 2.0);
        CHECK(psp_mem_read<uint32_t>(R, T) == 0);
        call("sceKernelSetEventFlag", ef, 1);
        psp_mem_write<uint32_t>(R, T, 50000);
        CHECK(call("sceKernelWaitEventFlag", ef, 1, PSP_EVENT_WAITOR, 0, int32_t(T)) == SCE_OK);
        CHECK(psp_mem_read<uint32_t>(R, T) > 0 && psp_mem_read<uint32_t>(R, T) <= 50000);
        call("sceKernelDeleteEventFlag", ef);
    }

    // --- eight threads create, use and delete at once: every UID and stack is handed out once, nothing is lost ---
    {
        const int N = 8, K = 1500;
        const int shared_ef = call("sceKernelCreateEventFlag", NAME, 0, 1), shared_sm = call("sceKernelCreateSema", NAME, 0, 1, 1 << 20);
        std::vector<std::vector<int>> uids(N);
        std::vector<std::vector<uint32_t>> stacks(N);
        std::vector<std::thread> th;
        for (int t = 0; t < N; ++t) th.emplace_back([&, t] {
            t_self.id = 10 + t;
            for (int i = 0; i < K; ++i) {
                const int ef = call("sceKernelCreateEventFlag", NAME, 0, 0), sm = call("sceKernelCreateSema", NAME, 0, 0, 4),
                          mx = call("sceKernelCreateMutex", NAME, 0, 0);
                uids[t].insert(uids[t].end(), {ef, sm, mx});
                if (i % 100 == 0) uids[t].push_back(call("sceKernelCreateThread", NAME, 0x08804000, 32, 0x100));
                stacks[t].push_back(psp_alloc_stack(R, 0x100));
                CHECK(call("sceKernelPollEventFlag", shared_ef, 1, PSP_EVENT_WAITOR) == SCE_OK);
                CHECK(call("sceKernelSignalSema", shared_sm, 1) == SCE_OK);
                CHECK(call("sceKernelWaitSema", shared_sm, 1) == SCE_OK);
                CHECK(call("sceKernelSignalSema", sm, 1) == SCE_OK);
                CHECK(call("sceKernelPollSema", sm, 1) == SCE_OK);
                CHECK(call("sceKernelLockMutex", mx, 1) == SCE_OK);
                CHECK(call("sceKernelUnlockMutex", mx, 1) == SCE_OK);
                if (i % 3) call("sceKernelDeleteEventFlag", ef);
                if (i % 2) call("sceKernelDeleteMutex", mx);
            }
        });
        for (auto& x : th) x.join();
        std::set<int> u; std::set<uint32_t> s; size_t nu = 0, ns = 0;
        for (auto& v : uids) { u.insert(v.begin(), v.end()); nu += v.size(); }
        for (auto& v : stacks) { s.insert(v.begin(), v.end()); ns += v.size(); }
        CHECK(u.size() == nu);
        CHECK(s.size() == ns);
    }
    const int n = g_fail;
    std::printf(n ? "test_kernel_objects: %d FAILURES\n" : "test_kernel_objects: all passed\n", n);
    return n ? 1 : 0;
}
