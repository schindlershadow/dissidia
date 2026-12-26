#pragma once
// What the living stages remember (psp_livefx.h), without any drawing: tests/test_livefx.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace livefx {
using Place = std::array<float, 12>;   // 4x3, column-major: where a draw stands in the world

// Marks stay for the whole fight, until newer ones need the room: pieces per level (a slam has up to 70).
constexpr double k_stay = 1e9;
constexpr int k_marks_room[4] = {0, 160, 320, 640};
/// was, is: the fight's age in 1/60 s, a picture ago and now. A rollback takes it back by some frames only.
inline bool new_fight(float was, float is) { return is < was - 60; }

// The broken floor or wall of a slam, as the game draws it: pieces that pop in, stand still and are gone after half a second to two. A piece that stood
// still for k_still seconds, or that the game begins to fade, is ours: the game's draw of it is left out, we draw the same picture in its place and go on
// after the game has stopped. A hit the rollback takes back is gone within k_back, so nothing of it is kept.
struct Cracks {
    static constexpr double k_still = 0.15, k_stands = 0.7, k_back = 0.35, k_fade = 2.0; static constexpr unsigned k_missed = 2;   // pictures without it: the game is done with it
    struct Piece { uint64_t look; Place place; double first, last, still, gone = -1; unsigned seen; float best = 0; bool ours = false, back = false, over = false; uint32_t id = 0, burst = 0; };
    struct Burst { double t; float mid[3] = {}, n[3] = {}; int count = 0; uint32_t id = 0, rgb = 0x808080; };   // dust, where new pieces came in
    std::vector<Piece> pieces; std::vector<Burst> bursts;

    void clear() { pieces.clear(); bursts.clear(); }
    /// Once per picture, before its draws: drops what is over. hold: seconds a piece stays after the game's own is gone; at most `limit` of ours.
    void begin(double now, int limit, double hold) {
        now_ = now; hold_ = hold; limit_ = limit; pic_++;
        const auto hit = [&](const Piece& p) { for (const Burst& b : bursts) if (b.id == p.burst) return b.t; return p.first; };
        const auto gone = [&](uint32_t mark) { for (const Piece& p : pieces) if (p.burst == mark && pic_ - p.seen <= k_missed) return false; return true; };
        std::vector<uint32_t> back; for (const Piece& p : pieces) if (p.gone < 0 && p.last - hit(p) < k_back && gone(p.burst)) back.push_back(p.burst);
        drop(pieces, [&](const Piece& p) { return p.gone < 0 && std::count(back.begin(), back.end(), p.burst); });   // all of it is gone so soon: taken back
        for (Piece& p : pieces) if (p.ours && p.gone < 0 && pic_ - p.seen > k_missed) p.gone = now;
        int n = 0; for (const Piece& p : pieces) n += fresh(p);
        for (size_t i = 0; i < pieces.size() && n > limit; i++) if (fresh(pieces[i])) {   // the oldest mark first, all of it
            for (Piece& p : pieces) if (p.burst == pieces[i].burst && &p != &pieces[i]) n -= retire(p);
            n -= retire(pieces[i]);
        }
        for (Burst& b : bursts) if (now - b.t < k_back) { bool any = false; for (const Piece& p : pieces) any = any || (p.burst == b.id && pic_ - p.seen <= k_missed); if (!any) b.t = -1e9; }
        drop(bursts, [&](const Burst& b) { return now - b.t > 4.0; });
        drop(pieces, [&](const Piece& p) { return p.ours ? p.gone >= 0 && now - p.gone > stays(p) + k_fade : pic_ - p.seen > k_missed; });
    }
    /// Is this draw of the game ours already? Then the caller leaves it out.
    bool takes(uint64_t look, const Place& place) { Piece* p = find(look, place); if (!p || !p->ours) return false; p->seen = pic_; p->last = now_; p->gone = -1; p->over = false; return true; }
    /// A draw of the game that is not ours; strength: how opaque it is. The piece, once, when it has just become ours: the caller keeps its picture.
    Piece* note(uint64_t look, const Place& place, const float mid[3], const float n[3], uint32_t rgb = 0x808080, float strength = 1) {
        Piece* p = find(look, place);
        if (!p) {
            Piece q{look, place, now_, now_, now_, -1, pic_, strength}; q.id = ++ids_; q.burst = burst(mid, n, rgb); pieces.push_back(q); return nullptr;
        }
        if (apart(p->place, place) > 0.004f) p->still = now_;
        p->seen = pic_; p->last = now_; p->place = place; p->best = std::max(p->best, strength); const bool fades = strength < 0.97f * p->best && now_ - p->first > 0.12;
        if (p->ours || p->back || !(fades || now_ - p->first >= k_stands || (now_ - p->first >= 0.2 && now_ - p->still >= k_still)) || int(std::count_if(pieces.begin(), pieces.end(), [](const Piece& o) { return o.ours && o.gone < 0; })) >= limit_) return nullptr;
        p->ours = true; return p;
    }
    float alpha(const Piece& p) const { return p.gone < 0 ? 1.0f : float(std::clamp((stays(p) + k_fade - (now_ - p.gone)) / k_fade, 0.0, 1.0)); }
    double now() const { return now_; }
private:
    double now_ = 0, hold_ = 0; int limit_ = 0; unsigned pic_ = 0; uint32_t ids_ = 0;
    double stays(const Piece& p) const { return p.over ? 0 : hold_; }
    bool fresh(const Piece& p) const { return p.ours && !p.over && (p.gone < 0 || now_ - p.gone <= hold_); }   // not fading yet
    int retire(Piece& p) { if (!fresh(p)) return 0; if (p.gone < 0) { p.ours = false; p.back = true; } else { p.over = true; p.gone = std::max(now_ - 0.6 * k_fade, 0.0); } return 1; }   // back to the game, or a quick fade
    template <class V, class F> static void drop(V& v, F f) { v.erase(std::remove_if(v.begin(), v.end(), f), v.end()); }
    static float apart(const Place& a, const Place& b) { float d = 0; for (size_t k = 0; k < 12; k++) d = std::max(d, std::fabs(a[k] - b[k])); return d; }
    Piece* find(uint64_t look, const Place& at) {   // the nearest one that looks the same
        Piece* best = nullptr; float least = 1e9f;   // it may creep, and the camera is taken out again with some noise; the original of one of ours may do what it likes
        for (Piece& p : pieces) if (p.look == look) { const float d = apart(p.place, at); if (d < std::min(least, p.seen == pic_ ? 0.002f : p.ours && p.gone < 0 ? 1.5f : 0.05f)) { least = d; best = &p; } }   // one met in this picture already: only if it is that very draw again
        return best;
    }
    uint32_t burst(const float mid[3], const float n[3], uint32_t rgb) {
        for (Burst& b : bursts) if (now_ - b.t < k_stands && std::hypot(b.mid[0] - mid[0], b.mid[1] - mid[1], b.mid[2] - mid[2]) < 4.0f) {
            if (now_ - b.t < 0.06) { const float k = 1.0f / float(++b.count); for (int i = 0; i < 3; i++) { b.mid[i] += k * (mid[i] - b.mid[i]); b.n[i] += k * (n[i] - b.n[i]); } }   // its middle: all that came in at once
            return b.id;
        }
        Burst b; b.t = now_; b.count = 1; b.id = ++ids_; b.rgb = rgb; std::memcpy(b.mid, mid, 12); std::memcpy(b.n, n, 12); bursts.push_back(b); return b.id;
    }
};

// Water: rings where fighters run, land or are slammed down.
struct Walker { float feet[3]; int slam; };   // slam: 1 = down on the floor
struct Rings {
    static constexpr double k_life = 2.4, k_back = 0.3;   // a hit younger than k_back can still be taken back
    struct Ring { float x, z, size, strength; double t; int who; bool hit; uint32_t id; };
    std::vector<Ring> rings;
    void clear() { rings.clear(); for (Was& w : was_) w = Was{}; }
    /// Once per picture. y: the water's height; at most `limit` rings; idle: slow ones around a fighter who stands.
    void step(double now, const Walker* f, int n, float y, int limit, bool idle) {
        rings.erase(std::remove_if(rings.begin(), rings.end(), [&](const Ring& r) { return now - r.t > k_life; }), rings.end());
        for (int i = 0; i < std::min(n, int(was_.size())); i++) {
            Was& w = was_[size_t(i)]; const float* p = f[i].feet; const float dt = float(now - w.t); if (w.known && dt <= 0) continue;
            const float go = std::hypot(p[0] - w.p[0], p[2] - w.p[2]), rise = p[1] - w.p[1], high = p[1] - y; const bool slam = f[i].slam == 1;
            const bool jumped = !w.known || dt > 0.5f || go > std::max(1.5f, 60 * dt) || rise > std::max(0.5f, 25 * dt);   // no fighter moves like that
            if (jumped || (w.slam && !slam)) rings.erase(std::remove_if(rings.begin(), rings.end(), [&](const Ring& r) { return r.hit && r.who == i && now - r.t < k_back; }), rings.end());
            const auto add = [&](float size, float strength, bool hit) {
                w.way = 0; w.rest = now;
                if (hit) for (Ring& r : rings) if (r.hit && r.who == i && now - r.t < k_back) { r.size = std::max(r.size, size); r.strength = std::max(r.strength, strength); return; }   // the same hit
                if (int(rings.size()) >= limit) rings.erase(rings.begin());
                rings.push_back({p[0], p[2], size, strength, now, i, hit, ++ids_});
            };
            if (jumped) { w.way = 0; w.fall = 0; w.rest = now; }
            else {
                const float vy = rise / dt, speed = go / dt; if (high < 1.0f) w.way += go;
                if (slam && !w.slam && high < 1.0f) add(4.2f, 1.5f, true);
                else if (high < 0.3f && w.fall < -5.0f && vy > -1.0f) add(3.2f, 1.0f, true);
                else if (high < 0.3f ? w.way > 1.1f : w.way > 1.6f && speed > 7.0f && high < 1.0f) add(speed > 7.0f ? 2.0f : 1.5f, speed > 7.0f ? 0.6f : 0.4f, false);
                else if (idle && high < 0.3f && now - w.rest > 1.6) add(1.1f, 0.16f, false);
                w.fall = vy;
            }
            std::memcpy(w.p, p, 12); w.t = now; w.slam = slam; w.known = true;
        }
    }
private:
    struct Was { float p[3] = {}, way = 0, fall = 0; double t = 0, rest = 0; bool slam = false, known = false; };
    std::array<Was, 8> was_; uint32_t ids_ = 0;
};
}  // namespace livefx
