// guest_copy.h against the game's byte loop: a copy the check allows must give the loop's result.
#include "guest_copy.h"

#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

int main() {
    int bad = 0;
    auto want = [&](bool got, bool exp, const char* what) { if (got != exp) { std::printf("FAIL %s\n", what); bad++; } };
    want(guest_copy_plain(0x08800000u, 0x09000000u, 64), true, "two blocks");
    want(guest_copy_plain(0x08800000u, 0x09000000u, 0), false, "nothing to copy");
    want(guest_copy_plain(0x00000100u, 0x09000000u, 64), false, "NULL page target");
    want(guest_copy_plain(0x08800000u, 0x0000FFF0u, 64), false, "source starts in the NULL page");
    want(guest_copy_plain(0x08800010u, 0x08800000u, 64), false, "target inside the source");
    want(guest_copy_plain(0x08800000u, 0x08800010u, 64), true, "source inside the target");
    want(guest_copy_plain(0x48800010u, 0x08800000u, 64), false, "target inside the source, uncached mirror");
    want(guest_copy_plain(0x0FFFFFF0u, 0x09000000u, 64), true, "into the host region (the mapping goes on there)");
    want(guest_copy_plain(0x07FFFFF0u, 0x09000000u, 64), false, "over the fold of the mirrors");
    want(guest_copy_plain(0x12000000u, 0x09000000u, 64), true, "host region target");
    want(guest_copy_plain(0xFFFFFFF0u, 0x09000000u, 64), false, "address wrap");
    want(guest_apart(0x08800000u, 64, 0x08800040u, 64), true, "side by side");
    want(guest_apart(0x08800000u, 65, 0x08800040u, 64), false, "one byte shared at the end");
    want(guest_apart(0x08800040u, 64, 0x08800000u, 65), false, "one byte shared at the start");
    want(guest_apart(0x08800000u, 256, 0x48800040u, 4), false, "inside, uncached mirror");
    std::mt19937 r(1);
    for (int k = 0; k < 20000; k++) {   // small blocks close together: every kind of overlap
        std::vector<uint8_t> a(256); for (auto& b : a) b = static_cast<uint8_t>(r());
        std::vector<uint8_t> b = a;
        const uint32_t d = r() % 128, s = r() % 128, n = r() % 128;
        if (!guest_copy_plain(0x08800000u + d, 0x08800000u + s, n)) continue;
        for (uint32_t i = 0; i < n; i++) a[d + i] = a[s + i];
        std::memmove(&b[d], &b[s], n);
        if (a != b) { std::printf("FAIL d %u s %u n %u\n", d, s, n); bad++; break; }
    }
    std::printf(bad ? "guest_copy: %d FAILED\n" : "guest_copy: ok\n", bad);
    return bad != 0;
}
