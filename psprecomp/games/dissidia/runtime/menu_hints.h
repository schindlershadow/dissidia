// menu_hints.h: button hints for the game-layer screens (see the comment below). Header only: each screen has its own MenuLayer.
#pragma once
#include "menu_layer.h"
#include "prompt_glyphs.h"
#include "psp_runtime.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace dissidia {
// ---- Button hints, drawn the way Settings draws them: a face button is a ring with its shape, or the letter of the pad in use (Controls > Button
// Prompts), or the key on a keyboard; a direction is a small arrow. One place, so no screen spells "Cross" to an Xbox pad.
template <class D> inline void hint_ink(MenuLayer& L, float x0, float y0, float x1, float y1, LayerColor c, D dist) {   // dist(x, y) <= 0 inside, in design units
    const float k = L.S();
    L.band(x0 - 1.f, y0 - 1.f, x1 + 1.f, y1 + 1.f, [&](float x, float y) { return LayerColor{c.r, c.g, c.b, c.a * std::clamp(0.5f - dist(x, y) * k, 0.f, 1.f)}; });
}
inline float hint_seg(float x, float y, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy, t = l2 > 0.f ? std::clamp(((x - ax) * vx + (y - ay) * vy) / l2, 0.f, 1.f) : 0.f;
    return std::hypot(x - (ax + t * vx), y - (ay + t * vy));
}
inline float hint_keycap(MenuLayer& L, const std::string& k, float x, float cy, float r, LayerColor c, bool measure) {   // a key or shoulder name in an outlined cap
    const float em = r * 1.3f, w = std::max(2.f * r, L.text(k, true, em, 0, 0, LayerColor{0, 0, 0, 0}, true) + r * 1.1f);
    if (measure) return w;
    L.note(0x4B434150u);
    hint_ink(L, x, cy - r, x + w, cy + r, c, [&](float px, float py) {
        const float qx = std::fabs(px - (x + w / 2.f)) - (w / 2.f - 1.6f), qy = std::fabs(py - cy) - (r - 1.6f);
        return std::fabs(std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - 1.6f) - 0.4f; });
    L.text(k, true, em, x + (w - L.text(k, true, em, 0, 0, LayerColor{0, 0, 0, 0}, true)) / 2.f, cy + em * 0.36f, c);
    return w;
}
inline float hint_face(MenuLayer& L, int f, float x, float cy, float r, LayerColor c, bool measure) {   // f: 0 Cross, 1 Circle, 2 Square, 3 Triangle (the PSP button)
    const PspPrompts P = psp_input_prompts();
    const PspPromptLabel& b = P.button[f];   // PspPromptButton has the same order
    if (P.style == PSP_PROMPT_KEYBOARD || b.pos < PSP_POS_SOUTH || b.pos > PSP_POS_NORTH) return hint_keycap(L, b.name[0] ? b.name : "?", x, cy, r, c, measure);
    if (measure) return 2.f * r;
    const int pos = b.pos;   // where that button is on the pad: south, east, west, north
    const float cx = x + r, t = r * 0.11f;
    L.note(0x47464143u); L.note(uint64_t(P.style) | uint64_t(pos) << 8 | uint64_t(f) << 16);
    hint_ink(L, cx - r, cy - r, cx + r, cy + r, c, [&](float px, float py) { return std::fabs(std::hypot(px - cx, py - cy) - (r - t)) - t; });
    if (P.style == PSP_PROMPT_XBOX || P.style == PSP_PROMPT_NINTENDO) {
        static const char* const kX[4] = {"A", "B", "X", "Y"}; static const char* const kN[4] = {"B", "A", "Y", "X"};
        const std::string ch = (P.style == PSP_PROMPT_XBOX ? kX : kN)[pos]; const float em = r * 1.35f;
        L.text(ch, true, em, cx - L.text(ch, true, em, 0, 0, LayerColor{0, 0, 0, 0}, true) / 2.f, cy + em * 0.36f, c);
        return 2.f * r;
    }
    const int sh = P.style == PSP_PROMPT_PLAYSTATION ? pos : f; const float q = r * 0.42f;   // a PlayStation pad: the shape printed on that button
    hint_ink(L, cx - r, cy - r, cx + r, cy + r, c, [&](float px, float py) {
        float d;
        if (sh == 0) d = std::min(hint_seg(px, py, cx - q, cy - q, cx + q, cy + q), hint_seg(px, py, cx - q, cy + q, cx + q, cy - q));
        else if (sh == 1) d = std::fabs(std::hypot(px - cx, py - cy) - q);
        else if (sh == 2) d = std::fabs(std::max(std::fabs(px - cx), std::fabs(py - cy)) - q);
        else d = std::min({hint_seg(px, py, cx, cy - q * 1.15f, cx + q * 1.1f, cy + q * 0.8f), hint_seg(px, py, cx + q * 1.1f, cy + q * 0.8f, cx - q * 1.1f, cy + q * 0.8f), hint_seg(px, py, cx - q * 1.1f, cy + q * 0.8f, cx, cy - q * 1.15f)});
        return d - t; });
    return 2.f * r;
}
inline void hint_arrow(MenuLayer& L, float cx, float cy, float r, int dir, LayerColor c) {   // a solid arrow head: 0 up, 1 down, 2 left, 3 right
    L.note(0x41525257u + uint64_t(dir));
    hint_ink(L, cx - r, cy - r, cx + r, cy + r, c, [&](float px, float py) {
        float u = px - cx, v = py - cy; if (dir < 2) std::swap(u, v); if (dir == 0 || dir == 2) u = -u;   // now it points to +u
        return std::max(-(u + r * 0.6f), std::fabs(v) - (r * 0.6f - u) * 0.75f); });
}
// One hint key ("Cross", "Up/Down", "L/R", "Cross / Circle", "Arrows") at x, centred on cy; returns its width.
inline float hint_key(MenuLayer& L, const std::string& key, float x, float cy, float r, LayerColor c, bool measure) {
    const PspPrompts P = psp_input_prompts(); const float x0 = x; size_t i = 0; bool first = true;
    while (i < key.size()) {
        size_t e = key.find_first_of("/ ", i); if (e == std::string::npos) e = key.size();
        const std::string w = key.substr(i, e - i); i = e + 1;
        if (w.empty()) continue;
        static const char* const kF[4] = {"Cross", "Circle", "Square", "Triangle"}; static const char* const kD[4] = {"Up", "Down", "Left", "Right"};
        int f = -1, d = -1; for (int k = 0; k < 4; k++) { if (w == kF[k]) f = k; if (w == kD[k]) d = k; }
        if (!first && d < 0) x += r * 0.5f;
        first = false;
        if (f >= 0) x += hint_face(L, f, x, cy, r, c, measure);
        else if (d >= 0) { if (!measure) hint_arrow(L, x + r * 0.7f, cy, r * 0.8f, d, c); x += r * 1.4f; }
        else if (w == "Arrows") { for (int k = 0; k < 4; k++) { if (!measure) hint_arrow(L, x + r * 0.7f, cy, r * 0.8f, k, c); x += r * 1.4f; } }
        else if (w == "L" || w == "R") { const char* kn = P.button[w == "L" ? PSP_BTN_L : PSP_BTN_R].name; x += hint_keycap(L, P.style != PSP_PROMPT_PSP && kn[0] ? kn : w, x, cy, r, c, measure); }
        else x += measure ? L.text(w, true, r * 1.3f, 0, 0, LayerColor{0, 0, 0, 0}, true) : L.text(w, true, r * 1.3f, x, cy + r * 0.47f, c);
    }
    return x - x0;
}
// A hint line "Key: action   Key: action" (hints split at runs of three spaces) from x on the baseline `by`; returns its width. A hint without a colon is plain text.
inline float hints(MenuLayer& L, std::string s, float x, float by, float em, LayerColor key, LayerColor label, bool measure, float gap = 12.f) {
    if (s.find('{') != std::string::npos) {   // button markers: those drawn as a button by the names hint_key knows, the others as the device's word
        static const char* const kM[6][2] = {{"{cross}", "Cross"}, {"{circle}", "Circle"}, {"{square}", "Square"}, {"{triangle}", "Triangle"}, {"{l}", "L"}, {"{r}", "R"}};
        for (const auto& m : kM) for (size_t p; (p = s.find(m[0])) != std::string::npos;) s.replace(p, std::string(m[0]).size(), m[1]);
        s = prompt_text(s);
    }
    const float x0 = x, r = em * 0.74f, cy = by - em * 0.34f; size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find("   ", i); if (e == std::string::npos) e = s.size();
        const std::string seg = s.substr(i, e - i); const size_t c = seg.find(':');
        if (i) x += gap;
        if (c == std::string::npos) x += L.text(seg, true, em, x, by, label, measure);
        else {
            x += hint_key(L, seg.substr(0, c), x, cy, r, key, measure);
            size_t l = c + 1; while (l < seg.size() && seg[l] == ' ') l++;
            x += em * 0.5f + L.text(seg.substr(l), true, em, x + em * 0.5f, by, label, measure);
        }
        i = e; while (i < s.size() && s[i] == ' ') i++;
    }
    return x - x0;
}
}  // namespace dissidia
