// watch_stream.h: decodes a match from the spectator server for the in-game Watch mode (watch.cpp). Host code only, no guest
// memory: tests/test_watch_stream.cpp. The records are the ones GET /api/matches/ID/replay.bin returns ({u32 length, record} ...) and
// the live socket sends one by one (tools/spectate_server/schema.py "stream records").
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace watch {

struct Fighter {   // one fighter at one tick (schema.py FIGHTER, 22 bytes, little endian)
    float x = 0, y = 0, z = 0;
    uint16_t script = 0, motion = 0xFFFF, mtime = 0, hp = 0, flags = 0;
    int16_t brv = 0;
    uint8_t yaw = 0, ex = 0, assist = 255, target = 255;
};
enum Ev : uint8_t { E_TAG_IN = 11 };
enum Flag : uint16_t { F_KO = 1, F_DOWN = 2, F_BROKEN = 4, F_EX = 8, F_OUT = 0x80 };

struct Event { uint32_t tick = 0; uint8_t type = 0, a = 255, b = 255; int32_t value = 0; std::string extra; };

// What the ENTITIES records say about the assists and the stage Bravery, from one tick on
struct Assist { bool on = false; float x = 0, y = 0, z = 0; uint8_t yaw = 0; uint16_t script = 0; };
constexpr int MAXF = 16;             // the most fighters a match has (spectate.cpp)
struct Ents { uint32_t tick = 0; uint16_t stage_brv = 0; Assist assist[MAXF]; };   // assist[i] = fighter i's

struct Tick { uint32_t tick = 0; uint32_t first = 0; uint8_t n = 0; };   // `n` fighters from `first` in Stream::fighters

class Stream {
public:
    std::string info, end;             // JSON of the INFO / END records
    std::vector<Tick> ticks;           // ascending, without repeats
    std::vector<Fighter> fighters;
    std::vector<Event> events;         // ascending by arrival
    std::vector<Ents> ents;            // ascending

    // A whole replay.bin. False: cut off or not a recording (what was read so far stays).
    bool load(const uint8_t* p, size_t n) {
        size_t o = 0;
        while (o + 4 <= n) {
            uint32_t l; std::memcpy(&l, p + o, 4); o += 4;
            if (l == 0 || l > n - o || !add(p + o, l)) return false;
            o += l;
        }
        return o == n && !info.empty();
    }

    // One record (a live message). False: damaged.
    bool add(const uint8_t* r, size_t n) {
        if (n < 1) return false;
        switch (r[0]) {
        case 0: info.assign(reinterpret_cast<const char*>(r + 1), n - 1); return true;
        case 4: end.assign(reinterpret_cast<const char*>(r + 1), n - 1); return true;
        case 1: return key(r, n);
        case 2: return delta(r, n);
        case 3: return event(r, n);
        case 5: return entities(r, n);
        default: return true;          // later record types
        }
    }

    // Index of the last tick at or before `t` (-1: none)
    int find(uint32_t t) const {
        auto it = std::upper_bound(ticks.begin(), ticks.end(), t, [](uint32_t v, const Tick& k) { return v < k.tick; });
        return static_cast<int>(it - ticks.begin()) - 1;
    }
    const Ents* ents_at(uint32_t t) const {
        auto it = std::upper_bound(ents.begin(), ents.end(), t, [](uint32_t v, const Ents& k) { return v < k.tick; });
        return it == ents.begin() ? nullptr : &*(it - 1);
    }
    // The characters fighter `f` was, in order. `first` = the character in the match's header, which is the LAST one: a TAG_IN whose value names another
    // character that stood there before (in | out << 8 | highest HP << 16) says where each one ended.
    struct Body { uint32_t from = 0; int ch = 0, hp_max = 0; };
    std::vector<Body> bodies(int f, int header_char, int header_hp) const {
        std::vector<Body> v;
        for (const Event& e : events) {
            if (e.type != E_TAG_IN || e.a != f) continue;
            const int in = e.value & 255, out = e.value >> 8 & 255, hp = e.value >> 16 & 0xFFFF;
            if (!in || !out || in == out) continue;
            if (v.empty()) v.push_back({0, out, 0});
            if (v.back().ch != in) v.push_back({e.tick, in, hp});
        }
        if (v.empty()) v.push_back({0, header_char, header_hp});
        else if (v.back().ch == header_char && !v.back().hp_max) v.back().hp_max = header_hp;
        for (size_t i = 0; i < v.size(); i++) {   // a highest HP nobody sent: the most he had
            if (v[i].hp_max) continue;
            for (int t = std::max(0, find(v[i].from)); t < static_cast<int>(ticks.size()) && (i + 1 == v.size() || ticks[t].tick < v[i + 1].from); t++)
                if (const Fighter* p = at(t, f)) v[i].hp_max = std::max<int>(v[i].hp_max, p->hp);
        }
        return v;
    }
    const Fighter* at(int i, int f) const {
        if (i < 0 || i >= static_cast<int>(ticks.size()) || f < 0 || f >= ticks[i].n) return nullptr;
        return &fighters[ticks[i].first + f];
    }

private:
    static constexpr size_t FSIZE = 22, NFIELD = 13;
    static constexpr uint8_t SIZES[NFIELD] = {2, 2, 2, 1, 2, 2, 2, 2, 2, 1, 1, 2, 1};
    std::vector<uint8_t> raw_;         // the newest tick's fighters, as sent

    static Fighter unpack(const uint8_t* p) {
        auto u = [&](int o) { return static_cast<uint16_t>(p[o] | p[o + 1] << 8); };
        auto s = [&](int o) { return static_cast<int16_t>(u(o)); };
        Fighter f;
        f.x = s(0) / 32.f; f.y = s(2) / 32.f; f.z = s(4) / 32.f; f.yaw = p[6];
        f.script = u(7); f.motion = u(9); f.mtime = u(11); f.hp = u(13); f.brv = s(15);
        f.ex = p[17]; f.assist = p[18]; f.flags = u(19); f.target = p[21];
        return f;
    }
    bool push(uint32_t tick) {
        if (!ticks.empty() && tick <= ticks.back().tick) return true;   // a live rejoin repeats the last ticks
        Tick t; t.tick = tick; t.first = static_cast<uint32_t>(fighters.size()); t.n = static_cast<uint8_t>(raw_.size() / FSIZE);
        for (size_t i = 0; i < raw_.size(); i += FSIZE) fighters.push_back(unpack(&raw_[i]));
        ticks.push_back(t);
        return true;
    }
    bool key(const uint8_t* r, size_t n) {
        if (n < 6 + FSIZE || (n - 6) % FSIZE || (n - 6) / FSIZE > 32) return false;
        uint32_t t; std::memcpy(&t, r + 1, 4);
        raw_.assign(r + 6, r + n);
        return push(t);
    }
    bool delta(const uint8_t* r, size_t n) {
        if (n < 6 || raw_.empty()) return false;
        uint32_t t; std::memcpy(&t, r + 1, 4);
        size_t o = 6;
        for (size_t f = 0; f < raw_.size(); f += FSIZE) {
            if (o + 2 > n) return false;
            const uint32_t mask = r[o] | r[o + 1] << 8; o += 2;
            size_t at = f;
            for (size_t j = 0; j < NFIELD; at += SIZES[j], j++) {
                if (!(mask >> j & 1)) continue;
                if (o + SIZES[j] > n) return false;
                std::memcpy(&raw_[at], r + o, SIZES[j]); o += SIZES[j];
            }
        }
        return o == n && push(t);
    }
    bool entities(const uint8_t* r, size_t n) {   // u32 tick, u8 count, count x {slot, owner, kind, u16 type, gen, i16 x y z, yaw, pitch, state, life, scale}
        if (n < 6 || n != 6 + size_t(17) * r[5]) return false;
        Ents e; std::memcpy(&e.tick, r + 1, 4);
        for (const uint8_t* p = r + 6; p < r + n; p += 17) {
            const uint16_t type = static_cast<uint16_t>(p[3] | p[4] << 8);
            if (p[2] == 7) e.stage_brv = type;
            if (p[2] == 4 && p[1] < MAXF && p[16] == 1) {   // an assist, its script id in state / life
                Assist& a = e.assist[p[1]]; int16_t v[3]; std::memcpy(v, p + 6, 6);
                a.on = true; a.x = v[0] / 32.f; a.y = v[1] / 32.f; a.z = v[2] / 32.f; a.yaw = p[12]; a.script = static_cast<uint16_t>(p[14] | p[15] << 8);
            }
        }
        if (!ents.empty() && e.tick < ents.back().tick) return true;
        ents.push_back(e);
        return true;
    }
    bool event(const uint8_t* r, size_t n) {
        if (n < 13 || n < size_t(13) + r[12]) return false;
        Event e; std::memcpy(&e.tick, r + 1, 4); e.type = r[5]; e.a = r[6]; e.b = r[7]; std::memcpy(&e.value, r + 8, 4);
        e.extra.assign(reinterpret_cast<const char*>(r + 13), r[12]);
        events.push_back(std::move(e));
        return true;
    }
};

// The characters of a fighter without those `known` refuses (the one before stays on the stage instead). Never empty.
template <class F> std::vector<Stream::Body> known_bodies(std::vector<Stream::Body> v, int header_char, int header_hp, F known) {
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Stream::Body& b) { return !known(b.ch); }), v.end());
    if (v.empty()) v.push_back({0, header_char, header_hp});
    v[0].from = 0;
    return v;
}

}  // namespace watch
