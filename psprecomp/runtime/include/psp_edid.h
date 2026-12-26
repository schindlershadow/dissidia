// Does a monitor support variable refresh rate? Read from its EDID, the only answer every system gives without driver code.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

/// True for a FreeSync / Adaptive-Sync block, an HDMI Forum block with a VRR range, or a "range limits only" descriptor that is
/// both fast (100 Hz up) and wide (2:1 up), which is how G-Sync Compatible screens and laptop panels say it. In doubt: false.
inline bool psp_edid_vrr(const uint8_t* e, size_t n) {
    static const uint8_t kHeader[8] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
    if (!e || n < 128 || std::memcmp(e, kHeader, 8) != 0) return false;
    for (size_t d = 54; d + 18 <= 126; d += 18) {   // the four 18-byte descriptors
        const uint8_t* p = e + d;
        if (p[0] || p[1] || p[2] || p[3] != 0xfd || p[10] != 1) continue;
        const int lo = p[5] + ((p[4] & 3) == 3 ? 255 : 0), hi = p[6] + ((p[4] & 2) ? 255 : 0);
        if (lo > 0 && hi >= 100 && hi >= 2 * lo) return true;
    }
    for (size_t x = 128; x + 128 <= n; x += 128) {   // CTA-861 extensions: vendor blocks (tag 3)
        const uint8_t* p = e + x;
        if (p[0] != 0x02) continue;
        const size_t end = p[2] < 127 ? p[2] : 127;
        for (size_t i = 4; i < end;) {
            const size_t len = p[i] & 31;
            const uint8_t* b = p + i + 1;
            if (i + 1 + len > end) break;
            if (p[i] >> 5 == 3 && len >= 3) {
                if (b[0] == 0x1a && b[1] == 0 && b[2] == 0) return true;   // AMD FreeSync
                if (b[0] == 0xd8 && b[1] == 0x5d && b[2] == 0xc4 && len >= 10 && (b[8] & 63)) return true;   // HDMI Forum: VRRmin set
            }
            i += 1 + len;
        }
    }
    return false;
}
