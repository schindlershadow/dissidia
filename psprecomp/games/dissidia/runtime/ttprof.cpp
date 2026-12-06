// PSPRECOMP_TTPROF=<s> (debug aid): after <s> seconds of process life it turns the dispatch function trace on, then: a sampler thread histograms the newest dispatched guest function
// (shared ring of psp_dispatch) every ~100 us and prints the top 30 as "[TTPROF]" every 5 s. A hook's own C++ time is booked on the last guest function it entered.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <thread>
#include <vector>

extern bool g_func_trace_on;   // psp_dispatch.cpp
void psp_set_checkpoint_hook(void (*fn)(uint32_t addr));

static thread_local bool t_game = false; static std::atomic<uint32_t> g_last{0}; static std::atomic<bool> g_on{false};
void dissidia_tagteam_acc_report(int frames);   // tagteam.cpp
void dissidia_ttprof_mark() {
    static bool want = std::getenv("PSPRECOMP_TTPROF") != nullptr; if (!want) return;
    if (g_on.load(std::memory_order_relaxed)) t_game = true;
    static int n = 0; static auto t0 = std::chrono::steady_clock::now(); n++;
    if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(5)) { t0 = std::chrono::steady_clock::now(); dissidia_tagteam_acc_report(n); n = 0; }
}   // the game thread, once per frame (framerate.cpp)
void dissidia_ttprof_start() {
    {
        if (!std::getenv("PSPRECOMP_TTPROF")) return;
        const double delay = std::atof(std::getenv("PSPRECOMP_TTPROF"));
        std::thread([delay] {
            std::this_thread::sleep_for(std::chrono::milliseconds((long)(delay * 1000))); g_on = true; psp_set_checkpoint_hook([](uint32_t a) { if (t_game) g_last.store(a, std::memory_order_relaxed); }); g_func_trace_on = true;
            std::map<uint32_t, int> h; int tot = 0; auto t0 = std::chrono::steady_clock::now();
            for (;;) {
                std::this_thread::sleep_for(std::chrono::microseconds(100));
                const uint32_t a = g_last.load(std::memory_order_relaxed); if (a) { h[a]++; tot++; }
                if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(5)) {
                    t0 = std::chrono::steady_clock::now();
                    std::vector<std::pair<int, uint32_t>> v; for (auto& kv : h) v.push_back({kv.second, kv.first });
                    std::sort(v.rbegin(), v.rend());
                    std::fprintf(stderr, "[TTPROF] %d samples:", tot);
                    for (size_t i = 0; i < v.size() && i < 30; i++) std::fprintf(stderr, " %08X=%.1f%%", v[i].second, 100.0 * v[i].first / (tot ? tot : 1));
                    std::fprintf(stderr, "\n"); h.clear(); tot = 0;
                }
            }
        }).detach();
    }
}
