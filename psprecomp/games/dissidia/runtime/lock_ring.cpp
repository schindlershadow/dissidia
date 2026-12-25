// The lock-on ring of our own: it stands in the world at the lock point, larger when he is near, in place of the game's flat crosshair.
// Only reads the game: the view of this machine, no rollback state. Settings > Display > Target Ring (ge_draw_lock_ring) switches it while the game runs.
#include "psp_ge_draw.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"
#include "hle/psp_hle.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>

extern FuncPtr psp_dispatch_probe_lookup(uint32_t vaddr);
extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);
extern std::atomic<bool> g_ge_resim;
uint32_t dissidia_player_actor();   // framerate.cpp
GeInterpTag dissidia_list_tag();    // framerate.cpp: the tag that the list being built will get

namespace {
FuncPtr g_orig_lock, g_orig_draw;
// The place in the last two gameplay frames: blended like the scene (GeInterpTag), or the ring would run ahead of the fighter it is on.
struct { float cur[3], prev[3]; uint32_t gen = 0; bool both = false, on = false; std::chrono::steady_clock::time_point t; } g_lock;

void lock_hook(uint8_t* rdram, recomp_context* ctx) {   // FUN_08B41BDC(crosshair, fighter): works out where the crosshair goes (+0x2C, a place in the world)
    const uint32_t c = static_cast<uint32_t>(ctx->r[4]), actor = static_cast<uint32_t>(ctx->r[5]);
    g_orig_lock(rdram, ctx);
    if (g_ge_resim || actor != dissidia_player_actor()) return;
    g_lock.on = psp_mem_read<uint8_t>(rdram, c) && psp_mem_read<uint8_t>(rdram, c + 1u) && psp_mem_read<uint32_t>(rdram, c + 0x3Cu);
    g_lock.t = std::chrono::steady_clock::now();
    const uint32_t gen = dissidia_list_tag().gen;
    float p[3], d = 0; for (uint32_t i = 0; i < 3u; i++) { p[i] = psp_mem_read<float>(rdram, c + 0x2Cu + 4u * i); d += (p[i] - g_lock.cur[i]) * (p[i] - g_lock.cur[i]); }
    if (gen != g_lock.gen) { g_lock.both = gen == g_lock.gen + 1u && d < 9.f; std::copy(g_lock.cur, g_lock.cur + 3, g_lock.prev); g_lock.gen = gen; }   // (3 m: another target, or a jump)
    std::copy(p, p + 3, g_lock.cur);
}
void draw_hook(uint8_t* rdram, recomp_context* ctx) {   // FUN_088D16F4(manager, list of sheets): the HUD of the list being built
    if (!g_ge_resim && ge_draw_lock_ring()) {
        const GeInterpTag tag = dissidia_list_tag();
        const bool on = g_lock.on && std::chrono::steady_clock::now() - g_lock.t < std::chrono::milliseconds(300);
        const float k = g_lock.both && tag.phase > -1.f && tag.gen == g_lock.gen ? tag.phase : 1.f;
        float p[3]; for (int i = 0; i < 3; i++) p[i] = g_lock.prev[i] + (g_lock.cur[i] - g_lock.prev[i]) * k;
        ge_draw_set_lock_ring(on ? p : nullptr, tag.seq);
    }
    g_orig_draw(rdram, ctx);
}
GeRingLook ring_look() {   // four arcs with a point inwards between them, light at the top, on a dark edge; 1.1 m across, but never too small to see
    GeRingLook l; l.radius = 0.55f; l.min_per_depth = 0.045f; l.replaces = {0x53F4A5375C72ED7Dull, 0xB92A42C70CD0F644ull};   // (the crosshair)
    const auto at = [&](float x, float y, bool dark) {
        const float t = std::clamp(0.5f + 0.5f * y, 0.f, 1.f);
        if (dark) l.mesh.push_back({x, y, {0, 24, 48, 170}});
        else l.mesh.push_back({x, y, {uint8_t(25 + 115 * t), uint8_t(166 + 89 * t), 255, 230}}); };
    for (const bool dark : {true, false}) {
        const float e = dark ? 0.035f : 0.f, deg = std::acos(-1.f) / 180.f;
        for (int q = 0; q < 4; q++) {
            for (int i = 0; i < 8; i++) {   // an arc
                const float a = (q * 90.f + 12.f + 66.f * i / 8) * deg - (i == 0 ? e : 0.f), b = (q * 90.f + 12.f + 66.f * (i + 1) / 8) * deg + (i == 7 ? e : 0.f), in = 0.86f - e, out = 1.f + e;
                at(in * std::cos(a), in * std::sin(a), dark); at(out * std::cos(a), out * std::sin(a), dark); at(out * std::cos(b), out * std::sin(b), dark);
                at(in * std::cos(a), in * std::sin(a), dark); at(out * std::cos(b), out * std::sin(b), dark); at(in * std::cos(b), in * std::sin(b), dark);
            }
            const float c = std::cos(q * 90.f * deg), s = std::sin(q * 90.f * deg);
            const auto tip = [&](float x, float y) { at(x * c - y * s, x * s + y * c, dark); };
            tip(0.72f - 2.f * e, 0.f); tip(1.12f + e, 0.14f + 1.6f * e); tip(1.12f + e, -0.14f - 1.6f * e);
        }
    }
    return l;
}
}  // namespace

void dissidia_lock_ring_install() {
    g_orig_lock = dissidia_ovl_battle_lookup(0x08B41BDCu); g_orig_draw = psp_dispatch_probe_lookup(0x088D16F4u);
    if (!g_orig_lock || !g_orig_draw) return;
    psp_dispatch_register(0x08B41BDCu, lock_hook); psp_dispatch_register(0x088D16F4u, draw_hook);
    ge_draw_set_lock_ring_look(ring_look());
}
