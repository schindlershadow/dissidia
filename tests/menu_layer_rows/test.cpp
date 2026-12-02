#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <vector>
#include <string>
#include "psp_ge_draw.h"
#include "hle/psp_hle_font.h"
extern "C++" {
extern const unsigned char psp_ui_font_bodyb[1] = {0}; extern const unsigned long psp_ui_font_bodyb_len = 0;
extern const unsigned char psp_sans_regular[1] = {0}, psp_sans_bold[1] = {0}; extern const unsigned long psp_sans_regular_len = 0, psp_sans_bold_len = 0;
}
bool psp_font_host_files(std::string*, std::string*) { return false; }
// stubs of the publisher: the held image honours the row mask exactly like the real one
static std::vector<uint32_t> held; static int hw, hh; static uint64_t serial; static long compared_rows, compared_px, masked_calls, calls;
void ge_draw_set_game_layer_copies(const GeLayerCopy*, int) {}
void ge_draw_set_game_layer(const uint32_t* p, int w, int h) { ge_draw_set_game_layer_rows(p, w, h, nullptr); }
void ge_draw_set_game_layer_zones(const uint32_t* p, int w, int h, const uint16_t* zones) {   // copies ONLY the flagged strips: a strip wrongly left out shows as a difference
    calls++; if (zones) masked_calls++;
    if (held.size() == size_t(w) * h && hw == w && hh == h) { const int zw = ge_layer_zone_w(w); for (int y = 0; y < h; y++) for (int z = 0; z < kGeLayerZones; z++) { if (zones && !(zones[y] & (1u << z))) continue; const int z0 = z * zw, z1 = std::min(w, z0 + zw); if (z1 <= z0) continue; compared_px += z1 - z0; std::memcpy(&held[size_t(y) * w + z0], p + size_t(y) * w + z0, size_t(z1 - z0) * 4); } }
    else held.assign(p, p + size_t(w) * h), hw = w, hh = h;
    serial++;
}
void ge_draw_set_game_layer_rows(const uint32_t* p, int w, int h, const uint8_t* rows) {
    calls++; if (rows) masked_calls++;
    if (held.size() == size_t(w) * h && hw == w && hh == h) { for (int y = 0; y < h; y++) { if (rows && !rows[y]) continue; compared_rows++; compared_px += w; std::memcpy(&held[size_t(y) * w], p + size_t(y) * w, size_t(w) * 4); } }
    else held.assign(p, p + size_t(w) * h), hw = w, hh = h;
    serial++;
}
void ge_draw_clear_game_layer() { held.clear(); hw = hh = 0; serial++; }
uint64_t ge_draw_game_layer_serial() { return serial; }
bool ge_draw_game_layer_touch() { return hw > 0; }
#define dissidia dissidia_old
#include "old/menu_layer.h"
#undef dissidia
#include "menu_layer.h"
template <class L> struct CT; template <> struct CT<dissidia::MenuLayer> { using T = dissidia::LayerColor; }; template <> struct CT<dissidia_old::MenuLayer> { using T = dissidia_old::LayerColor; };
struct Rng { uint64_t s; uint32_t u() { s = s * 6364136223846793005ull + 1442695040888963407ull; return uint32_t(s >> 33); } float f() { return u() / 2147483648.f; } };
// a HUD-like frame: bars at the top and bottom, a few moving glows, images, plus sometimes nothing
static std::vector<uint32_t> tex;
template <class L> auto pin_use(L& l, int) -> decltype(l.use_pin(1ull), void()) { l.use_pin(1); }
template <class L> void pin_use(L&, long) {}
template <class L> auto pin_set(L& l, int) -> decltype(l.pin_here(1ull), void()) { l.pin_here(1); }
template <class L> void pin_set(L&, long) {}
template <class L> void draw(L& l, int frame, uint64_t seed, int mode) {
    using LayerColor = typename CT<L>::T;
    Rng r{seed};
    l.begin(3);
    if (mode == 1 && (frame / 4) % 5 == 4) return;           // an empty frame sometimes
    const int stat = mode == 2 ? 0 : frame;                      // mode 2: the same state many frames (cache hits)
    if (mode == 4) {   // the FFA result screen: a static full-screen ground (pinned in the new layer), rows that animate, a prefix primitive that changes now and then, a white fade at the end
        pin_use(l, 0);
        l.band(0, 0, 480, 272, [&](float, float) { return LayerColor{14, 10, 9, 1.f}; });
        l.image(tex.empty() ? nullptr : tex.data(), 64, 64, 0, 0, 64, 64, 0, 0, 480, 272, 1.f);
        l.band(0, 0, 480, 272, [&](float x, float y) { const float dx = (x - 240) / 240, dy = (y - 136) / 136; return LayerColor{0, 0, 0, std::min(0.55f, std::max(0.f, (dx * dx + dy * dy - 0.35f) * 0.45f))}; });
        pin_set(l, 0);
        const float head = frame < 40 ? frame / 40.f : 1.f + ((frame / 53) & 1) * 0.0f;   // the heading fades in, later changes once in a while (a prefix change)
        l.band(0, 20, 480, 36, [&](float, float) { return LayerColor{20, 28, 120, 0.9f * (frame % 97 == 96 ? 0.5f : head)}; });
        for (int i = 0; i < 4; i++) { if (frame < 20 * i) continue; const float k = std::min(1.f, (frame - 20 * i) / 30.f), y = 44 + 40 * i;
            l.band(4 + (1 - k) * 100, y, 476, y + 37, [&](float x, float yy) { return LayerColor{30 + x / 8, 36, 100 + (yy - y), 0.9f * k}; });
            l.glow(60 + 3 * (frame % 20), y + 18, 9, LayerColor{255, 255, 255, 0.5f}); }
        if (frame % 150 > 120) l.band(0, 0, 480, 272, [&](float, float) { return LayerColor{255, 255, 255, std::min(1.f, (frame % 150 - 120) / 30.f)}; });
        return;
    }
    if (mode == 3) {   // the tag team HUD: panels at the left and the right edge in the same rows, one of them animated every frame, the rest steady
        for (int s = 0; s < 2; s++) for (int i = 0; i < 3; i++) {
            const float x = s ? 480 - 80 : 4, y = 100 + 30 * i, a = (i == 1 && s == 0) ? 0.5f + 0.5f * float((frame % 9)) / 9.f : 0.9f;
            l.band(x, y, x + 76, y + 22, [&](float px, float py) { return LayerColor{30 + 60 * (px - x) / 76, 40 + py - y, 120, a}; });
            l.glow(x + 30, y + 10, 6, LayerColor{255, 200, 80, (i == 2 && s == 1) ? 0.3f + 0.05f * float(frame % 11) : 0.6f});
        }
        return;
    }
    for (int i = 0; i < 4; i++) {   // top bars
        const float x = 10 + 115 * i + (r.f() * 3), y = 6 + r.f() * 4;
        l.band(x, y, x + 100, y + 5 + 3 * r.f(), [&](float px, float) { return LayerColor{200 * (px - x) / 100, 90, 160, 0.9f}; });
        l.line(x, x + 100, y + 14, 1.5f, LayerColor{255, 255, 255, 0.6f});
    }
    for (int i = 0; i < 3; i++) {   // bottom
        const float x = 20 + 150 * i;
        l.band(x, 240, x + 120 + (stat % 17), 262, [&](float px, float py) { return LayerColor{40, 44 + py, 70, 0.7f * (0.5f + 0.5f * ((px - x) / 120))}; });
    }
    for (int i = 0; i < 6; i++) l.glow(30 + r.f() * 420 + stat % 7, (i & 1 ? 20 : 250) + r.f() * 10, 6 + 10 * r.f(), LayerColor{255, 200, 80, 0.8f});
    l.set_zoom(0.8f, 100, 100); l.glow(60, 130 + stat % 5, 12, LayerColor{80, 255, 120, 0.7f}); l.set_zoom(1, 0, 0);
    l.opacity = 0.5f;
    if (tex.empty()) { Rng q{5}; tex.resize(64 * 64); for (auto& t : tex) t = q.u() | (q.u() & 1 ? 0xff000000u : 0x80000000u); }
    if (r.u() & 1) l.image(tex.data(), 64, 64, 0, 0, 64, 64, 200 + r.f() * 4, 120, 40, 40, 0.9f);
    l.opacity = 1.f;
}
template <class L> std::vector<std::vector<uint32_t>> run(bool cache, bool inc, int mode, int frames, double* ms) {
    L l("t", cache); l.incremental = inc; held.clear(); hw = hh = 0;
    std::vector<std::vector<uint32_t>> out; Rng seq{99};
    auto t0 = std::chrono::steady_clock::now();
    for (int f = 0; f < frames; f++) {
        uint64_t seed = mode == 2 ? 7 + (f / 6) % 3 : seq.u();
        draw(l, f, seed, mode); l.publish();
        if (!ms) out.push_back(held);
        if (f % 37 == 36) { l.clear(); }
    }
    if (ms) *ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / frames;
    return out;
}
int main() {
    int bad = 0;
    for (int cache = 0; cache < 2; cache++) for (int inc = 0; inc < 2; inc++) for (int mode = 0; mode < 5; mode++) {
        compared_rows = compared_px = masked_calls = calls = 0;
        auto a = run<dissidia_old::MenuLayer>(cache, inc, mode, 200, nullptr);
        long cr_old = compared_px; compared_rows = compared_px = masked_calls = calls = 0;
        auto b = run<dissidia::MenuLayer>(cache, inc, mode, 200, nullptr);
        bool same = a.size() == b.size(); int firstbad = -1;
        for (size_t i = 0; same && i < a.size(); i++) if (a[i] != b[i]) { same = false; firstbad = int(i); }
        std::printf("cache=%d inc=%d mode=%d: %s%s (publishes %ld, masked %ld, pixels compared old %ld new %ld)\n", cache, inc, mode, same ? "IDENTICAL" : "DIFFERENT frame ", same ? "" : std::to_string(firstbad).c_str(), calls, masked_calls, cr_old, compared_px);
        bad += !same;
    }
    for (int cache = 0; cache < 2; cache++) {
        for (int mode = 0; mode < 5; mode += mode == 0 ? 3 : 1) {
        double mo, mn; run<dissidia_old::MenuLayer>(cache, false, mode, 20, &mo); run<dissidia::MenuLayer>(cache, false, mode, 20, &mn);
        run<dissidia_old::MenuLayer>(cache, false, mode, 300, &mo); run<dissidia::MenuLayer>(cache, false, mode, 300, &mn);
        std::printf("scale 3 %s, cache=%d: old %.3f ms/frame, new %.3f ms/frame\n", mode == 4 ? "result screen" : mode == 3 ? "side panels" : "HUD-like", cache, mo, mn);
        }
    }
    return bad;
}
