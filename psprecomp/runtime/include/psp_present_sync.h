// Vertical sync, variable refresh rate and display refresh hints.
//
// The game paces itself (the simulated vblank in psp_hle_display.cpp); this decides how a finished frame reaches the
// screen. Off: present at once (lowest latency, may tear outside a compositor). On: wait for the display (Vulkan FIFO,
// GL swap interval -1 / 1), which on a VRR display lets the refresh follow the game. VRR: like On, but a late frame is
// shown at once (Vulkan FIFO_RELAXED) and a battle above the display's rate stays just under the display's rate: at that rate VRR stops
// working and frames queue up.
//
// PSPRECOMP_VSYNC=0|1|2|auto (2 = VRR, unset = off on desktops; Android sets 1), saved as `vsync` by the settings menu, which
// starts with auto: VRR while the window is full screen on a display whose EDID says it can (psp_edid.h), else On.
// PSPRECOMP_PRESENT_STATS=1 logs present-to-present timing every 5 s ([PRESENT_STATS]).
#pragma once
#include <SDL.h>

/// The setting / PSPRECOMP_VSYNC: 0 off, 1 on, 2 VRR.
int psp_vsync_wanted();
/// Change it while running (settings menu): applied by the presenting thread at the next swap.
void psp_vsync_set(int mode);
/// Back to the default: VRR in full screen on a capable display, else On.
void psp_vsync_set_auto();

/// The VRR frame rate cap for a display of `hz`: a little under it (0.28 ms per frame). 0 = no cap (unknown rate).
inline int psp_vrr_cap_for(int hz) { return hz <= 0 ? 0 : int(hz - hz * hz / 3600.0); }
/// The cap for the display the window is on, 0 when not in VRR mode. Any thread.
int psp_present_cap_fps();
/// Refresh rate of the display the window is on (looked up once a second), 0 = not known. Any thread.
int psp_present_refresh_hz();
/// Apply the current choice to a GL context (call on the GL thread; the Vulkan backend reads psp_vsync_wanted()).
void psp_vsync_apply_gl();

/// The frame rate the game is set to (battles; menus run at 30). Android asks the display for a matching refresh rate.
void psp_present_set_target_fps(int fps);
/// The vblank grid the game is paced on: the next boundary (steady_clock ms) and the period. 0, 0 while nobody set one.
/// psp_hle_display.cpp sets it, so that vkgl does not link against the HLE.
void psp_display_grid(double* next_ms, double* period_ms);
void psp_display_set_grid(void (*fn)(double* next_ms, double* period_ms));

/// Called by psp_gl_swap on the presenting thread, right before / after the swap (after a queued swap: by the presenter thread).
void psp_present_before_swap(SDL_Window* w);
void psp_present_after_swap(bool real = true);   // real: the game's own frame, not a generated one
