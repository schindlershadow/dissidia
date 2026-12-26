// Reuse of render target memory (src/vk/vkgl_memfit.h).
#include "vkgl_memfit.h"
#include <cstdio>

int main() {
    const std::vector<VkglKept> kept = {{4000, 0, 1}, {1200, 0, 1}, {900, 0, 1}, {1100, 8, 1}, {1000, 0, 2}};
    int fails = 0;
    auto check = [&](int got, int want, const char* what) { if (got != want) { std::printf("FAIL: %s (%d)\n", what, got); fails++; } };
    check(vkgl_best_fit(kept, 1000, 16, 1u << 1), 1, "smallest that fits, aligned, right type");
    check(vkgl_best_fit(kept, 1000, 8, 1u << 1), 3, "alignment 8 allows offset 8");
    check(vkgl_best_fit(kept, 1000, 16, 1u << 2), 4, "exact size, other type");
    check(vkgl_best_fit(kept, 5000, 16, 1u << 1), -1, "too small");
    check(vkgl_best_fit(kept, 20, 16, 1u << 1), -1, "over 32 times the need");
    check(vkgl_best_fit({}, 1, 1, 1), -1, "nothing kept");
    if (!fails) std::printf("vkgl_memfit: all passed\n");
    return fails != 0;
}
