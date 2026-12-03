// games/dissidia/runtime/retail_trace.cpp - PSPRECOMP_RETAIL_TRACE=1: a per-frame state trace of the battle for desync hunting against another
// emulator (PPSSPP, docs/multiplayer.md "PPSSPP compatible mode"). One line per delivered battle frame, taken at the entry of the game's
// per-frame exchange FUN_0890D664 (the same point a PPSSPP breakpoint logs): the net frame, the battle clock and the raw float words of
// both fighters' origin (+0x80/+0x84/+0x88: exactly what the game's own check value sums). Active only with the pad link off (the link owns
// that function otherwise); the game's function is called unchanged.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "psp_game_module.h"
#include "psp_runtime.h"
#include "hle/psp_hle.h"
#include "recomp.h"

namespace {
constexpr uint32_t HANDLER = 0x0890D664u, SESSION = 0x089D8364u, BATTLE_PTR = 0x089D6A10u;
uint8_t* g_ram = nullptr;
FuncPtr g_orig = nullptr;
uint32_t g_last = 0xFFFFFFFFu;
uint32_t r32(uint32_t a) { uint32_t v; std::memcpy(&v, g_ram + (a & 0x07FFFFFFu), 4); return v; }
bool user(uint32_t a) { return a >= 0x08000000u && a < 0x0C000000u; }

void trace_hook(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t net = static_cast<uint32_t>(ctx->r[4]);
    const uint32_t frame = user(net) ? r32(net + 0x48u) : 0;
    const uint32_t bo = r32(BATTLE_PTR);
    if (user(bo) && frame != g_last) {
        g_last = frame;
        const uint32_t f0 = r32(bo + 0x38u), f1 = r32(bo + 0x3Cu);
        if (user(f0) && user(f1))
            std::fprintf(stderr, "[RTRACE] f=%u clk=%08X p0=%08X,%08X,%08X p1=%08X,%08X,%08X\n", frame, r32(bo + 0x60u),
                         r32(f0 + 0x80u), r32(f0 + 0x84u), r32(f0 + 0x88u), r32(f1 + 0x80u), r32(f1 + 0x84u), r32(f1 + 0x88u));
    }
    g_orig(rdram, ctx);
}
}  // namespace

void dissidia_retail_trace_install(uint8_t* rdram) {
    const char* e = std::getenv("PSPRECOMP_RETAIL_TRACE");
    if (!e || !e[0] || e[0] == '0') return;
    const char* l = std::getenv("PSPRECOMP_NET_LINK");
    if (!l || l[0] != '0') { std::fprintf(stderr, "[RTRACE] needs PSPRECOMP_NET_LINK=0\n"); return; }
    g_ram = rdram;
    g_orig = psp_dispatch_probe_lookup(HANDLER);
    if (!g_orig) { std::fprintf(stderr, "[RTRACE] NOT installed\n"); return; }
    psp_dispatch_register(HANDLER, trace_hook);
    std::fprintf(stderr, "[RTRACE] per-frame battle trace on\n");
}
