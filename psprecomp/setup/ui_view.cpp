#include "ui_view.h"

#include <algorithm>
#include <cstring>

namespace ui {

static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }
static float frac(float x) { return x - std::floor(x); }
static Col mood_color(Mood m) { return m == Mood::Gold ? GOLD : m == Mood::Danger ? DANGER : CRYSTAL; }

// ------------------------------------------------------------------------------------------------------------ text field
void TextField::insert(const std::string& s) {
    for (int cp : code_points(s)) {
        if (cp < 0x20 || cp == 0x7F || cp == 0xFFFD || code_points(text).size() >= max) continue;
        const std::string c = utf8(cp);
        text.insert(caret, c);
        caret += c.size();
    }
}
void TextField::left() { if (caret) do caret--; while (caret && ((unsigned char)text[caret] & 0xC0) == 0x80); }
void TextField::right() { if (caret < text.size()) do caret++; while (caret < text.size() && ((unsigned char)text[caret] & 0xC0) == 0x80); }
void TextField::backspace() { const size_t e = caret; left(); text.erase(caret, e - caret); }
void TextField::del() { const size_t a = caret; right(); text.erase(a, caret - a); caret = a; }

std::string key_text(const TextField& f, int k) {
    static const char* plain = "1234567890qwertyuiopasdfghjkl'zxcvbnm,.?";
    static const char* shifted = "!@#$%&*()+QWERTYUIOPASDFGHJKL\"ZXCVBNM;:!";
    static const char* symbols = "1234567890/\\:-_~|=+*()[]{}<>'\"@#$%&^`;!?";
    if (k < 0 || k >= KEY_SHIFT) return k == KEY_SPACE ? " " : "";
    return std::string(1, (f.symbols ? symbols : f.shift ? shifted : plain)[k]);
}

// -------------------------------------------------------------------------------------------------------------- helpers
float View::toward(float& v, float goal, float seconds) {
    if (still || snap || std::fabs(goal - v) < .002f) { v = goal; return v; }
    v += (goal - v) * (1 - std::exp(-dt / seconds));
    animating = true;
    return v;
}

void View::settle() { snap = true; }

void View::renderer_gone() {
    if (still_sky) SDL_DestroyTexture(still_sky);
    still_sky = nullptr;
    g.close();
}

void View::grid(const Page& p) {
    wu = g.width_units();
    hu = g.height_units();
    side = std::max(64.f, (wu - 1500) / 2);
    const float in = wu - 2 * side;
    left_w = in * (p.layout == Layout::Side ? .38f : .37f);
    right_x = side + left_w + 56;
    right_w = wu - side - right_x;
    top = 64;
    bottom = hu - 64;
}

// ------------------------------------------------------------------------------------------------- backdrop and crystal
void View::sky() {
    const float w = (float)g.W, h = (float)g.H;
    g.triangles({{0, 0}, {w, 0}, {w, h * .45f}, {0, h * .45f}, {w, h}, {0, h}}, {BG_TOP, BG_TOP, BG_MID, BG_MID, BG_BOTTOM, BG_BOTTOM}, {0, 1, 2, 0, 2, 3, 3, 2, 4, 3, 4, 5});
    const float x = w * cx, y = h * cy, reach = std::max(w, h);
    g.glow(x, y, reach * .55f, {{0, alpha(mood, .22f)}, {.2f, alpha(mood, .145f)}, {.45f, alpha(mood, .06f)}, {1, alpha(mood, 0)}});
    for (int i = 0; i < 12; i++) {   // slowly turning rays
        const float a0 = (float)i * .5235988f + t * .0384f, a1 = a0 + .11f + .05f * std::sin(t * .4f + (float)i), l = reach * 1.2f;
        g.fill({{x, y}, {x + std::cos(a0) * l, y + std::sin(a0) * l}, {x + std::cos(a1) * l, y + std::sin(a1) * l}}, Gfx::solid(alpha(GOLD_LIGHT, .03f)));
    }
    g.stroke(Gfx::ellipse(w * .5f, h * .86f, w * .7f, h * .06f), U(1.2f), Gfx::solid(alpha(GOLD, .16f)), true);
    g.stroke(Gfx::ellipse(w * .5f, h * .86f, w * .85f, h * .11f), U(1.2f), Gfx::solid(alpha(mood, .10f)), true);
    if (crystal_a > .02f) wire_crystal(x, y, std::min(w, h) * .21f, crystal_a * .3f);
    uint32_t s = 12;
    auto rnd = [&] { s = s * 1103515245u + 12345u; return (float)((s >> 16) & 0x7FFF) / 32768.f; };
    for (int i = 0; i < 90; i++) {   // drifting motes of light
        const float mote_x = rnd(), y0 = rnd(), z = .25f + rnd() * .75f, ph = rnd() * 6.283f;
        const float yy = frac(y0 - energy * z + 64.f) * 1.04f - .02f, tw = .5f + .5f * std::sin(t * (1.2f + z) + ph), q = U(.7f + 1.3f * z);
        const float xx = mote_x + .01f * std::sin(t * .3f + ph);
        const Col c = i % 3 == 0 ? GOLD_LIGHT : mood;
        g.circle(xx * w, yy * h, q, alpha(c, .12f + .5f * tw * z));
        if (z > .85f) g.circle(xx * w, yy * h, q * 4, alpha(c, .08f * tw));
    }
    g.dither();
}

void View::backdrop(const Page& p) {
    const Page& b = p.under ? *p.under : p;
    const Col want = mood_color(b.mood);
    if (still || snap) mood = want;
    else if (mood != want) {
        const Col m = mix(mood, want, 1 - std::exp(-dt / .25f));
        mood = m == mood ? want : m;
        animating = true;
    }
    toward(crystal_a, b.big_crystal ? 1.f : 0.f, .2f);
    toward(cx, goal_x, .18f);
    toward(cy, goal_y, .18f);
    if (!still) energy += dt * (b.progress ? .06f : .012f);
    if (!g.software) { sky(); return; }
    // Without a GPU the sky is drawn once and kept: it is most of a frame's cost.
    char key[96];
    std::snprintf(key, sizeof key, "%dx%d %08x %.3f %.3f %.2f", g.W, g.H, mood, cx, cy, crystal_a);
    if (!still_sky || still_key != key) {
        if (still_sky) SDL_DestroyTexture(still_sky);
        still_sky = SDL_CreateTexture(g.r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, g.W, g.H);
        if (!still_sky) { sky(); return; }
        SDL_SetTextureBlendMode(still_sky, SDL_BLENDMODE_NONE);
        SDL_SetRenderTarget(g.r, still_sky);
        sky();
        g.flush();
        SDL_SetRenderTarget(g.r, nullptr);
        still_key = key;
    }
    g.flush();
    SDL_RenderCopy(g.r, still_sky, nullptr, nullptr);
}

void View::wire_crystal(float x, float y, float size, float a) {
    static const float V[6][3] = {{0, -1.6f, 0}, {0, 1.6f, 0}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}, {0, 0, -1}};
    static const int E[12][2] = {{0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {2, 3}, {3, 4}, {4, 5}, {5, 2}};
    const float ay = t * .35f + .6f, ax = .35f + .08f * std::sin(t * .5f), bob = std::sin(t * .8f) * size * .06f;
    P p[6];
    float z[6];
    for (int i = 0; i < 6; i++) {
        const float x1 = V[i][0] * std::cos(ay) + V[i][2] * std::sin(ay), z1 = -V[i][0] * std::sin(ay) + V[i][2] * std::cos(ay);
        const float y1 = V[i][1] * std::cos(ax) - z1 * std::sin(ax);
        z[i] = V[i][1] * std::sin(ax) + z1 * std::cos(ax);
        const float k = 3.2f / (3.2f + z[i]);
        p[i] = {x + x1 * size * k, y + bob + y1 * size * k};
    }
    auto orbit = [&](bool front) { g.stroke(Gfx::ellipse(x, y + bob, size * 1.55f, size * .32f, front ? 0 : 3.1416f, front ? 3.1416f : 6.2832f, -.21f, true), U(1.1f), Gfx::solid(alpha(GOLD, (front ? .38f : .18f) * a))); };
    orbit(false);
    const Col face = alpha(mood, .05f * a);
    for (int f = 0; f < 8; f++) g.triangles({p[f < 4 ? 0 : 1], p[2 + f % 4], p[2 + (f + 1) % 4]}, {face, face, face}, {0, 1, 2});
    for (const auto& e : E) {   // nearer edges brighter
        const float b = (.22f + .3f * (1 - ((z[e[0]] + z[e[1]]) * .5f + 1) / 2)) * a;
        g.line(p[e[0]].x, p[e[0]].y, p[e[1]].x, p[e[1]].y, U(5), alpha(mood, b * .25f));
        g.line(p[e[0]].x, p[e[0]].y, p[e[1]].x, p[e[1]].y, U(1.1f), alpha(mix(mood, WHITE, .4f), b));
    }
    orbit(true);
}

void View::ring(float x, float y, float rw, float rh, bool front, float speed) {
    const float rot = -.244f;
    g.stroke(Gfx::ellipse(x, y, rw, rh, front ? 0 : 3.1416f, front ? 3.1416f : 6.2832f, rot, true), U(front ? 1.4f : 1), Gfx::solid(alpha(GOLD, front ? .6f : .28f)));
    for (int k = 0; k < 2; k++) {   // two lights run around it
        const float a = t * speed + .9f + (float)k * 3.1416f, sy = std::sin(a);
        if ((sy > 0) != front) continue;
        const float dx = std::cos(a) * rw, dy = sy * rh, d = .75f + .25f * sy, px = x + dx * std::cos(rot) - dy * std::sin(rot), py = y + dx * std::sin(rot) + dy * std::cos(rot);
        g.circle(px, py, U(2.2f) * d, alpha(GOLD_LIGHT, .9f * d));
        g.circle(px, py, U(7) * d, alpha(GOLD_LIGHT, .18f * d));
    }
}

// The crystal of a page (ProgressEmblem.java): fills with light from the bottom. Centre x, y and height in pixels.
void View::emblem(float x, float y, float h, float fill_, Hero mode) {
    const Col c = mode == Hero::Failed ? DANGER : mode == Hero::Done ? GOLD : CRYSTAL;
    const float w = h * .58f, tp = y - h / 2, bt = y + h / 2, mid = tp + h * .44f, speed = mode == Hero::Spin ? 2.4f : 1.1f;
    const float lvl = mode == Hero::Spin ? .5f + .42f * std::sin(t * 1.6f) : fill_, pulse = .5f + .5f * std::sin(t * 2);
    g.glow(x, y, h * .85f, {{0, alpha(c, .20f + .07f * pulse)}, {.5f, alpha(c, .09f)}, {1, alpha(c, 0)}});
    ring(x, y, w * .95f, h * .14f, false, speed);
    const std::vector<P> gem = {{x, tp}, {x + w / 2, mid}, {x, bt}, {x - w / 2, mid}};
    g.fill(gem, [&](float, float py) { return mix(0x48FFFFFF, 0x20405080, (py - tp) / h); });
    g.triangles({{x, tp}, {x, mid}, {x - w / 2, mid}, {x + w / 2, mid}}, {0x18FFFFFF, 0x18FFFFFF, 0x18FFFFFF, 0x08FFFFFF}, {0, 1, 2, 0, 3, 1});
    if (lvl > .001f) {   // the light: columns between the crystal's edges, with a moving surface
        const float surf = bt - h * lvl, amp = lvl > .01f && lvl < .99f ? std::min(U(4), h * .02f) : 0, half = surf + (bt - surf) * .5f;
        const Col hi = mix(c, WHITE, .55f), lo = mix(c, 0xFF000000, .45f);
        auto shade = [&](float py) { return py < half ? mix(hi, c, (py - surf) / (half - surf)) : mix(c, lo, (py - half) / (bt - half)); };
        auto wave = [&](float px) { return surf + amp * std::sin((px - x) / U(12) + t * 3); };
        const int n = std::max(24, std::min(200, (int)w));
        std::vector<P> p;
        std::vector<Col> col;
        std::vector<int> ix;
        std::vector<P> line;
        for (int i = 0; i <= n; i++) {
            const float px = x - w / 2 + w * (float)i / (float)n, k = std::fabs(px - x) / (w / 2), gt = tp + (mid - tp) * k, gb = bt - (bt - mid) * k;
            const float y0 = std::min(gb, std::max(gt, wave(px))), y1 = std::min(gb, std::max(y0, half));
            for (float py : {y0, y1, gb}) { p.push_back({px, py}); col.push_back(shade(py)); }
            if (wave(px) > gt && wave(px) < gb) line.push_back({px, y0});
            if (i) { const int a = i * 3; for (int j : {a - 3, a, a + 1, a - 3, a + 1, a - 2, a - 2, a + 1, a + 2, a - 2, a + 2, a - 1}) ix.push_back(j); }
        }
        g.triangles(p, col, ix);
        g.stroke(line, U(1.6f), Gfx::solid(mix(c, WHITE, .75f)));
        for (int i = 0; i < 9; i++) {   // rising sparks
            const float ph = frac(t * .35f + (float)i * .13f), sy = bt - (bt - surf) * ph, room = (sy > mid ? (bt - sy) / (bt - mid) : (sy - tp) / (mid - tp)) * w / 2;
            g.circle(x + std::sin((float)i * 7.3f + t * .5f) * room * .7f, sy, U(1.3f), alpha(WHITE, .5f * (1 - ph)));
        }
    }
    const Col facet = alpha(mix(c, WHITE, .5f), .55f);
    g.line(x - w / 2, mid, x + w / 2, mid, U(1), facet);
    g.line(x, tp, x, bt, U(1), facet);
    g.stroke({{x - w / 2, mid}, {x, tp + h * .62f}, {x + w / 2, mid}}, U(1), Gfx::solid(facet));
    g.stroke(gem, U(2), Gfx::solid(alpha(mix(c, WHITE, .3f), .95f)), true);
    if (mode == Hero::Failed)
        g.stroke({{x - w * .08f, tp + h * .18f}, {x + w * .07f, tp + h * .36f}, {x - w * .1f, tp + h * .5f}, {x + w * .12f, tp + h * .66f}, {x - w * .02f, tp + h * .82f}}, U(1.6f), Gfx::solid(0xFFFFD9D2));
    ring(x, y, w * .95f, h * .14f, true, speed);
    if (mode == Hero::Done && done_t < 1.6f && !still) {   // a burst of rays when it is finished
        const float e = done_t / 1.6f, r0 = h * (.35f + .5f * e);
        for (int i = 0; i < 16; i++) { const float a = (float)i * .3927f + .2f; g.line(x + std::cos(a) * r0, y + std::sin(a) * r0, x + std::cos(a) * (r0 + h * .12f), y + std::sin(a) * (r0 + h * .12f), U(1.6f), alpha(GOLD_LIGHT, .7f * (1 - e))); }
        animating = true;
    }
}

void View::rule(float x, float y, bool centred) {   // the gold line with a diamond under a title
    if (centred) x -= 68;
    for (int k = 0; k < 2; k++) {
        const float a = k ? 74.f : 62.f, b = k ? 140.f : 0.f;
        g.stroke({{U(x + a), U(y)}, {U(x + b), U(y)}}, U(1.2f), [&](float px, float) { return alpha(GOLD, .85f * (1 - std::fabs(px - U(x + a)) / U(68))); });
    }
    g.fill(Gfx::diamond(U(x + 68), U(y), U(3.2f), U(4.5f)), Gfx::solid(GOLD_LIGHT));
}

// --------------------------------------------------------------------------------------------------------------- cards
// The chamfered panel with its gold frame (Card.java onDraw). Pixels.
void View::frame(Rect r, Col a, Col b, Col accent, float glow, float cut, float line, float base) {
    const std::vector<P> s = Gfx::chamfer(r.x, r.y, r.w, r.h, U(cut));
    g.fill(s, Gfx::vertical(r.y, r.y + r.h, a, b));
    if (glow > .01f) for (int i = 4; i >= 1; i--) g.stroke(s, U(2.6f * (float)i), Gfx::solid(alpha(accent, .075f * glow)), true);
    const Col f = alpha(accent, base + .6f * glow), f2 = alpha(accent, base * .6f + .4f * glow), light = mix(f, WHITE, .25f);
    g.stroke(s, U(line), [&](float x, float y) { return mix(light, f2, ((x - r.x) / r.w + (y - r.y) / r.h) / 2); }, true);
    const float c = U(cut);
    const Col tick = alpha(accent, .55f + .45f * glow);
    g.line(r.x + c * .1f, r.y + c * .9f, r.x + c * .9f, r.y + c * .1f, U(2), tick);
    g.line(r.x + r.w - c * .9f, r.y + r.h - c * .1f, r.x + r.w - c * .1f, r.y + r.h - c * .9f, U(2), tick);
}

void View::toggle(float x, float y, float on) {   // left edge, middle: pixels
    const float w = U(42), h = U(20), k = std::max(0.f, std::min(1.f, on));
    const std::vector<P> pill = Gfx::rounded(x, y - h / 2, w, h, h / 2);
    g.fill(pill, Gfx::solid(mix(0x30FFFFFF, alpha(CRYSTAL_DEEP, .85f), k)));
    g.stroke(pill, U(1), Gfx::solid(mix(0x50FFFFFF, CRYSTAL, k)), true);
    const float tx = x + h / 2 + (w - h) * k, q = h * .62f;
    if (k > .05f) g.circle(tx, y, q * 1.6f, alpha(CRYSTAL, .25f * k));
    const std::vector<P> thumb = Gfx::diamond(tx, y, q * .62f, q);
    g.fill(thumb, Gfx::solid(mix(0xFFB8BED0, 0xFFE9FFF7, k)));
    g.stroke(thumb, U(1), Gfx::solid(mix(0xFF7A8098, CRYSTAL_DEEP, k)), true);
}

static std::vector<P> clip_poly(std::vector<P> p, const std::vector<P>& by) {   // both convex and clockwise
    for (size_t i = 0; i < by.size() && !p.empty(); i++) {
        const P a = by[i], b = by[(i + 1) % by.size()];
        auto in = [&](P q) { return (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x); };
        std::vector<P> o;
        for (size_t k = 0; k < p.size(); k++) {
            const P c = p[k], d = p[(k + 1) % p.size()];
            const float ic = in(c), id = in(d);
            if (ic >= 0) o.push_back(c);
            if ((ic >= 0) != (id >= 0)) { const float f = ic / (ic - id); o.push_back({c.x + (d.x - c.x) * f, c.y + (d.y - c.y) * f}); }
        }
        p = o;
    }
    return p;
}

void View::shine(const std::vector<P>& shape, Rect r, float at) {   // a band of light that runs across once
    const float x = r.x + at * (r.w + r.h) - r.h, half = r.h * .55f, skew = r.h * .6f;
    for (int k = 0; k < 2; k++) {
        const float a = x + (k ? 0 : -half), b = a + half;
        const std::vector<P> band = clip_poly({{a + skew, r.y}, {b + skew, r.y}, {b, r.y + r.h}, {a, r.y + r.h}}, shape);
        g.fill(band, [&](float px, float py) { const float q = px - skew * (1 - (py - r.y) / r.h) - x; return alpha(0xFFFFF4D6, .17f * (1 - std::fabs(q) / half)); });
    }
}

float View::text_width(const Card& c, float w, bool sm, float* value_w) {   // units: the room for a card's title and summary
    float room = w - (c.icon == Icon::None ? 20.f : sm ? 56.f : 70.f) - 18;
    if (c.style != Style::Info && c.kind == Kind::Action && c.enabled) room -= 24;
    if (c.kind == Kind::Toggle) room -= 56;
    float vw = 0;
    if (!c.value.empty()) {
        vw = std::min(g.width(c.kind == Kind::Choice ? BOLD : BODY, 13, c.value) / g.u, room * .46f) + 1;
        room -= vw + (c.kind == Kind::Choice ? 64.f : 14.f);
    }
    if (value_w) *value_w = vw;
    return room;
}

float View::card_height(const Page& p, const Card& c, float w) {
    if (c.cols > 1) return 46;
    if (c.summary.empty()) return p.compact ? 44 : c.style == Style::Primary ? 64 : 50;
    if (p.compact && c.style != Style::Info && !c.pinned) return 58;
    const float lines = (float)g.wrap(BODY, 13, c.summary, U(text_width(c, w, false, nullptr)), 999, true).size();
    return std::max(c.style == Style::Primary ? 78.f : 64.f, 21 + 18.5f * lines + 25);
}

std::vector<View::Box> View::place(const Page& p, float w, float* total, float* pinned) {
    std::vector<Box> o(p.cards.size());
    const float gap = p.compact ? 8.f : 10.f;
    float y[2] = {0, 0};
    for (size_t i = 0; i < p.cards.size();) {
        const Card& c = p.cards[i];
        float& at = y[c.pinned ? 1 : 0];
        float label = 0;
        if (!c.section.empty()) { label = 24; at += at > 0 ? 12.f : 0.f; }
        at += label;
        const int n = std::max(1, c.cols);
        const float cw = (w - gap * (float)(n - 1)) / (float)n;
        float h = 0;
        size_t k = i;
        for (int j = 0; j < n && k < p.cards.size() && p.cards[k].cols == c.cols && p.cards[k].pinned == c.pinned && (k == i || p.cards[k].section.empty()); j++, k++) {
            const float in = p.cards[k].indent;
            o[k].r = {(cw + gap) * (float)j + in, at, cw - in, card_height(p, p.cards[k], cw - in)};
            o[k].label = label;
            h = std::max(h, o[k].r.h);
        }
        for (size_t j = i; j < k; j++) o[j].r.h = h;
        at += h + gap;
        i = k;
    }
    *total = std::max(0.f, y[0] - gap);
    *pinned = std::max(0.f, y[1] - gap);
    return o;
}

void View::draw_card(const Page& p, int i, Rect r, bool focus, bool live_page) {
    const Card& c = p.cards[(size_t)i];
    Anim& an = anims[p.key + "|" + std::to_string(i)];
    if (!an.seen) { an.seen = true; an.on = c.on ? 1.f : 0.f; an.focus = 0; }
    const float was = an.focus;
    toward(an.focus, focus ? 1.f : 0.f, .06f);
    if (focus && was < .02f && !still && !snap) an.shine = -.2f;
    toward(an.on, c.on ? 1.f : 0.f, .06f);
    toward(an.press, live_page && pressed == i ? 1.f : 0.f, .035f);
    if (an.shine < 1.2f) { an.shine += dt / .6f * 1.4f; animating = true; }
    const float ga = g.ga, F = an.focus, glow = std::max(F, c.pulse && !still ? .22f + .22f * std::sin(t * 1.75f) : 0.f);
    if (!c.enabled) g.ga *= .5f;
    const float card_y = r.y + r.h / 2;
    const float grow = U(4) * F - U(5) * an.press;
    r = {r.x - grow, r.y - grow * .3f, r.w + 2 * grow, r.h + grow * .6f};
    const Col accent = c.style == Style::Danger ? DANGER : GOLD;
    Col a = c.style == Style::Primary ? 0xE8473C26 : c.style == Style::Danger ? 0xC02A1420 : c.style == Style::Info ? 0x80101830 : PANEL_HI;
    Col b = c.style == Style::Primary ? 0xE81E1A2E : c.style == Style::Danger ? 0xC0160A12 : c.style == Style::Info ? 0x700A1024 : PANEL;
    if (c.style == Style::Primary) { a = mix(a, 0xF06A5930, F); b = mix(b, 0xF02F2838, F); }
    else if (c.style == Style::Danger) { a = mix(a, 0xF0522030, F); b = mix(b, 0xF02E121C, F); }
    else { a = mix(a, 0xF0344070, F * .45f); b = mix(b, 0xF0202A50, F * .45f); }
    frame(r, a, b, accent, glow, 12, c.style == Style::Primary ? 1.4f : 1 + .4f * F, c.style == Style::Primary ? .55f : .3f);
    if (an.shine > -.2f && an.shine < 1.2f) shine(Gfx::chamfer(r.x, r.y, r.w, r.h, U(12)), r, an.shine);

    const float h = r.h / g.u, w = (r.w - 2 * grow) / g.u, x0 = (r.x + grow) / g.u;
    const bool sm = c.cols > 1 || h < 49;
    float tx = x0 + 20;
    if (c.icon != Icon::None) {
        const float ix = r.x + U(sm ? 30 : 36), q = U(std::min(20.f, h * .36f));
        g.fill(Gfx::diamond(ix, card_y, q, q), Gfx::solid(alpha(accent, .08f + .1f * glow)));
        g.stroke(Gfx::diamond(ix, card_y, q, q), U(1), Gfx::solid(alpha(accent, .28f + .35f * glow)), true);
        g.icon(c.icon, ix, card_y, sm ? 17.f : 22.f, accent);
        tx = x0 + (sm ? 56.f : 70.f);
    }
    float end = x0 + w - 18, vw = 0;
    const float room = text_width(c, w, sm, &vw);
    if (c.style != Style::Info && c.kind == Kind::Action && c.enabled) { g.icon(Icon::Chevron, U(end - 6 + 2 * F), card_y, 15, alpha(accent, .5f + .5f * F)); end -= 24; }
    if (c.kind == Kind::Toggle) { toggle(U(end - 42), card_y, an.on); end -= 56; }
    if (!c.value.empty()) {
        const std::string v = g.elide(c.kind == Kind::Choice ? BOLD : BODY, 13, c.value, U(vw));
        const bool path = v.find('/') != std::string::npos || v.find('\\') != std::string::npos;
        if (c.kind == Kind::Choice) {
            const float cw = vw + 52, x = end - cw;
            const std::vector<P> chip = Gfx::rounded(U(x), card_y - U(14), U(cw), U(28), U(14));
            g.fill(chip, Gfx::solid(0x40E2C47A));
            g.stroke(chip, U(1), Gfx::solid(0x90E2C47A), true);
            if (c.enabled) { g.icon(Icon::Back, U(x + 14), card_y, 11, GOLD_LIGHT); g.icon(Icon::Chevron, U(x + cw - 14), card_y, 11, GOLD_LIGHT); }
            g.text(BOLD, 13, U(x + 26), card_y + U(4.6f), v, GOLD_LIGHT);
            if (live_page) { less_at[(size_t)i] = {U(x - 6), r.y, U(cw / 2 + 6), r.h}; more_at[(size_t)i] = {U(x + cw / 2), r.y, U(cw / 2 + 6), r.h}; }
        } else g.text_right(BODY, 13, U(end), card_y + U(4.6f), v, path ? TEXT_FAINT : TEXT_DIM);
    }
    const float size = sm ? 14.5f : c.style == Style::Quiet ? 15 : 16;
    const Col tc = c.style == Style::Primary ? GOLD_LIGHT : TEXT;
    const std::string title = g.elide(BOLD, size, c.title, U(room), c.kind == Kind::Action && p.compact);
    if (c.summary.empty()) g.text(BOLD, size, U(tx), card_y + U(size * .36f), title, tc);
    else {
        const int most = p.compact && c.style != Style::Info && !c.pinned ? 1 : 999;
        const float lines = (float)g.wrap(BODY, 13, c.summary, U(room), most, true).size(), y0 = card_y - U((21 + 18.5f * lines) / 2);
        g.text(BOLD, size, U(tx), y0 + U(15.5f), title, tc);
        g.para(BODY, 13, U(tx), y0 + U(22), c.summary, mix(TEXT_DIM, 0xFFD0D5E4, F), U(room), 1.42f, most, true);
    }
    g.ga = ga;
}

void View::bar(Rect k, float part, float at) {   // a scroll bar: part = how much is visible, at = where (0..1); units
    if (part >= 1) return;
    const float h = std::max(24.f, k.h * part);
    g.fill(Gfx::rounded(U(k.x), U(k.y), U(k.w), U(k.h), U(k.w / 2)), Gfx::solid(0x18FFFFFF));
    g.fill(Gfx::rounded(U(k.x), U(k.y + (k.h - h) * at), U(k.w), U(h), U(k.w / 2)), Gfx::solid(alpha(GOLD, .55f)));
}

void View::draw_list(const Page& p, int sel, float x, float w, float y0, float y1, bool centred, bool live_page) {
    float total, pinned;
    const std::vector<Box> at = place(p, w, &total, &pinned);
    const float pin_y = y1 - pinned, end = pinned > 0 ? pin_y - 14 : y1, room = end - y0;
    const bool scrolls = total > room + .5f;
    float yy = y0;
    if (!scrolls && centred) yy = y0 + (y1 - y0 - total - (pinned > 0 ? pinned + 14 : 0)) / 2;
    const float pin_at = !scrolls && centred ? yy + total + (total > 0 ? 14.f : 0.f) : pin_y;
    if (live_page) {
        list_max = scrolls ? total - room : 0;
        if (follow_focus && sel >= 0 && sel < (int)at.size() && !p.cards[(size_t)sel].pinned && scrolls) {
            const Box& b = at[(size_t)sel];
            if (sel == first_focus(p)) list_goal = 0;
            list_goal = std::min(list_goal, b.r.y - b.label - 10);
            list_goal = std::max(list_goal, b.r.y + b.r.h + 10 - room);
        }
        list_goal = std::max(0.f, std::min(list_goal, list_max));
        toward(list_y, list_goal, .07f);
        list_at = {U(x - 14), U(y0), U(w + 28), U(room)};
    }
    const float sy = live_page && scrolls ? list_y : 0;
    const float ga = g.ga, ox = g.ox;
    int shown = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (!pass && scrolls) g.push_clip({U(x - 14), U(y0 - 6), U(w + 28), U(room + 6)});
        for (size_t i = 0; i < p.cards.size(); i++) {
            if (p.cards[i].pinned != (pass == 1)) continue;
            const float top_y = pass ? pin_at : yy - sy;
            Rect r{x + at[i].r.x, top_y + at[i].r.y, at[i].r.w, at[i].r.h};
            if (!pass && scrolls && (r.y > end + 30 || r.y + r.h < y0 - 30)) continue;
            const float in = live_page && !still && !snap ? ease((change_t - .035f * (float)std::min(shown, 9)) / .26f) : 1;
            shown++;
            g.ga = ga * in;
            if (!pass && scrolls) g.ga *= .2f + .8f * clamp01((std::min(r.y + r.h, end) - std::max(r.y, y0 - 6)) / r.h);   // half-hidden cards fade
            g.ox = ox + U(forward ? 36.f : -36.f) * (1 - in);
            if (at[i].label > 0 && !p.cards[i].section.empty()) g.text(BOLD, 12, U(x), U(r.y - 13), p.cards[i].section, GOLD, .28f);
            const Rect q{U(r.x), U(r.y), U(r.w), U(r.h)};
            draw_card(p, (int)i, q, live_page && (int)i == sel, live_page);
            if (live_page) {
                Rect v = q;
                if (!pass && scrolls) { const float a = std::max(q.y, U(y0 - 6)), b = std::min(q.y + q.h, U(end)); v = {q.x, a, q.w, std::max(0.f, b - a)}; if (b <= a) v = {}; }
                card_at[i] = v;
            }
        }
        g.ga = ga;
        g.ox = ox;
        if (!pass && scrolls) g.pop_clip();
    }
    if (scrolls) {
        const Rect k{x + w + 14, y0, 4, room};
        bar(k, room / total, live_page && list_max > 0 ? list_y / list_max : 0);
        if (live_page) bar_at = {U(k.x - 8), U(k.y), U(20), U(k.h)};
    }
}

// ----------------------------------------------------------------------------------------------- the left side: the header
static std::pair<std::string, std::string> split_credit(const std::string& s) {   // an extra's help: what it does | who made it
    const size_t a = std::min(s.find("Credits: "), s.find("Credit: "));
    if (a == std::string::npos) return {s, ""};
    std::string h = s.substr(0, a);
    while (!h.empty() && h.back() == ' ') h.pop_back();
    return {h, s.substr(a)};
}

void View::draw_header(const Page& p, int sel, float x, float w, float y0, float y1) {
    float size = 34;
    while (size > 20 && (g.wrap(TITLE, size, p.title, U(w * .93f), 99).size() > 2 || [&] { for (const std::string& l : g.wrap(TITLE, size, p.title, U(w * .93f), 99)) if (g.width(TITLE, size, l, .05f) > U(w)) return true; return false; }())) size -= 1;
    const std::vector<std::string> title = g.wrap(TITLE, size, p.title, U(w * .93f), 99);
    const float lh = size * 1.22f, title_h = lh * (float)title.size();
    const float body_h = p.body.empty() ? 0 : (float)g.wrap(BODY, 15, p.body, U(w)).size() * std::round(15 * g.u * 1.5f) / g.u;
    const float tail_h = p.tail.empty() ? 0 : 14 + 26 + 16.5f * (float)p.tail.size();
    float detail_h = 0;   // room for the longest one, so nothing jumps while the focus moves
    if (!p.details) for (const Card& c : p.cards) if (!c.detail.empty()) detail_h = std::max(detail_h, 18 + 21 * (float)g.wrap(BODY, 14, c.detail, U(w)).size());
    const float text_h = 12 + 6 + title_h + 14 + 16 + body_h + detail_h + tail_h;
    float hero = p.hero == Hero::None ? 0 : p.tail.empty() ? 200.f : 160.f;
    hero = std::max(0.f, std::min(hero, y1 - y0 - text_h - 44));
    if (hero < 70) hero = 0;
    float y = p.details ? y0 + 8 : y0 + (y1 - y0 - text_h - (hero > 0 ? hero + 40 : 0)) / 2;
    if (hero > 0) {
        const float ex = x + w * .42f, ey = y + hero / 2;
        light_at(ex, ey);
        emblem(U(ex), U(ey), U(hero), level, p.hero);
        y += hero + 40;
    } else light_at(x + w * .6f, hu * .44f);
    g.text(BOLD, 12, U(x), U(y + 10), p.eyebrow, GOLD, .28f);
    y += 18;
    for (const std::string& l : title) { g.text(TITLE, size, U(x), U(y + lh * .82f), l, GOLD_LIGHT, .05f, .45f); y += lh; }
    y += 14;
    rule(x, y);
    y += 16;
    if (!p.body.empty()) y = g.para(BODY, 15, U(x), U(y), p.body, TEXT_DIM, U(w), 1.5f) / g.u;
    if (detail_h > 0 && sel >= 0 && sel < (int)p.cards.size() && !p.cards[(size_t)sel].detail.empty()) g.para(BODY, 14, U(x), U(y + 18), p.cards[(size_t)sel].detail, CRYSTAL, U(w), 1.5f);
    if (!p.tail.empty()) draw_tail(p.tail, x, y + 14, w);
    if (p.details && sel >= 0 && sel < (int)p.cards.size() && !p.cards[(size_t)sel].detail.empty()) {
        const Card& c = p.cards[(size_t)sel];
        const auto parts = split_credit(c.detail);
        y += 24;
        const float in = w - 40, lead = std::round(14 * g.u * 1.5f) / g.u, small = std::round(12.5f * g.u * 1.45f) / g.u;
        const float h1 = (float)g.wrap(BODY, 14, parts.first, U(in)).size() * lead, h2 = parts.second.empty() ? 0 : 10 + (float)g.wrap(BODY, 12.5f, parts.second, U(in)).size() * small;
        const float h = 56 + h1 + h2 + (c.note.empty() ? 0.f : 32.f) + 18;
        frame({U(x), U(y), U(w), U(h)}, 0xB0121A36, 0xA00A1024, GOLD, 0, 14, 1, .3f);
        g.icon(c.icon == Icon::None ? Icon::Info : c.icon, U(x + 32), U(y + 30), 22, c.style == Style::Danger ? DANGER : GOLD);
        g.text(BOLD, 16, U(x + 54), U(y + 36), g.elide(BOLD, 16, c.title, U(w - 72), false), TEXT);
        float q = y + 54;
        q = g.para(BODY, 14, U(x + 20), U(q), parts.first, 0xFFC4CADB, U(in), 1.5f) / g.u;
        if (h2 > 0) q = g.para(BODY, 12.5f, U(x + 20), U(q + 10), parts.second, TEXT_FAINT, U(in), 1.45f) / g.u;
        if (!c.note.empty()) { g.icon(Icon::Info, U(x + 28), U(q + 21), 15, CRYSTAL); g.text(BOLD, 12.5f, U(x + 42), U(q + 25.5f), g.elide(BOLD, 12.5f, c.note, U(w - 60), false), CRYSTAL); }
    }
}

static Col log_color(const std::string& s) {
    auto has = [&](const char* w) { return s.find(w) != std::string::npos; };
    if (has("error:") || has("ERROR") || has("FAILED") || has("Traceback")) return DANGER;
    if (has("warning:") || has("WARNING")) return WARN;
    if (s.rfind("[psp-build]", 0) == 0 || s.rfind("=====", 0) == 0 || s.rfind("== ", 0) == 0) return GOLD;
    if (s.rfind("$ ", 0) == 0 || s.rfind("+ ", 0) == 0) return SKY;
    return 0xFFC9CFDC;
}

static std::string plain(const std::string& s) {   // without terminal colour codes and other control characters
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == 27) { if (i + 1 < s.size() && s[i + 1] == '[') { i += 2; while (i < s.size() && !(s[i] >= '@' && s[i] <= '~')) i++; } }
        else if (s[i] == '\t') o += "    ";
        else if ((unsigned char)s[i] >= 0x20) o += s[i];
    }
    return o;
}

void View::draw_tail(const std::vector<std::string>& l, float x, float y, float w) {
    const float h = 26 + 16.5f * (float)l.size();
    const std::vector<P> s = Gfx::chamfer(U(x), U(y), U(w), U(h), U(14));
    g.fill(s, Gfx::solid(0xD0160709));
    g.stroke(s, U(1), Gfx::solid(alpha(DANGER, .35f)), true);
    for (size_t i = 0; i < l.size(); i++) { const std::string q = plain(l[i]); g.text(MONO, 11, U(x + 18), U(y + 25 + 16.5f * (float)i), g.elide(MONO, 11, q, U(w - 36)), log_color(q)); }
}

void View::track(const Page& p, float x, float y, float w) {   // the plan as segments, as wide as their share of the work (StepTrack.java)
    float total = 0;
    for (float k : p.weights) total += std::max(.02f, k);
    const float gap = 4, room = w - gap * (float)(p.weights.size() - 1);
    toward(step_part, p.step_part, .25f);
    for (size_t i = 0; i < p.weights.size(); i++) {
        const float s = room * std::max(.02f, p.weights[i]) / total, f = (int)i < p.step ? 1 : (int)i == p.step ? step_part : 0;
        const float q = std::min(4.f, s / 2);
        g.fill(Gfx::rounded(U(x), U(y), U(s), U(8), U(q)), Gfx::solid(0x30FFFFFF));
        const Col c = p.hero == Hero::Failed && (int)i == p.step ? DANGER : (int)i < p.step ? CRYSTAL_DEEP : CRYSTAL;
        if (f > 0) {
            const float fw = std::max(2 * q, s * f);
            g.fill(Gfx::rounded(U(x), U(y), U(fw), U(8), U(q)), [&](float px, float) { return mix(mix(c, WHITE, .45f), c, (px - U(x)) / U(s)); });
            if ((int)i == p.step && !still) {   // a shimmer on the running step
                const float sx = x + (frac(t * .45f) * 1.4f - .2f) * fw, half = std::max(8.f, fw * .12f);
                g.push_clip({U(x), U(y), U(fw), U(8)});
                g.triangles({{U(sx - half), U(y)}, {U(sx), U(y)}, {U(sx + half), U(y)}, {U(sx - half), U(y + 8)}, {U(sx), U(y + 8)}, {U(sx + half), U(y + 8)}}, {0xFFFFFF, 0x90FFFFFF, 0xFFFFFF, 0xFFFFFF, 0x90FFFFFF, 0xFFFFFF}, {0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4});
                g.pop_clip();
            }
        }
        x += s + gap;
    }
}

void View::draw_build(const Page& p) {
    const float x = side, w = left_w;
    float y = top + 14;
    light_at(x + 64, y + 72);
    emblem(U(x + 64), U(y + 72), U(140), level, p.hero);
    const float hx = x + 154, hw = w - 154;
    g.text(BOLD, 12, U(hx), U(y + 30), p.eyebrow, GOLD, .28f);
    float size = 26;
    while (size > 19 && g.width(TITLE, size, p.title, .04f) > U(hw)) size -= 1;
    const std::vector<std::string> title = g.wrap(TITLE, size, p.title, U(hw), 2);
    float ty = y + 63;
    for (const std::string& l : title) { g.text(TITLE, size, U(hx), U(ty), l, GOLD_LIGHT, .04f, .45f); ty += size * 1.2f; }
    ty = std::max(ty + 17, y + 104);
    const float px = g.text(TITLE, 30, U(hx), U(ty), p.percent, CRYSTAL, .02f);
    g.text(BOLD, 13.5f, px + U(14), U(ty - 1), p.step_text, GOLD);
    y += 166;
    track(p, x, y, w);
    y += 32;
    g.text(BOLD, 14, U(x), U(y), p.eta, CRYSTAL);
    g.text_right(BODY, 13, U(x + w), U(y), p.elapsed, TEXT_DIM);
    y = g.para(BODY, 14, U(x), U(y + 16), p.body, TEXT_DIM, U(w), 1.5f) / g.u + 16;
    const float room = bottom - 50 - 18 - y;   // above the buttons
    const int fit = std::max(1, (int)(room / 28)), n = (int)p.steps.size();
    int from = std::max(0, std::min(p.step - 1, n - fit));   // a long plan: the steps around the running one
    if (n <= fit) from = 0;
    for (int i = from; i < std::min(n, from + fit); i++) {
        const StepRow& s = p.steps[(size_t)i];
        const float m = y + 13;
        if (s.state == 2) g.icon(Icon::Check, U(x + 10), U(m), 16, CRYSTAL, 2);
        else {
            const std::vector<P> d = Gfx::diamond(U(x + 10), U(m), U(4.5f), U(6.5f));
            if (s.state == 0) g.stroke(d, U(1.2f), Gfx::solid(TEXT_FAINT), true);
            else { const Col c = s.state == 3 ? DANGER : CRYSTAL; g.circle(U(x + 10), U(m), U(11), alpha(c, .13f + (still ? .05f : .05f + .05f * std::sin(t * 3)))); g.fill(d, Gfx::solid(c)); }
        }
        const float nw = g.width(BODY, 12.5f, s.note) / g.u;
        const int f = s.state == 1 ? BOLD : BODY;
        g.text(f, 14, U(x + 32), U(m + 5), g.elide(f, 14, s.name, U(w - 44 - nw), false), s.state == 1 ? TEXT : s.state == 2 ? TEXT_DIM : TEXT_FAINT);
        g.text_right(BODY, 12.5f, U(x + w), U(m + 5), s.note, s.state == 1 ? CRYSTAL : TEXT_FAINT);
        y += 28;
    }
}

// ----------------------------------------------------------------------------------------------- the log and the release notes
void View::build_rows(const Page& p, float w) {   // w: units inside the panel
    if (p.log) {
        const int cols = std::max(20, (int)(U(w) / g.width(MONO, 12, "M")));
        const std::string key = "log " + std::to_string((size_t)p.log) + " " + std::to_string(p.log->gen) + " " + std::to_string(cols);
        if (key != rows_key) { rows.clear(); rows_lines = 0; rows_key = key; }
        for (; rows_lines < p.log->lines.size(); rows_lines++) {
            const std::string s = plain(p.log->lines[rows_lines]);
            const Col c = log_color(s);
            const std::vector<int> cp = code_points(s);
            size_t i = 0;
            do {
                std::string q;
                size_t n = std::min(cp.size(), i + (size_t)cols - (i ? 2 : 0));
                if (n < cp.size()) for (size_t k = n; k > i + (size_t)cols * 2 / 3; k--) if (cp[k - 1] == ' ' || cp[k - 1] == '/' || cp[k - 1] == '\\') { n = k; break; }   // between words when there is a space near the end
                for (; i < n; i++) q += utf8(cp[i]);
                rows.push_back({q, c, MONO, rows.empty() || n <= (size_t)cols ? 0.f : 16.f});
            } while (i < cp.size());
        }
        return;
    }
    const std::string key = "notes " + std::to_string(p.notes.size()) + " " + std::to_string((int)U(w));
    if (key == rows_key) return;
    rows.clear();
    rows_key = key;
    size_t a = 0;
    while (a <= p.notes.size()) {
        const size_t b = std::min(p.notes.size(), p.notes.find('\n', a));
        std::string l = p.notes.substr(a, b - a);
        a = b + 1;
        if (l.empty()) { if (!rows.empty()) rows.push_back({"", TEXT, BODY, 0}); continue; }
        const size_t hash = l.find_first_not_of('#');
        if (l[0] == '#' && hash != std::string::npos) {
            if (!rows.empty() && !rows.back().text.empty()) rows.push_back({"", TEXT, BODY, 0});
            for (const std::string& q : g.wrap(BOLD, 15, l.substr(l.find_first_not_of("# ") == std::string::npos ? hash : l.find_first_not_of("# ")), U(w))) rows.push_back({q, GOLD, BOLD, 0});
            continue;
        }
        const auto is_item = [&](size_t at) { for (const char* m : {"\xE2\x80\xA2 ", "- ", "* "}) if (p.notes.compare(at, std::strlen(m), m) == 0) return true; return false; };
        if (a < p.notes.size() && !is_item(a - l.size() - 1) && is_item(a)) {   // a line over a list is its heading
            if (rows.size() > 1 && !rows.back().text.empty() && !(rows.back().font == BOLD && rows.back().color == GOLD)) rows.push_back({"", TEXT, BODY, 0});
            for (const std::string& q : g.wrap(BOLD, 15, l, U(w))) rows.push_back({q, GOLD_LIGHT, BOLD, 0});
            continue;
        }
        bool item = false;
        for (const char* m : {"\xE2\x80\xA2 ", "- ", "* "}) if (l.rfind(m, 0) == 0) { l = l.substr(std::strlen(m)); item = true; break; }
        bool first = true;
        for (const std::string& q : g.wrap(BODY, 14, l, U(w - (item ? 18 : 0)))) { rows.push_back({q, item && first ? TEXT : 0xFFC4CADB, BODY, item ? (first ? -18.f : 18.f) : 0.f}); first = false; }
    }
}

void View::draw_panel(const Page& p, Rect k, bool live_page) {
    const std::vector<P> s = Gfx::chamfer(U(k.x), U(k.y), U(k.w), U(k.h), U(14));
    g.fill(s, Gfx::solid(0xD8050810));
    g.stroke(s, U(1), Gfx::solid(alpha(GOLD, .35f)), true);
    const float head = 40, lh = p.log ? 18.f : 22.f, pad_x = 18;
    g.icon(p.log ? Icon::Log : Icon::Info, U(k.x + 26), U(k.y + 21), 16, GOLD);
    g.text(BOLD, 12, U(k.x + 42), U(k.y + 25), p.log_title, GOLD, .16f);
    g.line(U(k.x + 1), U(k.y + head), U(k.x + k.w - 1), U(k.y + head), U(1), alpha(GOLD, .22f));
    build_rows(p, k.w - 2 * pad_x - 8);
    const float y0 = k.y + head + 6, room = k.h - head - 16, total = lh * (float)rows.size();
    if (live_page || (p.log && stick)) {   // the log goes on behind a dialog
        panel_max = std::max(0.f, total - room);
        if (p.log && stick) panel_y = panel_goal = panel_max;
        panel_goal = std::max(0.f, std::min(panel_goal, panel_max));
        toward(panel_y, panel_goal, .06f);
        if (live_page) panel_at = {U(k.x), U(k.y), U(k.w), U(k.h)};
    }
    g.push_clip({U(k.x + 4), U(y0), U(k.w - 8), U(room)});
    const int from = std::max(0, (int)(panel_y / lh));
    for (int i = from; i < (int)rows.size(); i++) {
        const float y = y0 + lh * (float)i - panel_y;
        if (y > y0 + room) break;
        const Row& q = rows[(size_t)i];
        const float x = k.x + pad_x + std::fabs(q.indent);
        if (q.indent < 0) g.fill(Gfx::diamond(U(x - 11), U(y + lh * .5f), U(2.6f), U(3.8f)), Gfx::solid(GOLD));
        g.text(q.font, p.log ? 12.f : q.font == BOLD ? 15.f : 14.f, U(x), U(y + lh * .5f + 4.6f), q.text, q.color);
    }
    g.pop_clip();
    if (rows.empty()) g.text(BODY, 13, U(k.x + pad_x), U(y0 + 18), p.log ? "Nothing yet." : "No release notes.", TEXT_FAINT);
    const Rect track_{k.x + k.w - 11, y0 + 4, 4, room - 12};
    if (total > room) {
        bar(track_, room / total, panel_max > 0 ? panel_y / panel_max : 0);
        if (live_page && !bar_at.w) bar_at = {U(track_.x - 8), U(track_.y), U(20), U(track_.h)};
    }
    if (p.log) {   // LIVE, or the way back to the newest line
        const bool tail = stick || total <= room;
        const std::string tag = tail ? (p.live ? "LIVE" : "END") : p.live ? "BACK TO LIVE" : "TO THE END";
        const float tw = g.width(BOLD, 11.5f, tag, .06f) / g.u + 38, x = k.x + k.w - 16 - tw, y = k.y + 9;
        const Col c = tail && !p.live ? TEXT_FAINT : tail ? CRYSTAL : GOLD;
        const Rect q{U(x), U(y), U(tw), U(23)};
        const std::vector<P> pill = Gfx::rounded(q.x, q.y, q.w, q.h, U(11.5f));
        g.fill(pill, Gfx::solid(mix(0xE0101830, alpha(c, .88f), q.has(mx, my) && !tail ? .4f : .18f)));
        g.stroke(pill, U(1), Gfx::solid(alpha(c, .5f)), true);
        g.circle(U(x + 14), U(y + 11.5f), U(3.2f), p.live && tail && !still ? alpha(c, .65f + .35f * std::sin(t * 4)) : c);
        g.text(BOLD, 11.5f, U(x + 24), U(y + 15.8f), tag, c, .06f);
        if (live_page && !tail) live_at = q;
    }
}

// ----------------------------------------------------------------------------------------------------------- text entry
void View::draw_text_page(const Page& p, int sel, bool live_page) {
    TextField& f = *p.field;
    const float w = std::min(880.f, wu - 2 * side), x = (wu - w) / 2;
    float y = top + 8;
    light_at(wu * .5f, hu * .3f);
    g.text(BOLD, 12, U(x), U(y + 10), p.eyebrow, GOLD, .28f);
    g.text(TITLE, 30, U(x), U(y + 48), p.title, GOLD_LIGHT, .05f, .45f);
    rule(x, y + 66);
    y = g.para(BODY, 14, U(x), U(y + 80), p.body, TEXT_DIM, U(w), 1.45f) / g.u + 14;
    const float osk_h = 5 * 46 + 4 * 8, fh = std::max(60.f, std::min(p.field->max > 220 ? 128.f : 60.f, bottom - y - osk_h - 20));
    const Rect box{U(x), U(y), U(w), U(fh)};
    frame(box, 0xE8080D1C, 0xE80C1226, GOLD, .55f, 12, 1.2f, .3f);
    if (live_page) field_at = box;
    // the text, wrapped by hand so that the caret has a place
    const float tx = U(x + 18), tw = U(w - 36), lh = 24;
    struct Ln { std::string s; size_t at; };
    std::vector<Ln> lines{{"", 0}};
    float lx = 0, car_x = 0;
    size_t car_line = 0, at = 0;
    for (int cp : code_points(f.text)) {
        const std::string c = utf8(cp);
        const float cw = g.width(BODY, 16, c);
        if (lx + cw > tw) {   // break after the last space of the line when there is one
            Ln& l = lines.back();
            const size_t sp = l.s.rfind(' ');
            Ln n{"", at};
            if (sp != std::string::npos && sp + 1 < l.s.size()) { n.s = l.s.substr(sp + 1); n.at = l.at + sp + 1; l.s.resize(sp + 1); }
            lines.push_back(n);
            lx = g.width(BODY, 16, n.s);
        }
        lines.back().s += c;
        lx += cw;
        at += c.size();
    }
    for (size_t i = 0; i < lines.size(); i++) if (f.caret >= lines[i].at) car_line = i;
    car_x = g.width(BODY, 16, lines[car_line].s.substr(0, std::min(lines[car_line].s.size(), f.caret - lines[car_line].at)));
    const int rows_fit = std::max(1, (int)((fh - 20) / lh)), first = std::max(0, (int)car_line - rows_fit + 1);
    const float y0 = rows_fit == 1 ? y + fh / 2 : y + 24;
    if (f.text.empty()) g.text(BODY, 16, tx, U(y0 + 5.6f), g.elide(BODY, 16, f.placeholder, tw), TEXT_FAINT);
    for (int i = first; i < std::min((int)lines.size(), first + rows_fit); i++) g.text(BODY, 16, tx, U(y0 + 5.6f + lh * (float)(i - first)), lines[(size_t)i].s, TEXT);
    const float cy_ = y0 + lh * (float)((int)car_line - first);
    if (still || frac(t * .9f) < .55f || snap) g.line(tx + car_x + U(1), U(cy_ - 10), tx + car_x + U(1), U(cy_ + 10), U(1.6f), CRYSTAL);
    if (!still) animating = true;   // the caret blinks
    y += fh + 20;
    if (!pad) { draw_list(p, sel, x, std::min(w, 520.f), y, bottom, false, live_page); return; }
    const float gap = 8, kw = (w - 9 * gap) / 10, kh = std::min(46.f, (bottom - y - 4 * gap) / 5);
    for (int k = 0; k < KEY_COUNT; k++) {
        Rect r;
        if (k < KEY_SHIFT) r = {x + (float)(k % 10) * (kw + gap), y + (float)(k / 10) * (kh + gap), kw, kh};
        else {
            static const int from[5] = {0, 1, 2, 7, 8}, span[5] = {1, 1, 5, 1, 2};
            const int i = k - KEY_SHIFT;
            r = {x + (float)from[i] * (kw + gap), y + 4 * (kh + gap), kw * (float)span[i] + gap * (float)(span[i] - 1), kh};
        }
        const Rect q{U(r.x), U(r.y), U(r.w), U(r.h)};
        const bool on = k == f.key, lit = (k == KEY_SHIFT && f.shift) || (k == KEY_SYMBOLS && f.symbols), done = k == KEY_DONE;
        frame(q, on ? 0xF0344070 : done ? 0xE8473C26 : lit ? 0xE0274B5A : PANEL_HI, on ? 0xF0202A50 : done ? 0xE81E1A2E : PANEL, GOLD, on ? 1.f : 0.f, 8, on ? 1.4f : 1, done ? .55f : .25f);
        const float mx_ = q.x + q.w / 2, my_ = q.y + q.h / 2;
        if (k == KEY_SHIFT) g.icon(Icon::Shift, mx_, my_, 20, lit ? CRYSTAL : GOLD_LIGHT);
        else if (k == KEY_BACK) g.icon(Icon::Backspace, mx_, my_, 22, GOLD_LIGHT);
        else g.text_mid(BOLD, k < KEY_SHIFT ? 17 : 14, mx_, my_ + U(k < KEY_SHIFT ? 6 : 5), k == KEY_SYMBOLS ? (f.symbols ? "abc" : "#+=") : k == KEY_SPACE ? "Space" : done ? "Done" : key_text(f, k), done || on ? GOLD_LIGHT : TEXT);
        if (live_page) key_at[(size_t)k] = q;
    }
}

// ------------------------------------------------------------------------------------------------------------- dialogs
void View::draw_dialog(const Page& p, int sel, bool live_page) {
    const float in = live_page && !still && !snap ? ease(change_t / .2f) : 1, ga = g.ga, oy = g.oy;
    g.ga = ga * in;
    g.triangles({{0, 0}, {(float)g.W, 0}, {(float)g.W, (float)g.H}, {0, (float)g.H}}, {0xB0020308, 0xB0020308, 0xB0020308, 0xB0020308}, {0, 1, 2, 0, 2, 3});
    float w = 520, total = 0, pinned = 0, size = 14.5f, body_h = 0;
    auto measure = [&] { place(p, w - 56, &total, &pinned); body_h = p.body.empty() ? 0 : (float)g.wrap(BODY, size, p.body, U(w - 56)).size() * std::round(size * g.u * 1.5f) / g.u; return 92 + body_h + (p.body.empty() ? 0.f : 22.f) + total + 28; };
    float h = measure();
    const float most = hu - 40;
    if (h > most) { w = std::min(820.f, wu - 80); size = 13; h = measure(); }
    int lines = 999;
    if (h > most) { lines = std::max(1, (int)((body_h - (h - most)) / (size * 1.5f))); body_h -= h - most; h = most; }
    const float x = (wu - w) / 2, y = (hu - h) / 2;
    g.oy = oy + U(18) * (1 - in);
    const Col accent = p.mood == Mood::Danger ? DANGER : GOLD;
    frame({U(x), U(y), U(w), U(h)}, 0xFA1C2648, 0xFA0B1028, accent, .25f, 16, 1.4f, .5f);
    const float ix = x + 52, iy = y + 48;
    g.fill(Gfx::diamond(U(ix), U(iy), U(23), U(23)), Gfx::solid(alpha(accent, .12f)));
    g.stroke(Gfx::diamond(U(ix), U(iy), U(23), U(23)), U(1), Gfx::solid(alpha(accent, .5f)), true);
    g.icon(p.dialog_icon == Icon::None ? Icon::Info : p.dialog_icon, U(ix), U(iy), 24, accent);
    float ts = 22;
    while (ts > 15 && g.width(TITLE, ts, p.title, .04f) > U(w - 90 - 28)) ts -= 1;
    g.text(TITLE, ts, U(x + 90), U(iy + ts * .36f), g.elide(TITLE, ts, p.title, U(w - 90 - 20), false), GOLD_LIGHT, .04f, .35f);
    if (!p.body.empty()) g.para(BODY, size, U(x + 28), U(y + 92), p.body, 0xFFC4CADB, U(w - 56), 1.5f, lines);
    const float keep = change_t;
    change_t = 9;   // the buttons come with the panel, not after it
    draw_list(p, sel, x + 28, w - 56, y + h - 28 - total, y + h - 28, false, live_page);
    change_t = keep;
    g.ga = ga;
    g.oy = oy;
}

// ----------------------------------------------------------------------------------------------- the top and bottom bars
float View::cap_width(const Hint& h) {
    if (pad) return h.pad == 'L' || h.pad == 'R' ? 30.f : h.pad == 'S' || h.pad == 'V' ? 42.f : 20.f;
    return h.key == "ud" || h.key == "lr" ? 24.f : std::max(22.f, g.width(BOLD, 11, h.key) / g.u + 12);
}

void View::key_cap(const Hint& h, float& x, float y, bool hover) {
    const float w = cap_width(h), m = U(x + w / 2);
    if (pad && std::strchr("ABXY", h.pad)) {
        const Col xb[4] = {0xFF9BE08A, 0xFFF08A7E, 0xFF8FC3FF, 0xFFF3D56B}, ps[4] = {0xFF9DB8F0, 0xFFF08A9E, 0xFFE6A5DC, 0xFF86EBCB};
        const int i = (int)(std::strchr("ABXY", h.pad) - "ABXY");
        const Col c = ps_pad ? ps[i] : xb[i];
        const std::vector<P> o = Gfx::ellipse(m, U(y), U(10), U(10));
        g.fill(o, Gfx::solid(hover ? 0xC0283460 : 0x60101830));
        g.stroke(o, U(1.2f), Gfx::solid(alpha(c, .8f)), true);
        static const Icon marks[4] = {Icon::PsCross, Icon::PsCircle, Icon::PsSquare, Icon::PsTriangle};
        if (ps_pad) g.icon(marks[i], m, U(y), 11, c, 1.6f);
        else g.text_mid(BOLD, 11.5f, m, U(y + 4.2f), std::string(1, h.pad), c);
    } else {
        const std::vector<P> s = Gfx::rounded(U(x), U(y - 10), U(w), U(20), U(pad ? 8 : 4));
        g.fill(s, Gfx::solid(hover ? 0xC0344070 : 0x401C2750));
        g.stroke(s, U(1), Gfx::solid(hover ? alpha(GOLD, .8f) : 0x60A9B0C4), true);
        if (h.key == "ud") g.icon(Icon::UpDown, m, U(y), 14, TEXT, 1.6f);
        else if (h.key == "lr") g.icon(Icon::LeftRight, m, U(y), 14, TEXT, 1.6f);
        else g.text_mid(BOLD, pad ? 10 : 11, m, U(y + 4), !pad ? h.key : h.pad == 'L' ? "LB" : h.pad == 'R' ? "RB" : h.pad == 'S' ? "Menu" : "View", TEXT);
    }
    x += w;
}

void View::draw_bars(const Page& p, bool live_page) {
    const float y = hu - 24;
    if (p.back) {
        const Rect q{U(side - 40), U(12), U(38), U(38)};
        const bool hover = live_page && q.has(mx, my);
        if (hover) g.circle(U(side - 22), U(31), U(16), 0x30E2C47A);
        g.icon(Icon::Back, U(side - 22), U(31), 20, hover ? WHITE : GOLD_LIGHT);
        if (live_page) back_at = {q.x, q.y, U(38 + 320), q.h};
    }
    g.text(TITLE, 13.5f, U(side), U(35.5f), "DISSIDIA 012  \xC2\xB7  RECOMP SETUP", GOLD, .14f);
    g.text_right(BODY, 12, U(wu - side), U(35), p.version, TEXT_FAINT);
    g.stroke({{0, U(hu - 48)}, {(float)g.W / 2, U(hu - 48)}, {(float)g.W, U(hu - 48)}}, U(1), [&](float px, float) { return alpha(GOLD, .05f + .2f * (1 - std::fabs(px / (float)g.W * 2 - 1))); });
    float x = wu - side;
    for (size_t i = p.hints.size(); i-- > 0;) {
        const Hint& h = p.hints[i];
        if (pad ? !h.pad : h.key.empty()) continue;
        const float tw = g.width(BODY, 12.5f, h.what) / g.u, w = cap_width(h) + 8 + tw;
        x -= w;
        const Rect q{U(x - 6), U(y - 16), U(w + 12), U(32)};
        const bool hover = live_page && h.act && q.has(mx, my);
        float kx = x;
        key_cap(h, kx, y, hover);
        g.text(BODY, 12.5f, U(kx + 8), U(y + 4.5f), h.what, hover ? TEXT : TEXT_DIM);
        if (live_page && h.act) hint_at[i] = q;
        x -= 20;
    }
    if (!p.footer.empty()) g.text(BODY, 12.5f, U(side), U(y + 4.5f), g.elide(BODY, 12.5f, p.footer, U(std::max(40.f, x - side))), TEXT_FAINT);
}

// ------------------------------------------------------------------------------------------------------------ a whole page
void View::draw_page(const Page& p, int sel, bool live_page) {
    grid(p);
    if (p.under) {
        const bool f = follow_focus;
        draw_page(*p.under, -1, false);
        follow_focus = f;
        draw_dialog(p, sel, live_page);
        return;
    }
    draw_bars(p, live_page);
    const float ga = g.ga, ox = g.ox, in = live_page && !still && !snap ? ease(change_t / .28f) : 1;
    auto head_in = [&] { g.ga = ga * in; g.ox = ox + U(forward ? 26.f : -26.f) * (1 - in); };
    auto head_out = [&] { g.ga = ga; g.ox = ox; };
    switch (p.layout) {
    case Layout::Header:
        head_in(); draw_header(p, sel, side, left_w, top, bottom); head_out();
        draw_list(p, sel, right_x, right_w, top + 4, bottom, !p.details, live_page);
        break;
    case Layout::Side: {
        float total, pinned;
        place(p, left_w, &total, &pinned);
        head_in();
        if (p.progress) draw_build(p); else draw_header(p, sel, side, left_w, top, bottom - total - 18);
        draw_panel(p, {right_x, top + 8, right_w, bottom - top - 8}, live_page);
        head_out();
        draw_list(p, sel, side, left_w, bottom - total, bottom, false, live_page);
        break;
    }
    case Layout::Panel: {
        float total, pinned;
        const float w = std::min(640.f, wu - 2 * side);
        place(p, w, &total, &pinned);
        light_at(wu * .5f, hu * .4f);
        head_in(); draw_panel(p, {side, top + 4, wu - 2 * side, bottom - top - 4 - total - 14}, live_page); head_out();
        draw_list(p, sel, side, w, bottom - total, bottom, false, live_page);
        break;
    }
    case Layout::Center: {
        float total, pinned;
        const float w = 400, tw = 620;
        place(p, w, &total, &pinned);
        const float body_h = p.body.empty() ? 0 : (float)g.wrap(BODY, 15, p.body, U(tw)).size() * 22.5f;
        float y = top + (bottom - top - (190 + 40 + 78 + body_h + 26 + total)) / 2;
        light_at(wu / 2, y + 95);
        head_in();
        emblem(U(wu / 2), U(y + 95), U(190), level, p.hero);
        y += 230;
        g.text_mid(BOLD, 12, U(wu / 2), U(y + 10), p.eyebrow, GOLD, .28f);
        g.text_mid(TITLE, 32, U(wu / 2), U(y + 48), p.title, GOLD_LIGHT, .05f, .45f);
        rule(wu / 2, y + 66, true);
        y += 82;
        if (!p.body.empty()) for (const std::string& l : g.wrap(BODY, 15, p.body, U(tw))) { g.text_mid(BODY, 15, U(wu / 2), U(y + 16), l, TEXT_DIM); y += 22.5f; }
        head_out();
        draw_list(p, sel, (wu - w) / 2, w, y + 26, y + 26 + total + 1, false, live_page);
        break;
    }
    case Layout::Text:
        if (p.field) { head_in(); draw_text_page(p, sel, live_page); head_out(); }
        break;
    }
}

void View::render(const Page& p, int sel, double now_ms) {
    if (mini) { small_window("Preparing", "Unpacking the build tools. This happens once.", .42f, now_ms); return; }
    dt = last > 0 ? (float)std::min(.1, (now_ms - last) / 1000) : .016f;
    last = now_ms;
    if (!still) t += dt;
    animating = false;
    bool turned = false;   // to another page
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(g.r, &w, &h);
    if (p.key != page_key) {
        turned = true;
        const bool dialog = p.under && p.under->key == page_key, closed = old_page.under && old_page.under->key == p.key;
        const auto it = std::find(trail.begin(), trail.end(), p.key);
        forward = it == trail.end();
        if (forward) trail.push_back(p.key); else trail.erase(it + 1, trail.end());
        for (auto a = anims.begin(); a != anims.end();) a = a->first.rfind(p.key + "|", 0) == 0 && !closed ? anims.erase(a) : std::next(a);
        change_t = closed ? 9.f : 0;
        old_t = dialog || closed || page_key.empty() || still ? 9.f : 0;
        if (!closed && !dialog) { list_y = list_goal = 0; panel_y = panel_goal = 0; stick = (p.under ? *p.under : p).log != nullptr; step_part = 0; }
        if (p.hero == Hero::Done) done_t = 0;
        if (p.hero == Hero::Fill && !p.progress) level = p.level;
        page_key = p.key;
        follow_focus = true;
    } else { change_t += dt; old_t += dt; done_t += dt; }
    auto frame_once = [&](bool dry) {
        g.begin(w, h, dpi);
        card_at.assign(p.cards.size(), {});
        less_at = more_at = card_at;
        hint_at.assign(p.hints.size(), {});
        key_at.assign(KEY_COUNT, {});
        back_at = live_at = field_at = list_at = panel_at = bar_at = Rect{};
        grid(p);
        const Page& face = p.under ? *p.under : p;
        toward(level, face.hero == Hero::Done ? 1.f : face.level, .3f);
        if (dry) g.push_clip({0, 0, 1, 1}); else backdrop(p);
        if (!dry && old_t < .1f && !old_page.key.empty()) {   // the page before fades out
            const float ct = change_t;
            change_t = 9;
            g.ga = 1 - old_t / .1f;
            draw_page(old_page, -1, false);
            g.ga = 1;
            change_t = ct;
        }
        draw_page(p, sel, true);
        if (dry) g.pop_clip();
        g.flush();
    };
    if (fresh || snap || (still && turned)) {   // the first frame knows no positions yet (where the light is, how far a list scrolls)
        const bool s = snap;
        snap = true;
        frame_once(true);
        frame_once(false);
        snap = s;
        fresh = false;
        if (snap) { snap = false; change_t = 9; }
        cx = goal_x;
        cy = goal_y;
    } else frame_once(false);
    follow_focus = false;
    if (change_t < .65f || old_t < .1f) animating = !still || animating;
    if (old_page.key != p.key || !still) old_page = p;
}

// --------------------------------------------------------------------------------------------------- pointer, focus, scrolling
Hit View::hit(float x, float y) const {
    if (live_at.has(x, y)) return {Hit::Live, 0};
    if (back_at.has(x, y)) return {Hit::Back, 0};
    for (size_t i = 0; i < hint_at.size(); i++) if (hint_at[i].has(x, y)) return {Hit::HintAt, (int)i};
    for (size_t i = 0; i < key_at.size(); i++) if (key_at[i].has(x, y)) return {Hit::KeyAt, (int)i};
    for (size_t i = 0; i < card_at.size(); i++) if (card_at[i].has(x, y)) {
        if (less_at[i].has(x, y)) return {Hit::Less, (int)i};
        if (more_at[i].has(x, y)) return {Hit::More, (int)i};
        return {Hit::CardAt, (int)i};
    }
    if (bar_at.has(x, y)) return {Hit::Scroll, 0};
    if (field_at.has(x, y)) return {Hit::Field, 0};
    return {};
}

int View::first_focus(const Page& p) {
    for (int i = 0; i < (int)p.cards.size(); i++) if (can_focus(p, i)) return i;
    return -1;
}

int View::move(const Page& p, int sel, int dx, int dy) const {
    View& self = const_cast<View&>(*this);   // measuring text fills the glyph cache
    float total, pinned;
    self.grid(p);
    const float w = p.under ? 464.f : p.layout == Layout::Side ? left_w : p.layout == Layout::Center ? 400.f : p.layout == Layout::Panel ? std::min(640.f, wu - 2 * side) : p.layout == Layout::Text ? 520.f : right_w;
    std::vector<Box> at = self.place(p, w, &total, &pinned);
    for (size_t i = 0; i < at.size(); i++) if (p.cards[i].pinned) at[i].r.y += total + 1000;
    if (!can_focus(p, sel)) return first_focus(p);
    const Rect a = at[(size_t)sel].r;
    int best = -1;
    float score = 1e9f;
    auto look = [&](float from_y, bool any) {
        for (int i = 0; i < (int)at.size(); i++) {
            if (i == sel || !can_focus(p, i)) continue;
            const Rect b = at[(size_t)i].r;
            float s;
            if (dy) {
                const float d = ((b.y + b.h / 2) - from_y) * (float)dy;
                if (d <= 1 && !any) continue;
                s = d * 4 + std::fabs((b.x + b.w / 2) - (a.x + a.w / 2)) * (b.x < a.x + a.w - 1 && b.x + b.w > a.x + 1 ? .1f : 1.f);
            } else {
                const float d = ((b.x + b.w / 2) - (a.x + a.w / 2)) * (float)dx;
                if (d <= 1 || std::fabs(b.y - a.y) > 2) continue;
                s = d;
            }
            if (s < score) { score = s; best = i; }
        }
    };
    look(a.y + a.h / 2, false);
    if (best < 0 && dy) look(dy > 0 ? -1e5f : 1e5f, false);   // past the end: around to the other side
    return best < 0 ? sel : best;
}

bool View::scroll(const Page& p, float units, bool panel) {
    follow_focus = false;
    if (has_panel(p) && (panel || list_max <= 0)) {
        if (panel_max <= 0) return false;
        panel_goal = std::max(0.f, std::min(panel_max, (stick ? panel_max : panel_goal) + units));
        stick = p.log && panel_goal >= panel_max - 1;
        return true;
    }
    if (list_max <= 0) return false;
    list_goal = std::max(0.f, std::min(list_max, list_goal + units));
    return true;
}

void View::scroll_to(const Page& p, bool end) {
    if (!has_panel(p)) return;
    stick = p.log && end;
    panel_goal = end ? panel_max : 0;
}

void View::drag_scroll(const Page& p, float y) {
    const float k = clamp01((y - bar_at.y) / std::max(1.f, bar_at.h));
    follow_focus = false;
    if (list_max > 0) list_y = list_goal = k * list_max;
    else if (has_panel(p)) { panel_y = panel_goal = k * panel_max; stick = p.log && k > .995f; }
}

// ------------------------------------------------------------------------------------------------- the first-start window
void View::small_window(const std::string& title, const std::string& body, float part, double now_ms) {
    dt = last > 0 ? (float)std::min(.1, (now_ms - last) / 1000) : 0;
    last = now_ms;
    t += dt;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(g.r, &w, &h);
    g.begin(w, h, 1);
    g.u = (float)h / 170.f;   // its own small layout: 560 x 170 units
    wu = (float)w / g.u;
    hu = 170;
    mood = CRYSTAL;
    crystal_a = 0;
    cx = 76 / wu;
    cy = .5f;
    sky();
    emblem(U(76), U(85), U(112), part, Hero::Fill);
    g.text(BOLD, 11, U(150), U(46), "FIRST START", GOLD, .28f);
    g.text(TITLE, 22, U(150), U(76), title, GOLD_LIGHT, .04f, .45f);
    g.text(BODY, 13, U(150), U(100), g.elide(BODY, 13, body, U(wu - 178)), TEXT_DIM);
    const float bw = wu - 178 - 46;
    g.fill(Gfx::rounded(U(150), U(121), U(bw), U(8), U(4)), Gfx::solid(0x30FFFFFF));
    if (part > 0) g.fill(Gfx::rounded(U(150), U(121), U(std::max(8.f, bw * part)), U(8), U(4)), Gfx::solid(CRYSTAL));
    g.text_right(BOLD, 13, U(wu - 28), U(130), std::to_string((int)(part * 100)) + "%", CRYSTAL);
    g.flush();
}

}  // namespace ui
