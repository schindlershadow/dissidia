#pragma once
// Is a file name from an archive, a patch or a shared mod safe to join to a folder of ours? The same rule as
// games/dissidia/tools/safe_path.py.
#include <string>

/// One part of a path (no separators in it): not a drive letter or stream (":"), no control character, and not made of
/// dots and spaces only (".", ".."; Windows drops trailing ones, so ".. " is ".." there).
inline bool psp_safe_path_part(const std::string& part) {
    for (char c : part) if (c == ':' || static_cast<unsigned char>(c) < 0x20) return false;
    return part.find_first_not_of(". ") != std::string::npos;
}

/// A plain relative path that stays below the folder it is joined to on every system. "\" counts as a separator.
inline bool psp_safe_path(const std::string& rel) {
    size_t a = 0;
    for (;;) {
        const size_t b = rel.find_first_of("/\\", a);
        if (!psp_safe_path_part(rel.substr(a, b == std::string::npos ? b : b - a))) return false;
        if (b == std::string::npos) return true;
        a = b + 1;
    }
}
