// The wind (psp_wind.h) and what bends the grass (psp_grass_push.h): seamless when the clock wraps, travelling, strong enough to see, even steps, pushes that
// go back up, start from the picture's own state and stay within their number.
#include "psp_grass_push.h"
#include "psp_wind.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) bad++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
int main() {
    const float W = float(PSP_WIND_WRAP); float jump = 0, lo = 9, hi = -9, still = 0;
    for (int i = 0; i < 4000; i++) {
        const float x = float(i % 61) - 30, z = float(i % 47) - 23, ph = float(i % 13) * 0.5f;
        jump = std::max({jump, std::fabs(wind_gust(x, z, 0) - wind_gust(x, z, W)), std::fabs(wind_rustle(x, z, 0, ph) - wind_rustle(x, z, W, ph))});
        const float g = wind_gust(x, z, float(i) * 0.031f); lo = std::min(lo, g); hi = std::max(hi, g); still += g < 0.15f;
    }
    check(jump < 1e-3f, "no jump when the clock starts again");
    check(lo >= 0 && hi <= 1 && hi > 0.85f && lo < 0.05f, "gusts from calm to full");
    check(still / 4000 > 0.25f && still / 4000 < 0.8f, "calm between them");
    float best = 0, at = 0;   // a gust is found again further along the wind a little later
    for (float s = -8; s <= 8; s += 0.25f) { float sum = 0; for (int i = 0; i < 900; i++) { const float x = float(i % 30) * 1.1f, z = float(i / 30) * 1.3f, t = float(i % 7) * 3; sum += wind_gust(x, z, t) * wind_gust(x + s * PSP_WIND_X, z + s * PSP_WIND_Z, t + 0.5f); } if (sum > best) best = sum, at = s; }
    std::printf("     gusts move %.1f units a second\n", double(at / 0.5f)); check(at >= 1.5f && at <= 4, "gusts travel with the wind");

    WindClock c; double real = 100; float worst = 0, before = 0; c.advance(real);
    for (int i = 0; i < 2000; i++) { real += i % 2 ? 0.012 : 0.0213; const float t = c.advance(real); if (i > 200 && t > before) worst = std::max(worst, std::fabs((t - before) - 1 / 60.f)); before = t; }
    check(worst < 0.002f, "uneven pictures: even steps");
    check(std::fabs(c.behind(real)) < 0.05, "and in time all the same");
    const float t0 = c.advance(real), t1 = c.advance(real += 5); check(t1 >= t0 && t1 - t0 < 0.12f, "no leap after a stop"); check(c.advance(real, 0.25f) - t1 > 0.249f, "a fixed step for films");

    // pushes
    const float dt = 1 / 60.f; float p[6] = {0, 0, 0, 20, 0, 0}; GrassPushes g;
    g.step(p, 2, dt, 24); check(g.n == 2 && g.at[0][3] > 0.8f && g.force[0][0] == 1, "every fighter bends the grass at its feet at once"); check(g.step(nullptr, 0, dt, 24), "no fighters is fine");
    check(g.n == 0, "and nothing is bent then");
    GrassPushes r; for (int i = 0; i < 60; i++) { p[0] = float(i) * 0.3f; r.step(p, 1, dt, 24); } const int trail = r.n;
    check(trail > 5, "a way through the grass"); bool newest = true; for (int i = 2; i < r.n; i++) newest = newest && r.at[i - 1][0] >= r.at[i][0]; check(newest, "the newest of it first");
    r.step(p, 1, dt, 4); check(r.n == 4 && std::fabs(r.at[0][0] - p[0]) < 1.5f, "never more than allowed, fighters before their way");
    for (int i = 0; i < 180; i++) r.step(p, 1, dt, 24); check(r.n == 1, "upright again after it");
    float peak = 0; { GrassPushes q; float a[3] = {0, 0, 0}; for (int i = 0; i < 30; i++) { if (!(i & 1)) a[0] += 0.6f; const float b4 = q.n ? q.at[0][0] : 0; q.step(a, 1, dt, 24); if (i > 12) peak = std::max(peak, std::fabs(q.at[0][0] - b4 - 0.3f)); } } check(peak < 0.12f, "30 places a second: smooth at 60 pictures");
    GrassPushes t; float a[3] = {0, 0, 0}; t.step(a, 1, dt, 24); a[0] = 30; t.step(a, 1, dt, 24); check(t.n == 1 && t.at[0][0] == 30, "a leap across the stage leaves no way");
    const auto rings = [](const GrassPushes& x) { int k = 0; for (int i = 0; i < x.n; i++) k += x.force[i][1] > 0.5f; return k; };
    GrassPushes l; float f[3] = {0, 6, 0}; int falling = 0, down = 0; for (int i = 0; i < 40; i++) { if (!(i & 1)) f[1] = std::max(0.f, f[1] - 0.5f); l.step(f, 1, dt, 24); (f[1] > 0 ? falling : down) += rings(l); }
    check(!falling && down > 5, "a ring where a fighter lands, not while it falls"); int walk = 0; { GrassPushes q; float b[3] = {0, 0, 0}; for (int i = 0; i < 100; i++) { b[0] += 0.1f; b[1] = 0.03f * float(i % 3); q.step(b, 1, dt, 24); walk += rings(q); } } check(!walk, "none from walking");
    check(PSP_GRASS_PUSHES == 24, "the shader's number of pushes");
    std::printf("%d failed\n", bad); return bad != 0;
}
