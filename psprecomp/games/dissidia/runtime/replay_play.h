// replay_play.h: the retail Battle Replay save being played (replay_play.cpp)
#pragma once
#include <cstdint>
#include <string>
#include "psp_runtime.h"
#include "recomp.h"

struct DissidiaReplay {
    uint64_t hash = 0;                 // identity of the record
    uint32_t frames = 0;               // recorded length (30 Hz frames)
    uint32_t runs[2] = {}, pad_frames[2] = {};
    std::string detail;                // PARAM.SFO SAVEDATA_DETAIL: date, fighters, stage
};
bool dissidia_replay_on();                               // PSPRECOMP_REPLAY_PLAY is set
const DissidiaReplay* dissidia_replay_info();            // null until playback was started
bool dissidia_replay_launch(uint8_t* rdram, recomp_context* ctx);   // starts it (tagteam_menu.cpp, the title's way out)
bool dissidia_replay_progress(uint32_t* pos, bool* pads_done);
bool dissidia_replay_result();                           // the replay is over: result phase or later for 1.5 s
void dissidia_replay_frame();
int dissidia_replay_missing(const uint8_t* rec);         // a fighter of this record that is not installed, 0 = none
bool dissidia_replay_play_record(uint8_t* rdram, recomp_context* ctx, const uint8_t* rec);   // starts mode 9 with a 48568 byte record (watch.cpp makes its own)
void dissidia_replay_stop();                             // that battle is over
