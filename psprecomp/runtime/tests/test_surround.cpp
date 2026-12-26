// The console's reverb (psp_reverb.h) and where a sound goes on 5.1 speakers (psp_surround.h).
#include "psp_reverb.h"
#include "psp_surround.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL: %s\n", what); fails++; } }
constexpr int kRate = 44100;

struct Out { std::vector<int32_t> l, r; };
static Out run(PspReverb& rv, const std::vector<int32_t>& in_l, const std::vector<int32_t>& in_r, int grain = 512) {
    Out o{std::vector<int32_t>(in_l.size()), std::vector<int32_t>(in_l.size())};
    for (size_t i = 0; i < in_l.size(); i += size_t(grain))
        rv.process(&in_l[i], &in_r[i], &o.l[i], &o.r[i], int(std::min(in_l.size() - i, size_t(grain))));
    return o;
}
static int peak(const std::vector<int32_t>& v, double from, double to) {
    int p = 0;
    for (size_t i = size_t(from * kRate); i < std::min(v.size(), size_t(to * kRate)); i++) p = std::max(p, std::abs(v[i]));
    return p;
}
static double level(const std::vector<int32_t>& v, double from, double to) {   // root mean square
    double e = 0; const size_t a = size_t(from * kRate), b = size_t(to * kRate);
    for (size_t i = a; i < b; i++) e += double(v[i]) * v[i];
    return std::sqrt(e / double(b - a));
}

int main() {
    std::vector<int32_t> click(size_t(kRate) * 7, 0), none(click.size(), 0), loud(size_t(kRate) * 4, 32767);
    for (int i = 0; i < 2000; i++) click[size_t(i)] = (i / 20) % 2 ? 20000 : -20000;   // a short burst, left only
    auto fresh = [](int type) { auto r = std::make_unique<PspReverb>(); r->set_type(type); return r; };

    check(peak(run(*fresh(-1), click, click).l, 0, 7) == 0, "off is silent");
    const Out hall = run(*fresh(4), click, none);
    check(peak(hall.l, 0.2, 0.6) > 100, "hall: a tail after 0.2 s");
    check(peak(hall.r, 0.2, 0.8) > 50, "hall: a left sound also comes back from the right");
    check(peak(hall.l, 6, 7) < 20, "hall: 60 dB down after 6 s");
    check(level(hall.l, 0.1, 0.2) < 20000 * 0.7, "hall: quieter than the sound itself");
    for (int t = 0; t <= 8; t++) {
        const Out o = run(*fresh(t), loud, loud);
        check(peak(o.l, 0, 4) <= 65535, "a loud steady input stays in range");
        check(peak(run(*fresh(t), click, click).l, 0.01, 7) > 100, "every type sounds");
    }
    const Out again = run(*fresh(4), click, none), other = run(*fresh(4), click, none, 257);
    check(again.l == hall.l && again.r == hall.r, "same input, same output");
    check(other.l == hall.l, "the block size does not matter");
    auto reused = fresh(4); run(*reused, loud, loud); reused->set_type(4);
    check(run(*reused, none, none).l != none, "setting the same type again keeps the tail");
    reused->set_type(0); reused->set_type(4);
    check(run(*reused, none, none).l == none, "a new type starts silent");

    enum { FL, FR, FC, LFE, BL, BR };
    const float pi = 3.14159265f;
    float g[6];
    auto near = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    psp_surround_gains(0, g);
    check(near(g[FC], 1) && near(g[FL], 0) && near(g[FR], 0) && near(g[BL], 0) && near(g[BR], 0), "ahead: centre only");
    psp_surround_gains(pi, g);
    check(near(g[BL], g[BR]) && g[BL] > 0.7f && near(g[FC] + g[FL] + g[FR], 0), "behind: both rear speakers");
    psp_surround_gains(pi / 2, g);
    check(g[FR] > 0 && g[BR] > 0 && near(g[FL] + g[BL] + g[FC], 0), "right: right speakers only");
    psp_surround_gains(-pi / 2, g);
    check(g[FL] > 0 && g[BL] > 0 && near(g[FR] + g[BR] + g[FC], 0), "left: left speakers only");
    for (float a = -7; a < 7; a += 0.05f) {
        psp_surround_gains(a, g);
        float p = 0;
        for (float x : g) p += x * x;
        check(near(p, 1) && near(g[LFE], 0), "same loudness from every direction");
    }

    auto bass = [](double hz) {   // peak of the bass channel for a full tone, after it settled
        float s = 0, p = 0;
        for (int i = 0; i < kRate; i++) {
            const int x = int(20000 * std::sin(6.2831853 * hz * i / kRate));
            const float y = psp_surround_bass(s, x, x);
            if (i > kRate / 2) p = std::max(p, std::fabs(y));
        }
        return p;
    };
    check(bass(30) > 9000 && bass(30) <= 10000, "bass: a low tone passes at half level");
    check(bass(80) > 6000 && bass(80) < 8000, "bass: about 3 dB down at 80 Hz");
    check(bass(1000) < 1000, "bass: 1 kHz is mostly gone");
    if (!fails) std::printf("surround: all passed\n");
    return fails != 0;
}
