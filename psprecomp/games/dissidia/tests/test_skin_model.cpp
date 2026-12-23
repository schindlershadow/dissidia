// Host test of skin_model.cpp: small models built here, then random damage (run_skin_model_test.sh, built with AddressSanitizer).
// With arguments: test_skin_model check|travel <retail.gmo> <file>...  runs real files and prints one line for each.
#include "../runtime/skin_model.h"
#include "skin_model_fixture.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>

using namespace dissidia_skins;
static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); g_bad++; } } while (0)

static B load(const char* p) { std::ifstream f(p, std::ios::binary); return B(std::istreambuf_iterator<char>(f), {}); }

int main(int argc, char** argv) {
    std::string why;
    if (argc > 3) {
        const B retail = load(argv[2]);
        for (int i = 3; i < argc; i++) {
            B g = load(argv[i]);
            if (!skin_model_check(g, &why)) { std::printf("%s REFUSED %s\n", argv[i], why.c_str()); continue; }
            if (!std::strcmp(argv[1], "check")) { std::printf("%s ok\n", argv[i]); continue; }
            const size_t before = g.size(); const bool same = skin_model_same_travel(g, retail);
            if (!skin_model_travel(&g, retail, &why)) { std::printf("%s NOTRAVEL %s\n", argv[i], why.c_str()); continue; }
            const bool ok = skin_model_same_travel(g, retail) && skin_model_check(g, &why);
            std::printf("%s %s %s %+lld bytes\n", argv[i], ok ? "ok" : "BROKEN", same ? "same" : "corrected", (long long)g.size() - (long long)before);
        }
        return 0;
    }
    const B good = model();
    CHECK(skin_model_check(good, &why)); if (!why.empty()) std::printf("  why: %s\n", why.c_str());
    const auto refused = [&](const B& b, const char* what) { why.clear(); const bool r = !skin_model_check(b, &why) && !why.empty(); if (!r) { std::printf("FAIL: accepted %s\n", what); g_bad++; } };
    { B b = good; const uint32_t n = uint32_t(b.size()); std::memcpy(&b[20], &n, 4); refused(b, "a chunk running past the end"); }
    { B b = good; b.resize(b.size() - 40); refused(b, "a cut file"); }
    refused({}, "nothing"); refused(B(64, 0), "zeros");
    { Opt o; o.curve = 2; refused(model(o), "a missing curve"); }
    { Opt o; o.index = 3; refused(model(o), "an index past the vertices"); }
    { Opt o; o.order = 0x100; o.index = 9; CHECK(skin_model_check(model(o), &why)); o.first = 1; refused(model(o), "vertices in order past the end"); }
    { Opt o; o.tex = 1; refused(model(o), "a missing texture"); }
    { Opt o; o.size = 1040; refused(model(o), "a texture wider than 1024"); }
    { B b = good; const uint32_t n = 4096; const auto at = std::search(b.begin(), b.end(), "trans_include", "trans_include" + 13) - b.begin(); std::memcpy(&b[size_t(at) - 4], &n, 4); refused(b, "a header that points elsewhere"); }
    { Opt o; o.bones = 128; CHECK(skin_model_check(model(o), &why)); o.bones = 129; refused(model(o), "129 bones"); }
    { Opt o; o.pad = 3u * 1024 * 1024 - good.size(); CHECK(model(o).size() == 3u * 1024 * 1024 && skin_model_check(model(o), &why)); o.pad += 4; refused(model(o), "more than 3 MB"); }

    Opt o; o.travel = 7.f; o.frames = 26.f; o.other = 9.f;
    const B skin = model(o);
    CHECK(!skin_model_same_travel(skin, good));
    B fixed = skin; CHECK(skin_model_travel(&fixed, good, &why)); CHECK(skin_model_same_travel(fixed, good)); CHECK(skin_model_check(fixed, &why));
    Opt o2 = o; o2.travel = 1.f; o2.frames = 20.f; CHECK(fixed == model(o2));   // only the travel and the length changed
    { Opt m = o; m.motions = 1; B b = model(m); const B was = b; CHECK(!skin_model_travel(&b, good, &why)); CHECK(b == was); CHECK(!skin_model_same_travel(b, good)); }
    { Opt m = o; m.trans = false; B b = model(m); CHECK(!skin_model_travel(&b, good, &why)); }

    std::mt19937 rng(1);
    int accepted = 0;
    for (int i = 0; i < 20000; i++) {
        B b = skin; const int n = 1 + int(rng() % 3);
        for (int k = 0; k < n; k++) b[rng() % (i % 2 ? 900 : b.size())] = uint8_t(rng());
        if (i % 7 == 0) b.resize(rng() % b.size());
        accepted += skin_model_check(b, &why);
        B t = b; if (skin_model_travel(&t, good, &why)) CHECK(skin_model_same_travel(t, good));
        skin_model_same_travel(good, b);
    }
    std::printf("skin_model: %s (%d of 20000 damaged models still valid)\n", g_bad ? "FAILED" : "ok", accepted);
    return g_bad != 0;
}
