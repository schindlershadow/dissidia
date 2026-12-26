// psp_layer_clock.h: the team HUD stays through one long frame, and still goes when nothing publishes it.
#include "psp_layer_clock.h"
#include <cstdio>
int main() {
    using ms = std::chrono::milliseconds;
    int bad = 0; const auto check = [&](bool ok, const char* what) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; };
    PspLayerClock c; PspLayerClock::T n{ms(1000000)};
    const auto run = [&](int pictures, int each) { for (int i = 0; i < pictures; i++) { n += ms(each); c.picture(n); } };
    run(10, 16);
    auto born = c.now(n); run(6, 16); check(c.now(n) - born == ms(96), "ordinary pictures: the real time");
    born = c.now(n); run(26, 8); check(c.now(n) - born == ms(208), "generated pictures between them: still the real time");
    born = c.now(n); run(1, 3900); check(c.now(n) - born <= ms(50), "one frame of 3.9 s adds at most 50 ms");
    born = c.now(n); run(13, 16); check(c.now(n) - born > ms(200), "not published for 13 pictures: older than 200 ms");
    n += ms(10); born = c.now(n); n += ms(6); c.picture(n); check(c.now(n) - born == ms(6), "published between two pictures");
    return bad != 0;
}
