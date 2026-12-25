// The vertical sync wait's rule for a late frame (psp_vblank_late.h).
#include "psp_vblank_late.h"
#include <cstdio>
#include <initializer_list>

static int g_failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); g_failed++; } } while (0)

int main() {
    for (int hz : {60, 90, 120}) CHECK(psp_vblank_late_fraction(nullptr, true, hz) == 1.0);   // a clock-paced fight
    CHECK(psp_vblank_late_fraction(nullptr, false, 90) == 0.5 && psp_vblank_late_fraction("", false, 120) == 0.5);   // menu, pause, a fight not clock-paced
    CHECK(psp_vblank_late_fraction(nullptr, false, 60) == 0);
    CHECK(psp_vblank_late_fraction("0.3", true, 90) == 0.3 && psp_vblank_late_fraction("0.3", false, 90) == 0.3);
    CHECK(psp_vblank_late_fraction("0", true, 90) == 0 && psp_vblank_late_fraction("0", false, 90) == 0);
    std::printf(g_failed ? "vblank_late: %d check(s) failed\n" : "vblank_late: all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
