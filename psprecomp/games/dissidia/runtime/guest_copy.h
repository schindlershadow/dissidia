#pragma once
// When the game's own memcpy (FUN_08935524, one byte per loop pass), or a loop of them, may be done as one host copy with the same result.
#include "psp_memory.h"

#include <cstdint>

/// n guest bytes from `a` are one plain stretch of the memory mapping (no NULL page, no fold in the middle).
inline bool guest_plain(uint32_t a, uint32_t n) {
    const uint32_t last = a + n - 1u;
    return n != 0 && a >= 0x10000u && last >= a && n <= 0x08000000u && psp_off(last) == psp_off(a) + n - 1u;
}
/// Both ends plain, and the target does not start inside the source (there the byte loop repeats what it just wrote).
inline bool guest_copy_plain(uint32_t dst, uint32_t src, uint32_t n) {
    return guest_plain(dst, n) && guest_plain(src, n) && psp_off(dst) - psp_off(src) >= n;
}
/// Two plain stretches with no byte in common.
inline bool guest_apart(uint32_t a, uint32_t na, uint32_t b, uint32_t nb) {
    return guest_plain(a, na) && guest_plain(b, nb) && psp_off(a) - psp_off(b) >= nb && psp_off(b) - psp_off(a) >= na;
}
