// Host unit test for runtime/nt_cloth.cpp: a flat cape of 2 chains on one bone. (a real one's file as argument: only read and timed)
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "../runtime/nt_cloth.h"
using Bytes = std::vector<uint8_t>;
template <class T> void put(Bytes& b, T v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); b.insert(b.end(), p, p + sizeof v); }
bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }

int main(int argc, char** argv) {
    // bones: 0 chest at (0, 2, 0), 1-2 and 3-4 the chains; the sheet hangs behind it at z -0.2 from y 2 down to y 1
    const uint32_t C = 5, R = 7;
    const float place[5][3] = {{0, 2, 0}, {-.4f, 2, -.2f}, {-.4f, 1.5f, -.2f}, {.4f, 2, -.2f}, {.4f, 1.5f, -.2f}};
    Bytes b;
    for (char c : {'N', 'T', 'C', 'L'}) b.push_back(uint8_t(c));
    for (uint32_t v : {1u, 5u, C, R, 121u, 2u, 0u, 0u}) put(b, v);
    for (const auto& p : place) for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) put(b, c == 3 ? p[r] : c == r ? 1.f : 0.f);
    for (uint32_t c = 0; c < C; c++) { for (float x : {-.4f, .4f}) { put(b, 0u); for (float v : {x, 0.f, -.2f}) put(b, v); } put(b, float(c) / 4.f); }
    for (uint32_t c = 0; c < C; c++) for (uint32_t r = 0; r < R; r++) for (float v : {-.4f + .2f * float(c), 2.f - float(r) / 6.f, -.2f}) put(b, v);
    for (uint32_t i = 0; i < C * R; i++) put(b, .05f);
    for (int i = 0; i < 121; i++) { for (float v : {-.5f + .1f * float(i % 11), 2.f - .1f * float(i / 11), -.1f, 0.f, 0.f, -1.f}) put(b, v); for (int k = 0; k < 3; k++) put(b, 0u); for (float w : {1.f, 0.f, 0.f}) put(b, w); }
    for (uint32_t k : {0u, 1u}) { put(b, 4u * k); put(b, 2u); put(b, 1u + 2u * k); put(b, 2u + 2u * k); for (float v : {0.f, 3.f, 6.f, 1.f, 1.f}) put(b, v); }
    const dissidia::NtCloth c = dissidia::nt_cloth(b);
    assert(c.ok() && c.chains.size() == 2 && near(c.far[R - 1], 1.f) && near(c.chains[0].size[0], .5f));
    for (size_t n = 0; n < b.size(); n++) assert(!dissidia::nt_cloth(Bytes(b.begin(), b.begin() + long(n))).ok());

    float w[5 * 16] = {};
    const auto stand = [&] { for (int i = 0; i < 5; i++) { for (int k = 0; k < 16; k++) w[16 * i + k] = k % 5 == 0 ? 1.f : 0.f; for (int k = 0; k < 3; k++) w[16 * i + 12 + k] = place[i][k]; } };
    const float down[3] = {0, -1, 0}, still[3] = {0, 0, 0}, gust[3] = {0, 0, -5};
    stand();
    dissidia::NtClothState s;
    for (int i = 0; i < 200; i++) s.step(c, w, 16, down, still, 0.f, 1.f);
    s.pose(c, w, 16);
    for (int i = 1; i < 5; i++) { assert(near(w[16 * i], 1.f, .02f) && near(w[16 * i + 5], 1.f, .02f)); for (int k = 0; k < 3; k++) assert(near(w[16 * i + 12 + k], place[i][k], .02f)); }   // stands as at rest
    for (int i = 0; i < 90; i++) { stand(); s.step(c, w, 16, down, gust, 0.f, 1.f); }
    s.pose(c, w, 16);
    assert(w[16 * 2 + 14] < -.45f && w[16 * 2 + 13] > 1.55f && near(w[16 * 1 + 14], -.2f, .02f));         // the wind of a run lifts it, its top stays
    stand();
    for (int i = 0; i < 300; i++) s.step(c, w, 16, down, still, 0.f, 1.f);
    s.pose(c, w, 16);
    assert(near(w[16 * 2 + 13], 1.5f, .03f));                                                             // and it comes to rest again
    stand();
    const float through[3] = {0, 0, 4};
    for (int i = 0; i < 200; i++) s.step(c, w, 16, down, through, 0.f, 1.f);
    for (uint32_t i = 0; i < C * R; i++) if (i % R > 0 && i % R < 5) assert(s.x[3 * i + 2] < -.1f);        // pressed on the back, not through it
    for (int k = 0; k < 3; k++) w[5 * k] = 0.f;                                                            // a bone the game hides
    for (int i = 0; i < 20; i++) s.step(c, w, 16, down, still, .2f, 4.f);
    s.pose(c, w, 16);
    for (float x : w) assert(std::isfinite(x));

    for (int a = 1; a < argc; a++) {
        std::ifstream f(argv[a], std::ios::binary);
        const dissidia::NtCloth r = dissidia::nt_cloth({std::istreambuf_iterator<char>(f), {}});
        assert(r.ok());
        std::vector<float> m(16 * r.bind.size());
        const auto rest = [&] { for (size_t i = 0; i < r.bind.size(); i++) { dissidia::store(r.bind[i], &m[16 * i]); m[16 * i + 15] = 1.f; } };
        rest();
        dissidia::NtClothState t; t.step(r, m.data(), 16, down, still, 0.f, 1.f);
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < 300; i++) t.step(r, m.data(), 16, down, still, 0.f, 1.f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 300.;
        t.pose(r, m.data(), 16);
        float off = 0.f, fast = 0.f;
        for (const auto& k : r.chains) for (uint32_t i : k.bones) for (int x = 0; x < 3; x++) off = std::max(off, std::fabs(m[16 * i + 12 + size_t(x)] - r.bind[i].t[x]));
        for (float v : t.v) fast = std::max(fast, std::fabs(v));
        std::printf("%s: %u x %u, %zu of the skin, %.3f ms a tick; at rest its bones are up to %.0f cm from the model's, %.3f m/s\n", argv[a], r.columns, r.rows, r.skin.size(), ms, 100.f * off, fast);
    }
    std::puts("nt_cloth ok");
}
