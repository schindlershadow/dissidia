// Which screen the game window opens on. SDL2 cannot name the main screen on Wayland: screen 0 is only the first one the desktop listed,
// so the game opened on the small upright one next to it. The screen it was last on is saved ("screen" in settings.ini).
#pragma once
#include <cstddef>
#include <string>
#include <vector>

struct PspScreen {
    std::string name; int x = 0, y = 0, w = 0, h = 0;
    std::string key() const { return name + " @" + std::to_string(x) + "," + std::to_string(y); }   // (two screens of one model differ only in their place)
};

std::vector<PspScreen> psp_screen_list();   // the screens connected now, in SDL's order (psp_settings.cpp)

inline int psp_screen_find(const std::vector<PspScreen>& s, const std::string& saved) {   // -1: not connected
    if (saved.empty()) return -1;
    for (size_t i = 0; i < s.size(); ++i) if (s[i].key() == saved) return int(i);
    const size_t at = saved.rfind(" @");
    for (size_t i = 0; i < s.size(); ++i) if (!s[i].name.empty() && s[i].name == saved.substr(0, at)) return int(i);   // the screens were arranged anew
    return -1;
}
// The saved screen; without one the desktop's main screen (first_is_main: SDL lists it first, everywhere but on Wayland), else the largest that is wider than high.
inline int psp_screen_pick(const std::vector<PspScreen>& s, const std::string& saved, bool first_is_main) {
    if (const int i = psp_screen_find(s, saved); i >= 0) return i;
    if (first_is_main) return 0;
    int best = 0; long long score = -1;
    for (size_t i = 0; i < s.size(); ++i) {
        const long long v = 1ll * s[i].w * s[i].h + (s[i].w >= s[i].h ? 1ll << 40 : 0);
        if (v > score) { score = v; best = int(i); }
    }
    return best;
}
