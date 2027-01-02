// gmo_chunks.h motion_times: what the online mark of an added fighter takes from his model file
#include "../runtime/gmo_chunks.h"
#include <cassert>
#include <cstdio>
using dissidia_skins::gmo::Bytes;
using namespace dissidia_skins::gmo;

static Bytes cmd(uint16_t type, std::vector<uint32_t> v) {
    Bytes b(8 + 4 * v.size()); const uint16_t hs = 0; const uint32_t n = uint32_t(b.size());
    std::memcpy(&b[0], &type, 2); std::memcpy(&b[2], &hs, 2); std::memcpy(&b[4], &n, 4); std::memcpy(&b[8], v.data(), 4 * v.size());
    return b;
}
static Bytes block(uint16_t type, std::vector<Bytes> kids) {
    Bytes b(16); const uint16_t hs = 16;
    for (const Bytes& k : kids) b.insert(b.end(), k.begin(), k.end());
    const uint32_t n = uint32_t(b.size());
    std::memcpy(&b[0], &type, 2); std::memcpy(&b[2], &hs, 2); std::memcpy(&b[4], &n, 4);
    return b;
}
static Bytes file(uint32_t end, uint32_t look) {
    Bytes b(16), f = block(FILE_, {block(MODEL, {cmd(PARENT, {look}), block(MOTION, {cmd(FRAME_LOOP, {0, end}), cmd(FRAME_RATE, {60})})})});
    b.insert(b.end(), f.begin(), f.end());
    return b;
}
int main() {
    assert(motion_times(file(40, 1)).size() == 12);
    assert(motion_times(file(40, 1)) == motion_times(file(40, 2)));   // another model, the same motions
    assert(motion_times(file(40, 1)) != motion_times(file(41, 1)));
    assert(motion_times({}).empty());
    for (size_t n = 0; n < file(40, 1).size(); n++) { Bytes cut = file(40, 1); cut.resize(n); motion_times(cut); }   // a file cut short
    Bytes bad = file(40, 1); const uint32_t huge = 0xFFFFFFF0u; std::memcpy(&bad[20], &huge, 4); assert(motion_times(bad).empty());
    std::puts("ok test_motion_times");
}
