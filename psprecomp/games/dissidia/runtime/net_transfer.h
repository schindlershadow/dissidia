// games/dissidia/runtime/net_transfer.h - what the room's players still have to get before the picks (net_packs.cpp), for the page that shows it (tagteam_menu.cpp).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct DissidiaTransferRow {
    std::array<uint8_t, 6> player{};   // who gets it
    bool mine = false, send = false;   // this copy gets it / this copy sends it (neither: two other players)
    bool fighter = false;              // a custom fighter, else a mod's moves for charId
    std::string name;                  // the fighter's or the mod's name
    int charId = 0, pct = 0;
    int state = 0;                     // 0 on its way, 1 there, 2 did not work
    bool other_build = false;          // ... and that player runs another build of the game: the usual reason
};
/// Rows in the order they began. True: somebody still gets something (or has not said yet what he has): the picks wait.
bool dissidia_net_transfer(std::vector<DissidiaTransferRow>* rows);
/// The page is up or about to be: no notices about the same files.
void dissidia_net_transfer_quiet(bool on);
