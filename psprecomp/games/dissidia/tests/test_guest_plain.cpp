// guest_plain.h: which stretches of guest memory a host loop may read and write.
#include "guest_plain.h"

#include <cstdio>

int main() {
    int bad = 0;
    auto want = [&](bool got, bool exp, const char* what) { if (got != exp) { std::printf("FAIL %s\n", what); bad++; } };
    want(guest_plain(0x08800000u, 64), true, "a block");
    want(guest_plain(0x08800000u, 0), false, "nothing");
    want(guest_plain(0x00000100u, 64), false, "NULL page");
    want(guest_plain(0x0000FFF0u, 64), false, "starts in the NULL page");
    want(guest_plain(0x0FFFFFF0u, 64), true, "into the host region (the mapping goes on there)");
    want(guest_plain(0x07FFFFF0u, 64), false, "over the fold of the mirrors");
    want(guest_plain(0xFFFFFFF0u, 64), false, "address wrap");
    want(guest_apart(0x08800000u, 64, 0x08800040u, 64), true, "side by side");
    want(guest_apart(0x08800000u, 65, 0x08800040u, 64), false, "one byte shared at the end");
    want(guest_apart(0x08800040u, 64, 0x08800000u, 65), false, "one byte shared at the start");
    want(guest_apart(0x08800000u, 256, 0x48800040u, 4), false, "inside, uncached mirror");
    std::printf(bad ? "guest_plain: %d FAILED\n" : "guest_plain: ok\n", bad);
    return bad != 0;
}
