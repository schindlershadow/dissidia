// what Android's performance hint is told about a frame (psp_frame_hint.h)
#include "psp_frame_hint.h"
#include <cstdio>
static int bad = 0;
static void check(const char* what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main() {
    const int64_t T = 16666667, ms = 1000000;
    check("a frame in time is told as it is", psp_frame_hint_ns(T, 12 * ms, T) == T);
    check("a late frame too", psp_frame_hint_ns(25 * ms, 12 * ms, T) == 25 * ms);
    check("a fight stuck at half the rate, the thread busy: told, so that the clock rises", psp_frame_hint_ns(2 * T, 18 * ms, T) == 2 * T);
    check("half the rate with little to do (a 30 fps menu): not told", psp_frame_hint_ns(2 * T, 5 * ms, T) == 0);
    check("a load: not told", psp_frame_hint_ns(400 * ms, 300 * ms, T) == 0);
    std::printf("%d failed\n", bad);
    return bad != 0;
}
