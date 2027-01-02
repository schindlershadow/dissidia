// games/dissidia/runtime/ability_merge.cpp — see ability_merge.h. A line-by-line port of tools/ability_add.py apply().
#include "ability_merge.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace dissidia {
namespace {

using Bytes = std::vector<uint8_t>;

constexpr size_t kChrp = 0x90, kObj = 0x44, kAblt = 40, kWpnp = 0x3c, kLevel = 8;
constexpr uint32_t kMpkKeepAlign = 256;
constexpr uint16_t kFree = 0xFFFF;
const int kChrlIds[3] = {2, 4, 6};
const int kWpnpIdFields[4] = {8, 0x2a, 0x2c, 0x2e};
const uint16_t kKey[16] = {0xED98, 0x90AB, 0x5E28, 0x8442, 0x32B1, 0x2DDA, 0xA657, 0xC8BF,
                           0x0033, 0x579A, 0xF227, 0x4B4C, 0x36A7, 0x927D, 0x739D, 0x84CE};
const char* const kLangs[] = {"en", "fr", "de", "it", "es", "jp"};

uint16_t u16(const Bytes& d, size_t o) { return uint16_t(d[o] | d[o + 1] << 8); }
uint32_t u32(const Bytes& d, size_t o) { return uint32_t(d[o]) | uint32_t(d[o + 1]) << 8 | uint32_t(d[o + 2]) << 16 | uint32_t(d[o + 3]) << 24; }
void put16(Bytes& d, size_t o, uint16_t v) { d[o] = v & 0xFF; d[o + 1] = v >> 8; }
void app16(Bytes& d, uint16_t v) { d.push_back(v & 0xFF); d.push_back(v >> 8); }
void app32(Bytes& d, uint32_t v) { for (int i = 0; i < 4; i++) d.push_back(uint8_t(v >> (8 * i))); }
void append(Bytes& d, const Bytes& s) { d.insert(d.end(), s.begin(), s.end()); }
Bytes slice(const Bytes& d, size_t a, size_t n) { return Bytes(d.begin() + a, d.begin() + a + n); }

struct Fail { std::string msg; };
void need(bool ok, const std::string& msg) { if (!ok) throw Fail{msg}; }
void check(const Bytes& d, size_t off, size_t n, const char* what) {
    need(off <= d.size() && n <= d.size() - off, std::string(what) + ": truncated");
}

// ---- MPK / ARC containers (roster_mainbin.py mpk_unpack / mpk_pack / arc_unpack / arc_pack)
struct MpkEnt { std::string name; uint32_t extra; Bytes data; };
struct Mpk { Bytes head; std::vector<MpkEnt> ents; std::map<std::string, uint32_t> offsets; };

Mpk mpk_unpack(const Bytes& d) {
    need(d.size() >= 16 && std::memcmp(d.data(), "MPK ", 4) == 0, "not an MPK archive");
    Mpk m;
    m.head = slice(d, 0, 8);
    const uint32_t cnt = u32(d, 8);
    check(d, 0x10, size_t(cnt) * 16, "MPK table");
    for (uint32_t i = 0; i < cnt; i++) {
        const uint32_t no = u32(d, 0x10 + 16 * i), dof = u32(d, 0x14 + 16 * i), sz = u32(d, 0x18 + 16 * i), ex = u32(d, 0x1C + 16 * i);
        check(d, dof, sz, "MPK member");
        need(no < d.size(), "MPK name");
        MpkEnt e;
        for (size_t p = no; p < d.size() && d[p]; p++) e.name.push_back(char(d[p]));
        e.extra = ex;
        e.data = slice(d, dof, sz);
        m.offsets[e.name] = dof;
        m.ents.push_back(std::move(e));
    }
    return m;
}

Bytes mpk_pack(const Mpk& m, bool keep) {
    const size_t n = m.ents.size();
    Bytes names;
    std::vector<size_t> offs;
    const size_t name_base = 0x10 + 16 * n;
    for (const MpkEnt& e : m.ents) {
        offs.push_back(name_base + names.size());
        names.insert(names.end(), e.name.begin(), e.name.end());
        names.push_back(0);
    }
    const size_t data_base = (name_base + names.size() + 15) & ~size_t(15);
    Bytes table, body;
    size_t out_pos = data_base;
    for (size_t i = 0; i < n; i++) {
        const MpkEnt& e = m.ents[i];
        out_pos = (out_pos + 15) & ~size_t(15);
        if (keep) {
            auto k = m.offsets.find(e.name);
            if (k != m.offsets.end()) {
                // python: out_pos += (keep - out_pos) % ALIGN (non-negative modulo)
                const int64_t diff = int64_t(k->second) - int64_t(out_pos);
                out_pos += size_t(((diff % int64_t(kMpkKeepAlign)) + kMpkKeepAlign) % kMpkKeepAlign);
            }
        }
        app32(table, uint32_t(offs[i])); app32(table, uint32_t(out_pos)); app32(table, uint32_t(e.data.size())); app32(table, e.extra);
        body.resize(out_pos - data_base, 0);
        append(body, e.data);
        out_pos += e.data.size();
    }
    body.resize(body.size() + ((16 - (data_base + body.size()) % 16) % 16), 0);
    Bytes out = m.head;
    app32(out, uint32_t(n)); app32(out, 0);
    append(out, table); append(out, names);
    out.resize(data_base, 0);
    append(out, body);
    return out;
}

struct ArcEnt { std::string tag; uint32_t flag; Bytes data; };
struct Arc { Bytes head; std::vector<ArcEnt> ents; };

Arc arc_unpack(const Bytes& d) {
    need(d.size() >= 16 && std::memcmp(d.data(), "ARC", 3) == 0, "not an ARC archive");
    Arc a;
    a.head = slice(d, 0, 4);
    const uint32_t cnt = u32(d, 4);
    check(d, 16, size_t(cnt) * 16, "ARC table");
    for (uint32_t i = 0; i < cnt; i++) {
        const size_t o = 16 + 16 * i;
        const uint32_t off = u32(d, o + 8), sz = u32(d, o + 12);
        check(d, off, sz, "ARC member");
        ArcEnt e;
        e.flag = u32(d, o);
        e.tag.assign(reinterpret_cast<const char*>(&d[o + 4]), 4);
        e.data = slice(d, off, sz);
        a.ents.push_back(std::move(e));
    }
    return a;
}

Bytes arc_pack(const Arc& a) {
    const size_t n = a.ents.size();
    size_t pos = 16 + 16 * n;
    Bytes table, body;
    for (const ArcEnt& e : a.ents) {
        const size_t pad = (4 - pos % 4) % 4;
        body.resize(body.size() + pad, 0);
        pos += pad;
        app32(table, e.flag);
        table.insert(table.end(), e.tag.begin(), e.tag.end());
        app32(table, uint32_t(pos)); app32(table, uint32_t(e.data.size()));
        append(body, e.data);
        pos += e.data.size();
    }
    Bytes out = a.head;
    app32(out, uint32_t(n));
    out.resize(out.size() + 8, 0);
    append(out, table); append(out, body);
    return out;
}

ArcEnt& arc_find(Arc& a, const char* tag) {
    for (ArcEnt& e : a.ents) if (e.tag == tag) return e;
    throw Fail{std::string("no ") + tag + " member"};
}
MpkEnt& mpk_find(Mpk& m, const char* name) {
    for (MpkEnt& e : m.ents) if (e.name == name) return e;
    throw Fail{std::string("no ") + name + " member"};
}

// ---- 'chrl' / 'amas' level tables
struct LevelRow { uint32_t w3 = 0; std::vector<Bytes> ents; };
struct LevelTable { Bytes head; std::map<uint32_t, LevelRow> rows; };

LevelTable level_parse(const Bytes& b, const char* tag) {
    need(b.size() >= 16, std::string(tag) + ": too short");
    LevelTable t;
    t.head = slice(b, 0, 16);
    const uint32_t n = u32(b, 8);
    size_t pos = 16 + 16 * size_t(n);
    check(b, 16, 16 * size_t(n), tag);
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t cid = u32(b, 16 + 16 * k), cnt = u32(b, 20 + 16 * k), off = u32(b, 24 + 16 * k), w3 = u32(b, 28 + 16 * k);
        need(off == pos && !t.rows.count(cid) && (t.rows.empty() || cid > t.rows.rbegin()->first), std::string(tag) + ": unexpected layout");
        check(b, off, size_t(cnt) * kLevel, tag);
        LevelRow r;
        r.w3 = w3;
        for (uint32_t j = 0; j < cnt; j++) r.ents.push_back(slice(b, off + kLevel * j, kLevel));
        t.rows[cid] = std::move(r);
        pos += kLevel * size_t(cnt);
    }
    need(pos == b.size(), std::string(tag) + ": bytes after the last entry");
    return t;
}

Bytes level_bytes(const LevelTable& t) {
    const size_t base = 16 + 16 * t.rows.size();
    Bytes index, body;
    for (const auto& kv : t.rows) {
        app32(index, kv.first); app32(index, uint32_t(kv.second.ents.size())); app32(index, uint32_t(base + body.size())); app32(index, kv.second.w3);
        for (const Bytes& e : kv.second.ents) append(body, e);
    }
    Bytes out = slice(t.head, 0, 8);
    app32(out, uint32_t(t.rows.size()));
    append(out, slice(t.head, 12, 4));
    append(out, index); append(out, body);
    return out;
}

// ---- main.bin tables
struct Main {
    Mpk mpk;
    Arc sys, battle;
    Bytes chrp_head, ablt_head, obj_head, wp_head;
    std::vector<Bytes> chrp, ablt, obj, wpnp;
    LevelTable chrl, amas;

    explicit Main(const Bytes& data) {
        mpk = mpk_unpack(data);
        sys = arc_unpack(mpk_find(mpk, "system.bin").data);
        const Bytes& cp = arc_find(sys, "chrp").data;
        need(cp.size() >= 8, "chrp");
        chrp_head = slice(cp, 0, 4);
        uint32_t n = u32(cp, 4);
        check(cp, 8, kChrp * n, "chrp");
        for (uint32_t i = 0; i < n; i++) chrp.push_back(slice(cp, 8 + kChrp * i, kChrp));
        const Bytes& ab = arc_find(sys, "ablt").data;
        need(ab.size() >= 16, "ablt");
        ablt_head = slice(ab, 0, 16);
        n = u32(ab, 8);
        check(ab, 16, kAblt * n, "ablt");
        for (uint32_t i = 0; i < n; i++) ablt.push_back(slice(ab, 16 + kAblt * i, kAblt));
        chrl = level_parse(arc_find(sys, "chrl").data, "chrl");
        amas = level_parse(arc_find(sys, "amas").data, "amas");
        const Bytes& ob = mpk_find(mpk, "objentry.bin").data;
        need(ob.size() >= 8, "objentry");
        obj_head = slice(ob, 0, 4);
        n = u32(ob, 4);
        check(ob, 8, kObj * n, "objentry");
        for (uint32_t i = 0; i < n; i++) obj.push_back(slice(ob, 8 + kObj * i, kObj));
        battle = arc_unpack(mpk_find(mpk, "battle.bin").data);
        const Bytes& wp = arc_find(battle, "wpnp").data;
        need(wp.size() >= 8, "wpnp");
        wp_head = slice(wp, 0, 4);
        n = u32(wp, 4);
        need(wp.size() == 8 + kWpnp * size_t(n), "wpnp size");
        for (uint32_t i = 0; i < n; i++) wpnp.push_back(slice(wp, 8 + kWpnp * i, kWpnp));
    }

    Bytes pack() {
        Bytes b = chrp_head;
        app32(b, uint32_t(chrp.size()));
        for (const Bytes& r : chrp) append(b, r);
        arc_find(sys, "chrp").data = b;
        b = slice(ablt_head, 0, 8);
        app32(b, uint32_t(ablt.size()));
        append(b, slice(ablt_head, 12, 4));
        for (const Bytes& r : ablt) append(b, r);
        arc_find(sys, "ablt").data = b;
        arc_find(sys, "chrl").data = level_bytes(chrl);
        arc_find(sys, "amas").data = level_bytes(amas);
        b = obj_head;
        app32(b, uint32_t(obj.size()));
        for (const Bytes& r : obj) append(b, r);
        mpk_find(mpk, "objentry.bin").data = b;
        b = wp_head;
        app32(b, uint32_t(wpnp.size()));
        for (const Bytes& r : wpnp) append(b, r);
        arc_find(battle, "wpnp").data = b;
        mpk_find(mpk, "system.bin").data = arc_pack(sys);
        mpk_find(mpk, "battle.bin").data = arc_pack(battle);
        return mpk_pack(mpk, true);
    }
};

uint16_t rid(const Bytes& r) { return u16(r, 0); }

// ---- mess text tables (mess_text.py) and mess paks (menu_pack.py)
using Texts = std::vector<std::u16string>;

Texts text_records(const Bytes& e) {
    Texts out;
    need(e.size() >= 4, "text table too short");
    if (std::memcmp(e.data(), "OFF4", 4) == 0) {
        const uint32_t cnt = u32(e, 4);
        check(e, 8, 4 * size_t(cnt), "OFF4 table");
        for (uint32_t i = 0; i < cnt; i++) {
            const size_t o = 4 * size_t(u32(e, 8 + 4 * i));
            check(e, o, 4, "OFF4 record");
            const uint32_t n = u32(e, o);
            check(e, o + 4, n, "OFF4 record");
            std::u16string s;
            for (uint32_t j = 0; j < n / 2; j++) s.push_back(char16_t(u16(e, o + 4 + 2 * j) ^ kKey[(i + j) % 16]));
            while (!s.empty() && s.back() == 0) s.pop_back();
            out.push_back(std::move(s));
        }
        return out;
    }
    const uint32_t cnt = u16(e, 0);
    check(e, 2, 2 * size_t(cnt), "text table");
    for (uint32_t i = 0; i < cnt; i++) {
        const size_t a = size_t(u16(e, 2 + 2 * i)) * 2;
        check(e, a, 2, "text record");
        const uint32_t n = u16(e, a);
        check(e, a + 2, n, "text record");
        std::u16string s;
        for (uint32_t j = 0; j < n / 2; j++) s.push_back(char16_t(u16(e, a + 2 + 2 * j) ^ kKey[(i + j) % 16]));
        while (!s.empty() && s.back() == 0) s.pop_back();
        out.push_back(std::move(s));
    }
    return out;
}

bool plain_fits(const Texts& t) {
    size_t pos = 1 + t.size();
    for (size_t i = 0; i + 1 < t.size(); i++) pos += 1 + t[i].size() + 1;
    return pos <= 0xFFFF;
}

Bytes text_build_plain(const Texts& t) {
    std::vector<Bytes> recs;
    for (size_t i = 0; i < t.size(); i++) {
        std::u16string u = t[i];
        u.push_back(0);
        Bytes r;
        app16(r, uint16_t(2 * u.size()));
        for (size_t j = 0; j < u.size(); j++) app16(r, uint16_t(u[j]) ^ kKey[(i + j) % 16]);
        recs.push_back(std::move(r));
    }
    Bytes out;
    app16(out, uint16_t(t.size()));
    size_t pos = 1 + t.size();
    for (const Bytes& r : recs) { app16(out, uint16_t(pos)); pos += r.size() / 2; }
    for (const Bytes& r : recs) append(out, r);
    return out;
}

Bytes text_build_off4(const Texts& t) {
    Bytes body, offs;
    const size_t base = 8 + 4 * t.size();
    for (size_t i = 0; i < t.size(); i++) {
        std::u16string u = t[i];
        u.push_back(0);
        if (u.size() % 2) u.push_back(0);
        app32(offs, uint32_t((base + body.size()) / 4));
        app32(body, uint32_t(2 * u.size()));
        for (size_t j = 0; j < u.size(); j++) app16(body, uint16_t(u[j]) ^ kKey[(i + j) % 16]);
    }
    Bytes out{'O', 'F', 'F', '4'};
    app32(out, uint32_t(t.size()));
    append(out, offs); append(out, body);
    return out;
}

Bytes text_build_fit(const Texts& t) { return plain_fits(t) ? text_build_plain(t) : text_build_off4(t); }

struct MessPak { Bytes magic; uint16_t ver; uint32_t base; std::vector<Bytes> blobs; };

MessPak pak_parse(const Bytes& d) {
    need(d.size() >= 16 && (std::memcmp(d.data(), "menu pak", 8) == 0 || std::memcmp(d.data(), "mess pak", 8) == 0), "not a menu/mess pak");
    MessPak p;
    p.magic = slice(d, 0, 8);
    p.ver = u16(d, 8);
    const uint16_t n = u16(d, 10);
    p.base = u32(d, 12);
    check(d, 0x10, 8 * size_t(n), "pak table");
    for (uint16_t i = 0; i < n; i++) {
        const uint32_t off = u32(d, 0x10 + 8 * i), sz = u32(d, 0x14 + 8 * i);
        check(d, off, sz, "pak entry");
        p.blobs.push_back(slice(d, off, sz));
    }
    return p;
}

Bytes pak_build(const MessPak& p) {
    const size_t n = p.blobs.size();
    Bytes out = p.magic;
    app16(out, p.ver); app16(out, uint16_t(n)); app32(out, p.base);
    size_t pos = 0x10 + 8 * n;
    Bytes table, body;
    body.resize((16 - pos % 16) % 16, 0x77);
    pos += (16 - pos % 16) % 16;
    for (const Bytes& b : p.blobs) {
        if (b.empty()) { app32(table, uint32_t((pos + 15) & ~size_t(15))); app32(table, 0); continue; }
        const size_t pad = (16 - pos % 16) % 16;
        body.resize(body.size() + pad, 0x77);
        pos += pad;
        app32(table, uint32_t(pos)); app32(table, uint32_t(b.size()));
        append(body, b);
        pos += b.size();
    }
    body.resize(body.size() + (16 - pos % 16) % 16, 0x77);
    append(out, table); append(out, body);
    return out;
}

std::string hex_s(unsigned v, int w) { char b[16]; std::snprintf(b, sizeof b, "%0*X", w, v); return b; }

Bytes from_hex(const std::string& s) {
    Bytes out;
    need(s.size() % 2 == 0, "odd hex");
    for (size_t i = 0; i < s.size(); i += 2) {
        auto dg = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        const int a = dg(s[i]), b = dg(s[i + 1]);
        need(a >= 0 && b >= 0, "bad hex");
        out.push_back(uint8_t(a << 4 | b));
    }
    return out;
}
long num(const std::string& s, int base = 10) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, base);
    need(!s.empty() && end && *end == 0, "bad number '" + s + "'");
    return v;
}

}  // namespace

namespace {
std::string hex_lower(const Bytes& b) { std::string s; for (uint8_t x : b) { char t[4]; std::snprintf(t, sizeof t, "%02x", x); s += t; } return s; }
// own ability id (high byte `from`) -> the same ability of `to`
uint16_t moved_id(uint16_t v, int from, int to) { return v != 0xFFFF && (v >> 8) == from ? uint16_t((to << 8) | (v & 0xFF)) : v; }
void move_ids(Bytes& r, const int* fields, int n, int from, int to) { for (int i = 0; i < n; i++) put16(r, fields[i], moved_id(u16(r, fields[i]), from, to)); }
const int kChrlAmasIds[2][3] = {{2, 4, 6}, {0, 4, 6}};
}  // namespace

bool menu_pak_parse(const std::vector<uint8_t>& d, MenuPak* out, std::string* err) {
    try { MessPak p = pak_parse(d); out->magic = p.magic; out->ver = p.ver; out->base = p.base; out->blobs = std::move(p.blobs); return true; }
    catch (const Fail& f) { if (err) *err = f.msg; return false; }
}
std::vector<uint8_t> menu_pak_build(const MenuPak& m) { MessPak p; p.magic = m.magic; p.ver = m.ver; p.base = m.base; p.blobs = m.blobs; return pak_build(p); }
bool mess_text_records(const std::vector<uint8_t>& e, std::vector<std::u16string>* out, std::string* err) {
    try { *out = text_records(e); return true; } catch (const Fail& f) { if (err) *err = f.msg; return false; }
}
std::vector<uint8_t> mess_text_build(const std::vector<std::u16string>& t) { return text_build_fit(t); }

void ability_adds_relocate(AbilityAdds* a, int to) {
    const int from = a->built_charid;
    if (from <= 0 || from == to) { a->built_charid = to > 0 ? to : from; return; }
    try {
        for (auto& t : a->ops) {
            const std::string& k = t.at(0);
            if (k == "chrp") { Bytes r = from_hex(t.at(1)); if (r.size() == kChrp && r[0] == from) { r[0] = uint8_t(to); t[1] = hex_lower(r); } }
            else if (k == "obj" && t.size() >= 4 && t[1] != "drop") { Bytes r = from_hex(t[3]); if (r.size() == kObj && r[6] == from) { r[6] = uint8_t(to); t[3] = hex_lower(r); } }
            else if (k == "wpnp" && t.size() >= 3) { Bytes r = from_hex(t[2]); if (r.size() == kWpnp && u16(r, 4) == from) { put16(r, 4, uint16_t(to)); t[2] = hex_lower(r); } }
            else if (k == "ablt") {
                if (t.at(1) == "drop") { t[2] = hex_s(moved_id(uint16_t(num(t[2], 16)), from, to), 4); continue; }
                Bytes r = from_hex(t[1]);
                if (r.size() != kAblt) continue;
                const int f[3] = {0, 6, 8};
                move_ids(r, f, 3, from, to);
                if (r[0x1B] == from) r[0x1B] = uint8_t(to);
                t[1] = hex_lower(r);
            } else if (k == "chrl" || k == "amas") {
                const int ti = k == "chrl" ? 0 : 1;
                const std::string& op = t.at(1);
                if (long(num(t.at(2))) == from) t[2] = std::to_string(to);
                auto fix8 = [&](std::string& s) { Bytes r = from_hex(s); if (r.size() == kLevel) { move_ids(r, kChrlAmasIds[ti], 3, from, to); s = hex_lower(r); } };
                if (op == "row" && t.size() > 4) {
                    std::string out, s = t[4];
                    size_t p = 0;
                    while (p < s.size()) { size_t q = s.find(',', p); if (q == std::string::npos) q = s.size(); std::string e = s.substr(p, q - p); if (!e.empty()) fix8(e); out += (out.empty() ? "" : ",") + e; p = q + 1; }
                    t[4] = out;
                } else if (k == "amas" && (op == "add" || op == "drop")) fix8(t.at(3));
                else if (op == "learn") t.at(5) = hex_s(moved_id(uint16_t(num(t[5], 16)), from, to), 4);
                else if (op == "unlearn") t.at(3) = hex_s(moved_id(uint16_t(num(t[3], 16)), from, to), 4);
            }
        }
    } catch (const Fail&) {} catch (const std::out_of_range&) {}
    a->built_charid = to;
}

std::vector<uint16_t> AbilityAdds::ability_ids() const {
    std::vector<uint16_t> ids;
    for (const auto& t : ops)
        if (t.size() >= 2 && t[0] == "ablt" && t[1] != "drop") {
            try { const Bytes r = from_hex(t[1]); if (r.size() == kAblt) ids.push_back(rid(r)); } catch (const Fail&) {}
        }
    return ids;
}

bool ability_adds_parse(const std::string& text, const std::string& folder, AbilityAdds* out, std::string* err) {
    try {
        AbilityAdds a;
        a.folder = folder;
        std::istringstream in(text);
        std::string ln;
        while (std::getline(in, ln)) {
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            if (ln.empty() || ln[0] == '#' || ln.compare(0, 13, "abilities.add") == 0) continue;
            std::vector<std::string> t;
            size_t p = 0;
            while (true) {
                const size_t q = ln.find(' ', p);
                if (q == std::string::npos) { t.push_back(ln.substr(p)); break; }
                t.push_back(ln.substr(p, q - p));
                p = q + 1;
            }
            if (t[0] == "built-charid") a.built_charid = int(num(t.at(1)));
            else if (t[0] == "names-base") a.names_base = uint32_t(num(t.at(1)));
            else if (t[0] == "help-base") a.help_base = uint32_t(num(t.at(1)));
            else if (t[0] == "name" || t[0] == "help") {
                size_t s = 0;
                for (int k = 0; k < 3; k++) { s = ln.find(' ', s); if (s == std::string::npos) break; s++; }
                const std::string raw = s == std::string::npos ? std::string() : ln.substr(s);
                std::u16string u;
                for (size_t i = 0; i < raw.size();) {   // the file is ASCII with \n, \\ and \uXXXX escapes
                    if (raw[i] != '\\') { u.push_back(char16_t((unsigned char)raw[i])); i++; continue; }
                    need(i + 1 < raw.size(), "bad escape");
                    if (raw[i + 1] == 'n') { u.push_back(u'\n'); i += 2; }
                    else if (raw[i + 1] == '\\') { u.push_back(u'\\'); i += 2; }
                    else if (raw[i + 1] == 'u' && i + 6 <= raw.size()) { u.push_back(char16_t(num(raw.substr(i + 2, 4), 16))); i += 6; }
                    else throw Fail{"bad escape"};
                }
                (t[0] == "name" ? a.names : a.helps)[t.at(1)][int(num(t.at(2)))] = u;
            } else a.ops.push_back(t);
        }
        *out = std::move(a);
        return true;
    } catch (const Fail& f) { if (err) *err = f.msg; }
    catch (const std::out_of_range&) { if (err) *err = "short line"; }
    return false;
}

std::vector<uint8_t> main_bin_objentry(const std::vector<uint8_t>& main) {
    try { Mpk m = mpk_unpack(main); return mpk_find(m, "objentry.bin").data; } catch (const std::exception&) { return {}; }
}

bool ability_merge(const MergeFiles& base, const std::vector<AbilityAdds>& adds, MergeFiles* out, std::string* log, std::string* err) {
    auto say = [&](const std::string& s) { if (log) *log += s + "\n"; };
    try {
        Main m(base.main);
        std::map<std::string, Texts> names, helps;   // lang -> records
        for (const char* g : kLangs) {
            const std::string arc = std::string("general_archive/main/") + g + "/main_lang.bin", pak = std::string("text/") + g + "/mess_pk_customize_ability_0.bin";
            auto a = base.text.find(arc), p = base.text.find(pak);
            if (a == base.text.end() || p == base.text.end()) continue;
            Mpk mm = mpk_unpack(a->second);
            names[g] = text_records(mpk_find(mm, "ability.bin").data);
            const MessPak mp = pak_parse(p->second);
            need(!mp.blobs.empty(), "help pack without entries");
            helps[g] = text_records(mp.blobs[0]);
        }
        bool added_text = false;
        std::map<std::pair<char, int>, std::string> owner;   // ('c', charId) / ('a', ability id) -> folder
        for (const AbilityAdds& ad : adds) {
            const std::string tag = ad.folder.empty() ? "?" : ad.folder;
            size_t n0 = 0, h0 = 0;
            for (auto& kv : names) n0 = std::max(n0, kv.second.size());
            for (auto& kv : helps) h0 = std::max(h0, kv.second.size());
            auto count = [](const std::map<std::string, std::map<int, std::u16string>>& d) {
                int k = -1;
                for (const auto& kv : d) if (!kv.second.empty()) k = std::max(k, kv.second.rbegin()->first);
                return size_t(k + 1);
            };
            const size_t kn = count(ad.names), kh = count(ad.helps);
            if (kn || kh) {
                added_text = true;
                auto fill = [](std::map<std::string, Texts>& tabs, const std::map<std::string, std::map<int, std::u16string>>& src, size_t start, size_t k) {
                    for (auto& kv : tabs) {
                        const std::map<int, std::u16string>* s = nullptr;
                        auto f = src.find(kv.first);
                        if (f != src.end() && !f->second.empty()) s = &f->second;
                        else if ((f = src.find("en")) != src.end() && !f->second.empty()) s = &f->second;
                        else if (!src.empty()) s = &src.begin()->second;   // python: next(iter(values)) (dict order = file order; one language in practice)
                        kv.second.resize(start);
                        for (size_t i = 0; i < k; i++) {
                            const std::u16string* t = nullptr;
                            if (s) { auto it = s->find(int(i)); if (it != s->end()) t = &it->second; }
                            kv.second.push_back(t ? *t : std::u16string());
                        }
                    }
                };
                if (kn) fill(names, ad.names, n0, kn); else fill(names, ad.names, n0, 0);
                if (kh) fill(helps, ad.helps, h0, kh); else fill(helps, ad.helps, h0, 0);
            }
            std::map<long, long> idmap;
            bool char_skipped = false;   // a character slot another folder took: its objects, weapon rows and abilities are not added either
            long objn = -1;
            int ops_done = 0, ops_skipped = 0;
            for (const auto& t : ad.ops) {
                const std::string& k = t.at(0);
                if (k == "chrp") {
                    Bytes r = from_hex(t.at(1));
                    need(r.size() == kChrp, "chrp size");
                    auto o = owner.find({'c', r[0]});
                    if (o != owner.end()) { say("[MERGE] " + tag + ": charId " + std::to_string(r[0]) + " already added by " + o->second + ": skipped"); ops_skipped++; char_skipped = true; continue; }
                    owner[{'c', r[0]}] = tag;
                    size_t at = 0, idx = m.chrp.size();
                    for (size_t i = 0; i < m.chrp.size(); i++) { if (m.chrp[i][0] == r[0]) idx = i; if (m.chrp[i][0] < r[0]) at++; }
                    if (idx < m.chrp.size()) m.chrp[idx] = r; else m.chrp.insert(m.chrp.begin() + at, r);
                    ops_done++;
                } else if ((k == "obj" || k == "wpnp" || k == "ablt") && char_skipped) {
                    ops_skipped++;
                } else if (k == "obj") {
                    const std::string& op = t.at(1);
                    if (op == "drop") {
                        const long id = num(t.at(2));
                        m.obj.erase(std::remove_if(m.obj.begin(), m.obj.end(), [&](const Bytes& r) { return rid(r) == id; }), m.obj.end());
                        ops_done++;
                        continue;
                    }
                    Bytes r = from_hex(t.at(3));
                    need(r.size() == kObj, "obj size");
                    if (op == "replace") {
                        for (Bytes& x : m.obj) if (rid(x) == num(t.at(2))) x = r;
                    } else {
                        if (objn < 0) { long mx = 0; for (const Bytes& x : m.obj) mx = std::max<long>(mx, rid(x)); objn = mx + 1; }
                        idmap[num(t.at(2))] = objn;
                        put16(r, 0, uint16_t(objn));
                        objn++;
                        m.obj.push_back(r);
                    }
                    ops_done++;
                } else if (k == "wpnp") {
                    const long i = num(t.at(1));
                    if (size_t(i) != m.wpnp.size()) { say("[MERGE] " + tag + ": wpnp row " + std::to_string(i) + ": the base has " + std::to_string(m.wpnp.size()) + " rows: skipped"); ops_skipped++; continue; }
                    Bytes r = from_hex(t.at(2));
                    need(r.size() == kWpnp, "wpnp size");
                    for (int f : kWpnpIdFields) { auto it = idmap.find(u16(r, f)); if (it != idmap.end()) put16(r, f, uint16_t(it->second)); }
                    m.wpnp.push_back(r);
                    ops_done++;
                } else if (k == "ablt") {
                    if (t.at(1) == "drop") {
                        const long id = num(t.at(2), 16);
                        m.ablt.erase(std::remove_if(m.ablt.begin(), m.ablt.end(), [&](const Bytes& r) { return rid(r) == id; }), m.ablt.end());
                        ops_done++;
                        continue;
                    }
                    Bytes r = from_hex(t.at(1));
                    need(r.size() == kAblt, "ablt size");
                    const int id = rid(r);
                    auto o = owner.find({'a', id});
                    if (o != owner.end()) { say("[MERGE] " + tag + ": ability " + hex_s(id, 4) + " already added by " + o->second + ": skipped"); ops_skipped++; continue; }
                    owner[{'a', id}] = tag;
                    const struct { int f; uint32_t base; size_t start, cnt; } tx[2] = {{2, ad.names_base, n0, kn}, {4, ad.help_base, h0, kh}};
                    for (const auto& x : tx) {
                        const uint32_t v = u16(r, x.f);
                        if (x.base <= v && v < x.base + x.cnt) put16(r, x.f, uint16_t(x.start + v - x.base));
                    }
                    size_t at = 0, idx = m.ablt.size();
                    for (size_t i = 0; i < m.ablt.size(); i++) { if (rid(m.ablt[i]) == id) idx = i; if (rid(m.ablt[i]) < id) at++; }
                    if (idx < m.ablt.size()) m.ablt[idx] = r; else m.ablt.insert(m.ablt.begin() + at, r);
                    ops_done++;
                } else if (k == "chrl" || k == "amas") {
                    LevelTable& tab = k == "chrl" ? m.chrl : m.amas;
                    const std::string& op = t.at(1);
                    const uint32_t cid = uint32_t(num(t.at(2)));
                    if (op == "row") {
                        if (tab.rows.count(cid)) { say("[MERGE] " + tag + ": " + k + " row " + std::to_string(cid) + " exists: skipped"); ops_skipped++; continue; }
                        LevelRow row;
                        row.w3 = uint32_t(num(t.at(3), 16));
                        if (t.size() > 4) {
                            size_t p = 0;
                            const std::string& s = t[4];
                            while (p < s.size()) {
                                size_t q = s.find(',', p);
                                if (q == std::string::npos) q = s.size();
                                if (q > p) row.ents.push_back(from_hex(s.substr(p, q - p)));
                                p = q + 1;
                            }
                        }
                        tab.rows[cid] = std::move(row);
                    } else if (k == "amas" && op == "add") {
                        auto it = tab.rows.find(cid);
                        if (it != tab.rows.end()) it->second.ents.push_back(from_hex(t.at(3)));
                    } else if (k == "amas" && op == "drop") {
                        auto it = tab.rows.find(cid);
                        if (it != tab.rows.end()) {
                            const Bytes e = from_hex(t.at(3));
                            auto f = std::find(it->second.ents.begin(), it->second.ents.end(), e);
                            if (f != it->second.ents.end()) it->second.ents.erase(f);
                        }
                    } else if (op == "learn") {
                        const int lv = int(num(t.at(3))), fl = int(num(t.at(4)));
                        const uint16_t aid = uint16_t(num(t.at(5), 16));
                        auto it = tab.rows.find(cid);
                        if (it == tab.rows.end()) continue;
                        std::vector<Bytes>& ents = it->second.ents;
                        Bytes* e = nullptr;
                        for (Bytes& x : ents) if (x[0] == lv) { e = &x; break; }
                        int slot = -1;
                        if (e) for (int f : kChrlIds) if (u16(*e, f) == kFree) { slot = f; break; }
                        bool has = false;
                        for (const Bytes& x : ents) for (int f : kChrlIds) if (u16(x, f) == aid) has = true;
                        if (has) {}
                        else if (slot >= 0) put16(*e, slot, aid);
                        else {
                            Bytes ne{uint8_t(lv), uint8_t(fl)};
                            app16(ne, aid); app16(ne, kFree); app16(ne, kFree);
                            ents.push_back(ne);
                            std::stable_sort(ents.begin(), ents.end(), [](const Bytes& a, const Bytes& b) { return a[0] < b[0]; });
                        }
                    } else if (op == "unlearn") {
                        const uint16_t aid = uint16_t(num(t.at(3), 16));
                        auto it = tab.rows.find(cid);
                        if (it == tab.rows.end()) continue;
                        std::vector<Bytes>& ents = it->second.ents;
                        for (Bytes& x : ents) for (int f : kChrlIds) if (u16(x, f) == aid) put16(x, f, kFree);
                        ents.erase(std::remove_if(ents.begin(), ents.end(), [](const Bytes& x) {
                                       for (int f : kChrlIds) if (u16(x, f) != kFree) return false;
                                       return true;
                                   }), ents.end());
                    }
                    ops_done++;
                }
            }
            say("[MERGE] " + tag + ": applied " + std::to_string(ops_done) + " table additions (" + std::to_string(ops_skipped) + " skipped), " +
                std::to_string(kn) + " names, " + std::to_string(kh) + " help texts");
        }
        out->main = m.pack();
        out->text.clear();
        if (added_text)
            for (auto& kv : names) {
                const std::string arc = std::string("general_archive/main/") + kv.first + "/main_lang.bin", pak = std::string("text/") + kv.first + "/mess_pk_customize_ability_0.bin";
                need(kv.second.size() <= 0x7FFF && helps[kv.first].size() <= 0x7FFF, "too many text records");
                Mpk mm = mpk_unpack(base.text.at(arc));
                mpk_find(mm, "ability.bin").data = text_build_fit(kv.second);
                Bytes a = mpk_pack(mm, false);
                need(a.size() <= 0x80000, arc + ": the game reads at most 512 KiB");
                out->text[arc] = std::move(a);
                MessPak mp = pak_parse(base.text.at(pak));
                mp.blobs[0] = text_build_fit(helps[kv.first]);
                out->text[pak] = pak_build(mp);
            }
        return true;
    } catch (const Fail& f) { if (err) *err = f.msg; }
    catch (const std::out_of_range&) { if (err) *err = "short additions line"; }
    return false;
}

namespace {
std::u16string utf16(const std::string& s) {   // (names are in the basic plane; anything else becomes '?')
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        const int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : -1;
        if (n < 0 || i + n >= s.size()) { out.push_back(u'?'); i++; continue; }
        uint32_t v = n == 0 ? c : n == 1 ? c & 0x1F : c & 0x0F;
        for (int k = 1; k <= n; k++) v = v << 6 | (uint8_t(s[i + k]) & 0x3F);
        out.push_back(char16_t(v));
        i += size_t(n) + 1;
    }
    return out;
}
// bgm_name.bin has records without text (start word 0), which a rebuild would turn into strings: the start list grows and the new records go to the end.
Bytes text_append(const Bytes& e, const Texts& add) {
    need(e.size() >= 4 && std::memcmp(e.data(), "OFF4", 4) != 0, "music names: unexpected layout");
    const size_t cnt = u16(e, 0), k = add.size();
    check(e, 2, 2 * cnt, "music names");
    need(e.size() % 2 == 0, "music names: odd size");
    Bytes out, recs = slice(e, 2 + 2 * cnt, e.size() - 2 - 2 * cnt);
    app16(out, uint16_t(cnt + k));
    for (size_t i = 0; i < cnt; i++) { const uint16_t s = u16(e, 2 + 2 * i); need(s + k <= 0xFFFF, "music names: too long"); app16(out, s ? uint16_t(s + k) : uint16_t(0)); }
    for (size_t i = 0; i < k; i++) {
        const size_t at = 1 + cnt + k + recs.size() / 2;
        need(at <= 0xFFFF, "music names: too long");
        app16(out, uint16_t(at));
        std::u16string u = add[i];
        u.push_back(0);
        app16(recs, uint16_t(2 * u.size()));
        for (size_t j = 0; j < u.size(); j++) app16(recs, uint16_t(u[j]) ^ kKey[(cnt + i + j) % 16]);
    }
    append(out, recs);
    return out;
}
}  // namespace

std::vector<MusicAdd> music_adds_parse(const std::string& text, std::string* log) {
    std::vector<MusicAdd> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream is(line);
        MusicAdd m;
        std::string name;
        bool ok = bool(is >> m.id >> m.file >> m.vol >> m.cat) && (is.peek() != ':' || bool(is.ignore() >> m.pool)) && std::getline(is >> std::ws, name) && m.id > 0 && m.id < 0x7FFF && m.vol >= 0 && m.vol <= 100 &&
                  m.cat >= 0 && m.cat <= 127 && m.file.size() < 16 && !name.empty();
        for (char c : m.file) ok &= (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        if (!ok) { if (log) *log += "bad line: " + line + "\n"; continue; }
        m.name = utf16(name);
        out.push_back(std::move(m));
    }
    return out;
}

std::vector<std::string> music_merge(MergeFiles* f, const std::vector<MusicAdd>& adds, std::string* log, std::string* err) {
    constexpr size_t kRow = 44, kRows = 256;   // FUN_0889EE60 copies the table into room for 256
    auto say = [&](const std::string& s) { if (log) *log += s + "\n"; };
    try {
        Mpk m = mpk_unpack(f->main);
        Bytes& t = mpk_find(m, "bgm_entry.bin").data;
        check(t, 0, 16, "bgm_entry.bin");
        size_t n = u32(t, 8);
        need(std::memcmp(t.data(), "BENT", 4) == 0 && n <= kRows && t.size() == 16 + n * kRow, "bgm_entry.bin: unexpected layout");
        std::map<int, bool> ids;
        std::map<std::string, bool> files;
        size_t names = 0;
        for (size_t i = 0; i < n; i++) {
            const size_t o = 16 + i * kRow;
            ids[u16(t, o)] = true;
            names = std::max(names, size_t(u16(t, o + 2)) + 1);
            std::string file;
            for (size_t p = o + 28; p < o + kRow && t[p]; p++) file.push_back(char(std::toupper(t[p])));
            files[file] = true;
        }
        std::map<std::string, Mpk> langs;
        std::map<std::string, size_t> have;
        for (auto& kv : f->text) {
            if (kv.first.find("/main_lang.bin") == std::string::npos) continue;
            Mpk l = mpk_unpack(kv.second);
            const Bytes& e = mpk_find(l, "bgm_name.bin").data;
            check(e, 0, 2, "music names");
            names = std::max(names, have[kv.first] = u16(e, 0));
            langs[kv.first] = std::move(l);
        }
        need(!langs.empty(), "no main_lang.bin");
        std::vector<std::string> out;
        Texts fresh;
        for (const MusicAdd& a : adds) {
            if (ids.count(a.id) || files.count(a.file)) { say(a.file + ": id " + std::to_string(a.id) + " or the file is in the table already, left out"); continue; }
            if (n == kRows) { say(a.file + ": the table is full (256), left out"); continue; }
            ids[a.id] = files[a.file] = true;
            const size_t at = t.size();
            t.resize(at + kRow, 0);
            put16(t, at, uint16_t(a.id));
            put16(t, at + 2, uint16_t(names + fresh.size()));
            for (int k = 0; k < 4; k++) put16(t, at + 4 + 2 * k, 0xFFFF);   // no unlock conditions
            t[at + 12] = 1; t[at + 13] = uint8_t(a.vol); t[at + 14] = uint8_t(a.cat);   // in the music picker; volume; battle category
            for (size_t i = 0; a.pool >= 0 && i < n; i++) {   // +0x10: the fighters, +0x18: the stages whose random music this is
                const size_t o = 16 + i * kRow;
                if (u16(t, o) == a.pool) { std::copy(t.begin() + o + 16, t.begin() + o + 28, t.begin() + at + 16); break; }
            }
            std::copy(a.file.begin(), a.file.end(), t.begin() + at + 28);
            fresh.push_back(a.name);
            out.push_back(a.file);
            n++;
        }
        if (out.empty()) return out;
        for (int i = 0; i < 4; i++) t[8 + i] = uint8_t(n >> (8 * i));
        std::map<std::string, Bytes> text;
        for (auto& kv : langs) {
            Texts add(names - have[kv.first]);   // the languages' lists are kept the same length
            add.insert(add.end(), fresh.begin(), fresh.end());
            Bytes& e = mpk_find(kv.second, "bgm_name.bin").data;
            e = text_append(e, add);
            text[kv.first] = mpk_pack(kv.second, false);
            need(text[kv.first].size() <= 0x80000, kv.first + ": the game reads at most 512 KiB");
        }
        f->main = mpk_pack(m, true);
        for (auto& kv : text) f->text[kv.first] = std::move(kv.second);
        return out;
    } catch (const Fail& x) { if (err) *err = x.msg; }
    return {};
}

}  // namespace dissidia
