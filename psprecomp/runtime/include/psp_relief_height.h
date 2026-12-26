#pragma once
// Height maps for the surface relief (psp_relief.h), made from a texture's own pixels by a rule per texture id. No GL.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct ReliefRule {
    enum Kind { None, Grid, Rects, Joints, Raised, Framed, Bowls, Bars, Plates, Ends, Crystal } kind = None;
    float depth = 1.0f;       // 0..3 times the full relief depth
    float scale() const { return depth > 1.0f ? depth : 1.0f; }   // how deep 0 in the height map is
    float crystal() const { return kind != Crystal ? 0.0f : v.empty() ? depth : -depth; }   // how far one sees into it, 0..1; below 0: the picture holds several parts
    std::vector<float> v;     // Grid: pitch x, pitch y, gap, first slab x, y, shift of every other row [, notch in the middle of each side: from, to, depth]. Rects: x0 y0 x1 y1 ... (all in 1/512 of the texture)
    struct { int repeats = -1; float x = 0, y = 0; std::vector<float> lines; } ends;   // an `ends` line of the same texture; repeats < 0: none
};
// `<id> grid|rects|joints|raised <depth 0..3> [numbers]`, # starts a comment. false = not a rule (blank, comment, broken).
//   grid / rects: flat slabs, everything between them is a joint. joints: a flat face with its narrow dark lines cut in (brick, cracks).
//     A number after the depth makes it see fainter lines (pale mortar: 3 to 5); below 0 the lines are light (white mortar).
//   raised: brighter parts stand out (a frame, a lattice, rock), measured against their surroundings. Two numbers (brightness 0..255 of the
//     bottom and of the top) make it a fixed scale instead: for a wall painted over several textures, whose heights must agree where they meet.
//   framed: both, for bright pillars or arches with brick between them.
//   bowls: round hollows in flat ground (craters), x y radius each.
//   bars: a grate in two layers: x0 y0 x1 y1 and half the width of each bar or wire; between them one sees the ground behind.
//   plates: machined or carved parts: every patch of one colour is flat, the darker the deeper. An optional number for how coarse the
//     patches are (default 40), then r g b level: patches of that tint lie at that level (0 deepest, 1 the painted surface).
// `<id> ends <repeats 0..3> <x> <y> [x0 y0 x1 y1]...`: where the picture stops on the stage's walls (1/512 of the texture). Within x / y of
//   these lines the surface is drawn less and less shifted, on them not at all, so that it meets its neighbour. repeats as in psp_relief_repeats().
// `<id> crystal <strength 0..1> [1]`: one sees into it (psp_crystals_level()), whatever its other rule is. 1: the picture holds several parts, so its far
//   side is not drawn (it would show a neighbour).
bool psp_relief_parse(const std::string& line, uint64_t* id, ReliefRule* rule);
// The height map: 255 = the painted surface, 0 = deepest. w and h come back as at most 256.
std::vector<uint8_t> psp_relief_height(const uint8_t* rgba, int sw, int sh, const ReliefRule& rule, int* w, int* h);
// The rule's `ends` lines for a height map of w x h: 255 = far from them, 0 = there.
std::vector<uint8_t> psp_relief_ends(int w, int h, int repeats, const ReliefRule& rule);
// `bars` as two layers, at most 512: rgb = what lies behind the metal, filled in where metal covers it; a = distance to the metal's edge
// (128 = the edge, above = metal, 127 steps = k_relief_edge / 512 of the texture).
constexpr float k_relief_edge = 12.0f;
std::vector<uint8_t> psp_relief_layers(const uint8_t* rgba, int sw, int sh, const ReliefRule& rule, int* w, int* h);
// The picture at 1/f of its size: the mean of each f x f pixels. On the draw thread, so rows are summed first (20 ms of a fight's first frame before).
std::vector<uint8_t> psp_relief_shrink(const uint8_t* rgba, int w, int h, int f);
// Does the picture go on over its left / right (1) and top / bottom (2) edge? Elsewhere the view ray must not leave it.
int psp_relief_repeats(const uint8_t* rgba, int w, int h);
// The level a device starts with: 1 (Low) on phones and GPUs that share the memory with the CPU, 3 (High) on a graphics card.
int psp_relief_default(bool phone, bool discrete_gpu);
// Which height maps leave the graphics memory so that `keep` stay: maps = texture id and the stage it was last used in. The longest unused go first,
// one used in the stage `last` or after it never goes.
std::vector<uint64_t> psp_relief_drop(std::vector<std::pair<uint64_t, uint32_t>> maps, size_t keep, uint32_t last);
// The game module's rules (lines as above); PSPRECOMP_RELIEF_MAP=<file> replaces them. A static string.
void psp_relief_set_builtin(const char* rules);
const char* psp_relief_builtin();
