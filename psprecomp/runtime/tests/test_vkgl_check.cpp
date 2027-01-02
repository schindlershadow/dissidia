// vkgl_check.h: what is done when the graphics card refuses work, and the limits of buffers and pictures
#include "../src/vk/vkgl_check.h"
#include <cstdint>
#include <cstdio>
#include <vector>
static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); g_bad++; } } while (0)
static VkResult run(std::vector<VkResult> answers, int* submits, int* idles) {
    *submits = *idles = 0;
    return vkgl::submit_with_retry([&] { return answers.at(size_t((*submits)++)); }, [&] { ++*idles; });
}
int main() {
    int s, i;
    CHECK(run({VK_SUCCESS}, &s, &i) == VK_SUCCESS && s == 1 && i == 0);
    // out of memory: the work before it is finished first (that frees some), then once more
    CHECK(run({VK_ERROR_OUT_OF_DEVICE_MEMORY, VK_SUCCESS}, &s, &i) == VK_SUCCESS && s == 2 && i == 1);
    CHECK(run({VK_ERROR_OUT_OF_HOST_MEMORY, VK_SUCCESS}, &s, &i) == VK_SUCCESS && s == 2 && i == 1);
    CHECK(run({VK_ERROR_OUT_OF_DEVICE_MEMORY, VK_ERROR_OUT_OF_DEVICE_MEMORY, VK_SUCCESS}, &s, &i) == VK_ERROR_OUT_OF_DEVICE_MEMORY && s == 2);
    CHECK(run({VK_ERROR_DEVICE_LOST, VK_SUCCESS}, &s, &i) == VK_ERROR_DEVICE_LOST && s == 1 && i == 0);   // nothing works on it any more
    CHECK(vkgl::range_ok(0, 16, 16)); CHECK(vkgl::range_ok(16, 0, 16)); CHECK(!vkgl::range_ok(1, 16, 16)); CHECK(!vkgl::range_ok(17, 0, 16));
    CHECK(!vkgl::range_ok(SIZE_MAX - 3, 8, 16)); CHECK(!vkgl::range_ok(8, SIZE_MAX - 3, 16));
    CHECK(vkgl::region_ok(64, 32, 0, 0, 0, 64, 32)); CHECK(vkgl::region_ok(64, 32, 1, 0, 0, 32, 16)); CHECK(vkgl::region_ok(64, 32, 6, 0, 0, 1, 1));
    CHECK(!vkgl::region_ok(64, 32, 1, 0, 0, 64, 32)); CHECK(!vkgl::region_ok(64, 32, 0, 1, 0, 64, 32)); CHECK(!vkgl::region_ok(64, 32, 0, -1, 0, 8, 8));
    CHECK(!vkgl::region_ok(64, 32, 0, INT32_MAX, 0, 8, 8)); CHECK(!vkgl::region_ok(64, 32, 0, 0, 0, 0, 8)); CHECK(!vkgl::region_ok(64, 32, -1, 0, 0, 1, 1)); CHECK(!vkgl::region_ok(64, 32, 40, 0, 0, 1, 1));
    CHECK(vkgl::whole_count(9, 3) == 9); CHECK(vkgl::whole_count(8, 3) == 6); CHECK(vkgl::whole_count(2, 3) == 0); CHECK(vkgl::whole_count(5, 2) == 4); CHECK(vkgl::whole_count(5, 1) == 5); CHECK(vkgl::whole_count(-4, 3) == 0);
    std::printf("vkgl_check: %s\n", g_bad ? "FAILED" : "ok");
    return g_bad ? 1 : 0;
}
