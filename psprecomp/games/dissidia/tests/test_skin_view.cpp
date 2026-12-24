// Host test of skin_view.cpp (run_skin_view_test.sh). With arguments: <model.gmo> <out.ppm> [yaw] draws one model.
#include "../runtime/skin_view.h"
#include "skin_model_fixture.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ctime>
#include <iterator>
#include <random>

static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static int covered(const B& p) { int n = 0; for (size_t i = 3; i < p.size(); i += 4) n += p[i] > 0; return n; }

static double cpu() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return double(t.tv_sec) * 1e3 + double(t.tv_nsec) / 1e6; }   // (of this thread: other programs do not count)

int main(int argc, char** argv) {
    using dissidia_skins::SkinView;
    if (argc > 2) {
        std::ifstream f(argv[1], std::ios::binary);
        const B m((std::istreambuf_iterator<char>(f)), {});
        SkinView v; B p; const int w = 480, h = 552;
        const auto t0 = cpu();
        if (!v.load(m)) { std::printf("no model\n"); return 1; }
        const auto t1 = cpu();
        for (int i = 0; i < 10; i++) v.render(argc > 3 ? float(std::atof(argv[3])) : 0.f, i * 0.05, w, h, &p);
        const auto t2 = cpu();
        std::printf("load %.1f ms, draw %.1f ms, %d of %d covered\n", t1 - t0, (t2 - t1) / 10, covered(p), w * h);
        std::ofstream o(argv[2], std::ios::binary); o << "P6\n" << w << " " << h << "\n255\n";
        for (size_t i = 0; i < p.size(); i += 4) for (int k = 0; k < 3; k++) o.put(char((p[i + size_t(k)] * p[i + 3] + 60 * (255 - p[i + 3])) / 255));
        return 0;
    }
    SkinView v; B a, b, c; Opt o; o.tri = true;
    CHECK(!v.load({}));
    CHECK(v.load(model(o)));
    v.render(0.f, 0, 64, 64, &a);
    CHECK(a.size() == 64 * 64 * 4);
    CHECK(covered(a) > 100);
    CHECK(a[3] == 0);                                   // the corner is empty
    v.render(0.8f, 0, 64, 64, &b); CHECK(a != b);       // another side
    v.render(0.f, 1e9, 64, 64, &c); CHECK(c.size() == a.size());
    v.render(0.f, 0, 64, 64, &c, false); CHECK(covered(c) > 100);
    v.render(0.f, 0, 0, 0, &c); CHECK(c.empty());
    // damaged models: refused or drawn, never a read outside (the sanitizer watches)
    std::mt19937 r(5); const B good = model(o); int drawn = 0;
    for (int i = 0; i < 4000; i++) {
        B bad = good;
        for (int k = 0; k < 1 + int(r() % 3); k++) bad[16 + r() % (bad.size() - 16)] = uint8_t(r());
        SkinView d; if (d.load(bad)) { d.render(0.3f, 0.4, 32, 32, &c); drawn++; }
    }
    std::printf(fails ? "skin_view: %d FAILED\n" : "skin_view: ok (%d damaged models drawn)\n", fails ? fails : drawn);
    return fails != 0;
}
