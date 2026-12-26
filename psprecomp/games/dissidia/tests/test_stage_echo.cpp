// Which stages echo (stage_echo.h). g++ -std=c++17 -o "$TMPDIR/test_stage_echo" test_stage_echo.cpp && "$TMPDIR/test_stage_echo"
#include "../runtime/stage_echo.h"
#include <cstdio>

int main() {
    int fails = 0;
    auto check = [&](int stage, int want, const char* name) {
        if (dissidia_stage_echo(stage) != want) { std::printf("FAIL: %s: %d, expected %d\n", name, dissidia_stage_echo(stage), want); fails++; }
    };
    check(-1, -1, "menus and scenes");
    check(0, -1, "Old Chaos Shrine"); check(4, -1, "Lunar Subterrane"); check(12, -1, "Order's Sanctuary"); check(19, -1, "Prima Vista");
    check(1, 5, "Pandaemonium"); check(6, 5, "Kefka's Tower"); check(8, 5, "Ultimecia's Castle"); check(17, 5, "Orphan's Cradle");
    check(18, 0, "Phantom Train");
    check(99, -1, "an unknown stage");
    if (!fails) std::printf("stage echo: all passed\n");
    return fails != 0;
}
