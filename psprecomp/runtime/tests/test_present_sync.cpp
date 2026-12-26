// The VRR frame cap: just under the display's refresh rate, none when the rate is unknown.
#include "psp_present_sync.h"
#include <cstdio>

static int fails = 0;
static void check(int hz, int want) {
    const int got = psp_vrr_cap_for(hz);
    if (got != want) { std::printf("FAIL: psp_vrr_cap_for(%d) = %d, expected %d\n", hz, got, want); fails++; }
}

int main() {
    check(60, 59);
    check(120, 116);
    check(144, 138);
    check(240, 224);
    check(0, 0);
    check(-1, 0);
    if (!fails) std::printf("present_sync: all passed\n");
    return fails != 0;
}
