// RamCopy and its searches against the plain loops they replaced, on random memory of awkward sizes.
#undef NDEBUG
#include "../runtime/ram_copy.h"
#include <cassert>
#include <cstdio>
#include <random>
int main() {
    std::mt19937 r(1); using Hits = std::vector<std::pair<size_t, uint32_t>>;
    for (size_t words : {size_t(0), size_t(1), size_t(255), size_t(256), size_t(257), size_t(5000)}) for (int turn = 0; turn < 40; turn++) {
        std::vector<uint32_t> mem(words); for (auto& w : mem) w = r() % 200;
        const auto old = mem; const uint8_t* at = reinterpret_cast<const uint8_t*>(mem.data());
        RamCopy a(at, words), b(at, words);   // two at once: a buffer each
        assert(!words || a.data() != b.data());
        for (int i = 0; words && i < turn; i++) mem[r() % words] = r() % 200;
        Hits eq, eq0, ch, ch0;
        words_equal(at, words, 7, [&](size_t i) { eq.push_back({i, 7}); }); words_changed(at, a.data(), words, [&](size_t i, uint32_t v) { ch.push_back({i, v}); });
        for (size_t i = 0; i < words; i++) { assert(a[i] == old[i] && b[i] == old[i]); if (mem[i] == 7) eq0.push_back({i, 7}); if (mem[i] != old[i]) ch0.push_back({i, mem[i]}); }
        assert(eq == eq0 && ch == ch0);
    }
    std::puts("ram copy: ok");
}
