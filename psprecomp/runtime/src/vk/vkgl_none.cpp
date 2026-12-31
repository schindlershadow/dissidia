// A build without the Vulkan backend (macOS, or no Vulkan headers / glslang; runtime/CMakeLists.txt): what the renderer calls without
// asking first. Nothing is recorded and nothing is played, so these have nothing to do.
#include "vkgl.h"

namespace vkgl {
bool active() { return false; }
bool device_info(DeviceInfo*) { return false; }
void take_prev_uniform(int, const float*, int, int, int) {}
void take_vertices(unsigned, size_t, size_t, size_t, const void*, const void*, unsigned, unsigned) {}
bool take_parts(unsigned, size_t, const PspTriPart*, size_t, unsigned) { return false; }
void take_late(int, int) {}
void take_eye_uniform(int, int, int, int, const float*, const float*, int) {}
double take_gpu_ms() { return -1; }
}  // namespace vkgl
