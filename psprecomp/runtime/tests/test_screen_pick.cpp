// psp_screen_pick.h: the window opens on the screen it was last on, else on the main one.
#include "psp_screen_pick.h"
#include <cstdio>
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main() {
    const PspScreen up{"Lenovo 24\"", 3440, 0, 1080, 1920}, wide{"MSI 34\"", 0, 0, 3440, 1440};
    const std::vector<PspScreen> s{up, wide};
    CHECK(psp_screen_pick(s, "", false) == 1);              // Wayland: not the upright one that is listed first
    CHECK(psp_screen_pick(s, "", true) == 0);               // elsewhere the first is the main one
    CHECK(psp_screen_pick(s, up.key(), false) == 0);        // the player's choice wins
    CHECK(psp_screen_pick(s, wide.key(), true) == 1);
    CHECK(psp_screen_pick(s, "MSI 34\" @1080,0", true) == 1);   // moved in the desktop's settings
    CHECK(psp_screen_pick(s, "TV @0,0", false) == 1);       // unplugged
    CHECK(psp_screen_find(s, "TV @0,0") == -1);
    const std::vector<PspScreen> twins{{"A", 0, 0, 1920, 1080}, {"A", 1920, 0, 1920, 1080}};
    CHECK(psp_screen_pick(twins, twins[1].key(), true) == 1);
    CHECK(psp_screen_pick({}, "", false) == 0);
    std::printf("ok\n"); return 0;
}
