// The fade rules of the touch move buttons (psp_touch_moves.h).
#include "psp_touch_moves.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main() {
    MoveFade f;
    auto run = [&](bool fight, bool ok, bool held, float grace, float s) {
        for (float t = 0; t < s - 1e-4f; t += 0.01f) move_fade_step(f, fight, ok, held, grace, 0.01f);
    };
    run(true, true, false, .25f, .2f);   CHECK(f.live && f.alpha == 1.f);
    run(true, false, false, .25f, .2f);  CHECK(f.live && f.alpha == 1.f);   // blocked 0.2 s: still there
    run(true, false, false, .25f, .2f);  CHECK(!f.live && f.alpha == 0.f);  // blocked 0.4 s: gone
    run(true, true, false, .25f, .01f);  CHECK(f.live);                     // usable again: at once
    run(true, false, true, .25f, 1.f);   CHECK(f.live && f.alpha > 0.f);    // a finger is on it
    run(false, true, true, .25f, 1.f);   CHECK(f.live);                     // the fight is over, the finger still down
    run(false, true, false, .25f, .2f);  CHECK(!f.live && f.alpha == 0.f);
    f = {}; run(true, true, false, 0, .2f); run(true, false, false, 0, .02f); CHECK(!f.live);   // no grace: assists
    f = {}; run(false, true, true, .25f, 1.f); CHECK(!f.live);              // a finger never brings a hidden button up
    if (!fails) std::printf("touch_moves: ok\n");
    return fails != 0;
}
