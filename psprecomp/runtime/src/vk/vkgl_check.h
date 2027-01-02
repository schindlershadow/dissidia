// What vkgl_core.cpp checks before it hands work to the graphics driver (tests/test_vkgl_check.cpp).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vulkan/vulkan.h>

namespace vkgl {

/// `submit` hands work to the graphics card. Refused for want of memory (nothing of it has run then), it is tried once more after `idle`,
/// which waits until the work before it is done. Any error left is final: the pictures no longer are what the renderer takes them for.
template <class Submit, class Idle>
VkResult submit_with_retry(Submit&& submit, Idle&& idle) {
    VkResult r = submit();
    if (r != VK_ERROR_OUT_OF_DEVICE_MEMORY && r != VK_ERROR_OUT_OF_HOST_MEMORY) return r;
    idle();
    return submit();
}
/// `len` bytes from `off` on lie within `size`.
inline bool range_ok(size_t off, size_t len, size_t size) { return off <= size && len <= size - off; }
/// The rectangle lies within level `level` of a picture of iw x ih.
inline bool region_ok(int iw, int ih, int level, int x, int y, int w, int h) {
    if (level < 0 || level > 30 || x < 0 || y < 0 || w <= 0 || h <= 0) return false;
    const int lw = std::max(1, iw >> level), lh = std::max(1, ih >> level);
    return w <= lw && h <= lh && x <= lw - w && y <= lh - h;
}
/// The vertices of `n` that make whole primitives of `per` vertices each: a rest draws nothing in OpenGL.
inline int whole_count(int n, int per) { return n <= 0 ? 0 : n - n % per; }

}  // namespace vkgl
