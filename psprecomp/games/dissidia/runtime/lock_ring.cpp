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
}  // namespace

void dissidia_lock_ring_install() {
    g_orig_lock = dissidia_ovl_battle_lookup(0x08B41BDCu); g_orig_draw = psp_dispatch_probe_lookup(0x088D16F4u);
    if (!g_orig_lock || !g_orig_draw) return;
    psp_dispatch_register(0x08B41BDCu, lock_hook); psp_dispatch_register(0x088D16F4u, draw_hook);
    static const uint64_t crosshair[] = {0x53F4A5375C72ED7Dull, 0xB92A42C70CD0F644ull};
    ge_draw_set_lock_ring_tex(crosshair, 2);
}
