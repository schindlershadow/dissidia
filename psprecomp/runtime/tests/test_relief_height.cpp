#include "psp_relief_height.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)

int main() {
    uint64_t id = 0; ReliefRule r;
    CHECK(!psp_relief_parse("", &id, &r)); CHECK(!psp_relief_parse("# floor", &id, &r));
    CHECK(!psp_relief_parse("e9a1672dcb6eced8 grid 0.5 256 256", &id, &r));      // a grid needs six numbers
    CHECK(!psp_relief_parse("e9a1672dcb6eced8 grid 0.5 0 256 16 8 8 0", &id, &r));   // no zero pitch
    CHECK(!psp_relief_parse("e9a1672dcb6eced8 rects 0.5 1 2 3", &id, &r)); CHECK(!psp_relief_parse("nothex raised 1", &id, &r));
    CHECK(psp_relief_parse("c74afdd6f9c00af4 crystal 0.9  # one stone", &id, &r) && r.kind == ReliefRule::Crystal && r.crystal() == 0.9f);
    CHECK(psp_relief_parse("0ffabf7e0e6f930a crystal 0.3 1", &id, &r) && r.crystal() == -0.3f);      // several parts in one picture
    CHECK(!psp_relief_parse("0ffabf7e0e6f930a crystal 0.3 1 2", &id, &r)); CHECK(!psp_relief_parse("0ffabf7e0e6f930a crystal 1.5", &id, &r)); CHECK(!psp_relief_parse("0ffabf7e0e6f930a crystal 0.3 2", &id, &r));
    CHECK(psp_relief_parse("0ffabf7e0e6f930a raised 0.4", &id, &r) && r.crystal() == 0);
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

    CHECK(!psp_relief_parse("1 bowls 1 100 100", &id, &r)); CHECK(!psp_relief_parse("1 bowls 1 100 100 0", &id, &r));   // x y radius
    CHECK(psp_relief_parse("1 bowls 1 100 100 30 500 300 20", &id, &r));        // craters: a round hollow, the ground around it is flat
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(100, 100) < 20); CHECK(at(100, 118) > at(100, 100) + 40); CHECK(at(100, 118) < 250); CHECK(at(100, 134) == 255); CHECK(at(250, 250) == 255);
    CHECK(at(500, 300) < 20); CHECK(at(4, 300) < 250);                           // the second one goes on over the edge
    for (auto& c : px) c = 160;                                                 // pale brick: the mortar is only a little darker
    for (int y = 0; y < 512; y++) for (int x = 100; x < 106; x++) put(x, y, 142);
    CHECK(psp_relief_parse("1 joints 1", &id, &r)); m = psp_relief_height(px.data(), 512, 512, r, &w, &h); CHECK(at(103, 200) > 200);
    CHECK(psp_relief_parse("1 joints 1 5", &id, &r)); m = psp_relief_height(px.data(), 512, 512, r, &w, &h); CHECK(at(103, 200) < 120); CHECK(at(200, 200) > 250);
    CHECK(!psp_relief_parse("1 joints 1 0", &id, &r));
    CHECK(psp_relief_parse("1 framed 1 2", &id, &r));                           // brick between bright pillars: the pillar stands out, the mortar is cut deeper than the brick
    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) put(x, y, x < 100 ? 200 : y % 64 < 6 ? 40 : 80);
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(90, 220) > at(130, 220) + 40); CHECK(at(300, 220) > at(300, 195) + 40);

    CHECK(!psp_relief_parse("1 bars 1 10 10", &id, &r)); CHECK(!psp_relief_parse("1 bars 1 10 10 20 20 0", &id, &r));   // x0 y0 x1 y1 half width
    CHECK(psp_relief_parse("1 bars 1 50 0 50 512 20 200 200 300 300 10", &id, &r));   // a grate: the bars stay up, all else is deep, bright or not
    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) put(x, y, x > 380 ? 150 : 40);
    for (int y = 0; y < 512; y++) for (int x = 120; x < 126; x++) put(x, y, 220);
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(50, 100) == 255); CHECK(at(250, 250) == 255); CHECK(at(250, 280) < 20);  CHECK(at(123, 400) < 20); CHECK(at(450, 100) < 20); CHECK(at(160, 100) < 20);

    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) put(x, y, std::abs(x - 50) < 20 ? 230 : 40);   // ... as two layers: what the metal hides is filled in with the ground beside it
    CHECK(psp_relief_parse("1 bars 1 50 0 50 512 20", &id, &r)); m = psp_relief_layers(px.data(), 512, 512, r, &w, &h);
    auto two = [&](int x, int y, int k) { return int(m[(size_t(y) * size_t(w) + size_t(x)) * 4 + size_t(k)]); };
    CHECK(w == 512 && m.size() == size_t(w) * h * 4); CHECK(two(50, 200, 0) < 60); CHECK(two(300, 200, 0) == 40);
    CHECK(two(50, 200, 3) == 255); CHECK(two(300, 200, 3) == 1); CHECK(two(65, 200, 3) > 140); CHECK(two(75, 200, 3) < 110); CHECK(std::abs(two(69, 200, 3) - 128) < 8);

    CHECK(!psp_relief_parse("1 plates 1 0", &id, &r)); CHECK(!psp_relief_parse("1 plates 1 40 200 0", &id, &r));   // coarseness, then r g b level
    CHECK(psp_relief_parse("1 plates 1 40 200 60 60 0.4", &id, &r));            // a mottled red panel in a dark frame, a groove in the frame: each is flat
    for (int y = 0; y < 512; y++) for (int x = 0; x < 512; x++) {
        const bool red = x > 100 && x < 300 && y > 100 && y < 400, groove = x > 400 && x < 420; const int n = (x / 12 * 7 + y / 12 * 5) % 4 * 6;   // blotches
        uint8_t* p = &px[size_t(y * 512 + x) * 4]; p[0] = uint8_t(red ? 200 + n : groove ? 20 : 90); p[1] = p[2] = uint8_t(red ? 60 + n / 3 : groove ? 20 : 90);
    }
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h); int lo = 255, hi = 0;
    for (int y = 120; y < 380; y += 4) for (int x = 120; x < 280; x += 4) { lo = std::min(lo, int(at(x, y))); hi = std::max(hi, int(at(x, y))); }
    CHECK(hi - lo <= 2); CHECK(std::abs(lo - 102) < 4); CHECK(at(410, 250) < 60); CHECK(at(350, 250) > at(410, 250) + 80); CHECK(at(350, 250) == at(460, 450));

    CHECK(!psp_relief_parse("1 ends 0 9", &id, &r)); CHECK(!psp_relief_parse("1 ends 0 9 9 0 0", &id, &r));   // where the picture stops the surface comes up to its painted level
    ReliefRule e; CHECK(psp_relief_parse("1 ends 1 20 20 0 512 512 512", &id, &e)); CHECK(e.kind == ReliefRule::Ends && e.ends.repeats == 1 && e.ends.lines.size() == 4);
    CHECK(psp_relief_parse("1 rects 1 0 0 200 512", &id, &r)); r.ends = e.ends; m = psp_relief_height(px.data(), 512, 512, r, &w, &h);
    CHECK(at(300, 511) == 0);                                                   // the shape itself stays, only the shift ends
    m = psp_relief_ends(w, h, 1, r); CHECK(at(300, 511) == 0); CHECK(at(300, 480) == 255); CHECK(at(300, 500) > 20 && at(300, 500) < 235); CHECK(at(300, 2) == 255);

    CHECK(psp_relief_parse("1 joints 1 -5", &id, &r));                          // below 0: the lines are light (white mortar)
    for (auto& c : px) c = 100;
    for (int y = 0; y < 512; y++) { for (int x = 100; x < 106; x++) put(x, y, 125); for (int x = 300; x < 306; x++) put(x, y, 70); }
    m = psp_relief_height(px.data(), 512, 512, r, &w, &h); CHECK(at(103, 200) < 120); CHECK(at(200, 200) > 250); CHECK(at(303, 200) > 250);
    CHECK(!psp_relief_parse("1 raised 4", &id, &r)); CHECK(psp_relief_parse("1 rects 2.5 0 0 200 512", &id, &r));   // up to three times the depth: the map uses its whole range
    CHECK(r.scale() == 2.5f); m = psp_relief_height(px.data(), 512, 512, r, &w, &h); CHECK(at(100, 100) == 255); CHECK(at(400, 100) == 0);
    CHECK(psp_relief_parse("1 rects 0.5 0 0 200 512", &id, &r)); CHECK(r.scale() == 1.0f);
    std::puts(bad ? "FAILED" : "relief heights: ok");
    {   // brick: a stain on a stone's face is no joint, a joint that runs over the edge of the picture is one
        std::vector<uint8_t> b(256 * 256 * 4, 160); auto dark = [&](int x0, int y0, int x1, int y1) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) for (int k = 0; k < 3; k++) b[size_t((y & 255) * 256 + (x & 255)) * 4 + size_t(k)] = 60; };
        dark(0, 100, 256, 104); dark(60, 40, 66, 46); dark(200, 236, 204, 276);
        CHECK(psp_relief_parse("1 joints 1", &id, &r)); const auto j = psp_relief_height(b.data(), 256, 256, r, &w, &h); auto at = [&](int x, int y) { return int(j[size_t(y * w + x)]); };
        CHECK(at(30, 102) < 60); CHECK(at(63, 43) > 240); CHECK(at(202, 245) < 90); CHECK(at(202, 10) < 90);
    }
    {   // two tiles cut from one wall, the second with much more frame in it: with a fixed range of brightness they agree where they meet, and the cells are deep
        const int n = 64; std::vector<uint8_t> a(size_t(n * n * 4), 255), b = a;
        const auto wall = [](int x, int y) { return x % 40 < 8 || y % 24 < 6 || x > 90 ? 200 : 80; };
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) for (int k = 0; k < 3; k++) { a[size_t((y * n + x) * 4 + k)] = uint8_t(wall(x, y)); b[size_t((y * n + x) * 4 + k)] = uint8_t(wall(x + n, y)); }
        uint64_t id; ReliefRule r; int w, h; CHECK(psp_relief_parse("1 raised 1 80 190", &id, &r)); CHECK(!psp_relief_parse("1 raised 1 190 80", &id, &r) && !psp_relief_parse("1 raised 1 80", &id, &r));
        psp_relief_parse("1 raised 1 80 190", &id, &r); r.ends.repeats = 0;
        const auto ha = psp_relief_height(a.data(), n, n, r, &w, &h), hb = psp_relief_height(b.data(), n, n, r, &w, &h);
        int worst = 0; for (int y = 10; y < 14; y++) worst = std::max(worst, std::abs(ha[size_t(y * n + n - 1)] - hb[size_t(y * n)]));
        CHECK(worst < 30); CHECK(ha[size_t(15 * n + 24)] < 20 && ha[size_t(15 * n + 3)] > 230);
    }
    for (const int f : {1, 2, 3, 4, 16}) {   // a smaller picture: the mean of each f x f pixels, a remainder at the right and below left out
        const int n = 41, m = 30; std::vector<uint8_t> a(size_t(n * m * 4)); for (size_t i = 0; i < a.size(); i++) a[i] = uint8_t(i * i * 31 + i / 7);
        const auto s = psp_relief_shrink(a.data(), n, m, f); const int sw = n / f, sh = m / f; CHECK(s.size() == size_t(sw * sh * 4)); bool same = true;
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) for (int c = 0; c < 4; c++) {
            int sum = 0; for (int j = 0; j < f; j++) for (int i = 0; i < f; i++) sum += a[size_t(((y * f + j) * n + x * f + i) * 4 + c)];
            same &= s[size_t((y * sw + x) * 4 + c)] == uint8_t(sum / (f * f));
        }
        CHECK(same);
    }
    {   // which height maps leave the graphics memory: the longest unused ones above the limit, never one of the stage just left
        std::vector<std::pair<uint64_t, uint32_t>> maps = {{1, 3}, {2, 1}, {3, 2}, {4, 3}, {5, 1}};
        auto d = psp_relief_drop(maps, 3, 3); std::sort(d.begin(), d.end()); CHECK((d == std::vector<uint64_t>{2, 5}));
        d = psp_relief_drop(maps, 1, 3); std::sort(d.begin(), d.end()); CHECK((d == std::vector<uint64_t>{2, 3, 5}));
        CHECK(psp_relief_drop(maps, 5, 3).empty());
    }
    return bad != 0;
}
