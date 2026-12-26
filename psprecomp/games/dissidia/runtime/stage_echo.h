// The echo of a place. The game's own table (map_sound_param.bin) gives every stage, open or closed, the same large-space
// echo, and keeps a hall echo in the menus; here only the closed stages have one.
#pragma once

/// Reverb type (psp_reverb.h) for a stage id; -1 = none. Outside a battle the id is -1.
inline int dissidia_stage_echo(int stage) {
    switch (stage) {
    case 1:              // Pandaemonium
    case 6:              // Kefka's Tower
    case 8:              // Ultimecia's Castle
    case 17: return 5;   // Orphan's Cradle; 5 = the game's own type
    case 18: return 0;   // Phantom Train: a small room
    default: return -1;
    }
}
