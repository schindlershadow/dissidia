// The memory behind the marks (psp_livefx_sim.h): what is kept, what is dropped, and that a hit the rollback takes back leaves nothing.
#include "psp_livefx_sim.h"
#include <cstdio>

static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)

static std::array<float, 12> at(float x, float z) { return {1, 0, 0, 0, 1, 0, 0, 0, 1, x, 0, z}; }
constexpr double k_pic = 1.0 / 60;
struct Run {
    livefx::Cracks c; double now = 100; int limit = 64; double hold = 4;
    int fresh = 0;   // draws that turned ours
    // one picture in which the game draws n pieces around x; returns how many of them we draw instead
    int picture(int n, float x, float strength = 1) {
        c.begin(now, limit, hold); int ours = 0;
        for (int i = 0; i < n; i++) {
            const auto p = at(x + 0.3f * float(i), 0);
            if (c.takes(1000 + i, p)) { ours++; continue; }
            const float mid[3] = {x + 0.3f * float(i), 0, 0}, up[3] = {0, 1, 0};
            if (c.note(1000 + i, p, mid, up, 0x808080, strength)) fresh++;
        }
        now += k_pic; return ours;
    }
    size_t kept() { size_t n = 0; for (const auto& p : c.pieces) n += p.ours && c.alpha(p) > 0; return n; }
};

int main() {
    {   // a slam: the game draws the pieces 92 pictures long; ours from the moment they stand, without a gap, then they stay and fade
        Run r; int mine = 0; for (int k = 0; k < 92; k++) mine = r.picture(10, 0);
        CHECK(r.fresh == 10); CHECK(mine == 10); CHECK(r.c.bursts.size() == 1);
        for (int k = 0; k < 60 * 3; k++) r.picture(0, 0);
        CHECK(r.kept() == 10); CHECK(r.c.alpha(r.c.pieces[0]) == 1.0f);
        for (int k = 0; k < 60 * 2; k++) r.picture(0, 0);
        CHECK(r.c.alpha(r.c.pieces[0]) > 0.1f && r.c.alpha(r.c.pieces[0]) < 0.9f);
        for (int k = 0; k < 60 * 2; k++) r.picture(0, 0);
        CHECK(r.c.pieces.empty());
    }
    {   // a stage whose cracks are short: the game fades them after 0.4 s. Ours from then on, at full strength, and they stay as long
        Run r; for (int k = 0; k < 9; k++) r.picture(10, 0.2f * float(k)); for (int k = 0; k < 8; k++) r.picture(10, 2);
        CHECK(r.fresh == 0); for (int k = 0; k < 14; k++) r.picture(10, 2, 1 - float(k) / 14);
        CHECK(r.fresh == 10); for (int k = 0; k < 60 * 3; k++) r.picture(0, 0);
        CHECK(r.kept() == 10);
        Run q; for (int k = 0; k < 10; k++) q.picture(10, 0); for (int k = 0; k < 6; k++) q.picture(10, 0, 0.5f);   // taken over, and then the hit is taken back
        CHECK(q.fresh == 10); for (int k = 0; k < 4; k++) q.picture(0, 0);
        CHECK(q.c.pieces.empty() && q.c.bursts.empty());
        Run g; for (int k = 0; k < 10; k++) g.picture(10, 0, 0.1f * float(k)); CHECK(g.fresh == 0);   // still coming in
    }
    {   // pieces that creep a little while they stand are still the same pieces, also next to one that looks alike
        Run r; for (int k = 0; k < 92; k++) r.picture(10, 0.002f * float(k));
        CHECK(r.kept() == 10); CHECK(r.c.pieces.size() == 10); CHECK(r.fresh == 10);
        livefx::Cracks c; double now = 1; int ours = 0; const float m[3] = {}, up[3] = {0, 1, 0};
        for (int k = 0; k < 60; k++) { c.begin(now, 64, 4); for (float x : {0.0f, 0.04f}) { const auto p = at(x + 0.001f * float(k), 0); if (!c.takes(7, p) && c.note(7, p, m, up)) ours++; } now += k_pic; }
        CHECK(ours == 2 && c.pieces.size() == 2);
    }
    {   // the rollback takes the hit back after a few pictures: no piece, no dust
        Run r; for (int k = 0; k < 12; k++) r.picture(10, 0);
        CHECK(r.c.bursts.size() == 1);
        for (int k = 0; k < 4; k++) r.picture(0, 0);
        CHECK(r.c.pieces.empty()); CHECK(r.c.bursts.empty()); CHECK(r.fresh == 0);
    }
    {   // the hit is replayed at a slightly other place: one mark and one burst, not two
        Run r; for (int k = 0; k < 6; k++) r.picture(10, 0);
        for (int k = 0; k < 92; k++) r.picture(10, 0.4f);
        r.picture(0, 0); r.picture(0, 0); r.picture(0, 0);
        CHECK(r.kept() == 10); CHECK(r.fresh == 10); CHECK(r.c.bursts.size() == 1);
    }
    {   // the same picture drawn twice (a list that is replayed) counts once
        Run r; for (int k = 0; k < 60; k++) { r.picture(10, 0); r.now -= k_pic; r.picture(10, 0); }
        CHECK(r.kept() == 10); CHECK(r.fresh == 10);
    }
    {   // the same crack again while the old one still lies there: it goes on, never doubled
        Run r; for (int k = 0; k < 92; k++) r.picture(10, 0);
        for (int k = 0; k < 100; k++) r.picture(0, 0);
        CHECK(r.picture(10, 0) == 10); CHECK(r.c.pieces.size() == 10);
        for (int k = 0; k < 60 * 3; k++) r.picture(0, 0);
        CHECK(r.c.alpha(r.c.pieces[0]) == 1.0f);
    }
    {   // the game lets the plates fall away at the end: ours stay where they stood, and the falling ones are left out
        Run r; for (int k = 0; k < 20; k++) r.picture(10, 0);
        CHECK(r.fresh == 10); int mine = 0; for (int k = 0; k < 10; k++) { mine = 0; r.c.begin(r.now, 64, 4); for (int i = 0; i < 10; i++) { auto p = at(0.3f * float(i), 0); p[10] = -0.08f * float(k); mine += r.c.takes(1000 + i, p); } r.now += k_pic; }
        CHECK(mine == 10); r.picture(0, 0); for (int k = 0; k < 60; k++) r.picture(0, 0);
        CHECK(r.kept() == 10); CHECK(r.c.pieces[0].place[10] == 0);
    }
    {   // it is taken over once it stands, not while it still comes in
        Run r; for (int k = 0; k < 30; k++) r.picture(10, 0.02f * float(k)); CHECK(r.fresh == 0); for (int k = 0; k < 12; k++) r.picture(10, 0.6f); CHECK(r.fresh == 10);
    }
    {   // too many: the oldest go first, and what the game still draws goes back to the game and stays there
        Run r; r.limit = 15; for (int k = 0; k < 92; k++) r.picture(10, 0);
        for (int k = 0; k < 92; k++) r.picture(10, 50);
        CHECK(r.kept() <= 15 + 10); for (int k = 0; k < 60; k++) r.picture(0, 0);
        CHECK(r.kept() == 10 && r.c.pieces.back().place[9] >= 50);
        Run q; q.limit = 4; int mine = 0; for (int k = 0; k < 90; k++) mine = q.picture(10, 0);
        CHECK(mine == 4); CHECK(q.fresh == 10 || q.fresh == 4);
    }
    {   // loading, another fight: a long gap forgets everything
        Run r; for (int k = 0; k < 92; k++) r.picture(10, 0);
        r.now += 0.1; r.c.clear(); CHECK(r.c.pieces.empty() && r.c.bursts.empty()); CHECK(r.picture(0, 0) == 0);
    }
    std::printf(bad ? "%d failed\n" : "livefx ok\n", bad);
    return bad != 0;
}
