// Which kept render target memory a new target takes (vkgl_core.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

struct VkglKept { uint64_t size, offset; uint32_t type; };

/// Index of the smallest block that fits, or -1. A block over 32 times the need stays for a big target.
inline int vkgl_best_fit(const std::vector<VkglKept>& kept, uint64_t size, uint64_t alignment, uint32_t type_bits) {
    int best = -1;
    for (size_t i = 0; i < kept.size(); i++) {
        const VkglKept& a = kept[i];
        if (a.size < size || a.size > size * 32 || a.offset % alignment || !(type_bits >> a.type & 1)) continue;
        if (best < 0 || a.size < kept[size_t(best)].size) best = int(i);
    }
    return best;
}
