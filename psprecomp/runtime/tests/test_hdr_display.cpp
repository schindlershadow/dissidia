// edid_hdr_peak (src/vk/psp_hdr_display.cpp): the HDR static metadata block of an EDID's CTA extension.
#include "vk/psp_vk_context.h"
#include <cstdio>
#include <vector>
int main() {
    std::vector<uint8_t> e(256, 0);
    uint8_t* x = &e[128];
    x[0] = 2; x[1] = 3; x[2] = 4 + 3 + 7;               // data blocks: 4..13
    x[4] = 0x42; x[5] = x[6] = 0x10;                    // a video block first
    const uint8_t hdr[7] = {0xE6, 6, 5, 1, 139, 128, 0};   // the Steam Deck OLED's values (gamescope's copy)
    for (int i = 0; i < 7; i++) x[7 + i] = hdr[i];
    int bad = 0;
    auto check = [&](const char* what, int got, int want) { if (got != want) { std::printf("FAIL %s: %d, want %d\n", what, got, want); bad++; } };
    check("peak", pspvk::edid_hdr_peak(e.data(), e.size()), 1015);
    check("cut short", pspvk::edid_hdr_peak(e.data(), 200), 0);
    x[11] = 0; check("no value", pspvk::edid_hdr_peak(e.data(), e.size()), 0);
    x[2] = 255; for (int i = 4; i < 128; i++) x[i] = 0xFF; check("garbage", pspvk::edid_hdr_peak(e.data(), e.size()), 0);
    pspvk::HdrDisplay d; d.add(0); d.add(1000); d.add(456); d.add(0); check("lowest known", d.peak, 456);
    if (!bad) std::printf("PASS\n");
    return bad != 0;
}
