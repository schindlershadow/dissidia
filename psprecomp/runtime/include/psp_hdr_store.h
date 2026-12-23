// The HDR settings are kept per display in settings.ini: "hdr_paper@<display>=543" (psp_settings.cpp).
#pragma once
#include <map>
#include <string>

inline constexpr const char* k_hdr_keys[4] = {"hdr_paper", "hdr_peak", "hdr_boost", "hdr_gamut"};

// A display's name as part of a settings key: nothing that could end the key or the line.
inline std::string hdr_display_key(const std::string& name) {
    std::string r = name.substr(0, 48);
    for (char& c : r) if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-')) c = '_';
    return r;
}

// Values saved before there was one set per display go to the first HDR display seen. True = something moved.
inline bool hdr_adopt(std::map<std::string, std::string>& saved, const std::string& id) {
    bool moved = false;
    if (id.empty()) return false;
    for (const char* k : k_hdr_keys) {
        auto it = saved.find(k);
        if (it == saved.end()) continue;
        saved.emplace(std::string(k) + "@" + id, it->second);
        saved.erase(it);
        moved = true;
    }
    return moved;
}
