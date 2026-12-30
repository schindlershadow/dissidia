// games/dissidia/runtime/nt_creature.h: Dissidia NT's summons in 012's battles, only drawn (install/nt_summons/<code>.creature, tools/ntmod/summoned.py).
//
// When 012's summon of that name is called and its picture has gone, NT's creature comes into the stage, moves once through NT's motions and leaves.
// The game never sees it: the model is not one of the game's, its memory is outside the PSP's and the game's display list is not changed.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dissidia {

/// The code of NT's creature for a summonstone of 012 ("bah"), "": NT has none of that name.
const char* nt_creature_of(uint32_t stone);

struct NtCreature {
    struct Draw { uint16_t tex = 0, bones = 0, bone[8] = {}; uint32_t vt = 0, count = 0, at = 0; };   // triangles; at: in the blob, its vertices
    struct Tex { uint32_t w = 0, h = 0, texels = 0, clut = 0; };                                       // 8 bits a texel, 256 RGBA colours
    std::vector<Draw> draws;
    std::vector<Tex> tex;
    uint32_t bones = 0, frames = 0, rate = 0, blob = 0;     // blob: where the vertices and pictures begin in the file
    float half = 1.f, mid[3] = {}, uv0[2] = {}, uv1[2] = {1.f, 1.f}, up = 0.f, rise = 0.f;
    std::vector<float> poses;                               // frames x bones x 7: quaternion xyzw and place, from the model at rest
    bool ok() const { return !draws.empty(); }
    float seconds() const { return rate ? float(frames - 1) / float(rate) : 0.f; }
    /// Every bone's matrix (4x3, row vectors, as the GE has them) `t` seconds in, for vertices of -1 .. 1, with the creature standing at `place`, turned by `yaw`.
    void pose(float t, const float place[3], float yaw, std::vector<float>& out) const;
};
/// tables: the file as far as the blob (or all of it); size: of the whole file. Not ok(): damaged.
NtCreature nt_creature(const std::vector<uint8_t>& tables, size_t size);

/// When a side's creature is there. It starts once the fight goes on after the summon was called (012 holds it for the picture), and goes early when the summon
/// or the fight ends.
struct NtCreatureState {
    static constexpr float kFade = 0.35f;                   // seconds
    bool was = false, waits = false, held = false, on = false, starts = false;
    float t = 0.f, left = 0.f, waited = 0.f;                // left: seconds until it has faded, once it has to go early
    /// running: the summon is; fight: the battle is being fought; dt: seconds the fight went on (0: held or paused). starts: this is its first step.
    void step(bool running, bool fight, float dt, float length);
    float alpha(float length) const;
};

}  // namespace dissidia
