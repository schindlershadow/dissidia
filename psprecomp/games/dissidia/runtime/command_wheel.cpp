#include "command_wheel.h"
#include "prompt_glyphs.h"
#include <array>

namespace dissidia {
namespace {
constexpr float kTau = 6.2831853f, kIn = 0.25f, kOut = 0.45f, kDial = 31.f;
constexpr LayerColor kWhite{236, 238, 255, 1.f}, kViolet{104, 98, 226, 1.f}, kRed{255, 96, 88, 1.f}, kGreen{96, 244, 140, 1.f};
const char* const kNames[4] = {"Swords", "Polearms", "Greatswords", "Daggers"};      // the kinds of weapons as that game names them, in the order of ntmod/burst.py `rounds`. shortcut: his alone, give them in roster.txt with the next fighter who has a wheel
struct State { CommandWheel w; bool on = false; double since = -10., off = -10., at = -10., struck = -10.; bool good = false; int which = -1; } g_s[2];

using Poly = std::vector<std::array<float, 2>>;
bool inside(const Poly& p, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0]) in = !in;
    return in;
}
uint32_t rgba(float r, float g, float b, float a) {
    const auto q = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.f, 255.f) + 0.5f); };
    return q(r) | q(g) << 8 | q(b) << 16 | q(a * 255.f) << 24;
}
// the weapons as white shapes, 64 x 64, y up in the drawing
const std::vector<uint32_t>& weapon(int k) {
    static std::array<std::vector<uint32_t>, 4> all;
    std::vector<uint32_t>& out = all[static_cast<size_t>(k & 3)];
    if (!out.empty()) return out;
    const auto box = [](float x0, float y0, float x1, float y1) { return Poly{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; };
    const std::vector<Poly> sword{{{-.1f, -.3f}, {-.1f, .72f}, {0.f, .98f}, {.1f, .72f}, {.1f, -.3f}}, box(-.34f, -.42f, .34f, -.31f), box(-.055f, -.86f, .055f, -.42f), box(-.1f, -.97f, .1f, -.85f)};
    const std::vector<Poly> lance{box(-.045f, -1.05f, .045f, .4f), {{0.f, 1.08f}, {.17f, .62f}, {.06f, .36f}, {-.06f, .36f}, {-.17f, .62f}}, {{-.3f, .5f}, {-.05f, .3f}, {-.05f, .18f}}, {{.3f, .5f}, {.05f, .3f}, {.05f, .18f}}};
    const std::vector<Poly> great{{{-.21f, -.36f}, {-.25f, .7f}, {.02f, 1.04f}, {.21f, .8f}, {.17f, -.36f}}, box(-.3f, -.5f, .3f, -.38f), box(-.06f, -.98f, .06f, -.5f)};
    std::vector<Poly> shape = k == 0 ? sword : k == 1 ? lance : k == 2 ? great : std::vector<Poly>{};
    const float turn = k == 3 ? 0.f : 0.785398f;
    if (k == 3) for (float a : {0.72f, -0.72f}) for (const Poly& p : sword) { Poly q; for (const auto& v : p) { const float x = v[0] * 1.15f, y = v[1] * .95f; q.push_back({x * std::cos(a) + y * std::sin(a), -x * std::sin(a) + y * std::cos(a)}); } shape.push_back(q); }
    out.resize(64 * 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        int n = 0;
        for (int s = 0; s < 16; s++) {
            const float u = ((x + (s % 4 + .5f) / 4.f) / 32.f - 1.f) * 1.05f, v = (1.f - (y + (s / 4 + .5f) / 4.f) / 32.f) * 1.05f, c = std::cos(turn), d = std::sin(turn);
            for (const Poly& p : shape) if (inside(p, u * c - v * d, u * d + v * c)) { n++; break; }
        }
        out[static_cast<size_t>(y * 64 + x)] = rgba(255, 255, 255, n / 16.f);
    }
    return out;
}
constexpr int kPic = 320; constexpr float kReach = 1.72f;            // the dial's picture goes out to so many of its radii
// the dial of the Armiger: a dark disc with leaves of light round its hub, and four faint spires
const std::vector<uint32_t>& dial() {
    static std::vector<uint32_t> out;
    if (!out.empty()) return out;
    out.resize(kPic * kPic);
    const auto near = [](float d, float s) { return std::exp(-(d / s) * (d / s)); };
    for (int y = 0; y < kPic; y++) for (int x = 0; x < kPic; x++) {
        const float u = ((x + .5f) / kPic * 2.f - 1.f) * kReach, v = ((y + .5f) / kPic * 2.f - 1.f) * kReach, r = std::hypot(u, v), a = std::atan2(v, u);
        float line = 0.f, ground = 0.f;
        const auto leaves = [&](int n, float off, float r0, float r1, float wide) {
            const float step = kTau / n; float b = std::fmod(a + off + 4.f * kTau, step) - step / 2.f;
            const float along = r * std::cos(b), across = std::fabs(r * std::sin(b));
            if (along < r0 || along > r1) return;
            const float half = wide * std::sin(kTau / 2.f * (along - r0) / (r1 - r0));
            line = std::max(line, near(across - half, .014f)); line = std::max(line, .55f * near(across - half * .45f, .012f));
        };
        if (r < 1.f) {
            leaves(8, 0.f, .13f, .6f, .1f); leaves(8, kTau / 16.f, .3f, .95f, .13f); leaves(16, 0.f, .62f, .96f, .055f);
            line = std::max(line, .7f * near(r - .115f, .02f)); line = std::max(line, .35f * near(r - .64f, .012f));
            ground = std::min(1.f, (1.f - r) / .015f);
        } else {                                            // a spire on each side: lines that meet at its point
            const float p = std::max(std::fabs(u), std::fabs(v)), q = std::min(std::fabs(u), std::fabs(v));
            const float edge = 1.66f - p;
            if (edge > 0.f) for (int k = 0; k < 4; k++) line = std::max(line, .34f * near(q - edge * (.98f - .24f * k), .014f) * std::min(1.f, (r - 1.02f) / .06f));
        }
        const float s = r < 1.f ? .85f * line : line;
        const float al = r < 1.f ? std::max(.74f * ground, s * ground) : s;
        out[static_cast<size_t>(y * kPic + x)] = r < 1.f ? rgba(14 + 190 * s, 15 + 196 * s, 28 + 212 * s, al) : rgba(196, 200, 240, al);
    }
    return out;
}
// the smoke of light round it, two pictures that turn over into each other
const std::vector<uint32_t>& smoke(int which) {
    static std::array<std::vector<uint32_t>, 2> all;
    std::vector<uint32_t>& out = all[static_cast<size_t>(which & 1)];
    if (!out.empty()) return out;
    out.resize(kPic * kPic);
    const float o = which ? 2.1f : 0.f;
    for (int y = 0; y < kPic; y++) for (int x = 0; x < kPic; x++) {
        const float u = ((x + .5f) / kPic * 2.f - 1.f) * kReach, v = ((y + .5f) / kPic * 2.f - 1.f) * kReach, r = std::hypot(u, v), a = std::atan2(v, u);
        const float n = .5f + .2f * std::sin(5 * a + 7 * r + o) + .16f * std::sin(9 * a - 11 * r + 2.3f * o) + .12f * std::sin(17 * a + 16 * r + 1.7f * o + 2 * std::sin(3 * a)) + .1f * std::sin(31 * a - 23 * r + o);
        const float reach = 1.1f + .34f * n, d = r < 1.f ? (1.f - r) / .07f : (r - 1.f) / (reach - 1.f);
        const float k = d < 1.f ? (1.f - d) * (1.f - d) * (.35f + .9f * n) : 0.f;
        out[static_cast<size_t>(y * kPic + x)] = rgba(118 + 110 * k, 112 + 112 * k, 238, std::min(1.f, k));
    }
    return out;
}
void rim(MenuLayer& l, float cx, float cy, float r, float t, float frac, LayerColor c) {      // from twelve o'clock on, against the clock's hand: what is gone is on its right
    l.note(0x57484545u); for (float v : {cx, cy, r, t, frac, c.r, c.g, c.b, c.a, l.opacity, l.PX(0.f), l.PY(0.f), l.S()}) l.notef(v);
    if (!l.want_raster() || frac <= 0.f) return;
    const float px = l.PX(cx), py = l.PY(cy), pr = r * l.S(), pt = std::max(1.f, t * l.S());
    for (int y = std::max(0, static_cast<int>(py - pr - 2)); y <= std::min(l.height() - 1, static_cast<int>(py + pr + 2)); y++)
        for (int x = std::max(0, static_cast<int>(px - pr - 2)); x <= std::min(l.width() - 1, static_cast<int>(px + pr + 2)); x++) {
            const float dx = static_cast<float>(x) + .5f - px, dy = static_cast<float>(y) + .5f - py;
            float a = std::atan2(-dx, -dy); if (a < 0.f) a += kTau;
            if (a > frac * kTau) continue;
            const float k = std::clamp(pt * .5f + .5f - std::fabs(std::hypot(dx, dy) - (pr - pt * .5f)), 0.f, 1.f) * c.a;
            if (k > .003f) l.blend(x, y, c.r, c.g, c.b, k);
        }
}
LayerColor with(LayerColor c, float a) { c.a *= a; return c; }
void label(MenuLayer& l, const std::string& s, float em, float cx, float y, LayerColor c) {
    const float w = l.text(s, false, em, 0, 0, LayerColor{0, 0, 0, 0}, true);
    l.text(s, false, em, cx - w / 2 + .5f, y + .5f, LayerColor{0, 0, 12, .8f * c.a}); l.text(s, false, em, cx - w / 2, y, c);
}
float ramp(double t, double a, double b) { return static_cast<float>(std::clamp((t - a) / (b - a), 0., 1.)); }
float steps(float v, float n) { return std::round(v * n) / n; }       // (a picture of its own for each value)

void one(MenuLayer& l, const State& s, int side, double now, float mid, float out) {
    const CommandWheel& w = s.w;
    const float seen = steps(s.on ? ramp(now, s.since, s.since + kIn) : 1.f - ramp(now, s.off, s.off + kOut), 12.f);
    if (seen <= 0.f) return;
    const float was = l.opacity; l.opacity = was * seen;
    const float cx = side ? 411.f : 69.f, cy = 143.f, R = kDial, big = R * kReach, in = .59f * R, sr = .325f * R;
    const float t = w.t < 0.f ? -1.f : w.t + std::min(2.f, static_cast<float>(now - s.at) * 60.f);          // (the game says it 30 times a second)
    const bool ask = t >= 0.f;
    const float hot = steps(1.f - ramp(now, s.struck, s.struck + .7), 12.f), left = ask ? std::clamp(1.f - t / std::max(1.f, w.last), 0.f, 1.f) : 1.f;

    l.set_shift(mid + out);
    const float breathe = .5f + .5f * static_cast<float>(std::sin(now * 2.4));
    l.image(smoke(0).data(), kPic, kPic, 0, 0, kPic, kPic, cx - big, cy - big, 2 * big, 2 * big, steps(.4f + .6f * breathe, 10.f));
    l.image(smoke(1).data(), kPic, kPic, 0, 0, kPic, kPic, cx - big, cy - big, 2 * big, 2 * big, steps(1.f - .6f * breathe, 10.f));
    l.image(dial().data(), kPic, kPic, 0, 0, kPic, kPic, cx - big, cy - big, 2 * big, 2 * big, 1.f);
    layer_disc(l, cx, cy, R + .6f, LayerColor{8, 8, 20, .7f}, 2.8f);
    rim(l, cx, cy, R, 1.7f, steps(left, 96.f), ask && left < .3f ? kRed : kWhite);
    const LayerColor said = s.good ? kGreen : kRed;                         // what he pressed was right or wrong: round the whole dial, in the weapon's circle and in its name
    const float all = ask ? steps(1.f - ramp(now, s.struck, s.struck + .2), 12.f) : hot;        // (a late one: the next prompt is up at once, its time and its name must be seen)
    if (all > 0.f) { layer_disc(l, cx, cy, R + .6f, with(said, std::min(1.f, 1.6f * all)), 2.2f); layer_disc(l, cx, cy, R + 2.f + 7.f * (1.f - all), with(said, .8f * all), .5f + 1.5f * all); }
    static constexpr float kX[4] = {0, 1, 0, -1}, kY[4] = {-1, 0, 1, 0};
    for (int i = 0; i < std::min(w.rounds, 4); i++) {
        const float x = cx + in * kX[i], y = cy + in * kY[i];
        const bool hit = w.hit >> i & 1u, miss = w.miss >> i & 1u, wrong = hot > 0.f && w.wrong >> i & 1u, lit = i == w.lit && !hit && !miss, last = i == s.which && hot > 0.f;
        const float k = last || wrong ? .35f + .6f * hot : .35f;
        layer_disc(l, x, y, sr, lit ? LayerColor{84, 78, 200, .97f} : hit ? LayerColor{24, 132, 66, k} : miss || wrong ? LayerColor{170, 28, 36, k} : LayerColor{6, 7, 18, .72f});
        layer_disc(l, x, y, sr, lit ? kWhite : hit ? kGreen : miss || wrong ? with(kRed, last || wrong ? 1.f : .6f) : with(kViolet, 0.f), lit || last || wrong ? 1.1f : .7f);
        if (lit && ask) layer_disc(l, x, y, sr + 1.f + 3.f * steps(std::fmod(t / 20.f, 1.f), 10.f), with(kWhite, .8f * (1.f - steps(std::fmod(t / 20.f, 1.f), 10.f))), .8f);      // (it calls)
        const float half = .8f * sr;
        l.image(weapon(i).data(), 64, 64, 0, 0, 64, 64, x - half, y - half, 2 * half, 2 * half, lit || hit || last || wrong ? 1.f : miss ? .3f : .6f);
        if (last && s.good) layer_disc(l, x, y, sr + 9.f * (1.f - hot), with(kGreen, hot), .6f + 1.4f * hot);
    }
    for (int i = 0; i < 4; i++) {                                          // the D-pad: the way to press
        const bool lit = i == w.lit && ask; const float x = cx + 3.3f * kX[i], y = cy + 3.3f * kY[i], u = kX[i] != 0.f ? 2.f : 1.35f, v = kX[i] != 0.f ? 1.35f : 2.f;
        layer_round_box(l, x - u, y - v, x + u, y + v, .6f, lit ? kWhite : LayerColor{150, 154, 190, .55f}, lit ? kWhite : LayerColor{150, 154, 190, .55f});
    }
    // the gauge: a quarter a strike
    const float x0 = cx - 40.f, x1 = cx + 40.f, y0 = cy - 48.f, q = (x1 - x0) / static_cast<float>(std::max(1, w.rounds));
    const LayerColor halo = with(kViolet, .12f + .05f * steps(breathe, 5.f));
    for (int k = 4; k >= 1; k--) layer_round_box(l, x0 - k * 1.1f, y0 - 1.6f - k * .9f, x1 + k * 1.1f, y0 + 1.6f + k * .9f, 2.f + k, halo, halo);
    l.band(x0 - .8f, y0 - 1.9f, x1 + .8f, y0 + 1.9f, [](float, float) { return LayerColor{226, 228, 250, .95f}; });
    l.band(x0, y0 - 1.1f, x1, y0 + 1.1f, [](float, float) { return LayerColor{10, 10, 26, .95f}; });
    float full = 0.f; for (int i = 0; i < w.rounds; i++) if (w.hit >> i & 1u) full += i == s.which ? 1.f - hot * hot : 1.f;
    if (full > 0.f) l.band(x0, y0 - 1.1f, x0 + q * steps(full, 24.f), y0 + 1.1f, [](float, float) { return LayerColor{198, 202, 255, 1.f}; });
    for (int i = 1; i < w.rounds; i++) { const float x = x0 + q * static_cast<float>(i); layer_lines(l, {x, y0 - 2.2f, x + 1.5f, y0, x + 1.5f, y0, x, y0 + 2.2f, x, y0 + 2.2f, x - 1.5f, y0, x - 1.5f, y0, x, y0 - 2.2f}, .8f, LayerColor{20, 18, 44, 1.f}); }
    if (w.end || w.lit >= 0) label(l, w.end ? "Armiger" : kNames[w.lit & 3], 8.f, cx, cy + R + 11.f, !w.end && !ask && hot > 0.f ? said : kWhite);
    l.opacity = was;
}
}  // namespace

void command_wheel_set(int side, const CommandWheel* w) {
    State& s = g_s[side & 1];
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!w) { if (s.on) { s.on = false; s.off = now; s.w.t = -1.f; } return; }
    if (!s.on) { s.on = true; s.since = now; s.struck = -10.; s.w = CommandWheel(); }
    for (int i = 0; i < 4; i++) if (((w->hit | w->miss) & ~(s.w.hit | s.w.miss)) >> i & 1u) { s.struck = now; s.good = w->hit >> i & 1u; s.which = i; }
    if (w->t != s.w.t || w->lit != s.w.lit) s.at = now;
    s.w = *w;
}
bool command_wheel_shown(double now) { for (const State& s : g_s) if (s.on || now - s.off < kOut) return true; return false; }
void command_wheel_draw(MenuLayer& l, double now, float mid, const float sides[2]) { for (int i = 0; i < 2; i++) one(l, g_s[i], i, now, mid, sides[i]); }

}  // namespace dissidia
