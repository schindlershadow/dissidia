// NT's drawn poses: the file, the pose on the bones, the easing.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../runtime/nt_poses.h"
using Bytes = std::vector<uint8_t>;
template <class T> void put(Bytes& b, T v) { uint8_t x[sizeof v]; std::memcpy(x, &v, sizeof v); b.insert(b.end(), x, x + sizeof v); }
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main() {
    // three bones in a row; NT moves the middle one: a quarter turn about Z and one up, in both frames; the last hangs on it
    Bytes b{'N', 'T', 'P', 'O'};
    for (uint32_t v : {2u, 3u, 1u, 1u}) put(b, v);
    for (int16_t p : {-1, 0, 1}) put(b, p);
    put(b, uint16_t(1));
    for (uint32_t v : {0u, 3u, 2u, 7u, 9u}) put(b, v);
    for (int f = 0; f < 3; f++) for (float v : {0.f, 0.f, std::sqrt(.5f), std::sqrt(.5f), 0.f, 1.f, 0.f}) put(b, v);
    const dissidia::NtPoses p = dissidia::nt_poses(b);
    assert(p.parents.size() == 3 && p.clips.at(0).frames == 3 && p.scripts.at(9) == 0);
    for (size_t n = 0; n < b.size(); n++) assert(dissidia::nt_poses(Bytes(b.begin(), b.begin() + long(n))).clips.empty());
    float w[3 * 20] = {};
    for (int i = 0; i < 3; i++) { for (int k = 0; k < 4; k++) w[20 * i + 5 * k] = k < 3 ? 2.f : 1.f; w[20 * i + 12] = 2.f * float(i); }   // size 2, one apart along X
    float one[60]; std::memcpy(one, w, sizeof w);
    p.apply(p.clips.at(0), 0.5f, 1.f, one, 20);
    assert(near(one[0], 2.f) && near(one[32], 0.f) && near(one[33], 2.f));                                   // the root stays; the middle one is up
    assert(near(one[20], 0.f) && near(one[21], 2.f) && near(one[52], 0.f) && near(one[53], 4.f));            // turned, its size kept; the last goes round with it
    Bytes r = b;                                                                                              // the same for the first bone: all go round
    r[4 + 16 + 6] = 0;
    dissidia::NtPoses q = dissidia::nt_poses(r);
    float all[60]; std::memcpy(all, w, sizeof w);
    q.apply(q.clips.at(0), 0.f, 1.f, all, 20);
    assert(near(all[13], 1.f) && near(all[1], 2.f) && near(all[52], 0.f) && near(all[53], 5.f));
    float none[60]; std::memcpy(none, w, sizeof w);
    p.apply(p.clips.at(0), 0.f, 0.f, none, 20);
    for (int i = 0; i < 60; i++) assert(near(none[i], w[i]));
    for (int k = 0; k < 3; k++) w[20 + 5 * k] = 0.f;                                                          // a hidden part
    p.apply(p.clips.at(0), 0.f, 1.f, w, 20);
    for (float x : w) assert(std::isfinite(x));

    float beast[60] = {};                                                                                      // a creature of size 0 in the model
    p.show(p.clips.at(0), 0.f, 0.5f, beast, 20);
    assert(near(beast[21], .5f) && near(beast[32], 0.f) && near(beast[33], 1.f) && near(beast[0], 0.f));     // half its size, on its first bone
    Bytes small = b;                                                                                           // a turn of half the length: half as big, about the bone's own place
    for (size_t i = small.size() - 3 * 28; i < small.size(); i += 28) for (size_t k = 0; k < 4; k++) { float v; std::memcpy(&v, &small[i + 4 * k], 4); v *= .5f; std::memcpy(&small[i + 4 * k], &v, 4); }
    for (char c : {'P', 'I', 'V', 'O'}) put(small, c);
    for (float v : {3.f, 0.f, 0.f}) put(small, v);
    const dissidia::NtPoses sm = dissidia::nt_poses(small);
    assert(sm.pivots.size() == 3 && dissidia::nt_poses(Bytes(small.begin(), small.end() - 4)).clips.empty());
    sm.show(sm.clips.at(0), 0.f, 1.f, beast, 20);
    assert(near(beast[21], .5f) && near(beast[32], 0.f) && near(beast[33], 1.f - 1.5f));                      // (its rest place three along X, now half that and turned up, lands on 0 1 0)

    dissidia::NtPoseState s;
    float t = 0.f;
    for (int i = 0; i < 8; i++) s.step(p, 7, t += 1.f);
    assert(s.clip == 0 && near(s.weight, 1.f));
    const float held = s.frame; s.step(p, 7, t); assert(s.frame == held);                               // paused
    for (int i = 0; i < 4; i++) s.step(p, 500, float(i));
    assert(s.clip == 0 && near(s.weight, .5f));
    for (int i = 4; i < 9; i++) s.step(p, 500, float(i));
    assert(s.weight == 0.f && s.clip == -1);
    dissidia::NtPoses m = p; m.clips[0].kind = 1;                                                              // a move: goes with 012's time
    for (int i = 0; i < 3; i++) s.step(m, 9, float(i));
    assert(s.clip == 0 && near(s.frame, 1.f) && s.weight == 1.f);                                             // ... all there at once: it brings its own beginning
    s.step(m, 9, 1.f);                                                                                         // the same move from its beginning: the old one goes first
    assert(s.clip == 0 && near(s.frame, 1.f) && s.weight < 1.f);
    for (int i = 2; i < 5; i++) s.step(m, 9, float(i));
    assert(near(s.frame, 1.f) && near(s.weight, .5f));
    for (int i = 5; i < 9; i++) s.step(m, 9, float(i));
    assert(s.weight == 1.f && near(s.frame, 2.f));
    for (int i = 0; i < 3; i++) s.step(m, 500, float(i));                                                      // cut short: it goes from where it was
    assert(s.clip == 0 && near(s.frame, 2.f) && s.weight < 1.f);
    Bytes h = b;                                                                                               // a weapon part shown with the pose
    for (char c : {'S', 'H', 'O', 'W'}) put(h, c);
    put(h, 1u); put(h, uint16_t(2)); put(h, uint16_t(0));
    assert(dissidia::nt_poses(h).shown == std::vector<uint16_t>{2} && dissidia::nt_poses(h).clips.size() == 1);
    assert(dissidia::nt_poses(Bytes(h.begin(), h.end() - 2)).clips.empty());
    Bytes e = b;                                                                                               // 012's stance: bone 2 one along X from bone 1, in a second frame two
    for (char c : {'S', 'T', 'N', 'D'}) put(e, c);
    for (uint32_t v : {2u, 2u}) put(e, v);
    for (uint16_t v : {1, 2}) put(e, v);
    for (float v : {1.f, 0.f, 0.f, 2.f, 0.f, 0.f}) put(e, v);
    const dissidia::NtPoses st = dissidia::nt_poses(e);
    assert(st.limbs.size() == 2 && st.stance.size() == 6 && near(p.settled(one, 20), -1.f));
    const float nan = std::nanf(""); Bytes odd = e; std::memcpy(&odd[odd.size() - 4], &nan, 4);
    assert(dissidia::nt_poses(odd).clips.empty());                      // (a number that is none would go into the bones)
    for (size_t n = b.size() + 1; n < e.size(); n++) assert(dissidia::nt_poses(Bytes(e.begin(), e.begin() + long(n))).clips.empty());
    float g[60] = {};
    g[32] = 5.f; g[52] = 7.f; assert(near(st.settled(g, 20), 1.f));
    g[53] = .18f; assert(near(st.settled(g, 20), .5f));
    g[53] = .4f; assert(near(st.settled(g, 20), 0.f));
    using dissidia::nt_getting_up;                                                                             // the way up from the floor: nothing while he lies, all at its end, no jump
    assert(nt_getting_up(40.f, 118.f) == 0.f && near(nt_getting_up(118.f, 118.f), 1.f) && nt_getting_up(5.f, 0.f) == 0.f);
    for (float x = 0.f; x < 118.f; x += 2.f) assert(nt_getting_up(x + 2.f, 118.f) >= nt_getting_up(x, 118.f) && nt_getting_up(x + 2.f, 118.f) - nt_getting_up(x, 118.f) < .05f);
    dissidia::NtPoseState u;
    u.step(st, 500, 0.f, 0.f); assert(u.clip == -1 && u.weight == 0.f);
    for (int i = 1; i < 9; i++) u.step(st, 500, float(i), 1.f);                                                // before 012's attack is over
    assert(u.clip == 0 && near(u.weight, 1.f));
    for (int i = 0; i < 20; i++) u.step(st, 501, float(i), .25f);
    assert(near(u.weight, .25f));

    dissidia::NtPoses w2 = p;                                                                                 // a run (loops with 012's) and a dodge (ends with it)
    w2.clips = {p.clips[0], p.clips[0], p.clips[0]}; w2.clips[1].kind = 2; w2.clips[2].kind = 1;
    w2.scripts = {{1, 0}, {2, 1}, {400, 2}};
    dissidia::NtMoveState v;
    v.step(w2, 1, 5.f); assert(v.clip == -1 && v.left == 0.f);                                                // the idle is not one of them
    v.step(w2, 2, 0.f); assert(v.clip == 1 && v.left == 0.f);                                                 // never drawn yet: nothing to come out of
    v.step(w2, 2, 5.f); assert(near(v.frame, .5f));
    v.drawn = w2.taken(one, 20);
    v.step(w2, 400, 0.f); assert(v.clip == 2 && v.left > .8f && v.left < 1.f && !v.from.data.empty());
    const float half = v.left; v.step(w2, 400, 0.f); assert(v.left == half);                                  // paused
    v.step(w2, 400, 90.f); assert(near(v.frame, 2.f));
    v.step(w2, 10000, 0.f); assert(v.clip == -1 && v.left > .8f);                                             // an attack: 012's, out of the last pose
    for (int i = 1; i < 7; i++) v.step(w2, 10000, float(i));
    assert(v.left == 0.f && !v.rest);
    v.step(w2, 1, 0.f); assert(v.clip == -1 && v.rest && v.left > .8f);                                       // and out of an attack of NT's into the stance
    for (int i = 1; i < 7; i++) v.step(w2, 1, float(i));
    assert(v.left == 0.f && v.rest);
    v.step(w2, 2, 0.f); v.step(w2, 1, 0.f); assert(!v.rest);                                                  // not out of a run: 012's body leads
    v.step(w2, 9999, 0.f); v.step(w2, 1, 0.f); assert(!v.rest);                                               // nor out of 012's attacks
    float back[60] = {}; for (int i = 0; i < 3; i++) { for (int k = 0; k < 4; k++) back[20 * i + 5 * k] = k < 3 ? 2.f : 1.f; back[20 * i + 12] = 2.f * float(i); }
    w2.apply(w2.taken(one, 20), 0.f, 1.f, back, 20);                                                          // a pose taken and put back is the same
    for (int i = 0; i < 60; i++) assert(near(back[i], one[i]));
    assert(near(st.lowest(g, 20), g[53]) && w2.lowest(one, 20) == 0.f);                                         // the lowest limb; none without a stance
    dissidia::NtPoses orb = w2;                                                                               // no turn at all: it stays, whatever its parent does
    size_t last = 0; for (size_t i = 0; i < orb.posed.size(); i++) if (orb.parents[orb.posed[i]] >= 0) last = i;
    for (auto& c : orb.clips) for (size_t f = 0; f < c.frames; f++) std::fill_n(&c.data[(f * orb.posed.size() + last) * 7], 7, 0.f);
    float o[60]; std::memcpy(o, back, sizeof o);
    orb.apply(orb.clips[1], 0.f, 1.f, o, 20);
    const auto out = orb.taken(o, 20);
    for (int k = 0; k < 16; k++) assert(o[20 * orb.posed[last] + k] == back[20 * orb.posed[last] + k]);
    for (int k = 0; k < 7; k++) assert(out.data[last * 7 + k] == 0.f);
    dissidia::NtPoseState off;                                                                                // a switch that goes off mid-blend:
    for (int i = 0; i < 4; i++) off.step(p, 7, float(i));                                                     // the state goes, and the file with it
    assert(off.clip == 0 && off.weight > 0.f && off.weight < 1.f);
    off = {};
    off.step(dissidia::NtPoses{}, 7, 4.f);
    assert(off.clip == -1 && off.weight == 0.f);                                                              // nothing is drawn over 012's pose
    Bytes old = b; old[4] = 1;                                                                                 // a .poses of an older build
    assert(dissidia::nt_poses(old).clips.empty());
    std::puts("nt_poses ok");
}
