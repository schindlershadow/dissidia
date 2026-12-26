// RetroAchievements: when achievements run in this game (the client itself: runtime/src/psp_achievements.cpp).
// They follow game time, 60 frames per game second at any drawn frame rate, and pause where our own modes change the rules.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "hle/psp_hle_adhoc.h"
#include "psp_achievements.h"

bool dissidia_rb_resim_active(); bool dissidia_rb_tracking();                              // rollback.cpp
bool dissidia_ttnet_running();                                                             // tagteam_net.cpp
bool dissidia_tagteam_sp_tag_on(); bool dissidia_tagteam_group_on(); bool dissidia_tagteam_ffa_battle();   // tagteam.cpp
bool dissidia_training_chosen();                                                           // training.cpp
bool dissidia_cheats_used();                                                               // cheats.cpp
std::vector<std::string> dissidia_xmod_active_dirs();                                      // xdelta_mods.cpp

static const char* pause_reason() {
    if (dissidia_cheats_used()) return "a cheat was used";
    static const bool code_mod = !dissidia_xmod_active_dirs().empty();   // (chosen at start-up)
    if (code_mod) return "a code mod is on";
    if (dissidia_training_chosen()) return "Training";
    if (dissidia_ttnet_running() || dissidia_tagteam_sp_tag_on() || dissidia_tagteam_group_on() || dissidia_tagteam_ffa_battle()) return "Tag Team";
    if (dissidia_rb_tracking()) return "online fight with rollback";
    return nullptr;
}

// framerate.cpp, every frame end. ticks: game time of the frame in 1/60 s.
void dissidia_achievements_frame(float ticks) {
    if (dissidia_rb_resim_active()) return;   // a frame played again after a rollback
    const char* why = pause_reason();
    psp_ach::frame(ticks, why);
    static const bool log = [] { const char* e = std::getenv("PSPRECOMP_ACH_LOG"); return e && *e && *e != '0'; }();
    if (!log) return;
    static float acc = 0;
    static int n = 0, frames = 0;
    static auto t0 = std::chrono::steady_clock::now();
    frames++;
    if (!why) n += psp_ach::frames_due(acc, ticks);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (s < 5) return;
    std::fprintf(stderr, "[ACH] %.1f achievement frames/s at %.1f game frames/s%s%s\n", n / s, frames / s, why ? ", paused: " : "", why ? why : "");
    n = frames = 0;
    t0 = std::chrono::steady_clock::now();
}
