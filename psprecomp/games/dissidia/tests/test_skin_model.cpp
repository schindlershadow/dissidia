// Host test of skin_model.cpp: small models built here, then random damage (run_skin_model_test.sh, built with AddressSanitizer).
// With arguments: test_skin_model check|travel <retail.gmo> <file>...  runs real files and prints one line for each.
//                 test_skin_model hits <retail.gmo> <retail.objx> <out dir> <file>...  travel and hits, writes the results.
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
    if (argc > 5 && !std::strcmp(argv[1], "hits")) {
        const B retail = load(argv[2]); const auto bones = skin_hit_bones(load(argv[3]), retail);
        for (int i = 5; i < argc; i++) {
            B g = load(argv[i]); const size_t before = g.size(); why.clear();
            const bool ok = skin_model_travel(&g, retail, &why) && skin_model_hits(&g, retail, bones, &why) && skin_model_same_hits(g, retail, bones) && skin_model_check(g, &why);
            std::printf("%s %s %+lld bytes = %zu %s\n", argv[i], ok ? "ok" : "REFUSED", (long long)g.size() - (long long)before, g.size(), why.c_str());
            const std::string p = argv[i]; std::ofstream(std::string(argv[4]) + p.substr(p.rfind('/')), std::ios::binary).write(reinterpret_cast<const char*>(g.data()), long(g.size()));
        }
        return 0;
    }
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
    { Opt o; o.blink = o.empty = true; refused(model(o), "an empty curve that shows a bone"); }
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

    // hits: bone 1 hangs on bone 0, which moves in another way here: both get a hidden copy of the disc's own
    const std::vector<int> hb = {1};
    B hit = fixed; CHECK(skin_model_hits(&hit, good, hb, &why)); CHECK(skin_model_check(hit, &why)); CHECK(skin_model_same_travel(hit, good));
    const auto times = [](const B& b, const char* t) { int n = 0; for (auto i = b.begin(); (i = std::search(i, b.end(), t, t + std::strlen(t))) != b.end(); ++i) n++; return n; };
    CHECK(times(hit, "_hit_") == 2 && times(hit, "_hit_000") == 1 && times(hit, "_hit_001") == 1 && times(hit, "_hit_002") == 0);
    CHECK(skin_model_same_hits(hit, good, hb)); CHECK(!skin_model_same_hits(fixed, good, hb));
    { B b = hit; CHECK(skin_model_hits(&b, good, hb, &why)); CHECK(b == hit); }                                  // a second time changes nothing
    { B b = good; CHECK(skin_model_hits(&b, good, hb, &why)); CHECK(b == good); CHECK(skin_model_same_hits(good, good, hb)); }   // the disc's own needs none
    { B b = fixed; CHECK(skin_model_hits(&b, good, {2}, &why)); CHECK(b == fixed); }                             // a bone that moves as on the disc
    { Opt m; m.other = 5.0008f; B b = model(m); CHECK(!skin_model_same_hits(b, good, hb)); CHECK(skin_model_hits(&b, good, hb, &why)); CHECK(b == good); }   // the same movement, rounded another way: the disc's bytes, no copies
    { Opt m = o2; m.other = 6.f; B b = model(m); CHECK(skin_model_hits(&b, model(m), hb, &why)); CHECK(skin_model_hits(&b, good, hb, &why));
      B c = b; CHECK(!skin_model_same_hits(c, fixed, hb)); CHECK(!skin_model_hits(&c, fixed, hb, &why)); CHECK(c == b); }   // hidden bones that are not this disc's
    { Opt m = o2; m.bones = 127; Opt r; r.bones = 127; B b = model(m); const B was = b; CHECK(!skin_model_hits(&b, model(r), hb, &why)); CHECK(b == was); }   // 129 bones
    {   // the disc has the motions in one model and the mesh in another; the game poses the mesh's bones, so that one counts and all get the copies
        Opt d; d.mesh_bones = 3; d.place = 2.f; const B two = model(d); CHECK(skin_model_check(two, &why)); CHECK(skin_model_same_hits(two, two, hb));
        Opt m = d; m.mesh_bones = 5; m.place = 3.f; const B was = model(m); B b = was; CHECK(!skin_model_same_hits(was, two, hb));
        CHECK(skin_model_hits(&b, two, hb, &why)); CHECK(skin_model_check(b, &why)); CHECK(times(b, "_hit_001") == 2 && times(b, "_hit_000") == 2 && times(b, "_hit_pad") == 2);
        CHECK(skin_model_same_hits(b, two, hb)); CHECK(!skin_model_same_hits(b, was, hb));
        m.mesh_bones = 0; b = model(m); CHECK(skin_model_hits(&b, two, hb, &why)); CHECK(times(b, "_hit_001") == 1 && skin_model_same_hits(b, two, hb));   // a costume with all in one model
        m.place = 2.0004f; m.mesh_bones = 5; b = model(m); CHECK(skin_model_hits(&b, two, hb, &why)); CHECK(times(b, "_hit_") == 0 && b == model([&] { Opt x = m; x.place = 2.f; return x; }()));
    }
    CHECK(std::search(hit.begin(), hit.end(), "\x02\0HT", "\x02\0HT" + 4) != hit.end());   // the mark the running game finds them by: kHitMark + the number + 1
    {   // a motion that leaves out what others move takes it from the places in the model with the motions, not from the mesh's
        Opt d; d.mesh_bones = 3; d.place = 2.f; d.rest = 4.f; const B disc = model(d); CHECK(skin_model_same_hits(disc, disc, hb));
        const auto at = [&](const B& b, float x) { const B w = cmd(0x8048, floats({x, 0, 0})); int n = 0; for (auto i = b.begin(); (i = std::search(i, b.end(), w.begin(), w.end())) != b.end(); ++i) n++; return n; };
        Opt m = d; m.rest = 5.f; B b = model(m); CHECK(!skin_model_same_hits(b, disc, hb)); CHECK(skin_model_hits(&b, disc, hb, &why)); CHECK(at(b, 4.f) == 2 && at(b, 5.f) == 1 && skin_model_same_hits(b, disc, hb));
        m = d; m.mesh_bones = 0; b = model(m); CHECK(skin_model_same_hits(b, disc, hb));   // all in one model, the same places
        m.place = 3.f; b = model(m); CHECK(skin_model_hits(&b, disc, hb, &why)); CHECK(at(b, 4.f) == 2 && at(b, 2.f) == 1 && skin_model_same_hits(b, disc, hb));
    }
    { Opt m; m.other = 6.f; B a = model(m); m.spare = 4; B b = model(m); CHECK(a.size() < b.size()); CHECK(skin_model_hits(&a, good, hb, &why)); CHECK(skin_model_hits(&b, good, hb, &why)); CHECK(a == b); }   // curves that nothing uses make room for the copies
    { Opt m = o2; m.shown = kHitMark + 1; B b = model(m); CHECK(!skin_model_hits(&b, good, hb, &why)); CHECK(!skin_model_same_hits(b, good, hb)); m.shown = 1; b = model(m); CHECK(skin_model_hits(&b, good, hb, &why)); }   // a mark on a bone of its own
    {   // showing and hiding a bone is no movement, and would overwrite the mark
        Opt d; d.blink = true; const B disc = model(d); CHECK(skin_model_same_hits(good, disc, hb));
        B b = fixed; CHECK(skin_model_hits(&b, disc, hb, &why)); CHECK(skin_model_same_hits(b, disc, hb));
        for (uint32_t i : {3u, 4u}) { const B line = words({ref(4, i), 0x42}); CHECK(std::search(b.begin(), b.end(), line.begin(), line.end()) == b.end()); }
    }
    {   // a hidden bone shown or hidden by a motion loses its mark, and hits would follow the costume: refused, also in a motion the disc does not have
        const auto aimed = [&](const B& from, uint32_t was, uint32_t now) { B b = from; const B a = words({ref(4, was), 0x42}), z = words({ref(4, now)}); int n = 0;
            for (auto i = b.begin(); (i = std::search(i, b.end(), a.begin(), a.end())) != b.end(); ++i) { std::copy(z.begin(), z.end(), i); n++; } CHECK(n > 0); return b; };
        Opt m = o2; m.blink = true; B b = model(m); CHECK(skin_model_hits(&b, good, hb, &why) && skin_model_same_hits(b, good, hb));
        for (uint32_t bone : {3u, 4u}) CHECK(!skin_model_same_hits(aimed(b, 1, bone), good, hb));
        m.motions = 3; b = model(m); CHECK(skin_model_hits(&b, good, hb, &why) && skin_model_same_hits(b, good, hb));
        const B move = words({ref(4, 0), 0x48}); const auto last = std::find_end(b.begin(), b.end(), move.begin(), move.end()); const B to = words({ref(4, 3)}); std::copy(to.begin(), to.end(), last);
        CHECK(!skin_model_same_hits(b, good, hb));
        m = Opt(); m.blink = true; m.other = 1e9f; refused(model(m), "a value to show a bone that could pass for a mark");
    }
    { Opt m; m.blink = true; const B b = model(m); B c = b; const B a = words({ref(4, 1), 0x42}), z = words({ref(8, 1)}); const auto i = std::search(c.begin(), c.end(), a.begin(), a.end()); std::copy(z.begin(), z.end(), i); refused(c, "a motion of a missing material"); }
    { B b = good; const B a = words({ref(7, 0), 3, 3, 1}), z = words({ref(7, 0), 3, 0, 0xF0000000u}); const auto i = std::search(b.begin(), b.end(), a.begin(), a.end()); CHECK(i != b.end()); if (i != b.end()) std::copy(z.begin(), z.end(), i); refused(b, "a draw of nothing, four billion times"); }
    { B b = fixed; CHECK(!skin_model_hits(&b, good, {7}, &why) || b == fixed); }                                 // a bone the disc's model does not have

    std::mt19937 rng(1);
    int accepted = 0;
    for (int i = 0; i < 20000; i++) {
        B b = skin; const int n = 1 + int(rng() % 3);
        for (int k = 0; k < n; k++) b[rng() % (i % 2 ? 900 : b.size())] = uint8_t(rng());
        if (i % 7 == 0) b.resize(rng() % b.size());
        accepted += skin_model_check(b, &why);
        B t = b; if (skin_model_travel(&t, good, &why)) CHECK(skin_model_same_travel(t, good));
        skin_model_same_travel(good, b);
        B u = b; if (skin_model_hits(&u, good, hb, &why) && skin_model_check(b, &why)) CHECK(skin_model_same_hits(u, good, hb));
        skin_model_same_hits(good, b, hb);
    }
    std::printf("skin_model: %s (%d of 20000 damaged models still valid)\n", g_bad ? "FAILED" : "ok", accepted);
    return g_bad != 0;
}
