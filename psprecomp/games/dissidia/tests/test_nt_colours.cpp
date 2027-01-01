// runtime/nt_colours.h: the list of NT's other colours, going through them, what stands in for what, and the pick in the settings.
#include "../runtime/nt_colours.h"
#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main() {
    dissidia::NtColours n;
    std::istringstream list(
        "11 1 six100_1p1 1 00000000000000a1 00000000000000a1 102030,405060\n"
        "11 1 six100_1p1 2 00000000000000a1 00000000000000a2 112030,415060\n"
        "11 1 six100_1p1 3 00000000000000a1 00000000000000a3 122030,425060\n"
        "11 4 six100_1p1 1 00000000000000b1 00000000000000b1 102030\n"      // a DLC look in the same outfit, a picture of its own
        "11 4 six100_1p1 2 00000000000000b1 00000000000000a2 112030\n"
        "11 2 six100_2p1 1 00000000000000c1 00000000000000c1 102030\n"
        "11 2 six100_2p1 3 00000000000000c1 00000000000000c3 102030\n"      // no second colour
        "damaged\n"
        "11 3 x 2 zz 00000000000000a2 102030\n"
        "13 1 sev100_1p1 1 00000000000000d1 00000000000000d1 102030\n"
        "13 1 sev100_1p1 2 00000000000000d1 00000000000000d2 102030\n");
    n.read(list);
    {   // an added fighter: by his code
        dissidia::NtColours a;
        std::istringstream in("nct200 1 fit100_1p1 1 a1 a1 102030\nnct200 1 fit100_1p1 2 a1 a2 102030\ngone00 1 x_1p1 2 a1 a2 102030\n");
        a.read(in, [](const std::string& c) { return c == "nct200" ? 35 : 0; });
        CHECK(a.outfits.size() == 1 && a.next(35, 1) && a.colour(35, 1) == 2);
    }
    CHECK(n.outfits.size() == 3 && !n.outfit(11, 3) && !n.outfit(12, 1) && n.outfit(11, 1) == n.outfit(11, 4));
    CHECK(n.outfit(11, 1)->shades.at(2) == (std::vector<uint32_t>{0x112030, 0x415060}));
    CHECK(n.colour(11, 1) == 1 && n.stand_ins().empty() && n.saved().empty());

    CHECK(n.next(11, 1) && n.colour(11, 1) == 2 && n.colour(11, 4) == 2 && n.colour(11, 2) == 1);
    CHECK(n.stand_ins() == (std::unordered_map<uint64_t, uint64_t>{{0xa1, 0xa2}, {0xb1, 0xa2}}));
    CHECK(n.next(13, 1) && n.saved() == "11 six100_1p1 2,13 sev100_1p1 2" && n.stand_ins().size() == 3);
    CHECK(n.next(11, 1) && n.colour(11, 1) == 3 && !n.next(11, 1) && n.colour(11, 1) == 1);   // after the last: the first, and the game's next look
    CHECK(n.next(11, 2) && n.colour(11, 2) == 3 && !n.next(11, 2));
    CHECK(!n.next(11, 3) && !n.next(12, 1));                                                  // a look without colours

    n.restore("11 six100_1p1 3,9 gone100_1p1 2,rubbish,13 sev100_1p1 1");
    CHECK(n.colour(11, 1) == 3 && n.colour(13, 1) == 1 && n.stand_ins().at(0xa1) == 0xa3);
    CHECK(n.saved() == "9 gone100_1p1 2,11 six100_1p1 3");                                     // a mod that is off keeps its pick
    std::printf("nt colours: ok\n");
}
