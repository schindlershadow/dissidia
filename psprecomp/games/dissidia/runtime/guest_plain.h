#pragma once
// When a loop of the game's copies may be done as one host loop with the same result.
#include "psp_memory.h"

#include <cstdint>

/// n guest bytes from `a` are one plain stretch of the memory mapping (no NULL page, no fold in the middle).
inline bool guest_plain(uint32_t a, uint32_t n) {
    const uint32_t last = a + n - 1u;
    return n != 0 && a >= 0x10000u && last >= a && n <= 0x08000000u && psp_off(last) == psp_off(a) + n - 1u;
}
/// Two plain stretches with no byte in common.
inline bool guest_apart(uint32_t a, uint32_t na, uint32_t b, uint32_t nb) {
    return guest_plain(a, na) && guest_plain(b, nb) && psp_off(a) - psp_off(b) >= nb && psp_off(b) - psp_off(a) >= na;
}
