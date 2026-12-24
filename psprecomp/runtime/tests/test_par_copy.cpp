// psp_par_copy: random parts, small and big, land whole and in place.
#include "psp_par_copy.h"
#include <cstdint>
#include <cstdio>
#include <random>
int main() {
    std::mt19937 rng(1);
    for (int round = 0; round < 400; round++) {
        std::vector<std::vector<uint8_t>> src(rng() % 40 + 1);
        size_t total = 0;
        for (auto& s : src) { s.resize(rng() % (round % 4 ? 200000 : 900)); for (auto& b : s) b = uint8_t(rng()); total += s.size(); }
        PspRawVec<uint8_t> dst(total);
        std::vector<PspCopyPart> parts;
        size_t o = 0;
        for (auto& s : src) { parts.push_back({dst.data() + o, s.data(), s.size()}); o += s.size(); }
        psp_par_copy(parts.data(), parts.size());
        o = 0;
        for (auto& s : src) for (uint8_t b : s) if (dst[o++] != b) { std::fprintf(stderr, "test_par_copy: round %d differs at %zu\n", round, o - 1); return 1; }
    }
    std::printf("test_par_copy: PASS\n");
}
