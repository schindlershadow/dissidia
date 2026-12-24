// watch_tag.h: a watched match with more than two fighters: what watch.cpp asks of the tag code (tagteam.cpp).
// Everything here is inert unless dissidia_tagteam_watch_begin() ran, which only watch.cpp does, from the start menu and never in a Communications session.
#pragma once
#include <cstdint>
#include "recomp.h"

void dissidia_tagteam_watch_begin(int fighters, bool ffa);   // before the battle's setup: no partners, KO rules, tag-ins or CPU brains of the tag code's own
void dissidia_tagteam_watch_end();                           // the battle is gone: the player's own tag settings again
int dissidia_tagteam_watch_add(uint32_t side, int ch, int costume, int assist, int assist_costume);   // one more fighter (its files load, it stands some frames later); its number, -1 = no room
uint32_t dissidia_tagteam_watch_actor(int number);           // that fighter, 0 = not there yet, 0xFFFFFFFF = could not be made
void dissidia_tagteam_watch_body(uint32_t actor, int ch, int costume, int hp);   // the fighter becomes another character in the same place
bool dissidia_tagteam_watch_changing(uint32_t actor);        // ... and that has not finished
void dissidia_tagteam_watch_view(uint32_t actor);            // the camera and the big HUD panel follow this fighter
void dissidia_tagteam_watch_target(uint8_t* rdram, recomp_context* ctx, uint32_t actor, uint32_t foe);   // who it is locked on
