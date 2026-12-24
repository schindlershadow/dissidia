// Android glue, see psp_android.cpp.
#pragma once
#include <string>
#ifdef __ANDROID__
std::string psp_android_workdir();   // <external storage>/Android/data/<package>/files/game
void psp_android_init();
int psp_android_display_hdr_peak_nits();   // Display.getHdrCapabilities().getDesiredMaxLuminance(), or -1 when the display has no HDR / it cannot be read
float psp_android_system_brightness();     // the screen brightness the user has set, 0..1 (read once a second); -1 = unknown, or an APK without org.psprecomp.game.Backlight
void psp_android_window_brightness(float v);   // the game window's own brightness, 0..1; negative = follow the system
void psp_android_wifi_multicast_lock();   // once: WifiManager.MulticastLock acquired, so the Wi-Fi driver passes LAN broadcasts (ad-hoc LAN beacons) to us
void psp_android_wifi_low_latency_lock();   // once: WifiManager.WifiLock (low latency), so Wi-Fi power save does not hold online packets back
void psp_android_frame_hint();       // once per presented frame: Android performance hint (clocks up in time for the frame rate in use)             // log redirect, chdir, default PSPRECOMP_* paths (call first in main)
#endif
#ifdef __ANDROID__
/// Why Android ended this app's previous process (ApplicationExitInfo, API 30+): "<reason number>|<reason name>|<description>|<timestamp ms>", or "" when unknown.
std::string psp_android_last_exit();
#endif
