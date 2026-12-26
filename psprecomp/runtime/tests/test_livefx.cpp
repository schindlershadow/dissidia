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

// a fighter over water, 60 pictures a second
struct Swim {
    livefx::Rings r; double now = 50; livefx::Walker f{{0, 0, 0}, 0}; int limit = 24; bool idle = false; double dt = k_pic;
    void picture() { r.step(now, &f, 1, 0.0f, limit, idle); now += dt; }
    void go(int pictures, float dx, float dy = 0) { for (int k = 0; k < pictures; k++) { f.feet[0] += dx; f.feet[1] += dy; picture(); } }
    int hits() { int n = 0; for (const auto& q : r.rings) n += q.hit; return n; }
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
    {   // a mark stays for the whole fight, whatever the level, and several slams fit (one has up to 70 pieces)
        for (int level = 1; level <= 3; level++) {
            Run r; r.hold = livefx::k_stay; r.limit = livefx::k_marks_room[level]; for (int k = 0; k < 92; k++) r.picture(70, 0); for (int k = 0; k < 92; k++) r.picture(70, 60);
            r.now += 300; r.picture(0, 0); CHECK(r.kept() == 140);
        }
        CHECK(livefx::k_marks_room[1] < livefx::k_marks_room[2] && livefx::k_marks_room[2] < livefx::k_marks_room[3]);
    }
    {   // a long fight: past the level's limit the oldest slams fade, the newest stay, and the number never grows
        for (int level = 1; level <= 3; level++) {
            Run r; r.hold = livefx::k_stay; r.limit = livefx::k_marks_room[level]; size_t most = 0;
            for (int slam = 0; slam < 15; slam++) { for (int k = 0; k < 92; k++) r.picture(66, 60.0f * float(slam)); for (int k = 0; k < 60 * 3; k++) r.picture(0, 0); most = std::max(most, r.c.pieces.size()); }
            CHECK(most <= size_t(r.limit)); CHECK(r.kept() >= size_t(r.limit) - 66); CHECK(r.c.pieces.back().place[9] >= 60.0f * 14); CHECK(r.c.pieces.front().place[9] > 60.0f);
        }
    }
    {   // a new fight on the same stage starts clean; a pause, the settings menu, a rollback of some frames do not
        CHECK(livefx::new_fight(3000, 0)); CHECK(!livefx::new_fight(3000, 3000)); CHECK(!livefx::new_fight(3000, 3170)); CHECK(!livefx::new_fight(3000, 2985)); CHECK(!livefx::new_fight(0, 0));
    }
    {   // another fight: everything is forgotten
        Run r; for (int k = 0; k < 92; k++) r.picture(10, 0);
        r.now += 0.1; r.c.clear(); CHECK(r.c.pieces.empty() && r.c.bursts.empty()); CHECK(r.picture(0, 0) == 0);
    }
    {   // water: running leaves small rings on its way, standing none (or slow ones when asked for), a high jump none
        Swim s; s.go(60, 0.1f); CHECK(s.r.rings.size() >= 3 && s.r.rings.size() <= 8); CHECK(s.hits() == 0);
        Swim t; t.go(240, 0); CHECK(t.r.rings.empty()); t.idle = true; t.go(240, 0); CHECK(!t.r.rings.empty() && t.r.rings.size() <= 3);
        Swim h; h.f.feet[1] = 5; h.go(120, 0.1f); CHECK(h.r.rings.empty());
        s.go(60 * 3, 0); CHECK(s.r.rings.empty());   // and they end
    }
    {   // a landing is one hit, a slam is one bigger hit
        Swim s; s.f.feet[1] = 4; s.go(20, 0, -0.2f); s.f.feet[1] = 0; s.go(20, 0); CHECK(s.hits() == 1); const float land = s.r.rings.back().strength;
        s.f.slam = 1; s.go(60, 0); CHECK(s.hits() == 2); CHECK(s.r.rings.back().strength > land);
    }
    {   // the rollback takes a slam back after a few pictures: the ring goes; a real one stays when its fighter gets up
        Swim s; s.go(5, 0); s.f.slam = 1; s.go(8, 0); CHECK(s.hits() == 1); s.f.slam = 0; s.go(2, 0); CHECK(s.hits() == 0);
        Swim t; t.go(5, 0); t.f.slam = 1; t.go(40, 0); t.f.slam = 0; t.go(2, 0); CHECK(t.hits() == 1);
    }
    {   // it takes a landing back: the fighter is up in the air again at once; the replayed landing gives one ring, not two
        Swim s; s.f.feet[1] = 2; s.go(9, 0, -0.2f); s.f.feet[1] = 0; s.go(4, 0); CHECK(s.hits() == 1);
        s.f.feet[1] = 1.4f; s.picture(); CHECK(s.hits() == 0); s.go(6, 0, -0.2f); s.f.feet[1] = 0; s.go(10, 0); CHECK(s.hits() == 1);
        Swim t; t.go(5, 0); t.f.slam = 1; t.go(3, 0); t.f.slam = 0; t.picture(); t.f.slam = 1; t.f.feet[0] += 0.3f; t.go(30, 0); CHECK(t.hits() == 1);
    }
    {   // the slam a landing turns into is the same hit; a jump by hand (another place at once) leaves no trail; a picture shown twice counts once; the limit holds
        Swim s; s.f.feet[1] = 4; s.go(20, 0, -0.2f); s.f.feet[1] = 0; s.go(3, 0); s.f.slam = 1; s.go(20, 0); CHECK(s.hits() == 1);
        Swim t; t.go(5, 0); t.f.feet[0] = 40; t.go(5, 0); CHECK(t.r.rings.empty());
        Swim u; u.dt = 0; u.go(50, 0.1f); CHECK(u.r.rings.empty());
        Swim v; v.limit = 5; v.go(200, 0.2f); CHECK(v.r.rings.size() == 5);
        Swim w; w.dt = 0.1; w.go(20, 0.8f); CHECK(w.r.rings.size() >= 6);   // a slow machine
    }
    std::printf(bad ? "%d failed\n" : "livefx ok\n", bad);
    return bad != 0;
}
