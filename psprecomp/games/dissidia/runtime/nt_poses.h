// games/dissidia/runtime/nt_poses.h: Dissidia NT's idle and other fight motions, only drawn (p_<code>_<costume>.poses next to the model, tools/ntmod/poses.py).
//
// The game goes on with 012's motion: hits, steps, replays and online matches never see these. While the model is drawn its bones stand as in NT.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace dissidia {

struct NtPoses {
    struct Clip { uint32_t kind = 0, frames = 0; std::vector<float> data; };   // kind 0: loops at its own speed, 1: a frame for each of 012's motion
    std::vector<int16_t> parents;                                              // of every bone of the model
    std::vector<uint16_t> posed;                                               // the bones NT moves; the others (cloth, hair) go along with what they hang on
    std::vector<Clip> clips;
    std::map<uint32_t, uint32_t> scripts;                                      // 012's script -> its clip
    /// The model's bones as the game has them -> `weight` of the way to the clip's frame. `world`: a column-major 4x4 for each bone, `stride` floats apart.
    void apply(const Clip& c, float frame, float weight, float* world, size_t stride) const;
    /// A creature of NT in the model, of size 0 there: its bones at the clip's frame as seen from the fighter's own place, of size `weight` (tools/ntmod/creature.py).
    void show(const Clip& c, float frame, float weight, float* world, size_t stride) const;
};
NtPoses nt_poses(const std::vector<uint8_t>& bytes);   // empty: damaged

/// Which pose a fighter is drawn in: it eases in and out over kEase ticks (1/60 s).
struct NtPoseState {
    static constexpr float kEase = 8.f;
    int clip = -1;                                        // the one drawn, -1: none
    float frame = 0.f, weight = 0.f, last = 0.f;
    uint32_t was = 0;
    /// One step of the game: 012's script and its motion time in ticks.
    void step(const NtPoses& p, uint32_t now, float ticks);
};

}  // namespace dissidia
