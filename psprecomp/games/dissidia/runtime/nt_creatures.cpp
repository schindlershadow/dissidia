// games/dissidia/runtime/nt_creatures.cpp: NT's summons in 012's battles (nt_creature.h): when they come, where they stand and how they are drawn.
// Reads the game's memory, never writes it (docs/nt-models.md "Summons called in a fight").
#include "nt_creature.h"
#include "hle/psp_hle.h"
#include "psp_env_hot.h"
#include "psp_ge.h"
#include "psp_ge_draw.h"
#include "psp_memory.h"
#include "psp_runtime.h"
#include "recomp.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <map>
#include <memory>

std::string dissidia_nt_creature_file(const std::string& code);   // hooks_io.cpp
bool dissidia_fight_on();                                         // framerate.cpp: false while 012 holds the fight (a cut-in, the pause menu)
bool dissidia_rb_resim_active();

namespace {

using dissidia::NtCreature;

struct Model {
    std::future<std::vector<uint8_t>> file;
    std::shared_ptr<const NtCreature> c;     // null: not read yet, or not usable
    uint32_t guest = 0;                      // where its vertices and pictures are, outside the game's memory. They stay for the session, as stand-ins do
};
std::map<std::string, Model> g_models;
struct Side { std::string code; dissidia::NtCreatureState state; float place[3] = {}, yaw = 0.f; } g_side[2];
bool g_hide = false;

uint32_t r32(const uint8_t* ram, uint32_t a) { uint32_t v; std::memcpy(&v, ram + psp_off(a), 4); return v; }
bool vec(const uint8_t* ram, uint32_t a, float* v) {
    std::memcpy(v, ram + psp_off(a), 12);
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

/// The model of a summon, read on a thread from the battle's start on (8 to 12 MB); null until it is there.
const Model* model(uint8_t* ram, const std::string& code) {
    if (code.empty()) return nullptr;
    const auto [at, fresh] = g_models.try_emplace(code);
    Model& m = at->second;
    if (fresh) {
        if (const std::string path = dissidia_nt_creature_file(code); !path.empty())
            m.file = std::async(std::launch::async, [path] {
                std::ifstream f(path, std::ios::binary | std::ios::ate);
                std::vector<uint8_t> b(f ? size_t(f.tellg()) : 0u);
                f.seekg(0); f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
                return f ? b : std::vector<uint8_t>();
            });
    }
    if (m.file.valid() && m.file.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const std::vector<uint8_t> b = m.file.get();
        NtCreature c = dissidia::nt_creature(b, b.size());
        if (!c.ok()) std::fprintf(stderr, "[NTSUMMON] %s: not a usable model\n", code.c_str());
        else if (!(m.guest = psp_kmem_bump_alloc_xhi(uint32_t(b.size() - c.blob), "NT_SUMMON", true))) std::fprintf(stderr, "[NTSUMMON] %s: no memory for %zu KB: not shown\n", code.c_str(), b.size() >> 10);
        else {
            std::memcpy(ram + psp_off(m.guest), b.data() + c.blob, b.size() - c.blob);
            std::fprintf(stderr, "[NTSUMMON] %s: %zu draws, %.1f s, %zu KB at %08X\n", code.c_str(), c.draws.size(), c.seconds(), b.size() >> 10, m.guest);
            m.c = std::make_shared<const NtCreature>(std::move(c));
        }
    }
    return m.c ? &m : nullptr;
}

/// Where it stands: beyond the fighters as the camera sees them now, on its summoner's side of the picture, turned to the one it was called against.
/// shortcut: the ground is the lower fighter's feet and no wall is looked for; ask the stage when a creature stands in the wrong place on one.
void place(Side& s, uint32_t side, const NtCreature& c, const float eye[3], const float at[2][3]) {
    float d[2] = {(at[0][0] + at[1][0]) / 2 - eye[0], (at[0][2] + at[1][2]) / 2 - eye[2]};
    const float n = std::max(std::hypot(d[0], d[1]), 1e-3f);
    d[0] /= n; d[1] /= n;
    float far = 0.f;
    for (int i = 0; i < 2; i++) far = std::max(far, (at[i][0] - eye[0]) * d[0] + (at[i][2] - eye[2]) * d[1]);
    static const char* const e = ENV_HOT("PSPRECOMP_NT_SUMMONS_AT");      // "beyond,aside" in metres (trying places out)
    float beyond = 5.f, aside = 0.28f;
    if (e) std::sscanf(e, "%f,%f", &beyond, &aside);
    const float away = std::clamp(far + beyond, 12.f, 24.f), off = away * aside * (side ? 1.f : -1.f);
    s.place[0] = eye[0] + d[0] * away - d[1] * off;
    s.place[2] = eye[2] + d[1] * away + d[0] * off;
    s.place[1] = std::min(at[0][1], at[1][1]) + c.up;
    s.yaw = std::atan2(at[1 - side][0] - s.place[0], at[1 - side][2] - s.place[2]);
}

struct Shown { std::shared_ptr<const NtCreature> c; uint32_t guest = 0; std::vector<float> bones; float alpha = 1.f; };

int log2of(uint32_t v) { int n = 0; while ((1u << n) < v) n++; return n; }

/// Render thread, at its place in the game's list: with the light, fog and camera the fighter before it was drawn with.
void draw(uint8_t* ram, const std::vector<Shown>& all) {
    GeState& st = ge_get_state_mut();
    const GeState saved = st;
    static bool told = false;
    if (!told && ENV_HOT("PSPRECOMP_NT_SUMMONS_LOG")) {
        told = true;
        std::fprintf(stderr, "[NTSUMMON] state: light %d amb %06X mat amb %06X dif %06X emi %06X upd %X blend %d %X atest %d %X ztest %d %u zw %d cull %d %u fog %d tex %d func %u map %u stencil %d colortest %d\n", st.lighting_enable,
            st.ambient_color, st.material_ambient, st.material_diffuse, st.material_emissive, st.material_update, st.alpha_blend_enable, st.blend_mode, st.alpha_test_enable, st.alpha_test,
            st.depth_test_enable, st.depth_func, st.depth_write_disable, st.cull_enable, st.cull_face, st.fog_enable, st.texture_enable, st.tex_func, st.tex_map_mode, st.stencil_test_enable, st.color_test_enable);
    }
    std::memset(st.world_matrix, 0, sizeof st.world_matrix);
    st.world_matrix[0] = st.world_matrix[4] = st.world_matrix[8] = 1.f;
    st.index_addr = 0;
    st.texture_enable = true; st.tex_map_mode = 0; st.tex_mode = 0; st.tex_format = 5; st.clut_format = 0xFF03u; st.clut_load_blocks = 32;
    st.tex_func = 0; st.tex_func_rgba = true;                                    // the picture times the light
    st.cull_enable = false;                                                      // (wings and cloaks are one sheet)
    st.depth_test_enable = true; st.depth_write_disable = false;
    st.alpha_test_enable = true; st.alpha_test = 0xFF0006u;                      // more than none
    st.blend_mode = 0x32u;
    for (const Shown& s : all) {
        const NtCreature& c = *s.c;
        const bool fades = s.alpha < 1.f;
        st.tex_scale_u = c.uv1[0]; st.tex_scale_v = c.uv1[1]; st.tex_offset_u = c.uv0[0]; st.tex_offset_v = c.uv0[1];
        st.material_alpha = uint32_t(std::lround(255.f * s.alpha));
        for (int pass = fades ? 0 : 1; pass < 2; pass++) {                       // fading: its depth first, so that only its nearest side shows through
            st.alpha_blend_enable = fades && pass;
            st.mask_rgb = pass ? saved.mask_rgb : 0xFFFFFFu; st.mask_alpha = pass ? saved.mask_alpha : 0xFFu;
            for (const NtCreature::Draw& d : c.draws) {
                for (uint32_t k = 0; k < d.bones; k++) std::memcpy(&st.bone_matrix[12u * k], &s.bones[12u * d.bone[k]], 48u);
                const NtCreature::Tex& t = c.tex[d.tex];
                const uint32_t px = s.guest + t.texels, cl = s.guest + t.clut;
                st.tex_addr[0] = px & 0xFFFFFFu; st.tex_bufw[0] = t.w | ((px >> 24) << 16);
                st.tex_size[0] = uint32_t(log2of(t.w)) | uint32_t(log2of(t.h)) << 8;
                st.clut_addr = cl & 0xFFFFFFu; st.clut_addr_upper = (cl >> 8) & 0x3F0000u;
                st.vertex_addr = s.guest + d.at; st.vertex_type = d.vt;
                g_ge_state_gen += 2; g_ge_xf_gen++;
                ge_draw_prim(ram, 3, int(d.count));
            }
        }
    }
    st = saved;
    g_ge_state_gen += 2; g_ge_xf_gen++;
}

/// Test aid PSPRECOMP_TEST_STONE ("side:id[,side:id]", tagteam.cpp): the summon entry of a side (FUN_08890BB8(entry, side, stone)) is made
/// from the save's stone before the record is written, so the stone it is made with is changed here too.
FuncPtr g_orig_entry = nullptr;
void test_stone(uint8_t* rdram, recomp_context* ctx) {
    for (const char* q = ENV_HOT("PSPRECOMP_TEST_STONE"); q && *q;) {
        const char* c = std::strchr(q, ':');
        if (!c) break;
        if (static_cast<uint32_t>(std::atoi(q)) == static_cast<uint32_t>(ctx->r[5])) {
            std::fprintf(stderr, "[TESTSTONE] side %d: made with stone %d, not %d\n", std::atoi(q), std::atoi(c + 1), static_cast<int>(ctx->r[6]));
            ctx->r[6] = std::atoi(c + 1);
        }
        q = std::strchr(c, ',');
        if (q) q++;
    }
    g_orig_entry(rdram, ctx);
}

}  // namespace

void dissidia_nt_creatures_step(uint8_t* ram, bool on, bool hide, float dt, const float eye[3], const uint32_t actor[2]) {
    // the battle's summons: 40 bytes a side at +0x754: +0 there is one, +8 it runs, +24 the stone (with "random" the one it became)
    const uint32_t bs = r32(ram, 0x089D6A10u);
    const bool battle = on && actor[0] && actor[1] && psp_guest_user_ok(bs, 0x754u + 80u);
    const bool fight = battle && r32(ram, bs + 72u) == 3u;
    const float step = fight && dissidia_fight_on() ? std::clamp(dt, 0.f, 0.1f) : 0.f;
    g_hide = hide;
    for (uint32_t side = 0; side < 2; side++) {
        Side& s = g_side[side];
        if (!battle) { s = {}; continue; }
        const uint32_t e = bs + 0x754u + 40u * side;
        const bool there = (r32(ram, e) & 0xFFu) != 0;
        if (const std::string code = there ? dissidia::nt_creature_of(r32(ram, e + 24u)) : ""; code != s.code) { s = {}; s.code = code; }
        const Model* m = model(ram, s.code);
        if (!m) continue;
        s.state.step(there && (r32(ram, e + 8u) & 0xFFu), fight, step, m->c->seconds());
        if (s.state.starts) {
            float at[2][3];
            if (vec(ram, actor[0] + 0x30u, at[0]) && vec(ram, actor[1] + 0x30u, at[1])) place(s, side, *m->c, eye, at); else s.state = {};
            std::fprintf(stderr, "[NTSUMMON] side %u: %s at %.1f %.1f %.1f, fighters %.1f %.1f %.1f and %.1f %.1f %.1f, eye %.1f %.1f %.1f\n", side, s.code.c_str(), s.place[0], s.place[1], s.place[2],
                         at[0][0], at[0][1], at[0][2], at[1][0], at[1][1], at[1][2], eye[0], eye[1], eye[2]);
        }
    }
}

void dissidia_nt_creatures_drawn(uint8_t* ram) {
    if (g_hide || dissidia_rb_resim_active() || !(g_side[0].state.on || g_side[1].state.on)) return;
    const uint32_t gu = r32(ram, 0x09AF6830u);                    // the list's write pointer is at +8 (framerate.cpp mark_hud)
    if (!psp_guest_user_ok(gu, 16u)) return;
    std::vector<Shown> all;
    for (const Side& s : g_side) {
        const Model* m = s.state.on ? model(ram, s.code) : nullptr;
        if (!m) continue;
        Shown d{m->c, m->guest, {}, s.state.alpha(m->c->seconds())};
        float at[3] = {s.place[0], s.place[1], s.place[2]};
        if (m->c->rise > 0.f) { const float left = std::max(0.f, 1.f - s.state.t / m->c->rise); at[1] -= 2.f * m->c->half * left * left; }
        m->c->pose(s.state.t, at, s.yaw, d.bones);
        if (d.alpha > 0.f) all.push_back(std::move(d));
    }
    if (!all.empty()) ge_draw_set_own_draw(r32(ram, gu + 8u), [all = std::move(all)](uint8_t* r) { draw(r, all); });
}

void dissidia_nt_creatures_install() {
    if (ENV_HOT("PSPRECOMP_TEST_STONE") && (g_orig_entry = psp_dispatch_probe_lookup(0x08890BB8u))) psp_dispatch_register(0x08890BB8u, test_stone);
}
