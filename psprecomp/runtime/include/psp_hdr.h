// HDR output hooks the Vulkan backend fills in; read by the settings page and the final pass (psp_post.cpp).
#pragma once
#include <string>

struct PspHdrHooks {
    bool (*available)() = nullptr;               // the surface offers an HDR format (scRGB or HDR10)
    int (*encoding)() = nullptr;                 // 0 SDR, 1 scRGB linear (80 nits = 1.0), 2 HDR10 PQ, 3 panel headroom (an SDR swapchain on a screen the game runs at full brightness); what the swapchain is now
    bool (*wanted)() = nullptr;                  // the backend's choice while the user has made none (on when the display is in HDR mode)
    void (*set_wanted)(bool) = nullptr;          // ask the backend to switch swapchain (a restart-free swapchain rebuild)
    int (*peak)() = nullptr;                     // the display's peak brightness in nits, 0 = unknown
    int (*white)() = nullptr;                    // nits to send for ordinary white so that it looks like the system's own, 0 = unknown
    std::string (*display_id)() = nullptr;       // the screen's name where SDL does not know it (gamescope), else empty
    const char* (*reason)() = nullptr;           // why it is unavailable, for the settings page
};
extern PspHdrHooks g_psp_hdr;
