// games/dissidia/runtime/skin_share.h - skin_net.h on the ad-hoc side channel of the running game (docs/multiplayer.md "Skins").
#pragma once
#include "skin_net.h"

/// Network thread: a side channel message. True when it was one of ours.
bool dissidia_skin_side(const uint8_t mac[6], const uint8_t* data, size_t len);
/// The net_packs.cpp worker, about every 30 ms, with the players of this copy's group.
void dissidia_skin_worker(const std::vector<dissidia_skins::Mac>& group);
