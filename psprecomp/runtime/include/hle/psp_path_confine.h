#pragma once
// A path inside one of the PSP's devices with its "." and ".." taken out, so it never leaves the host folder that stands for
// the device (code of an ISO-patch mod chooses paths too). ".." at the top stays at the top, as on a PSP. Windows drops dots
// and spaces at the end of a name, so ".. " counts as ".." there; no game file has such a name.
#include <string>
#include <vector>

inline std::string psp_confine(const std::string& rel) {
    std::vector<std::string> out;
    bool changed = false;
    for (size_t i = 0; i <= rel.size();) {
        size_t e = rel.find('/', i);
        if (e == std::string::npos) e = rel.size();
        const std::string c = rel.substr(i, e - i);
        i = e + 1;
        if (!c.empty() && c.find_first_not_of(". ") == std::string::npos) {
            changed = true;
            if (c.rfind("..", 0) == 0 && c.find('.', 2) == std::string::npos && !out.empty()) out.pop_back();
            continue;
        }
        out.push_back(c);
    }
    if (!changed) return rel;
    std::string r;
    for (size_t i = 0; i < out.size(); i++) r += (i ? "/" : "") + out[i];
    return r;
}
