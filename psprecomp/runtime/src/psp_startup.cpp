#include "psp_startup.h"
#include "psp_env_hot.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#if defined(__linux__) || defined(__ANDROID__)
#include <unistd.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
const Clock::time_point g_t0 = Clock::now();   // as early as a static initializer gets

// Milliseconds the process lived before g_t0 (0 when unknown): /proc/uptime minus the start time in /proc/self/stat (field 22, clock ticks).
double age_before_main_ms() {
#if defined(__linux__) || defined(__ANDROID__)
    double up = 0;
    if (FILE* f = std::fopen("/proc/uptime", "r")) {
        if (std::fscanf(f, "%lf", &up) != 1) up = 0;
        std::fclose(f);
    }
    char buf[1024];
    unsigned long long start = 0;
    if (FILE* f = std::fopen("/proc/self/stat", "r")) {
        const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        std::fclose(f);
        buf[n] = 0;
        const char* p = std::strrchr(buf, ')');   // the command name may hold spaces
        if (p) {
            int field = 2;   // p is at field 2 (comm)
            while (*p && field < 22) { if (*p == ' ') ++field; ++p; }
            if (field == 22) start = std::strtoull(p, nullptr, 10);
        }
    }
    const long hz = sysconf(_SC_CLK_TCK);
    if (up > 0 && start > 0 && hz > 0) {
        const double age = (up - double(start) / double(hz)) * 1000.0;
        const double since = std::chrono::duration<double, std::milli>(Clock::now() - g_t0).count();
        return age > since ? age - since : 0;
    }
#endif
    return 0;
}
}  // namespace

void psp_startup_mark(const char* what) {
    static std::mutex mu;
    static double base = -1, last = 0;
    static bool off = [] { const char* e = ENV_HOT("PSPRECOMP_STARTUP_LOG"); return e && e[0] == '0'; }();
    if (off) return;
    std::lock_guard<std::mutex> lk(mu);
    if (base < 0) base = age_before_main_ms();
    const double now = base + std::chrono::duration<double, std::milli>(Clock::now() - g_t0).count();
    std::fprintf(stderr, "[STARTUP] %7.0f ms (+%5.0f) %s%s\n", now, now - last, what, last == 0 && base > 0 ? "  (time before this point = process start, library load)" : "");
    last = now;
}
