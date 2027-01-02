// games/dissidia/runtime/nt_poses.h: Dissidia NT's idle, run, jump, dash and dodges, only drawn (p_<code>_<costume>.poses next to the model, tools/ntmod/poses.py).
//
// The game goes on with 012's motion: hits, steps, replays and online matches never see these. While the model is drawn its bones stand as in NT.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace dissidia {

struct NtPoses {
    struct Clip { uint32_t kind = 0, frames = 0; std::vector<float> data; };   // kind 0: loops at its own speed, 1: a frame for each of 012's motion, 2: the same, looping
    std::vector<int16_t> parents;                                              // of every bone of the model
    std::vector<uint16_t> posed;                                               // the bones NT moves; the others (cloth, hair) go along with what they hang on
    std::vector<Clip> clips;
    std::map<uint32_t, uint32_t> scripts;                                      // 012's script -> its clip
    std::vector<uint16_t> limbs;                                               // 012's own stance: the hips and the limbs ...
    std::vector<float> stance;                                                 // ... and the limbs' places from the hips in each of its frames
    std::vector<uint16_t> shown;                                               // weapon parts NT has in the hands in these poses, 012 hides them there
    std::vector<float> pivots;                                                 // show(): where each posed bone is in the model at rest; empty: the places are its matrix's
    /// How near the game's bones are to 012's own stance: 1 in it, 0 far off, -1 no stance in the file.
    float settled(const float* world, size_t stride) const;
    /// How high the lowest of the limbs is over the fighter's place; 0: no stance in the file.
    float lowest(const float* world, size_t stride) const;
    /// The model's bones as the game has them -> `weight` of the way to the clip's frame. `world`: a column-major 4x4 for each bone, `stride` floats apart.
    void apply(const Clip& c, float frame, float weight, float* world, size_t stride) const;
    /// The pose the model has now, as a clip of one frame.
    Clip taken(const float* world, size_t stride) const;
    /// A creature of NT in the model, of size 0 there: its bones at the clip's frame as seen from the fighter's own place, of size `weight`;
    /// a turn shorter than 1 is a bone smaller by that (tools/ntmod/creature.py).
    void show(const Clip& c, float frame, float weight, float* world, size_t stride) const;
};
NtPoses nt_poses(const std::vector<uint8_t>& bytes);   // empty: damaged

/// How much of NT's stance is drawn as he gets up from the floor, `ticks` into a motion that ends at `end`: 012's own motion comes near its stance only at the
/// very end, and he swung over in a third of a second.
float nt_getting_up(float ticks, float end);

/// Which pose a fighter is drawn in: it eases in and out over kEase ticks (1/60 s). With a stance in the file 012's own body leads: as an attack ends in
/// 012's stance he comes to rest in NT's at once, not in one after the other.
struct NtPoseState {
    static constexpr float kEase = 8.f;
    int clip = -1;                                        // the one drawn, -1: none
    float frame = 0.f, weight = 0.f, last = 0.f;
    uint32_t was = 0;
    bool cut = false;                                     // it goes away: another move, or the same one from its beginning
    /// One step of the game: 012's script, its motion time in ticks, settled().
    void step(const NtPoses& p, uint32_t now, float ticks, float settled = -1.f);
};

/// NT's motions that go with 012's own scripts (run, jump, dodges). At each change he comes out of the pose he was last drawn in, over kEase ticks.
struct NtMoveState {
    static constexpr float kEase = 6.f;
    int clip = -1;                                        // -1: 012's own motion
    float frame = 0.f, left = 0.f, last = 0.f;            // left: how much of `from` is still drawn
    NtPoses::Clip drawn, from;                            // drawn: set by whoever draws
    float low = 0.f, from_low = 0.f;                      // NtPoses::lowest() of the two
    uint32_t was = 0;
    bool rest = false;                                    // he stands after an attack of NT's (script 10000 and up): it ends in no stance of 012's, so NT's is his at once
    void step(const NtPoses& p, uint32_t script, float ticks);
};

}  // namespace dissidia
