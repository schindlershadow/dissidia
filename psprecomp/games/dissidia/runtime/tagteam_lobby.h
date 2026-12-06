// games/dissidia/runtime/tagteam_lobby.h - the room's players as the battle lobby screens draw them (3 Dec, branch lobby-rework).
#pragma once
#include <cstdint>
struct LobbyRow {
    char name[32] = {};
    uint8_t regs[5] = {};       // the characters this player registered on the setup screen (his party rows)
    uint8_t n = 0, cpu_mask = 0, own_mask = 0;
    int8_t party = -1;          // 0 = Party A, 1 = Party B, -1 = not chosen yet
    bool host = false, local = false;
    uint8_t job = 0;            // the job of his main row (beacon byte 27)
};
// tagteam.cpp: the room's players in the AGREED order (party, first own character, MAC: the order every machine's battle uses), up to 16; returns the count
int dissidia_tagteam_lobby_roster(LobbyRow out[16]);
void dissidia_tagteam_set_my_job(int job);   // this player's job (his main row's), sent in his beacon
// the host's CPU party (the party opposite a CPU-only side): its characters; returns the count (0 = none), `party` = which party it is (-1 none)
int dissidia_tagteam_lobby_cpu_party(uint8_t regs[5], int* party);
// the online Free-for-all's seats (tagteam_teams.h): which player of the roster (index into dissidia_tagteam_lobby_roster) sits on seat 0..3; -1 = a CPU / empty seat
void dissidia_tagteam_lobby_seats(int seat_player[4]);
uint8_t dissidia_tagteam_lobby_teams_get();
void dissidia_tagteam_lobby_teams_set(uint8_t packed);
