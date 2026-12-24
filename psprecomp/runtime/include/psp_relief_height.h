#pragma once
// Height maps for the surface relief (psp_relief.h), made from a texture's own pixels by a rule per texture id. No GL.
#include <cstdint>
#include <string>
#include <vector>

struct ReliefRule {
    enum Kind { None, Grid, Rects, Joints, Raised, Framed, Bowls, Bars } kind = None;
    float depth = 1.0f;       // 0..3 times the full relief depth
    float scale() const { return depth > 1.0f ? depth : 1.0f; }   // how deep 0 in the height map is
    std::vector<float> v;     // Grid: pitch x, pitch y, gap, first slab x, y, shift of every other row [, notch in the middle of each side: from, to, depth]. Rects: x0 y0 x1 y1 ... (all in 1/512 of the texture)
};
// `<id> grid|rects|joints|raised <depth 0..3> [numbers]`, # starts a comment. false = not a rule (blank, comment, broken).
//   grid / rects: flat slabs, everything between them is a joint. joints: a flat face with its narrow dark lines cut in (brick, cracks).
//     A number after the depth makes it see fainter lines (pale mortar: 3 to 5); below 0 the lines are light (white mortar).
//   raised: brighter parts stand out (a frame, a lattice, rock). framed: both, for bright pillars or arches with brick between them.
//   bowls: round hollows in flat ground (craters), x y radius each.
//   bars: a grate: a number for how faint a wire may be (0 = no wires), then x0 y0 x1 y1 and half the width of each bar; the rest is deep.
bool psp_relief_parse(const std::string& line, uint64_t* id, ReliefRule* rule);
// The height map: 255 = the painted surface, 0 = deepest. w and h come back as at most 256.
std::vector<uint8_t> psp_relief_height(const uint8_t* rgba, int sw, int sh, const ReliefRule& rule, int* w, int* h);
// Does the picture go on over its left / right (1) and top / bottom (2) edge? Elsewhere the view ray must not leave it.
int psp_relief_repeats(const uint8_t* rgba, int w, int h);
// The level a device starts with: 1 (Low) on phones and GPUs that share the memory with the CPU, 3 (High) on a graphics card.
int psp_relief_default(bool phone, bool discrete_gpu);
// The game module's rules (lines as above); PSPRECOMP_RELIEF_MAP=<file> replaces them. A static string.
void psp_relief_set_builtin(const char* rules);
const char* psp_relief_builtin();
