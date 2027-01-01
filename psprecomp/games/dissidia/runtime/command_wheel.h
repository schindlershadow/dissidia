// games/dissidia/runtime/command_wheel.h - how an EX Burst with `ringburst=` asks for its presses: the battle commands of FINAL FANTASY XV. The four weapons on a wheel over
// his HUD panel, one for each direction of the D-pad: the one to take is lit, the rim runs out with the time; a right press turns both green,
// a wrong or late one red, with the way that was pressed; above it the Armiger gauge, a quarter for each strike.
// View only: nt_burst.cpp says where the burst is, tagteam_hud.cpp draws it with the fight HUD.
#pragma once
#include <cstdint>
#include "menu_layer.h"

namespace dissidia {

struct CommandWheel {
    int lit = -1, rounds = 0;              // the weapon asked for or striking (up, right, down, left; -1: none)
    float t = -1.f, last = 0.f;            // ticks of this prompt (< 0: nothing is asked for now) and how many there are
    uint32_t hit = 0, miss = 0;            // a bit a weapon
    uint32_t wrong = 0;                    // ways pressed instead of the one asked for, in the round judged last
    bool end = false;                      // the last strike of all
};
void command_wheel_set(int side, const CommandWheel* w);   // side 0 left, 1 right; null: goes out
bool command_wheel_shown(double now);
// mid: the shift of the 480 wide layout on the layer; sides: how much further out the HUD panels stand
void command_wheel_draw(MenuLayer& l, double now, float mid, const float sides[2]);

}  // namespace dissidia
