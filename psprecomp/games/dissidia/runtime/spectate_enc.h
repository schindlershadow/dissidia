// spectate_enc.h: the publisher's datagram payloads (docs/SPECTATOR_PROTOCOL.md): what spectate.cpp's game thread hands to its sender and how that is
// packed. Host code only, no guest memory: tests/test_spectate_enc.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace spectate {

// ================= byte writers =================
using Buf = std::vector<uint8_t>;
inline void p8(Buf& b, uint32_t v) { b.push_back(uint8_t(v)); }
inline void p16(Buf& b, uint32_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }
inline void p32(Buf& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i))); }
inline void p64(Buf& b, uint64_t v) { for (int i = 0; i < 8; i++) b.push_back(uint8_t(v >> (8 * i))); }
inline void pvar(Buf& b, uint64_t v) { while (v >= 0x80) { b.push_back(uint8_t(v) | 0x80); v >>= 7; } b.push_back(uint8_t(v)); }
inline void pzz(Buf& b, int64_t v) { pvar(b, (uint64_t(v) << 1) ^ uint64_t(v >> 63)); }
inline void pstr(Buf& b, const std::string& s, size_t max = 255) { const size_t n = std::min(s.size(), max); p8(b, uint32_t(n)); b.insert(b.end(), s.begin(), s.begin() + n); }

enum { MAXF = 16, MAXEV = 28, RING = 256 };
struct FSnap { float x = 0, y = 0, z = 0; uint8_t yaw = 0, ex = 0, assist = 255, target = 0xFF; uint16_t script = 0, motion = 0xFFFF, mtime = 0, flags = 0; uint32_t hp = 0; int16_t brv = 0; };
struct EvRec { uint8_t type, a, b; int32_t value; uint32_t tick; uint8_t nx = 0; char name[32]; };
// Non-fighter battle objects (protocol 0x07 ENTITIES): magi bullets / beams, summoned objects, assists, EX cores. One per slot (the slot is stable while the object lives).
enum { MAXENT = 32 };
enum EntKind : uint8_t { EK_BULLET = 1, EK_BEAM = 2, EK_SUMMON = 3, EK_ASSIST = 4, EK_CORE = 5, EK_OBJECT = 6, EK_STAGE = 7 };   // EK_STAGE: pseudo entity, `type` = the stage BRV (the break bonus)
struct EntSnap { uint8_t owner = 0xFF, kind = 0, gen = 0, state = 0, life = 255, scale = 0, yaw = 0; int8_t pitch = 0; uint16_t type = 0; float x = 0, y = 0, z = 0; };
struct TickEntry { uint32_t tick = 0, gen = 0, emask = 0; uint16_t mask = 0; uint8_t nev = 0, paused = 0; EvRec ev[MAXEV]; FSnap f[MAXF]; EntSnap en[MAXENT]; };

inline int16_t q16(float v) { if (!std::isfinite(v)) return 0; const float s = v * 32.f; return int16_t(std::max(-32768.f, std::min(32767.f, s))); }
struct PendEv { uint16_t seq; EvRec e; int sent = 0; };
// one tick record (4.1 full / 4.2 delta)
inline void enc_full(Buf& b, const TickEntry& t, int nf) {
    pvar(b, t.mask);
    for (int i = 0; i < nf; i++) if (t.mask >> i & 1) { const FSnap& f = t.f[i]; p16(b, uint16_t(q16(f.x))); p16(b, uint16_t(q16(f.y))); p16(b, uint16_t(q16(f.z))); p8(b, f.yaw); p16(b, f.script); p16(b, f.motion); p16(b, f.mtime); pvar(b, f.hp); pzz(b, f.brv); p8(b, f.ex); p8(b, f.assist); p16(b, f.flags); p8(b, f.target); }
}
inline void enc_delta(Buf& b, const TickEntry& prev, const TickEntry& t, int nf) {
    // a fighter appearing / disappearing between ticks of one datagram is rare; it forces the datagram to be split (handled by the caller: masks must match)
    uint32_t changed = 0; Buf body;
    for (int i = 0; i < nf; i++) if (t.mask >> i & 1) {
        const FSnap& o = prev.f[i]; const FSnap& s = t.f[i]; uint8_t fm = 0; Buf f;
        const int dx = q16(s.x) - q16(o.x), dy = q16(s.y) - q16(o.y), dz = q16(s.z) - q16(o.z);
        if (dx || dy || dz) { fm |= 1; pzz(f, dx); pzz(f, dy); pzz(f, dz); }
        const int dyaw = int8_t(uint8_t(s.yaw - o.yaw)); if (dyaw) { fm |= 2; pzz(f, dyaw); }
        const bool sm = s.script != o.script || s.motion != o.motion; if (sm) { fm |= 4; p16(f, s.script); p16(f, s.motion); }
        const int expect = (!sm) ? (o.mtime + 8) : -1; if (sm || s.mtime != expect) { fm |= 8; p16(f, s.mtime); }
        if (s.hp != o.hp) { fm |= 16; pzz(f, int64_t(s.hp) - int64_t(o.hp)); }
        if (s.brv != o.brv) { fm |= 32; pzz(f, int(s.brv) - int(o.brv)); }
        if (s.ex != o.ex || s.assist != o.assist) { fm |= 64; p8(f, s.ex); p8(f, s.assist); }
        if (s.flags != o.flags || s.target != o.target) { fm |= 128; p16(f, s.flags); p8(f, s.target); }
        // in the changed set when ANYTHING differs, including a plain +8 motion time step (fmask 0): the server carries unchanged fighters over as they were
        if (fm || s.mtime != o.mtime) { changed |= 1u << i; p8(body, fm); body.insert(body.end(), f.begin(), f.end()); }
    }
    pvar(b, changed); b.insert(b.end(), body.begin(), body.end());
}
// ENTITIES (0x07): the objects of a batch of ticks. First tick full, the others deltas (protocol doc 4.4).
inline void enc_ent_full(Buf& b, const EntSnap& e) { p8(b, e.owner); p8(b, e.kind); p16(b, e.type); p8(b, e.gen); p16(b, uint16_t(q16(e.x))); p16(b, uint16_t(q16(e.y))); p16(b, uint16_t(q16(e.z))); p8(b, e.yaw); p8(b, uint8_t(e.pitch)); p8(b, e.state); p8(b, e.life); p8(b, e.scale); }
inline void enc_ents(Buf& b, const TickEntry* t, size_t count) {
    pvar(b, t[0].emask); for (int k = 0; k < MAXENT; k++) if (t[0].emask >> k & 1) enc_ent_full(b, t[0].en[k]);
    for (size_t i = 1; i < count; i++) {
        const TickEntry& pr = t[i - 1]; const TickEntry& c = t[i]; uint32_t changed = 0; Buf body;
        for (int k = 0; k < MAXENT; k++) if (c.emask >> k & 1) {
            const EntSnap& o = pr.en[k]; const EntSnap& s = c.en[k]; const bool had = pr.emask >> k & 1; uint8_t fm = 0; Buf f;
            if (!had || o.gen != s.gen || o.kind != s.kind || o.type != s.type || o.owner != s.owner) { fm = 1; enc_ent_full(f, s); }
            else {
                const int dx = q16(s.x) - q16(o.x), dy = q16(s.y) - q16(o.y), dz = q16(s.z) - q16(o.z); if (dx || dy || dz) { fm |= 2; pzz(f, dx); pzz(f, dy); pzz(f, dz); }
                const int dyaw = int8_t(uint8_t(s.yaw - o.yaw)), dp = int(s.pitch) - int(o.pitch); if (dyaw || dp) { fm |= 4; pzz(f, dyaw); pzz(f, dp); }
                if (s.state != o.state || s.life != o.life || s.scale != o.scale) { fm |= 8; p8(f, s.state); p8(f, s.life); p8(f, s.scale); }
            }
            if (fm || !had) { changed |= 1u << k; p8(body, fm); body.insert(body.end(), f.begin(), f.end()); }
        }
        pvar(b, c.emask); pvar(b, changed); b.insert(b.end(), body.begin(), body.end());
    }
}

inline void enc_event(Buf& b, const PendEv& p) { p16(b, p.seq); pvar(b, p.e.tick); p8(b, p.e.type); p8(b, p.e.a); p8(b, p.e.b); pzz(b, p.e.value); p8(b, p.e.nx); b.insert(b.end(), p.e.name, p.e.name + p.e.nx); }

inline bool seq_le(uint16_t a, uint16_t b) { return int16_t(uint16_t(b - a)) >= 0; }

constexpr size_t MAX_PAYLOAD = 1200 - 38;   // the server refuses a datagram above 1200 bytes (30 bytes of header, 8 of tag)
constexpr size_t MAX_EVENTS = 32;           // ... and more events than that in one

// A TICKS payload from up to `count` ticks and the oldest pending events, as many of both as fit. Returns the ticks taken (at least 1).
inline size_t pack_ticks(Buf& out, const TickEntry* t, size_t count, std::vector<PendEv>& pend, int nf) {
    const size_t room = MAX_PAYLOAD - (pend.empty() ? 0 : 300);   // (some of the events always go along)
    size_t n = 1, ev = 0;
    out.clear(); p32(out, t[0].tick); p8(out, 1); p8(out, 1); p16(out, pend.empty() ? 0 : pend.front().seq); p8(out, 0);
    enc_full(out, t[0], nf);
    for (Buf d; n < count; n++) { d.clear(); enc_delta(d, t[n - 1], t[n], nf); if (out.size() + d.size() > room) break; out.insert(out.end(), d.begin(), d.end()); }
    for (Buf d; ev < pend.size() && ev < MAX_EVENTS; ev++) { d.clear(); enc_event(d, pend[ev]); if (out.size() + d.size() > MAX_PAYLOAD) break; out.insert(out.end(), d.begin(), d.end()); pend[ev].sent++; }
    out[4] = uint8_t(n); out[8] = uint8_t(ev);
    return n;
}
// An ENTITIES payload from up to `count` ticks. Returns the ticks taken (at least 1).
inline size_t pack_ents(Buf& out, const TickEntry* t, size_t count) {
    for (;; count--) {
        out.clear(); p32(out, t[0].tick); p8(out, uint32_t(count)); enc_ents(out, t, count);
        if (count == 1 || out.size() <= MAX_PAYLOAD) return count;
    }
}

}  // namespace spectate
