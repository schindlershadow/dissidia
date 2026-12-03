// games/dissidia/runtime/tagteam_teams.h - the tag team code's ONE team model (2 Dec, branch ffa-nteams, user: "we should be able to set an arbitrary amount of 'teams'").
//
// N players (at most kMaxPlayers, sized for growth; the stage holds 3-4 today), each with a team id. Team count is free: Free-for-all = every player its own team, team
// modes = several players on one team. Every decision of the Free-for-all code (enemy or ally, is the match decided, who won, whose reserve, which row a result belongs
// to) asks this model; the game's own two sides (the retail record / reserve tables, the slot words) are only fed what retail needs and decide nothing.
//
// Player index = the Free-for-all's player number: 0 = you (P1), 1 = P2, 2 = P3, 3 = P4, 4.. = further players.
// Assignment text (PSPRECOMP_TAGTEAM_TEAMS, or the set-up's own): "0,1,2,3" (FFA of four), "0,0,1,1" (2 v 2), "0,1,1" (you against two who play together)...
// The ids are only labels (renumbered 0.. by first appearance); at least two different teams are needed.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>

constexpr int kMaxPlayers = 8;

struct TeamModel {
    int n = 0;                    // players in the battle
    int team[kMaxPlayers] = {};   // team of each player, dense 0 .. nteams-1
    int nteams = 0;
    bool custom = false;          // an assignment was given (else: the mode's default)

    // the default of the Free-for-all: every player is his own team
    static TeamModel ffa(int players) {
        TeamModel m; m.n = players < 0 ? 0 : (players > kMaxPlayers ? kMaxPlayers : players);
        for (int i = 0; i < m.n; i++) m.team[i] = i;
        m.nteams = m.n; return m;
    }
    // parse "a,b,c,..." (separators , ; space or /): needs at least `players` entries (extra ones are ignored), two different teams; false = unusable (out is the default then)
    static bool parse(const char* s, int players, TeamModel& out) {
        out = ffa(players);
        if (!s || !*s || out.n < 2) return false;
        int raw[kMaxPlayers]; int cnt = 0; const char* p = s;
        while (*p && cnt < kMaxPlayers) {
            while (*p == ',' || *p == ';' || *p == ' ' || *p == '/') p++;
            if (!*p) break;
            char* end = nullptr; const long v = std::strtol(p, &end, 10);
            if (end == p) return false;   // not a number
            raw[cnt++] = static_cast<int>(v); p = end;
        }
        if (cnt < out.n) return false;
        TeamModel m; m.n = out.n; m.custom = true;
        int labels[kMaxPlayers]; int nl = 0;
        for (int i = 0; i < m.n; i++) {
            int t = -1; for (int k = 0; k < nl; k++) if (labels[k] == raw[i]) t = k;
            if (t < 0) { labels[nl] = raw[i]; t = nl++; }
            m.team[i] = t;
        }
        m.nteams = nl;
        if (m.nteams < 2) return false;
        out = m; return true;
    }
    // a player outside the model (unknown fighter, p < 0 or >= n) is his own team: a foe of everybody
    int team_of(int p) const { return p >= 0 && p < n ? team[p] : -1 - (p < 0 ? 0 : p); }
    bool same(int a, int b) const { return a >= 0 && b >= 0 && a < n && b < n && team[a] == team[b]; }
    int members(int t) const { int c = 0; for (int i = 0; i < n; i++) if (team[i] == t) c++; return c; }
    std::string str() const { std::string r; for (int i = 0; i < n; i++) { if (i) r += ","; r += std::to_string(team[i]); } return r; }
};
