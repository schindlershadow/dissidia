// Dissidia 012: what the living stages (psp_livefx.h) need to know about the game. Reads only.
#include "psp_livefx.h"
#include <iterator>

namespace {
// The plates and crack sheets of the stages' own slam effects (G00xx_<MAP>_UPHEAVAL_*, docs/effects.md). Not here: rocks, smoke, streaks, splinters.
const uint64_t k_mark_tex[] = {
    0x4eef76518318c9a4ull, 0x8803663459629975ull, 0xb9ebe9faf42426a0ull, 0x2c921b92140f549aull, 0x9b4494122ff980ebull, 0xe56dd12b84fcb37bull, 0x7f74bb68c2940c71ull, 0xbccbaff296babf63ull,
    0x3cb32bce1efaec5eull, 0xcc68de09bde5ddb0ull, 0xcd976139d2e4789eull, 0x539e5bd67a65b8d1ull, 0x6e04566b8d6a0446ull, 0x4aa0f4674d723181ull, 0xca9ae6f07b982f08ull, 0x5c688dba7433ee55ull,
    0xe2ede95722837247ull, 0x1ad9d70ee4897582ull, 0x0cf723e49b112afaull, 0x5beb1e1cae9d723eull, 0x0344db455bdd0a2bull, 0x0337fa27eed7f0ddull, 0xbeb8d0105d4ed83cull,
};
}  // namespace

void dissidia_register_live_stages() {
    psp_marks_set_textures(k_mark_tex, int(std::size(k_mark_tex)));
}
