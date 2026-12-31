// hle/psp_path_confine.h: a path of the game stays on its device. g++ -std=c++17 -Iinclude tests/test_path_confine.cpp && ./a.out
#include "hle/psp_path_confine.h"
#include <cstdio>
int main() {
    const char* t[][2] = {{"PSP/SAVEDATA/X/PARAM.SFO", "PSP/SAVEDATA/X/PARAM.SFO"}, {"", ""}, {"a/", "a/"}, {"a//b", "a//b"}, {"a..b/..c/d..", "a..b/..c/d.."},
        {"../../etc/passwd", "etc/passwd"}, {"/../x", "x"}, {"PSP/../../../x", "x"}, {"PSP/GAME/../SAVEDATA", "PSP/SAVEDATA"}, {"a/./../b/", "b/"}, {"..", ""}, {"PSP/..", ""}, {".. /x", "x"}, {"a/... /x", "a/x"}};
    int bad = 0;
    for (auto& c : t) if (const std::string r = psp_confine(c[0]); r != c[1]) { std::printf("FAIL %s -> %s, not %s\n", c[0], r.c_str(), c[1]); bad++; }
    std::printf(bad ? "%d FAILED\n" : "path confine: ok\n", bad);
    return bad != 0;
}
