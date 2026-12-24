// Host test of Watch mode's decoders (runtime/watch_stream.h, watch_json.h). With an argument: a replay.bin from the spectator server, whose totals are printed.
#include "../runtime/watch_json.h"
#include "../runtime/watch_stream.h"
#include <cstdio>
#include <fstream>
#include <iterator>

static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %d: %s\n", __LINE__, #c); bad++; } } while (0)
using Bytes = std::vector<uint8_t>;

static void put(Bytes& b, uint64_t v, int n) { for (int i = 0; i < n; i++) b.push_back(uint8_t(v >> (8 * i))); }
static Bytes head(uint8_t type, uint32_t tick, uint8_t x) { Bytes b{type}; put(b, tick, 4); b.push_back(x); return b; }
static void fighter(Bytes& b, int x, int brv, uint16_t script) {   // schema.py FIGHTER
    put(b, uint16_t(x), 2); put(b, uint16_t(-64), 2); put(b, 32, 2); b.push_back(128); put(b, script, 2); put(b, 59, 2); put(b, 7, 2);
    put(b, 6602, 2); put(b, uint16_t(brv), 2); b.push_back(100); b.push_back(255); put(b, watch::F_EX, 2); b.push_back(1);
}
static void rec(Bytes& out, const Bytes& r) { put(out, r.size(), 4); out.insert(out.end(), r.begin(), r.end()); }

static Bytes sample() {
    Bytes f; const char info[] = "{\"stage\":12}"; Bytes i{0}; i.insert(i.end(), info, info + sizeof info - 1); rec(f, i);
    Bytes k = head(1, 10, 0); fighter(k, -96, -5, 101); fighter(k, 64, 900, 40000); rec(f, k);
    Bytes d = head(2, 11, 0); put(d, 1 << 3 | 1, 2); put(d, uint16_t(-128), 2); d.push_back(64); put(d, 0, 2); rec(f, d);      // fighter 0: x and yaw
    Bytes e = head(3, 11, 5); e.push_back(0); e.push_back(1); put(e, uint32_t(-3), 4); e.push_back(2); e.push_back('h'); e.push_back('i'); rec(f, e);
    Bytes n = head(5, 11, 2);
    for (uint8_t kind : {uint8_t(7), uint8_t(4)}) {   // the stage Bravery, and fighter 1's assist running script 0x0204
        n.push_back(0); n.push_back(1); n.push_back(kind); put(n, 1460, 2); n.push_back(0); put(n, 32, 2); put(n, 0, 2); put(n, uint16_t(-32), 2); n.push_back(9); n.push_back(0); n.push_back(4); n.push_back(2); n.push_back(1);
    }
    rec(f, n);
    Bytes l = head(2, 13, 0); put(l, 0, 2); put(l, 0, 2); rec(f, l);   // (tick 12 was never sent)
    return f;
}

int main(int argc, char** argv) {
    if (argc > 1) {
        std::ifstream in(argv[1], std::ios::binary); const Bytes b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        watch::Stream s; const bool ok = s.load(b.data(), b.size()); watch::Json j; const bool js = watch::Json::parse(s.info, j);
        std::printf("%s, info %s, ticks %zu (%u..%u), events %zu, entity records %zu\n", ok ? "whole" : "DAMAGED", js ? "ok" : "BAD", s.ticks.size(), s.ticks.empty() ? 0 : s.ticks.front().tick, s.ticks.empty() ? 0 : s.ticks.back().tick, s.events.size(), s.ents.size());
        return ok && js ? 0 : 1;
    }
    const Bytes f = sample();
    watch::Stream s; CHECK(s.load(f.data(), f.size()));
    CHECK(s.info == "{\"stage\":12}"); CHECK(s.ticks.size() == 3);
    CHECK(s.find(9) == -1); CHECK(s.find(10) == 0); CHECK(s.find(12) == 1); CHECK(s.find(99) == 2);
    const watch::Fighter *a = s.at(0, 0), *b = s.at(1, 0), *c = s.at(2, 1);
    CHECK(a && a->x == -3.f && a->y == -2.f && a->z == 1.f && a->yaw == 128 && a->script == 101 && a->brv == -5 && a->hp == 6602 && a->mtime == 7 && a->flags == watch::F_EX);
    CHECK(b && b->x == -4.f && b->yaw == 64 && b->script == 101 && b->brv == -5);      // the rest is kept
    CHECK(c && c->x == 2.f && c->script == 40000 && c->brv == 900 && c->target == 1);
    CHECK(!s.at(0, 2) && !s.at(3, 0) && !s.at(-1, 0));
    CHECK(s.events.size() == 1 && s.events[0].type == 5 && s.events[0].value == -3 && s.events[0].extra == "hi");
    CHECK(!s.ents_at(10)); const watch::Ents* e = s.ents_at(12);
    CHECK(e && e->stage_brv == 1460 && !e->assist[0].on && e->assist[1].on && e->assist[1].script == 0x0204 && e->assist[1].z == -1.f && e->assist[1].yaw == 9);
    { Bytes k = head(1, 11, 0); fighter(k, 0, 0, 1); fighter(k, 0, 0, 1); CHECK(s.add(k.data(), k.size()) && s.ticks.size() == 3); }   // a live rejoin repeats ticks
    // cut or damaged data never reads outside it (the sanitizers watch), and whole ticks before the damage stay
    for (size_t n = 0; n < f.size(); n++) { watch::Stream t; const Bytes cut(f.begin(), f.begin() + long(n)); t.load(cut.data(), cut.size()); CHECK(t.ticks.size() <= 3); }
    uint32_t r = 1; for (int i = 0; i < 20000; i++) { Bytes m = f; for (int q = 0; q < 3; q++) { r = r * 1664525u + 1013904223u; m[(r >> 8) % m.size()] = uint8_t(r >> 24); } watch::Stream t; t.load(m.data(), m.size()); }

    watch::Json j; CHECK(watch::Json::parse(R"({"a":[1,-2.5e1,"x\n\u00e9"],"b":{"c":true,"d":null}})", j));
    CHECK(j["a"].size() == 3 && j["a"][size_t(0)].i() == 1 && j["a"][size_t(1)].d() == -25.0 && j["a"][size_t(2)].s() == "x\n\xc3\xa9");
    CHECK(j["none"]["deeper"].s().empty() && j["a"][size_t(9)].i() == 0);
    for (const char* t : {"", "{", "{\"a\"", "[1,", "\"abc", "{\"a\":}", "nul"}) { watch::Json q; CHECK(!watch::Json::parse(t, q)); }
    { watch::Json q; watch::Json::parse(std::string(200000, '['), q); }   // deep nesting must not overflow the stack
    std::printf(bad ? "%d check(s) FAILED\n" : "watch stream: all checks passed\n", bad);
    return bad ? 1 : 0;
}
