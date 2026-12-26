// How moves start: every motion script start (FUN_0882FA10: blend time in f12, motion controller, script) and how far the
// fighter's bones jump on the first update after it (docs/moves-and-events.md "Blend times"). PSPRECOMP_POSE_LOG=1.
#include "psp_memory.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "recomp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
constexpr uint32_t SCRIPT_PLAY = 0x0882FA10u, BONE_POST = 0x0880EA20u, ACT_MOTION = 0x130u, ACT_MODEL = 0x394u;
FuncPtr g_play = nullptr, g_bones = nullptr;
struct Pose { std::vector<float> last; float step = 0; int script = -1, from = -1; float blend = 0; uint32_t ra = 0; bool started = false; };
std::map<uint32_t, Pose> g_pose;
uint32_t r32(const uint8_t* r, uint32_t a) { uint32_t v; std::memcpy(&v, r + psp_off(a), 4); return v; }

void play_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t actor = static_cast<uint32_t>(ctx->r[4]) - ACT_MOTION;
    if (auto it = g_pose.find(actor); it != g_pose.end()) {   // an actor with a bone pass: a fighter
        Pose& p = it->second;
        std::memcpy(&p.blend, &ctx->f[12], 4);
        p.from = p.script; p.script = static_cast<int>(ctx->r[5]); p.ra = static_cast<uint32_t>(ctx->r[31]); p.started = true;
    }
    g_play(r, ctx);
}
void bones_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t actor = static_cast<uint32_t>(ctx->r[6]);
    g_bones(r, ctx);
    if (!psp_guest_ok(actor, ACT_MODEL + 4u)) return;
    const uint32_t ctrl = r32(r, actor + ACT_MODEL), gm = psp_guest_ok(ctrl, 0x10u) ? r32(r, ctrl + 0x0Cu) : 0;
    if (!psp_guest_ok(gm, 0x24u)) return;
    const uint32_t n = r32(r, gm + 0x20u) & 0xFFFFu, tab = r32(r, gm + 0x0Cu);
    if (n == 0 || n > 400 || !psp_guest_ok(tab, n * 0x100u)) return;
    std::vector<float> now(n * 3);
    for (uint32_t i = 0; i < n; i++) std::memcpy(&now[i * 3], r + psp_off(tab + i * 0x100u + 0x80u + 48u), 12);
    Pose& p = g_pose[actor];
    if (p.last.size() == now.size()) {
        float jump = 0; uint32_t bone = 0;
        for (uint32_t i = 0; i < n; i++) {
            const float d = std::hypot(now[i * 3] - p.last[i * 3], now[i * 3 + 1] - p.last[i * 3 + 1], now[i * 3 + 2] - p.last[i * 3 + 2]);
            if (d > jump) jump = d, bone = i;
        }
        if (p.started) std::fprintf(stderr, "[POSE] actor %08X script %d -> %d blend %.1f from %08X jump %.3f bone %u step before %.3f\n", actor, p.from, p.script, p.blend, p.ra, jump, bone, p.step);
        p.step = jump;
    }
    p.started = false;
    p.last.swap(now);
}
}  // namespace

void dissidia_pose_install() {
    if (!ENV_HOT("PSPRECOMP_POSE_LOG")) return;
    g_play = psp_dispatch_probe_lookup(SCRIPT_PLAY); g_bones = psp_dispatch_probe_lookup(BONE_POST);
    if (!g_play || !g_bones) return;
    psp_dispatch_register(SCRIPT_PLAY, play_hook); psp_dispatch_register(BONE_POST, bones_hook);
}
