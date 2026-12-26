// The dynamic resolution controller (include/psp_dynres.h).
#include "psp_dynres.h"

#include <cmath>
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

int main() {
    const float B = 16.7f;
    {   // the GPU is too slow: down on the 2nd look, in fine steps, then a second of rest
        DynRes d; d.rs = 4; double t = 0;
        CHECK(psp_dynres_update(d, 4, 16, 20, B, t += .5) == 4);
        const float a = psp_dynres_update(d, 4, 16, 20, B, t += .5);
        CHECK(a < 4 && a >= 3 && near(a * 10, std::round(a * 10)));
        CHECK(psp_dynres_update(d, 4, 16, 20, B, t += .5) == a);
    }
    {   // 1.1x and the like are used: a small miss makes a small step
        DynRes d; d.rs = 1.3f; double t = 0;
        psp_dynres_update(d, 4, 14, 18, B, t += .5);
        const float a = psp_dynres_update(d, 4, 14, 18, B, t += .5);
        CHECK(near(a, 1.2f) || near(a, 1.1f));
    }
    {   // the CPU is too slow (the GPU is relaxed), or frames are on time although the GPU reads busy (a phone at low clocks): no change
        DynRes d; d.rs = 4; double t = 0;
        for (int i = 0; i < 20; i++) CHECK(psp_dynres_update(d, 4, 6, 20, B, t += .5) == 4);
        for (int i = 0; i < 20; i++) CHECK(psp_dynres_update(d, 4, 16, 16.7f, B, t += .5) == 4);
        for (int i = 0; i < 20; i++) CHECK(psp_dynres_update(d, 4, -1, 20, B, t += .5) == 4);   // not measured
    }
    {   // room again: up after 3 s on time, never past the player's scale
        DynRes d; d.rs = 2; double t = 0; int first = 0; float r = 2;
        for (int i = 1; i <= 200; i++) { const float n = psp_dynres_update(d, 4, 4, 16.7f, B, t += .5); if (n > r && !first) first = i; CHECK(n >= r && n <= 4); r = n; }
        CHECK(first >= 6 && r == 4);
    }
    {   // too little room for the next step: stays
        DynRes d; d.rs = 2; double t = 0;
        for (int i = 0; i < 40; i++) CHECK(psp_dynres_update(d, 4, 11.5f, 16.7f, B, t += .5) == 2);
    }
    {   // a GPU whose cost follows the picture's size: settles without going back and forth, and holds the frame rate
        for (float full : {17.f, 24.f, 40.f, 90.f}) {
            DynRes d; d.rs = 4; double t = 0; float r = 4; int changes = 0, late = 0;
            for (int i = 0; i < 240; i++) {
                const float gpu = 1.5f + (full - 1.5f) * (r / 4) * (r / 4);
                const float n = psp_dynres_update(d, 4, gpu, std::max(B, gpu * 1.1f), B, t += .5);
                if (n != r) { changes++; if (i > 60) late++; }
                r = n;
            }
            const float gpu = 1.5f + (full - 1.5f) * (r / 4) * (r / 4);
            CHECK(late == 0 && changes <= 8 && gpu * 1.1f <= B * 1.05f && r > 1);
        }
    }
    {   // never below 1x; a lower maximum (the player changed the scale) counts at once
        DynRes d; d.rs = 1.1f; double t = 0;
        for (int i = 0; i < 40; i++) CHECK(psp_dynres_update(d, 4, 60, 80, B, t += .5) >= 1);
        CHECK(d.rs == 1);
        d.rs = 4; CHECK(psp_dynres_update(d, 2, 5, 16.7f, B, t += .5) == 2);
    }
    {   // the goal is the frame cap itself: 58 of 60 fps is a miss, not good enough
        DynRes d; d.rs = 4; double t = 0;
        psp_dynres_update(d, 4, 15.5f, 1000 / 58.f, B, t += .5);
        CHECK(psp_dynres_update(d, 4, 15.5f, 1000 / 58.f, B, t += .5) < 4);
    }
    {   // far off the cap: the first look is enough
        DynRes d; d.rs = 4; double t = 0;
        CHECK(psp_dynres_update(d, 4, 24, 26, B, t += .5) < 4);
    }
    {   // a 60 fps battle whose frames take 17 ms runs at 30 (each waits for the next slot): the first look is enough there too
        DynRes d; d.rs = 4; double t = 0;
        CHECK(psp_dynres_update(d, 4, 17, 33.3f, B, t += .5) < 4);
    }
    {   // hopelessly over: halves at once instead of three steps of a quarter
        DynRes d; d.rs = 8; double t = 0;
        CHECK(near(psp_dynres_update(d, 8, 100, 110, B, t += .5), 4));
    }
    {   // the CPU keeps frames late and the GPU is nearly idle: a lower scale would not help, so the picture gets sharp again
        DynRes d; d.rs = 2; double t = 0;
        for (int i = 0; i < 60; i++) psp_dynres_update(d, 4, 2, 33.3f, B, t += .5);
        CHECK(d.rs == 4);
    }
    {   // a scene that gets heavy every 5 s: the scale stops climbing back into missed frames
        DynRes d; d.rs = 4; double t = 0; float r = 4; int early = 0, late = 0;
        for (int i = 0; i < 480; i++) {
            const float gpu = (i % 10 < 2 ? 34.f : 14.f) * (r / 4) * (r / 4);
            const float n = psp_dynres_update(d, 4, gpu, std::max(B, gpu * 1.1f), B, t += .5);
            if (n < r) (i < 240 ? early : late)++;
            r = n;
        }
        CHECK(early > 0 && late <= 3);
    }
    {   // the goal is the player's frame cap; a screen that cannot show it, or no cap at all, leaves the screen's rate
        CHECK(psp_dynres_goal(60, 1, 144, 0) == 60);
        CHECK(psp_dynres_goal(120, 1, 60, 0) == 60);     // vertical sync holds it at the screen's rate
        CHECK(psp_dynres_goal(120, 0, 60, 0) == 120);    // without it all 120 are drawn
        CHECK(psp_dynres_goal(1000, 1, 144, 0) == 144);
        CHECK(psp_dynres_goal(1000, 2, 144, 138) == 138);
        CHECK(psp_dynres_goal(1000, 0, 144, 0) == 0);    // no cap, no sync: no rate to hold, stays at the chosen scale
        CHECK(psp_dynres_goal(60, 1, 0, 0) == 60);       // refresh rate not known
        CHECK(psp_dynres_goal(1000, 1, 0, 0) == 0);
    }
    {   // a headset (72 Hz): single late frames with a GPU at 12.3 of 13.9 ms are the processor's; at 14 ms the GPU's
        DynRes d; double t = 0; const float H = 1000 / 72.f;
        for (int i = 0; i < 40; i++) CHECK(psp_dynres_update(d, 2, 12.3f, 14.3f, H, t += .5, 0.92f) == 2);
        for (int i = 0; i < 4; i++) psp_dynres_update(d, 2, 14, 14.7f, H, t += .5, 0.92f);
        CHECK(d.rs < 2);
    }
    {   // its chip slows down when there is less to do: 14 ms at every scale. The floor holds
        DynRes d; double t = 0; const float H = 1000 / 72.f;
        for (int i = 0; i < 80; i++) CHECK(psp_dynres_update(d, 2.5f, 14, 14.7f, H, t += .5, 0.92f, 2) >= 2);
        CHECK(near(d.rs, 2));
    }
    if (!fails) std::printf("dynres: all passed\n");
    return fails != 0;
}
