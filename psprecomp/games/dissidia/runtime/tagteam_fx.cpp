// games/dissidia/runtime/tagteam_fx.cpp — the tag team's own effects, drawn on the game layer (menu_layer.h) at a
// fighter's screen position, such as a member's entrance. World points are projected with the matrices of the game's
// last 3D draw (ge_draw_last_view_proj). PSPRECOMP_TAGTEAM_NOFX=1 turns it off.
#include <cmath>
#include "psp_env_hot.h"
#include "psp_memory.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <vector>
#include <algorithm>
#include "menu_layer.h"
#include "psp_ge_draw.h"
#include "psp_vr.h"
#include "tagteam_hud.h"
#include "../../../runtime/src/hle/psp_savedata_dialog.h"
bool dissidia_camera_split_matrix(float V[12]);   // camera.cpp
#define ENV_ONCE(name) ([]() -> const char* { static const char* e = std::getenv(name); return e; }())   // read once per call site (getenv per frame showed up in perf)

namespace {

dissidia::MenuLayer* g_fxl = nullptr;   // the layer being drawn (tagteam_hud.cpp's, set by tagteam_fx_draw)
#define g_fx (*g_fxl)
float g_fx_age = -1.f; float g_fx_pos[3] = {}; bool g_fx_have = false;   // this frame's entrant feet and battle age (tagteam_fx_frame)

struct Fx {
    uint32_t actor = 0;
    float t0 = 0, pose_at = 0, until = 0;   // battle ages (60ths): warp-in start, pose start, end
} g_ent;

// Projects a world point to design units of the PSP's 480 x 272 part of the last picture (a wide or tall one goes on beyond it); false behind the camera.
bool project(const float p[3], float& sx, float& sy) {
    float V[12], P[16];
    if (!ge_draw_last_view_proj(V, P)) return false;
    dissidia_camera_split_matrix(V);
    return ge_draw_project(V, P, p, sx, sy);
}

float hash01(uint32_t n) { n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15; return float(n & 0xFFFFFFu) / float(0xFFFFFF); }
float smooth(float x) { x = std::min(1.f, std::max(0.f, x)); return x * x * (3.f - 2.f * x); }

// The entrance: warp-in (t0 .. pose_at) and the pose (pose_at .. until). pos = the fighter's feet; with `mark` the whole effect is one part of the layer that
// goes where his feet are in every picture.
void draw_entrance(const float pos[3], float age, GeLayerMark* mark) {
    using dissidia::LayerColor;
    const float t = (age - g_ent.t0) / 60.f, tp = (age - g_ent.pose_at) / 60.f, total = (g_ent.until - g_ent.t0) / 60.f;
    const float fade_out = 1.f - smooth((t - (total - 0.6f)) / 0.6f);
    float fx, fy, hx, hy, dx = 0.f, dy = 0.f;   // feet and head (1.7 m up) on the screen; how far from there it is painted
    const auto place = [&](const float p[3], float& x, float& y) { if (!project(p, x, y)) return false; x += dx; y += dy; return true; };
    const float head[3] = {pos[0], pos[1] + 1.7f, pos[2]}, top[3] = {pos[0], pos[1] + 5.f, pos[2]};
    if (!project(pos, fx, fy) || !project(head, hx, hy)) { static int n = 0; if (n++ < 3 && ENV_ONCE("PSPRECOMP_TAGTEAM_FXLOG")) std::fprintf(stderr, "[FX] t=%.2f no projection\n", t); return; }
    if (ENV_ONCE("PSPRECOMP_TAGTEAM_FXLOG")) { static int n = 0; if (n++ % 10 == 0) std::fprintf(stderr, "[FX] t=%.2f tp=%.2f feet %.1f,%.1f head %.1f,%.1f\n", t, tp, fx, fy, hx, hy); }
    float tx, ty; if (!project(top, tx, ty)) { tx = hx; ty = hy - 60.f; }
    const float unit = std::max(4.f, std::fabs(fy - hy) / 1.7f);   // design units per metre at his distance
    struct Part { bool on; ~Part() { if (on) { g_fx.end_group(); g_fx.end_mark(); } } } part{mark != nullptr};
    if (mark) {   // painted inside the canvas where it fits, so that no part of it is missing in a picture that moved on or is higher than the canvas
        const float over = float(g_fx.width()) / float(g_fx.scale()) - 480.f, r = 4.f * unit, lo[2] = {-over * 0.5f, 0.f}, hi[2] = {480.f + over * 0.5f, 272.f};
        const float a0[2] = {fx - r, std::min(ty, fy) - 4.f}, a1[2] = {fx + r, fy + unit}; float d[2];
        for (int i = 0; i < 2; i++) d[i] = a1[i] - a0[i] > hi[i] - lo[i] ? 0.f : a0[i] < lo[i] ? lo[i] - a0[i] : a1[i] > hi[i] ? hi[i] - a1[i] : 0.f;
        dx = d[0]; dy = d[1]; fx += dx; hx += dx; tx += dx; fy += dy; hy += dy; ty += dy;
        g_fx.begin_mark(*mark, fx, fy); g_fx.begin_group();
    }
    const LayerColor glowc{150, 200, 255, 1.f};

    // the column of light: strongest while he arrives, thinning out once he stands
    const float col_a = smooth(t / 0.25f) * (tp < 0 ? 1.f : 1.f - smooth(tp / 0.5f)) * fade_out;
    if (col_a > 0.01f) {
        const float half = 0.85f * unit, x0 = fx - half * 2.4f, x1 = fx + half * 2.4f;
        // The column is separable: core / edge depend on x only, the vertical profile on y only. Each is computed once
        // per pixel column / row (lazily, from the coordinates the band hands over), not per pixel, which is too slow
        // at close-up. PSPRECOMP_TAGTEAM_FXSLOW=1: per pixel.
        static const bool slow = ENV_HOT("PSPRECOMP_TAGTEAM_FXSLOW") != nullptr;
        const int nx = g_fx.width() + 8, ny = g_fx.height() + 8;
        static std::vector<float> cc, ce, cv; cc.assign(size_t(nx), -1.f); ce.assign(size_t(nx), 0.f); cv.assign(size_t(ny), -1.f);
        g_fx.band(x0, std::min(ty, fy) , x1, fy + 2.f, [&](float x, float y) {
            const float h = (fy - y) / std::max(1.f, fy - ty);   // 0 at the feet, 1 at the top
            float core, edge, vert;
            const int ix = int(std::floor(g_fx.PX(x))), iy = int(std::floor(g_fx.PY(y)));
            const bool cached = !slow && ix >= 0 && ix < nx && iy >= 0 && iy < ny;
            if (cached && cc[size_t(ix)] >= 0.f) { core = cc[size_t(ix)]; edge = ce[size_t(ix)]; }
            else { const float d = (x - fx) / half; core = std::exp(-d * d * 4.f); edge = std::exp(-d * d * 0.7f) * 0.5f; if (cached) { cc[size_t(ix)] = core; ce[size_t(ix)] = edge; } }
            if (cached && cv[size_t(iy)] >= 0.f) vert = cv[size_t(iy)];
            else { vert = std::pow(std::max(0.f, 1.f - h), 0.7f) * (0.75f + 0.25f * std::sin(9.f * h - 10.f * t)); if (cached) cv[size_t(iy)] = vert; }
            const float a = (core * 1.0f + edge) * vert * col_a;
            return LayerColor{150.f + 100.f * core, 200.f + 50.f * core, 255.f, std::min(1.f, a)};
        });
    }
    // the ring on the floor: grows out from his feet during the warp-in, a fast wide one at the pose
    auto ring = [&](float radius_m, float a, float dot) {
        if (a <= 0.01f) return;
        const int n = 40;
        for (int i = 0; i < n; i++) {
            const float ang = 6.2831853f * float(i) / float(n);
            const float p[3] = {pos[0] + std::cos(ang) * radius_m, pos[1] + 0.03f, pos[2] + std::sin(ang) * radius_m};
            float x, y; if (place(p, x, y)) g_fx.glow(x, y, dot, LayerColor{glowc.r, glowc.g, glowc.b, a});
        }
    };
    if (tp < 0) ring(0.3f + 1.2f * smooth(t / 1.0f), 0.7f * smooth(t / 0.2f) * fade_out, 2.0f);
    // a soft glow on the floor under him and a flash where he appears
    if (col_a > 0.01f) g_fx.glow(fx, fy - 0.2f * unit, 1.3f * unit, LayerColor{170, 215, 255, 0.55f * col_a});
    if (t < 0.35f) g_fx.glow(fx, (fy + hy) * 0.5f, 1.4f * unit * (0.6f + t * 2.f), LayerColor{235, 245, 255, 0.9f * (1.f - smooth(t / 0.35f))});
    if (tp >= 0 && tp < 0.6f) ring(0.6f + 3.f * smooth(tp / 0.6f), 0.8f * (1.f - smooth(tp / 0.6f)), 2.2f);
    // rising sparks around him
    const int ns = 44;
    for (int i = 0; i < ns; i++) {
        const float life = 0.9f + 0.6f * hash01(i * 7u + 1u), born = hash01(i * 13u + 5u) * 1.2f;
        float k = (t - born) / life; if (k < 0.f) continue;
        k = std::fmod(k, 1.f);
        if (t - born > life && tp > 0.4f) continue;   // the last round dies out after the pose starts
        const float ang = 6.2831853f * hash01(i * 31u + 3u), r = 0.25f + 0.55f * hash01(i * 17u + 9u);
        const float p[3] = {pos[0] + std::cos(ang + k * 1.5f) * r, pos[1] + 0.1f + 2.4f * k, pos[2] + std::sin(ang + k * 1.5f) * r};
        float x, y; if (!place(p, x, y)) continue;
        const float a = std::sin(3.14159f * k) * 0.9f * fade_out;
        g_fx.glow(x, y, 1.6f + 1.4f * hash01(i * 3u), LayerColor{215, 238, 255, a});
    }
    // the flash as he strikes the pose
    if (tp >= 0 && tp < 0.45f) {
        const float a = 0.85f * (1.f - smooth(tp / 0.45f));
        const float cx = (fx + hx) * 0.5f, cy = (fy + hy) * 0.5f;
        g_fx.glow(cx, cy, 1.6f * unit + 30.f * tp, LayerColor{235, 245, 255, a});
    }
}

// VR: the same as one shape in metres that stands on the floor (x to the side, y up, z towards the viewer).
void entrance_mesh(float age, std::vector<psp_vr::MarkVertex>& m) {
    const float t = (age - g_ent.t0) / 60.f, tp = (age - g_ent.pose_at) / 60.f, total = (g_ent.until - g_ent.t0) / 60.f, fade_out = 1.f - smooth((t - (total - 0.6f)) / 0.6f);
    using V = psp_vr::MarkVertex;
    const auto v = [](float x, float y, float z, float r, float g, float b, float a) { const auto u = [](float f) { return uint32_t(std::clamp(f, 0.f, 255.f)); }; return V{x, y, z, u(r) | u(g) << 8 | u(b) << 16 | u(a * 255.f) << 24}; };
    const auto quad = [&](const V& a, const V& b, const V& c, const V& d) { m.insert(m.end(), {a, b, c, a, c, d}); };
    const auto glow = [&](float x, float y, float z, float r, float a, int n) {
        for (int i = 0; i < n; i++) { const float p = 6.2831853f * i / n, q = 6.2831853f * (i + 1) / n; m.insert(m.end(), {v(x, y, z, 235, 245, 255, a), v(x + r * std::cos(p), y + r * std::sin(p), z, 150, 200, 255, 0.f), v(x + r * std::cos(q), y + r * std::sin(q), z, 150, 200, 255, 0.f)}); }
    };
    const auto ring = [&](float r, float a) {   // on the floor, soft on both sides
        constexpr int n = 40;
        for (int i = 0; a > 0.01f && i < n; i++) for (const float side : {-0.12f, 0.12f}) {
            const float p = 6.2831853f * i / n, q = 6.2831853f * (i + 1) / n, o = r + side;
            quad(v(r * std::cos(p), 0.03f, r * std::sin(p), 200, 230, 255, a), v(o * std::cos(p), 0.03f, o * std::sin(p), 150, 200, 255, 0.f), v(o * std::cos(q), 0.03f, o * std::sin(q), 150, 200, 255, 0.f), v(r * std::cos(q), 0.03f, r * std::sin(q), 200, 230, 255, a));
        }
    };
    const float col = smooth(t / 0.25f) * (tp < 0 ? 1.f : 1.f - smooth(tp / 0.5f)) * fade_out;
    if (col > 0.01f) {
        constexpr int nx = 14, ny = 10; constexpr float half = 0.85f;
        const auto at = [&](int i, int j) {
            const float x = half * 2.4f * (2.f * i / nx - 1.f), h = float(j) / ny, d = x / half, core = std::exp(-d * d * 4.f), edge = i % nx ? std::exp(-d * d * 0.7f) * 0.5f : 0.f;
            return v(x, 5.f * h, 0.f, 150.f + 100.f * core, 200.f + 50.f * core, 255.f, std::min(1.f, (core + edge) * std::pow(1.f - h, 0.7f) * (0.75f + 0.25f * std::sin(9.f * h - 10.f * t)) * col));
        };
        for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
        glow(0.f, 0.2f, 0.f, 1.3f, 0.55f * col, 24);
    }
    if (tp < 0) ring(0.3f + 1.2f * smooth(t), 0.7f * smooth(t / 0.2f) * fade_out);
    else if (tp < 0.6f) ring(0.6f + 3.f * smooth(tp / 0.6f), 0.8f * (1.f - smooth(tp / 0.6f)));
    if (t < 0.35f) glow(0.f, 0.85f, 0.f, 1.4f * (0.6f + t * 2.f), 0.9f * (1.f - smooth(t / 0.35f)), 24);
    if (tp >= 0 && tp < 0.45f) glow(0.f, 0.85f, 0.f, 1.6f + 0.5f * tp, 0.85f * (1.f - smooth(tp / 0.45f)), 24);
    for (int i = 0; i < 44; i++) {   // the sparks, as in draw_entrance
        const float life = 0.9f + 0.6f * hash01(i * 7u + 1u), born = hash01(i * 13u + 5u) * 1.2f; float k = (t - born) / life;
        if (k < 0.f || (t - born > life && tp > 0.4f)) continue;
        k = std::fmod(k, 1.f);
        const float ang = 6.2831853f * hash01(i * 31u + 3u) + k * 1.5f, r = 0.25f + 0.55f * hash01(i * 17u + 9u);
        glow(std::cos(ang) * r, 0.1f + 2.4f * k, std::sin(ang) * r, 0.03f + 0.03f * hash01(i * 3u), std::sin(3.14159f * k) * 0.9f * fade_out, 8);
    }
}

}  // namespace
void tagteam_fx_marks(std::vector<psp_vr::WorldMark>& out) {   // (called with the HUD's mutex held)
    if (!g_fx_have) return;
    psp_vr::WorldMark w{{g_fx_pos[0], g_fx_pos[1], g_fx_pos[2]}, 0, 1.f, 0.f, 1.f}; w.upright = true;
    entrance_mesh(g_fx_age, w.mesh);
    if (!w.mesh.empty()) out.push_back(std::move(w));
}
bool tagteam_fx_project(const float p[3], float& sx, float& sy) { std::lock_guard<std::recursive_mutex> hl_(tagteam_hud_mutex()); return project(p, sx, sy); }

// tagteam.cpp: the entrance of a member (warp-in from now, the pose at pose_at, the end at until; battle ages in 60ths)
void tagteam_fx_entrance(uint32_t actor, float now, float pose_at, float until) { std::lock_guard<std::recursive_mutex> hl_(tagteam_hud_mutex());
    if (ENV_ONCE("PSPRECOMP_TAGTEAM_NOFX")) return;
    g_ent.actor = actor; g_ent.t0 = now; g_ent.pose_at = pose_at > 0.f ? pose_at : now; g_ent.until = until;
}

// tagteam.cpp, once per frame: the battle age and the entrant's feet (actor + 0x80) for this frame's effects
void tagteam_fx_frame(const uint8_t* rdram, float age) { std::lock_guard<std::recursive_mutex> hl_(tagteam_hud_mutex());
    g_fx_have = false; g_fx_age = age;
    if (!g_ent.actor || age < 0.f) return;
    if (age >= g_ent.until) { g_ent.actor = 0; return; }
    if (age < g_ent.t0) return;
    tagteam_hud_track(g_ent.actor);
    std::memcpy(g_fx_pos, rdram + psp_off((g_ent.actor + 0x80u)), 12);
    { float q[3]; if (tagteam_hud_pos(g_ent.actor, q)) std::memcpy(g_fx_pos, q, 12); }   // the interpolated scene's place (tagteam_hud.cpp)
    g_fx_have = std::isfinite(g_fx_pos[0]) && std::fabs(g_fx_pos[0]) < 2000.f;
}
// tagteam_hud.cpp (tagteam_layer_frame): draws this frame's effects into its layer; true when something was drawn
bool tagteam_fx_draw(dissidia::MenuLayer& layer, bool over) { std::lock_guard<std::recursive_mutex> hl_(tagteam_hud_mutex());
    if (!g_fx_have) return false;
    g_fxl = &layer;
    GeLayerMark m; m.over = over;
    draw_entrance(g_fx_pos, g_fx_age, layer.has_marks() && tagteam_hud_mark(g_ent.actor, 0.f, m) ? &m : nullptr);
    return true;
}
