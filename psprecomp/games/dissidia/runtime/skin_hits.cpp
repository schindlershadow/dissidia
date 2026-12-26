// Hits follow the disc's skeleton, never a costume's. A costume whose bones are others carries the disc's as hidden bones at the end of its bones,
// marked with the bone's number (skin_model.h, docs/formats.md "Hit bones"). Here the game reads those:
//   - FUN_088369A4 (actor, out, bone): where hit volumes, throws, projectiles and aim read a bone. The weapon trail reads through it too and stays on the costume.
//   - after the motion the game turns the upper body towards the target (FUN_088050E0, battle overlay FUN_08A62390) and waist and head where the fighter looks
//     (FUN_08830D6C). They work out the turn from the bones themselves and store nothing else, so they run twice: for the costume, then for the hidden bones.
//   - FUN_0886CB0C marks a bone to follow only the newest motion while two blend: its hidden bone too.
//   - FUN_08806A34 (out, actor): the head's place that a look is aimed at and from.
// PSPRECOMP_SKIN_HITS_LOG=1 prints how far a bone and its hidden one are apart (0 with copies in the disc's own model).
#include "skin_model.h"

#include "psp_memory.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "recomp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

extern FuncPtr dissidia_ovl_battle_lookup(uint32_t vaddr);

namespace {
constexpr uint32_t BONE_WORLD = 0x088369A4u, TRAIL = 0x0884D658u, TRAIL_END = TRAIL + 824u, ACT_MODEL = 0x394u;
constexpr uint32_t BONE_AT = 0x089B0E78u, BONE_TURN = 0x089B2D48u, AIM = 0x088050E0u, LOOK = 0x08830D6Cu, LEAN = 0x08A62390u, HEAD_PLACE = 0x08806A34u, NO_BLEND = 0x0886CB0Cu;
FuncPtr g_bone = nullptr, g_bone_at = nullptr, g_bone_turn = nullptr, g_aim = nullptr, g_look = nullptr, g_lean = nullptr, g_head_place = nullptr, g_no_blend = nullptr;
recomp_context* g_hidden_view = nullptr;   // the guest thread that sees hidden bones in place of the costume's
bool g_log = false;
uint32_t r32(const uint8_t* r, uint32_t a) { uint32_t v; std::memcpy(&v, r + psp_off(a), 4); return v; }
uint32_t arg(const recomp_context* ctx, int i) { return static_cast<uint32_t>(ctx->r[i]); }

/// The number of a hidden bone, -1 for any other: it is in the word that says which of a bone's parts are drawn, and a hidden bone has no parts.
int hidden_number(const uint8_t* r, uint32_t bone) {
    const uint32_t v = r32(r, bone + 0x24u);
    return (v & 0xFFFFFF00u) == dissidia_skins::kHitMark ? int(v & 0xFFu) - 1 : -1;
}

struct Bones { uint32_t n = 0, at = 0; };
Bones bones_of(const uint8_t* r, uint32_t model) {
    if (!psp_guest_ok(model, 0x24u)) return {};
    const uint32_t n = r32(r, model + 0x20u) & 0xFFFFu, at = r32(r, model + 0x0Cu);
    return n && n <= 128u && psp_guest_ok(at, n * 0x100u) ? Bones{n, at} : Bones{};
}
uint32_t model_of_ctrl(const uint8_t* r, uint32_t ctrl) {
    const uint32_t slot = psp_guest_ok(ctrl, 0x88u) ? r32(r, ctrl + 0x84u) : 0;
    return psp_guest_ok(slot, 12u) ? r32(r, slot + 8u) : 0;
}
uint32_t ctrl_of_actor(const uint8_t* r, uint32_t actor) { return psp_guest_ok(actor, ACT_MODEL + 4u) ? r32(r, actor + ACT_MODEL) : 0; }
bool has_hidden(const uint8_t* r, const Bones& b) { return b.n && hidden_number(r, b.at + (b.n - 1) * 0x100u) >= 0; }

/// The hidden bone of `bone`, 0 if there is none. They are the last ones: the disc's own models stop at once.
uint32_t hidden_of(const uint8_t* r, const Bones& b, uint32_t bone) {
    for (uint32_t i = b.n; i-- > bone + 1;) {
        const int v = hidden_number(r, b.at + i * 0x100u);
        if (v < 0) break;
        if (uint32_t(v) == bone) return i;
    }
    return 0;
}

void note(const uint8_t* r, uint32_t actor, uint32_t bones, uint32_t bone, uint32_t hidden) {   // the largest difference so far, per actor and bone
    static std::map<uint64_t, float> worst;
    float m[2][16], d = 0;
    std::memcpy(m[0], r + psp_off(bones + bone * 0x100u + 0x80u), 64);
    std::memcpy(m[1], r + psp_off(bones + hidden * 0x100u + 0x80u), 64);
    for (int i = 0; i < 16; i++) d = std::max(d, std::fabs(m[0][i] - m[1][i]));
    const auto [it, first] = worst.emplace(uint64_t(actor) << 32 | bone, d);
    if (!first && d <= it->second) return;
    it->second = d;
    std::fprintf(stderr, "[SKINHITS] actor %08X bone %u reads %u, apart %g\n", actor, bone, hidden, d);
}

void bone_hook(uint8_t* r, recomp_context* ctx) {
    const uint32_t actor = arg(ctx, 4), bone = arg(ctx, 6), ra = arg(ctx, 31);
    if (bone < 0x4000u && (ra < TRAIL || ra >= TRAIL_END)) {
        const Bones b = bones_of(r, model_of_ctrl(r, ctrl_of_actor(r, actor)));
        if (const uint32_t h = hidden_of(r, b, bone)) {
            if (g_log) note(r, actor, b.at, bone, h);
            ctx->r[6] = static_cast<int32_t>(h);
        }
    }
    g_bone(r, ctx);
}

void bone_at_hook(uint8_t* r, recomp_context* ctx) {   // (model, bone) -> its address
    if (g_hidden_view == ctx && arg(ctx, 5) < 0x4000u)
        if (const uint32_t h = hidden_of(r, bones_of(r, arg(ctx, 4)), arg(ctx, 5))) ctx->r[5] = static_cast<int32_t>(h);
    g_bone_at(r, ctx);
}
void bone_turn_hook(uint8_t* r, recomp_context* ctx) {   // (model, bone, matrix)
    if (g_hidden_view == ctx) {
        const uint32_t h = hidden_of(r, bones_of(r, arg(ctx, 4)), arg(ctx, 5));
        if (!h) return;   // no hit reads it, and the costume's own was turned before
        ctx->r[5] = static_cast<int32_t>(h);
    }
    g_bone_turn(r, ctx);
}
void in_view(FuncPtr f, uint8_t* r, recomp_context* ctx) {
    recomp_context* const was = g_hidden_view;
    g_hidden_view = ctx;
    f(r, ctx);
    g_hidden_view = was;
}
void head_place_hook(uint8_t* r, recomp_context* ctx) { in_view(g_head_place, r, ctx); }
void twice(FuncPtr f, uint32_t model, uint8_t* r, recomp_context* ctx) {
    const bool again = has_hidden(r, bones_of(r, model));
    const auto a4 = ctx->r[4], a5 = ctx->r[5], ra = ctx->r[31];
    f(r, ctx);
    if (!again) return;
    ctx->r[4] = a4; ctx->r[5] = a5; ctx->r[31] = ra;
    in_view(f, r, ctx);
}
void aim_hook(uint8_t* r, recomp_context* ctx) { twice(g_aim, model_of_ctrl(r, ctrl_of_actor(r, arg(ctx, 4))), r, ctx); }
void look_hook(uint8_t* r, recomp_context* ctx) { twice(g_look, model_of_ctrl(r, arg(ctx, 5)), r, ctx); }
void lean_hook(uint8_t* r, recomp_context* ctx) { twice(g_lean, model_of_ctrl(r, arg(ctx, 5)), r, ctx); }   // (its state, model controller)
void no_blend_hook(uint8_t* r, recomp_context* ctx) {   // (model controller, one of the 25 bones the game knows by name, off)
    const uint32_t ctrl = arg(ctx, 4), index = arg(ctx, 5), off = arg(ctx, 6);
    g_no_blend(r, ctx);
    if (index >= 25u || !psp_guest_ok(ctrl, 0x108u)) return;
    const uint32_t bone = r32(r, ctrl + 0xA4u + 4 * index);
    const Bones b = bones_of(r, model_of_ctrl(r, ctrl));
    if (const uint32_t h = bone < b.n ? hidden_of(r, b, bone) : 0) { const uint32_t v = !(off & 0xFFu); std::memcpy(r + psp_off(b.at + h * 0x100u + 0xC4u), &v, 4); }
}
}  // namespace

void dissidia_skin_hits_install() {
    struct { uint32_t at; FuncPtr* was; FuncPtr hook; } const all[] = {{BONE_WORLD, &g_bone, bone_hook}, {BONE_AT, &g_bone_at, bone_at_hook}, {BONE_TURN, &g_bone_turn, bone_turn_hook},
        {AIM, &g_aim, aim_hook}, {LOOK, &g_look, look_hook}, {LEAN, &g_lean, lean_hook}, {HEAD_PLACE, &g_head_place, head_place_hook}, {NO_BLEND, &g_no_blend, no_blend_hook}};
    for (auto& h : all) if (!(*h.was = h.at < 0x089DD4C0u ? psp_dispatch_probe_lookup(h.at) : dissidia_ovl_battle_lookup(h.at))) { std::fprintf(stderr, "[SKINHITS] %08X not found: hits read the costume's bones\n", h.at); return; }
    for (auto& h : all) psp_dispatch_register(h.at, h.hook);
    g_log = ENV_HOT("PSPRECOMP_SKIN_HITS_LOG") != nullptr;
}
