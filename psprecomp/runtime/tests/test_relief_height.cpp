#include "psp_relief_height.h"
#include <cstdio>
static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)

int main() {
    uint64_t id = 0; ReliefRule r;
    CHECK(!psp_relief_parse("", &id, &r)); CHECK(!psp_relief_parse("# floor", &id, &r));
    CHECK(!psp_relief_parse("e9a1672dcb6eced8 grid 0.5 256 256", &id, &r));      // a grid needs six numbers
    CHECK(!psp_relief_parse("e9a1672dcb6eced8 grid 0.5 0 256 16 8 8 0", &id, &r));   // no zero pitch
    CHECK(!psp_relief_parse("e9a1672dcb6eced8 rects 0.5 1 2 3", &id, &r)); CHECK(!psp_relief_parse("nothex raised 1", &id, &r));
    CHECK(psp_relief_parse("e9a1672dcb6eced8 grid 0.5 256 256 16 7 7 0  # Old Chaos Shrine floor", &id, &r));
    CHECK(id == 0xe9a1672dcb6eced8ull && r.kind == ReliefRule::Grid && r.depth == 0.5f && r.v.size() == 6);

    // a dark slab with a bright line on it: the slab and its line are one flat face, only the joint is cut
    std::vector<uint8_t> px(512 * 512 * 4, 40);
    auto put = [&](int x, int y, uint8_t c) { for (int k = 0; k < 3; k++) px[(y * 512 + x) * 4 + k] = c; };
    for (int y = 0; y < 512; y++) for (int x = 240; x < 247; x++) put(x, y, 220);
    int w = 0, h = 0;
    auto m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    auto at = [&](int x, int y) { return m[size_t(y * h / 512) * w + x * w / 512]; };
    CHECK(w == 256 && h == 256);
    CHECK(at(128, 128) == 255); CHECK(at(242, 128) >= 250); CHECK(at(255, 128) <= 130); CHECK(at(128, 255) <= 130); CHECK(at(384, 384) == 255);
    CHECK(at(0, 128) <= 130 || at(511, 128) <= 130);                             // the pattern goes on over the texture's edge

    CHECK(!psp_relief_parse("1 grid 0.6 256 256 16 7 7 0 104 149", &id, &r));   // notches: from, to, depth
    CHECK(psp_relief_parse("1 grid 0.6 256 256 16 7 7 0 104 149 13", &id, &r));   // each side of a slab has a notch that belongs to the joint
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(126, 10) <= 110); CHECK(at(126, 243) <= 110); CHECK(at(10, 126) <= 110); CHECK(at(243, 126) <= 110); CHECK(at(382, 266) <= 110);
    CHECK(at(60, 14) == 255); CHECK(at(200, 240) == 255); CHECK(at(126, 28) == 255); CHECK(at(14, 60) == 255); CHECK(at(255, 128) <= 110);

    CHECK(psp_relief_parse("1 joints 1", &id, &r));                             // a brick wall: narrow dark line cut, wide dark face not
    for (auto& c : px) c = 160;
    for (int y = 0; y < 512; y++) { for (int x = 100; x < 108; x++) put(x, y, 60); for (int x = 300; x < 420; x++) put(x, y, 120); }
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(104, 200) < 100); CHECK(at(200, 200) > 250); CHECK(at(360, 200) > 250);

    CHECK(psp_relief_parse("1 raised 1", &id, &r));                             // a lattice: the bright bars stand out
    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) put(x, y, x % 128 < 24 ? 220 : 70);
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(140, 200) > at(200, 200) + 100);
    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) put(x, y, (x + 32) % 128 < 24 ? 220 : 70);   // no bar starts right on the edge
    CHECK(psp_relief_repeats(px.data(), 512, 512) == 3);                        // bars every 128 texels go on over both edges
    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) put(x, y, (y < 256) == ((x + 32) % 128 < 64) ? 220 : 70);
    CHECK(psp_relief_repeats(px.data(), 512, 512) == 1);                        // the top edge does not go on where the bottom one ends
    CHECK(psp_relief_repeats(px.data(), 1, 1) == 3);
    m = psp_relief_height(px.data(), 1, 1, r, &w, &h); CHECK(w == 1 && h == 1 && m.size() == 1);
    CHECK(psp_relief_height(px.data(), 0, 0, r, &w, &h).empty());
    CHECK(psp_relief_default(true, true) == 1); CHECK(psp_relief_default(false, false) == 1); CHECK(psp_relief_default(false, true) == 3);
    std::puts(bad ? "FAILED" : "relief heights: ok");
    return bad != 0;
}
