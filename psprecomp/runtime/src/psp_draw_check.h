// Small sums of psp_ge_draw.cpp with a test of their own (tests/test_draw_check.cpp).
#pragma once
#include <cstdint>

/// The texel of `size` that coordinate `c` (0..1) falls into. A model file can hold anything: what is no number is 0.
inline int texel_index(float c, int size) {
    if (!(c > 0.f)) return 0;
    return c >= 1.f ? size - 1 : int(c * float(size)) < size ? int(c * float(size)) : size - 1;
}
/// The id of draw key `id` while its wall fades: keys with the same id count as equal, so the fade step (0..255) is part of it. tri: drawn as
/// triangles of its own. 0 (no id) stays 0.
inline uint64_t faded_key_id(uint64_t id, uint32_t step, bool tri) { return id ? id ^ (uint64_t(0x100u | (step & 0xFFu) | (tri ? 0x200u : 0u)) << 48) : 0; }
