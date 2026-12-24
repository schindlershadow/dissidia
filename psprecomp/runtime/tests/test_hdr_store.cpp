// psp_hdr_store.h: the HDR settings of each display.
#include "psp_hdr_store.h"
#include <cstdio>
int main() {
    int bad = 0;
    auto check = [&](const char* what, bool ok) { if (!ok) { std::printf("FAIL %s\n", what); bad++; } };
    check("key", hdr_display_key("DEL Dell=AW\n34") == "DEL_Dell_AW_34");
    check("no name", hdr_display_key("").empty());
    check("long name", hdr_display_key(std::string(200, 'x')).size() == 48);
    std::map<std::string, std::string> s = {{"hdr_paper", "543"}, {"volume", "80"}};
    check("unknown display", !hdr_adopt(s, "") && s.count("hdr_paper"));
    check("adopt", hdr_adopt(s, "deck") && s == std::map<std::string, std::string>{{"hdr_paper@deck", "543"}, {"volume", "80"}});
    check("second display", !hdr_adopt(s, "tv") && s.size() == 2);
    if (!bad) std::printf("PASS\n");
    return bad != 0;
}
