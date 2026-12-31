// psp_draw_check.h: texture coordinates from a model file, and the batch keys of fading walls
#include "../src/psp_draw_check.h"
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); g_bad++; } } while (0)
int main() {
    const float inf = std::numeric_limits<float>::infinity();
    for (float c : {std::nanf(""), -std::nanf(""), inf, -inf, -1.f, 0.f, 0.5f, 1.f, 1e30f, -1e30f}) { const int i = texel_index(c, 64); CHECK(i >= 0 && i < 64); }
    CHECK(texel_index(0.5f, 64) == 32); CHECK(texel_index(1.f, 64) == 63); CHECK(texel_index(0.f, 64) == 0); CHECK(texel_index(inf, 64) == 63);
    std::set<uint64_t> ids;   // every fade step of a draw has a key of its own, and none is the draw's own
    for (uint64_t id : {uint64_t(1), uint64_t(2), uint64_t(1) << 30, uint64_t(3) << 29}) {
        CHECK(ids.insert(id).second);
        for (uint32_t step = 0; step <= 255; step += 17) for (bool tri : {false, true}) CHECK(ids.insert(faded_key_id(id, step, tri)).second);
    }
    CHECK(faded_key_id(0, 17, false) == 0);   // no id: the keys are compared word by word
    std::printf("draw_check: %s\n", g_bad ? "FAILED" : "ok");
    return g_bad ? 1 : 0;
}
