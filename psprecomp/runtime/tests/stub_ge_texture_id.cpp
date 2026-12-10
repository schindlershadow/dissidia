// Test stub: ge_texture_id_at (psp_ge_texture.cpp) for test_ge_vertex, which links psp_ge_vertex.cpp without the texture cache.
// 0 = no content id, so no texture counts as a HUD texture.
#include <cstdint>
uint64_t ge_texture_id_at(uint32_t) { return 0; }
