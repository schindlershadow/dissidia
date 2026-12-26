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
GeRingLook ring_look() {   // Dissidia NT's: six thin arcs, a pair at the top, one at each side, a pair at the bottom, pale blue-white with a cyan glow; 1.2 m across, but never too small to see
    GeRingLook l; l.radius = 0.62f; l.min_per_depth = 0.05f; l.replaces = {0x53F4A5375C72ED7Dull, 0xB92A42C70CD0F644ull};   // (the crosshair)
    const float deg = std::acos(-1.f) / 180.f;
    struct Arc { float at, half; }; static const Arc kArcs[6] = {{72.f, 15.f}, {108.f, 15.f}, {0.f, 15.f}, {180.f, 15.f}, {-51.f, 14.f}, {-129.f, 14.f}};
    struct Tone { float r, g, b, a; };
    // One arc as bands from `in` to `out`, blended across it, both ends drawn to a point.
    const auto band = [&](const Arc& c, float in, float out, float more, Tone a, Tone b) {
        constexpr int N = 12;
        for (int i = 0; i < N; i++) {
            const auto at = [&](int k, bool outer) {
                const float t = 2.f * k / N - 1.f, w = (c.at + t * (c.half + more)) * deg, thin = std::sqrt(std::max(0.f, 1.f - t * t * t * t)), mid = 0.965f, r = mid + ((outer ? out : in) - mid) * thin;
                const Tone& q = outer ? b : a; l.mesh.push_back({r * std::cos(w), r * std::sin(w), {uint8_t(q.r), uint8_t(q.g), uint8_t(q.b), uint8_t(q.a)}}); };
            at(i, false); at(i, true); at(i + 1, true); at(i, false); at(i + 1, true); at(i + 1, false);
        }
    };
    for (const Arc& c : kArcs) {
        band(c, 0.80f, 0.94f, 2.f, {60, 210, 232, 0}, {60, 210, 232, 120}); band(c, 0.99f, 1.13f, 2.f, {60, 210, 232, 120}, {60, 210, 232, 0});   // the glow
        band(c, 0.905f, 1.025f, 1.2f, {8, 26, 48, 150}, {8, 26, 48, 150});                                                                          // a dark edge, for bright stages
        band(c, 0.925f, 1.005f, 0.f, {196, 226, 255, 245}, {244, 250, 255, 255});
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
