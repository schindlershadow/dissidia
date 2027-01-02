// games/dissidia/runtime/nt_cloth.h: a fighter's cape as real cloth, only drawn (p_<code>_<costume>.cloth next to the NT model, tools/ntmod/cloth.py).
//
// 012 swings a cape on stiff rods. Here it is one sheet of points on threads, fixed at the shoulders, that falls on the body, is dragged by the air as the
// fighter moves, and gives its shape to the cape's bones while they are drawn. The game keeps its own springs: hits, replays and online never see this.
#pragma once
#include <cstdint>
#include <vector>

#include "nt_affine.h"

namespace dissidia {

struct NtCloth {
    struct Pin { uint32_t bone[2]; float at[2][3], mix; };
    struct Skin { float p[3], n[3]; uint32_t bone[3]; float w[3]; };
    struct Chain { uint32_t column = 0; std::vector<uint32_t> bones; std::vector<float> joint, share, size; std::vector<Affine> rest; };
    struct Lift { uint32_t bone; float top[3]; };
    struct Thread { uint32_t a, b; float len, soft; };
    uint32_t columns = 0, rows = 0, chest = 0;
    std::vector<Affine> bind, inv;             // every bone of the model at rest
    std::vector<Pin> pins;                     // of the top row
    std::vector<float> rest, gap, far, wide;   // the sheet (x, y, z of each point, column by column); how far off the skin, from the top; how wide each row stays
    std::vector<Skin> skin;
    std::vector<Chain> chains;
    std::vector<Lift> lifts;
    std::vector<Thread> threads;
    bool keyed = true;                         // NT's scenes move its bones themselves
    bool follows = true;                       // where a move begins and his back turns through the cape, it goes along with the back
    bool ok() const { return !chains.empty(); }
};
NtCloth nt_cloth(const std::vector<uint8_t>& bytes);   // !ok(): damaged

constexpr float kNtGround = 0.012f, kNtNoGround = -1e6f;      // the floor under a fighter's own place; in an EX Burst the pair floats, their hips at 0, and there is none

struct NtClothState {
    float ground = kNtGround;
    std::vector<float> x, v, top;              // the points as seen from the fighter's own place, their speeds; the top row's last place
    std::vector<uint32_t> by; std::vector<float> skin, off;   // the point of the skin next to each, its last place, and how far the cloth hung outside of it
    /// `ticks` (1/60 s) on. bones: a column-major 4x4 for each, `stride` floats apart; down: which way things fall; air: how the air moves past the
    /// fighter (m/s); yaw: how far he has turned (rad). All seen from his own place.
    void step(const NtCloth& c, const float* bones, size_t stride, const float down[3], const float air[3], float yaw, float ticks);
    /// The cape's bones as the cloth hangs now.
    void pose(const NtCloth& c, float* bones, size_t stride) const;
};

/// What hangs on a fighter's weapons (Tidus's tassel, Squall's chain; p_<code>_<costume>.strands, tools/ntmod/strands.py), only drawn. 012 turns each as its
/// own hand moves: under a hand that stands as NT's they spun about. Here each is a rope on the hand that is drawn.
struct NtStrands {
    struct Piece { uint32_t bone; float len, way[3]; Affine rest; };                          // way: where it goes at rest, as its holder has it; rest: the bone's turn in the piece's axes
    struct Strand { uint32_t holder; float top[3], side[3]; std::vector<Piece> pieces; };
    uint32_t bones = 0;                        // of the model
    std::vector<Strand> strands;
    bool ok() const { return !strands.empty(); }
};
NtStrands nt_strands(const std::vector<uint8_t>& bytes);   // !ok(): damaged

struct NtStrandState {
    float ground = kNtGround;
    struct Rope { std::vector<float> x, v; float way[3], side[3]; };                          // way, side: the first piece's, kept from step to step so that it never spins
    std::vector<Rope> ropes;
    void step(const NtStrands& s, const float* bones, size_t stride, const float down[3], const float air[3], float yaw, float ticks);     // as NtClothState's
    void pose(const NtStrands& s, float* bones, size_t stride) const;
};

}  // namespace dissidia
