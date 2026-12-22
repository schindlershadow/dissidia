// savetool: inspect / repair Dissidia 012 GameData saves (see ../../docs/savedata.md, "Repairing a damaged character").
//
//   savetool dump  SAVEDIR                       list the 31 character records
//   savetool diff  SAVEDIR_A SAVEDIR_B           records that differ
//   savetool transplant --from SRC --to DST --chars 11[,28] --out OUT
//   savetool verify DIR                          decrypt + hash check
//   savetool names RAMDUMP OUT.tsv               item names out of a RAM dump of your own game (for --names)
//   savetool gear SAVEDIR [--chars 11,24]        what every character wears, per set
//   savetool history DIR... [--name GameData00]  every change of a set through a row of saves; DIR may be a SAVEDATA_BACKUP folder
//   savetool restore-gear --from SRC --to DST --sets 11C[,24B] --out OUT   (equipment and accessories;
//            --whole: also the equipped abilities, assist, costume, summon; --keep-filled: an empty slot in SRC keeps DST's item)
//
// SAVEDIR = a save folder (ULUS10566GameData00) with PARAM.SFO + DISSIDIA.BIN. The save key is NOT part of this tool:
// give --key HEX32 | --key-file FILE | --eboot FILE (your decrypted EBOOT, searched for the key) | env SAVETOOL_KEY /
// SAVETOOL_EBOOT, checked in that order. --save-key FILE stores a found key so the slow search runs once.
#include "psp_savedata_crypto.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <filesystem>
#include <map>
#include <set>
#include <sys/stat.h>
using namespace std;
using V = vector<uint8_t>;
namespace sd = psp_sdcrypto;

static constexpr size_t REC = 0x778;
static constexpr int NREC = 31;
static const char* kNames[34] = {nullptr,
    "Warrior of Light", "Garland", "Firion", "The Emperor", "Onion Knight", "Cloud of Darkness", "Cecil", "Golbez", "Bartz", "Exdeath",
    "Terra", "Kefka", "Cloud", "Sephiroth", "Squall", "Ultimecia", "Zidane", "Kuja", "Tidus", "Jecht", "Shantotto", "Gabranth", "Chaos",
    "Kain", "Gilgamesh", "Tifa", "Laguna", "Yuna", "Prishe", "Vaan", "Lightning", "Feral Chaos", "Aerith"};

static V rf(const string& p) {
    V v; FILE* f = fopen(p.c_str(), "rb"); if (!f) return v;
    uint8_t b[65536]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n);
    fclose(f); return v;
}
static bool wf(const string& p, const V& v) {
    FILE* f = fopen(p.c_str(), "wb"); if (!f) return false;
    bool ok = fwrite(v.data(), 1, v.size(), f) == v.size(); fclose(f); return ok;
}
static uint32_t le(const V& v, size_t o, int n) { uint32_t r = 0; for (int i = 0; i < n; i++) r |= uint32_t(v[o + i]) << (8 * i); return r; }

static bool sfo_find(const V& s, const char* key, size_t* valoff) {
    if (s.size() < 20 || memcmp(s.data(), "\0PSF", 4)) return false;
    uint32_t kt = le(s, 8, 4), dt = le(s, 12, 4), n = le(s, 16, 4);
    for (uint32_t i = 0; i < n && 20 + 16 * (i + 1) <= s.size(); i++) {
        size_t e = 20 + 16 * i; uint16_t ko = le(s, e, 2);
        if (kt + ko < s.size() && !strcmp((const char*)&s[kt + ko], key)) { *valoff = dt + le(s, e + 12, 4); return true; }
    }
    return false;
}

struct Save {
    string dir; V sfo, bin, plain; size_t po = 0, fl = 0; int mode = 0; bool hash_ok = false, decrypted = false;
    bool load(const string& d) {
        dir = d; sfo = rf(d + "/PARAM.SFO"); bin = rf(d + "/DISSIDIA.BIN");
        if (sfo.empty() || bin.empty()) { fprintf(stderr, "%s: PARAM.SFO / DISSIDIA.BIN missing\n", d.c_str()); return false; }
        if (!sfo_find(sfo, "SAVEDATA_PARAMS", &po) || !sfo_find(sfo, "SAVEDATA_FILE_LIST", &fl) || fl + 29 > sfo.size()) {
            fprintf(stderr, "%s: not a save PARAM.SFO\n", d.c_str()); return false; }
        mode = sd::crypt_mode_from_params_flag(sfo[po]);
        return true;
    }
    bool decrypt(const uint8_t key[16]) {
        plain.clear(); hash_ok = false;
        int r = sd::decrypt_file(mode, mode, bin.data(), bin.size(), key, &sfo[fl + 13], plain, &hash_ok);
        decrypted = r == 0; return decrypted && hash_ok;
    }
};

static bool parse_hex(const string& h, uint8_t* k) {
    if (h.size() < 32) return false;
    for (int i = 0; i < 16; i++) { unsigned x; if (sscanf(h.c_str() + 2 * i, "%2x", &x) != 1) return false; k[i] = x; }
    return true;
}

// Cheap pre-filter score: decrypt only the first 4 KB (no hash check); a wrong key gives noise, the right one a
// plaintext with many zero bytes. Returns the zero-byte count (0 = reject).
static int quick_score(const Save& s, const uint8_t* key) {
    size_t n = min<size_t>(s.bin.size(), 0x1010); V p; bool ok;
    if (sd::decrypt_file(s.mode, s.mode, s.bin.data(), n, key, nullptr, p, &ok) != 0) return 0;
    int z = 0; for (uint8_t b : p) z += b == 0;
    return z > int(p.size()) / 16 ? z : 0;
}

struct KeyOpts { string key, keyfile, eboot, savekey; };
static bool find_key(const KeyOpts& o, Save& s, uint8_t key[16]) {
    string hex = o.key;
    if (hex.empty() && !o.keyfile.empty()) { V v = rf(o.keyfile); hex.assign(v.begin(), v.end()); }
    if (hex.empty() && getenv("SAVETOOL_KEY")) hex = getenv("SAVETOOL_KEY");
    if (!hex.empty()) {
        if (!parse_hex(hex, key)) { fprintf(stderr, "bad key (need 32 hex digits)\n"); return false; }
        if (!s.decrypt(key)) { fprintf(stderr, "this key does not decrypt %s (hash check failed)\n", s.dir.c_str()); return false; }
        return true;
    }
    string eb = o.eboot; if (eb.empty() && getenv("SAVETOOL_EBOOT")) eb = getenv("SAVETOOL_EBOOT");
    if (eb.empty()) { fprintf(stderr, "no key: give --key, --key-file or --eboot (see --help)\n"); return false; }
    V e = rf(eb); if (e.empty()) { fprintf(stderr, "cannot read %s\n", eb.c_str()); return false; }
    fprintf(stderr, "searching %s (%zu bytes) for the save key...\n", eb.c_str(), e.size());
    // The key is 16 bytes somewhere in the game's own data. Rank every offset by how "plain" a 4 KB prefix decrypts
    // (many zero bytes), then run the full hash check on the best candidates.
    vector<pair<int, size_t>> cand;
    for (size_t i = 0; i + 16 <= e.size(); i += 4) {
        int z = 0; for (int k = 0; k < 16; k++) z += e[i + k] == 0; if (z > 6) continue;
        int sc = quick_score(s, &e[i]); if (sc > 0) cand.push_back({sc, i});
    }
    sort(cand.rbegin(), cand.rend());
    for (size_t c = 0; c < cand.size() && c < 64; c++) {
        size_t i = cand[c].second;
        if (!s.decrypt(&e[i])) continue;
        memcpy(key, &e[i], 16); fprintf(stderr, "key found at offset 0x%zx\n", i);
        if (!o.savekey.empty()) {
            string h; char b[3]; for (int k = 0; k < 16; k++) { snprintf(b, 3, "%02x", key[k]); h += b; }
            h += "\n"; FILE* f = fopen(o.savekey.c_str(), "w"); if (f) { fputs(h.c_str(), f); fclose(f); chmod(o.savekey.c_str(), 0600); }
        }
        return true;
    }
    fprintf(stderr, "key not found in %s\n", eb.c_str()); return false;
}

// Record table: 31 records of 0x778 bytes, ids 1..32 ascending (23 is unused), id at +0, level at +1.
static long find_table(const V& p) {
    for (size_t o = 0; o + REC * 4 <= p.size(); o++)
        if (p[o] == 1 && p[o + REC] == 2 && p[o + 2 * REC] == 3 && p[o + 3 * REC] == 4 && p[o + 0xC6] == 1) return long(o);
    return -1;
}
static bool tableOf(const Save& s, long& t) {
    t = find_table(s.plain);
    if (t < 0 || size_t(t) + REC * NREC > s.plain.size()) { fprintf(stderr, "%s: character table not found\n", s.dir.c_str()); return false; }
    return true;
}
static const uint8_t* rec(const Save& s, long t, int i) { return &s.plain[t + i * REC]; }
static const char* nameOf(int id) { return id >= 1 && id <= 33 ? kNames[id] : "?"; }
// fields (empirical): +1 level, +4 u32 exp, +0x10..+0x6F ability/slot bytes (0xFF = empty)
static int abilityCount(const uint8_t* r) { int n = 0; for (int i = 0x10; i < 0x70; i++) n += r[i] != 0xFF; return n; }

static bool open_save(const KeyOpts& ko, const string& dir, Save& s, uint8_t key[16], bool* have_key) {
    if (!s.load(dir)) return false;
    if (*have_key) { if (!s.decrypt(key)) { fprintf(stderr, "%s: hash check failed with the key\n", dir.c_str()); return false; } return true; }
    if (!find_key(ko, s, key)) return false;
    *have_key = true; return true;
}

static int cmd_dump(const KeyOpts& ko, const string& dir) {
    Save s; uint8_t key[16]; bool hk = false; if (!open_save(ko, dir, s, key, &hk)) return 1;
    long t; if (!tableOf(s, t)) return 1;
    printf("%s: hash ok, %zu plain bytes, table at 0x%lx\n", dir.c_str(), s.plain.size(), t);
    printf("%-3s %-18s %5s %10s %5s\n", "id", "name", "level", "exp", "abil");
    for (int i = 0; i < NREC; i++) { const uint8_t* r = rec(s, t, i);
        printf("%-3u %-18s %5u %10u %5d\n", r[0], nameOf(r[0]), r[1], le(s.plain, t + i * REC + 4, 4), abilityCount(r)); }
    return 0;
}

static int cmd_records(const KeyOpts& ko, const string& dir, const string& file) {   // raw 31 records, for external checks
    Save s; uint8_t key[16]; bool hk = false; if (!open_save(ko, dir, s, key, &hk)) return 1;
    long t; if (!tableOf(s, t)) return 1;
    return wf(file, V(s.plain.begin() + t, s.plain.begin() + t + REC * NREC)) ? 0 : 1;
}

static int cmd_diff(const KeyOpts& ko, const string& da, const string& db) {
    Save a, b; uint8_t key[16]; bool hk = false;
    if (!open_save(ko, da, a, key, &hk) || !open_save(ko, db, b, key, &hk)) return 1;
    long ta, tb; if (!tableOf(a, ta) || !tableOf(b, tb)) return 1;
    int nd = 0;
    for (int i = 0; i < NREC; i++) { const uint8_t *x = rec(a, ta, i), *y = rec(b, tb, i);
        if (!memcmp(x, y, REC)) continue; nd++; int bytes = 0; for (size_t k = 0; k < REC; k++) bytes += x[k] != y[k];
        printf("%-3u %-18s A: lv %u exp %u abil %d | B: lv %u exp %u abil %d | %d bytes differ\n", x[0], nameOf(x[0]),
               x[1], le(a.plain, ta + i * REC + 4, 4), abilityCount(x), y[1], le(b.plain, tb + i * REC + 4, 4), abilityCount(y), bytes); }
    size_t ra = ta, rb = tb; // everything outside the table
    bool restsame = a.plain.size() == b.plain.size() && !memcmp(a.plain.data(), b.plain.data(), ra == rb ? ra : 0) && ra == rb &&
        !memcmp(&a.plain[ta + REC * NREC], &b.plain[tb + REC * NREC], a.plain.size() - ta - REC * NREC);
    printf("%d record(s) differ; the rest of the file is %s\n", nd, restsame ? "identical" : "different");
    return nd ? 2 : 0;
}

// ---- equipment sets (docs/savedata.md "Equipment sets") ----
// Record: 5 sets of 0xC6 bytes at +0x10 (the menus show A-C): +0 equipped abilities: the low byte of the ability id, FF = none
// (attack slots 0-89: charId<<8|n, from slot 90 on and for shared attacks 0x40nn),
// +0x9A 4 equipment ids, +0xA2 10 accessory ids (s16, -1 = empty), +0xB8 assist, costume, summonstone. +0x3EE: 150 learned
// abilities {u16 id, AP, flags}. The owned items follow the table: lists of {u16 id, u8 count, u8 flags}, sorted by id.
static constexpr size_t SET0 = 0x10, SETN = 0xC6, GEAR = 0x9A, LEARNED = 0x3EE;
static constexpr int NSET = 5, NGEAR = 14, NEQUIP = 4;
using Gear = array<int, NGEAR>;
static map<pair<bool, int>, string> g_names;   // {accessory, id}
static bool load_names(const string& file) {
    V v = rf(file); if (v.empty()) { fprintf(stderr, "cannot read %s\n", file.c_str()); return false; }
    char kind; int id, at; size_t o = 0; const string t(v.begin(), v.end());
    while (o < t.size()) { size_t e = t.find('\n', o); if (e == string::npos) e = t.size(); const string l = t.substr(o, e - o); o = e + 1;
        if (sscanf(l.c_str(), "%c\t%d\t%n", &kind, &id, &at) == 2) g_names[{kind == 'A', id}] = l.substr(at); }
    return true;
}
static string item(int slot, int id) {
    if (id < 0) return "-";
    auto it = g_names.find({slot >= NEQUIP, id}); return it != g_names.end() ? it->second : "#" + to_string(id);
}
static size_t set_at(int k) { return SET0 + SETN * k; }
static Gear gear(const uint8_t* r, int k) { Gear g; for (int i = 0; i < NGEAR; i++) { const uint8_t* p = r + set_at(k) + GEAR + 2 * i; g[i] = int16_t(p[0] | p[1] << 8); } return g; }
static bool learned(const uint8_t* r, int id) {
    for (int i = 0; i < 150; i++) { const uint8_t* p = r + LEARNED + 6 * i; const int x = p[0] | p[1] << 8; if (x == 0xFFFF) break; if (x == id) return true; } return false;
}
static multiset<int> abilities(const uint8_t* r, int k) {   // the ids of the equipped abilities
    multiset<int> a; for (int i = 0; i < int(GEAR); i++) { const int x = r[set_at(k) + i]; if (x != 0xFF) a.insert(i < 90 && learned(r, r[0] << 8 | x) ? r[0] << 8 | x : 0x4000 | x); } return a;
}
// How many of each item the save owns; {accessory, id} -> count. The two lists sit a fixed way behind the character table.
static bool owned_items(const Save& s, long t, map<pair<bool, int>, int>& own) {
    static const size_t OFF[2] = {0xE788, 0xF234};   // from the table's start: equipment, accessories
    for (int a = 0; a < 2; a++) { int last = -1, n = 0;
        for (size_t o = t + OFF[a]; o + 4 <= s.plain.size(); o += 4, n++) { const int id = le(s.plain, o, 2); if (id <= last || id == 0xFFFF) break; own[{a == 1, id}] = s.plain[o + 2]; last = id; }
        if (n < 100) { fprintf(stderr, "%s: item list not found\n", s.dir.c_str()); own.clear(); return false; } }
    return true;
}
static string not_owned(const Gear& g, const map<pair<bool, int>, int>& own) {
    string r; map<pair<bool, int>, int> used;
    for (int i = 0; i < NGEAR && !own.empty(); i++) if (g[i] >= 0) { const pair<bool, int> k{i >= NEQUIP, g[i]}; auto it = own.find(k); if (++used[k] > (it == own.end() ? 0 : it->second)) r += (r.empty() ? "" : ", ") + item(i, g[i]); }
    return r;
}
static string gear_text(const Gear& g) {
    string r; for (int i = 0; i < NGEAR; i++) r += (i == 0 ? "" : i == NEQUIP ? " | " : ", ") + item(i, g[i]); return r;
}
// Another character's set with (nearly) the same gear: 5 or more filled slots, at most 2 of 14 different.
static string copy_of(const Save& s, long t, int id, const Gear& g) {
    int filled = 0; for (int x : g) filled += x >= 0; if (filled < 5) return "";
    for (int i = 0; i < NREC; i++) { const uint8_t* r = rec(s, t, i); if (r[0] == id) continue;
        for (int k = 0; k < NSET; k++) { const Gear o = gear(r, k); int diff = 0; for (int j = 0; j < NGEAR; j++) diff += o[j] != g[j]; if (diff <= 2) return string(nameOf(r[0])) + " " + char('A' + k); } }
    return "";
}
static set<int> char_list(const string& s) { set<int> r; size_t p = 0; while (p < s.size()) { r.insert(atoi(s.c_str() + p)); p = s.find(',', p); if (p == string::npos) break; p++; } return r; }

static int cmd_names(const string& ram, const string& out) {
    // A table: u16 count, count u16 starts (in u16 units), then per entry a u16 length and UTF-16. The two item tables are told by their size.
    const V v = rf(ram); string o; int found = 0;
    for (int a = 0; a < 2; a++) { const uint32_t want = a ? 601 : 762; bool hit = false;
        for (size_t h = 0; h + 2 + 2 * want < v.size() && !hit; h += 2) {
            if (le(v, h, 2) != want) continue;
            uint32_t last = le(v, h + 2, 2); if (last != want && last != want + 1) continue;
            bool ok = true; int ascii = 0; string t;
            for (uint32_t i = 0; i < want && ok; i++) { const uint32_t st = le(v, h + 2 + 2 * i, 2); ok = st >= last; last = st; const size_t q = h + 2 * st; if (!ok || q + 2 > v.size()) { ok = false; break; }
                const uint32_t n = le(v, q, 2); if (q + 2 + n > v.size()) { ok = false; break; }
                string w; bool plain = true; for (uint32_t k = 0; k + 1 < n; k += 2) { const uint32_t c = le(v, q + 2 + k, 2); if (!c) break; if (c == 0x2266 || c == 0x2267) w += c == 0x2266 ? "<=" : ">="; else if (c < 32 || c > 126) plain = false; else w += char(c); }   // (the menus' icon glyphs are left out)
                ascii += plain && !w.empty(); if (!w.empty()) t += string(a ? "A" : "E") + "\t" + to_string(i) + "\t" + w + "\n"; }
            if (ok && ascii > int(want) / 2) { o += t; hit = true; found++; } } }   // (a second, scrambled copy of each table is skipped)
    if (found != 2) { fprintf(stderr, "item tables not found in %s\n", ram.c_str()); return 1; }
    return wf(out, V(o.begin(), o.end())) ? 0 : 1;
}

static int cmd_gear(const KeyOpts& ko, const string& dir, const string& chars) {
    Save s; uint8_t key[16]; bool hk = false; if (!open_save(ko, dir, s, key, &hk)) return 1;
    long t; if (!tableOf(s, t)) return 1;
    map<pair<bool, int>, int> own; owned_items(s, t, own); const set<int> only = char_list(chars);
    for (int i = 0; i < NREC; i++) { const uint8_t* r = rec(s, t, i); if (!only.empty() && !only.count(r[0])) continue;
        printf("%s (%d), wears set %c\n", nameOf(r[0]), r[0], 'A' + r[0x773]);
        for (int k = 0; k < 3; k++) { const Gear g = gear(r, k); const string c = copy_of(s, t, r[0], g), n = not_owned(g, own);
            printf("  %c: %s; %zu abilities%s%s\n", 'A' + k, gear_text(g).c_str(), abilities(r, k).size(), c.empty() ? "" : ("  [same as " + c + "]").c_str(), n.empty() ? "" : ("  [NOT OWNED: " + n + "]").c_str()); } }
    return 0;
}

static int cmd_history(const KeyOpts& ko, const vector<string>& in, const string& name, const string& chars) {
    namespace fs = std::filesystem; vector<string> dirs; error_code ec;
    for (const string& d : in) {
        if (fs::exists(d + "/PARAM.SFO", ec)) { dirs.push_back(d); continue; }
        vector<string> sub; for (auto& e : fs::directory_iterator(d, ec)) if (e.is_directory()) for (auto& f : fs::directory_iterator(e.path(), ec)) { const string n = f.path().filename().string(); if (n.size() >= name.size() && n.compare(n.size() - name.size(), name.size(), name) == 0 && fs::exists(f.path() / "PARAM.SFO", ec)) sub.push_back(f.path().string()); }
        sort(sub.begin(), sub.end()); dirs.insert(dirs.end(), sub.begin(), sub.end());
    }
    if (dirs.size() < 2) { fprintf(stderr, "need two saves or more\n"); return 1; }
    uint8_t key[16]; bool hk = false; Save prev; long tp = 0; bool have = false; const set<int> only = char_list(chars); int n = 0, used = 0;
    auto label = [](const string& d) { const fs::path p = fs::path(d); const string up = p.parent_path().filename().string(); return up == "SAVEDATA" || up.empty() ? p.filename().string() : up; };
    for (const string& d : dirs) {
        Save s; long t; if (!open_save(ko, d, s, key, &hk) || !tableOf(s, t)) { if (!hk) return 1; continue; }
        used++; map<pair<bool, int>, int> own; owned_items(s, t, own); bool head = false;
        for (int i = 0; have && i < NREC; i++) { const uint8_t *x = rec(prev, tp, i), *y = rec(s, t, i); if (!only.empty() && !only.count(y[0])) continue;
            for (int k = 0; k < NSET; k++) { const Gear a = gear(x, k), b = gear(y, k); const auto pa = abilities(x, k), pb = abilities(y, k); if (a == b && pa == pb) continue;
                if (!head) { printf("\n%s -> %s\n", label(prev.dir).c_str(), label(d).c_str()); head = true; }
                n++; printf("  %s %c (%d%c)\n", nameOf(y[0]), 'A' + k, y[0], 'A' + k);
                if (a != b) { string c = copy_of(s, t, y[0], b); if (c.empty()) c = copy_of(prev, tp, y[0], b); const string no = not_owned(b, own);
                    printf("    before: %s\n    after:  %s\n", gear_text(a).c_str(), gear_text(b).c_str());
                    if (!c.empty()) printf("    !! the same gear as %s\n", c.c_str());
                    if (!no.empty()) printf("    !! not owned: %s\n", no.c_str()); }
                if (pa != pb) { vector<int> out, in2; set_difference(pa.begin(), pa.end(), pb.begin(), pb.end(), back_inserter(out)); set_difference(pb.begin(), pb.end(), pa.begin(), pa.end(), back_inserter(in2));
                    printf("    abilities: %zu -> %zu equipped (%zu taken off, %zu put on)\n", pa.size(), pb.size(), out.size(), in2.size()); } } }
        prev = s; tp = t; have = true;
    }
    printf("\n%d change(s) in %d saves\n", n, used); return 0;
}

static int write_save(const string& out, Save& s, const uint8_t key[16], const string& icon_from) {
    V enc; uint8_t h[16];
    if (sd::encrypt_file(s.mode, s.plain.data(), s.plain.size(), key, enc, h)) { fprintf(stderr, "encrypt failed\n"); return 1; }
    memcpy(&s.sfo[s.fl + 13], h, 16);
    if (sd::update_sfo_hash(s.sfo, s.po, s.mode)) { fprintf(stderr, "re-signing PARAM.SFO failed\n"); return 1; }
    mkdir(out.c_str(), 0755);
    if (!wf(out + "/DISSIDIA.BIN", enc) || !wf(out + "/PARAM.SFO", s.sfo)) { fprintf(stderr, "cannot write into %s\n", out.c_str()); return 1; }
    V ic = rf(icon_from + "/ICON0.PNG"); if (!ic.empty()) wf(out + "/ICON0.PNG", ic);
    return 0;
}

static int finish(const string& out, Save& dst, const uint8_t key[16], const string& to) {   // write a changed save and read it back
    const V want = dst.plain;
    if (write_save(out, dst, key, to)) return 1;
    Save back; if (!back.load(out) || !back.decrypt(key) || back.plain != want) { fprintf(stderr, "verification of %s FAILED\n", out.c_str()); return 1; }
    printf("wrote %s (hash ok). Copy DISSIDIA.BIN, PARAM.SFO, ICON0.PNG over the save folder with the game closed.\n", out.c_str());
    return 0;
}

static int cmd_verify(const KeyOpts& ko, const string& dir) {
    Save s; uint8_t key[16]; bool hk = false; if (!open_save(ko, dir, s, key, &hk)) { printf("FAIL\n"); return 1; }
    V enc; uint8_t h[16]; sd::encrypt_file(s.mode, s.plain.data(), s.plain.size(), key, enc, h);
    V back; bool ok = false; sd::decrypt_file(s.mode, s.mode, enc.data(), enc.size(), key, h, back, &ok);
    long t; bool tab = tableOf(s, t);
    printf("%s: data hash ok, re-encrypt round trip %s, character table %s\n", dir.c_str(), ok && back == s.plain ? "ok" : "FAILED", tab ? "found" : "MISSING");
    return ok && back == s.plain && tab ? 0 : 1;
}

static int cmd_transplant(const KeyOpts& ko, const string& from, const string& to, const string& chars, const string& out) {
    if (from.empty() || to.empty() || chars.empty() || out.empty()) { fprintf(stderr, "need --from, --to, --chars and --out\n"); return 1; }
    if (out == to || out == from) { fprintf(stderr, "--out must be a new folder (never the input)\n"); return 1; }
    Save src, dst; uint8_t key[16]; bool hk = false;
    if (!open_save(ko, to, dst, key, &hk) || !open_save(ko, from, src, key, &hk)) return 1;
    long ts, td; if (!tableOf(src, ts) || !tableOf(dst, td)) return 1;
    size_t pos = 0; int done = 0;
    while (pos <= chars.size()) {
        size_t e = chars.find(',', pos); if (e == string::npos) e = chars.size();
        int id = atoi(chars.substr(pos, e - pos).c_str()); pos = e + 1;
        int i = -1; for (int k = 0; k < NREC; k++) if (rec(dst, td, k)[0] == id && rec(src, ts, k)[0] == id) i = k;
        if (id < 1 || i < 0) { fprintf(stderr, "character id %d not in both saves\n", id); return 1; }
        printf("%s (id %d): lv %u exp %u -> lv %u exp %u\n", nameOf(id), id, rec(dst, td, i)[1], le(dst.plain, td + i * REC + 4, 4),
               rec(src, ts, i)[1], le(src.plain, ts + i * REC + 4, 4));
        memcpy(&dst.plain[td + i * REC], rec(src, ts, i), REC); done++;
    }
    if (!done) return 1;
    return finish(out, dst, key, to);
}

static int cmd_restore_gear(const KeyOpts& ko, const string& from, const string& to, const string& sets, const string& out, bool whole, bool keep) {
    if (from.empty() || to.empty() || sets.empty() || out.empty()) { fprintf(stderr, "need --from, --to, --sets and --out\n"); return 1; }
    if (out == to || out == from) { fprintf(stderr, "--out must be a new folder (never the input)\n"); return 1; }
    Save src, dst; uint8_t key[16]; bool hk = false; long ts, td;
    if (!open_save(ko, to, dst, key, &hk) || !open_save(ko, from, src, key, &hk) || !tableOf(src, ts) || !tableOf(dst, td)) return 1;
    map<pair<bool, int>, int> own; if (!owned_items(dst, td, own)) return 1;
    for (size_t p = 0; p < sets.size();) {
        size_t e = sets.find(',', p); if (e == string::npos) e = sets.size();
        int id = 0; char c = 0; if (sscanf(sets.substr(p, e - p).c_str(), "%d%c", &id, &c) != 2 || c < 'A' || c >= 'A' + NSET) { fprintf(stderr, "bad --sets (like 11C,24B)\n"); return 1; }
        p = e + 1; const int k = c - 'A'; int i = -1;
        for (int q = 0; q < NREC; q++) if (rec(dst, td, q)[0] == id && rec(src, ts, q)[0] == id) i = q;
        if (i < 0) { fprintf(stderr, "character id %d not in both saves\n", id); return 1; }
        const uint8_t* a = rec(src, ts, i); uint8_t* b = &dst.plain[td + i * REC]; const Gear was = gear(b, k); Gear put = gear(a, k);
        if (whole) {
            for (int x : abilities(a, k)) if (!learned(b, x)) { fprintf(stderr, "%s %c: ability %04x is not learned in the target, nothing written\n", nameOf(id), c, x); return 1; }
            memcpy(b + set_at(k), a + set_at(k), SETN);
        }
        for (int q = 0; q < NGEAR; q++) { const int x = keep && put[q] < 0 ? was[q] : put[q]; put[q] = x; b[set_at(k) + GEAR + 2 * q] = uint8_t(x); b[set_at(k) + GEAR + 2 * q + 1] = uint8_t(x >> 8); }
        map<pair<bool, int>, int> used; string gone;
        for (int q = 0; q < NGEAR; q++) if (put[q] >= 0) { const pair<bool, int> w{q >= NEQUIP, put[q]}; auto it = own.find(w); if (++used[w] <= (it == own.end() ? 0 : it->second)) continue;
            gone += (gone.empty() ? "" : ", ") + item(q, put[q]); b[set_at(k) + GEAR + 2 * q] = b[set_at(k) + GEAR + 2 * q + 1] = 0xFF; }
        printf("%s %c\n  was: %s\n  now: %s\n", nameOf(id), c, gear_text(was).c_str(), gear_text(gear(b, k)).c_str());
        if (!gone.empty()) printf("  left empty (no longer owned): %s\n", gone.c_str());
    }
    return finish(out, dst, key, to);
}

static void usage() {
    puts("usage: savetool [key options] COMMAND ...\n"
         "  dump SAVEDIR | diff A B | transplant --from BACKUP --to SAVE --chars 11[,28] --out DIR | verify DIR | records DIR OUT.bin (raw records)\n"
         "  gear SAVEDIR [--chars 11,24] | history DIR... [--name GameData00] [--chars ..] (DIR: saves in order, or a SAVEDATA_BACKUP folder)\n"
         "  restore-gear --from BACKUP --to SAVE --sets 11C[,24B] --out DIR [--whole] [--keep-filled] | names RAMDUMP OUT.tsv (then --names OUT.tsv shows item names)\n"
         "key options: --key HEX32 | --key-file FILE | --eboot DECRYPTED_EBOOT [--save-key FILE]\n"
         "  (env SAVETOOL_KEY / SAVETOOL_EBOOT work too). SAVEDIR holds PARAM.SFO and DISSIDIA.BIN. Work on copies.");
}

int main(int argc, char** argv) {
    KeyOpts ko; vector<string> pos; string from, to, chars, out, sets, names, name = "GameData00"; bool whole = false, keep = false;
    for (int i = 1; i < argc; i++) {
        string a = argv[i]; auto nxt = [&]() -> string { return i + 1 < argc ? argv[++i] : string(); };
        if (a == "--key") ko.key = nxt(); else if (a == "--key-file") ko.keyfile = nxt(); else if (a == "--eboot") ko.eboot = nxt();
        else if (a == "--save-key") ko.savekey = nxt(); else if (a == "--from") from = nxt(); else if (a == "--to") to = nxt();
        else if (a == "--chars") chars = nxt(); else if (a == "--out") out = nxt();
        else if (a == "--whole") whole = true; else if (a == "--keep-filled") keep = true; else if (a == "--sets") sets = nxt(); else if (a == "--names") names = nxt(); else if (a == "--name") name = nxt();
        else if (a == "-h" || a == "--help") { usage(); return 0; } else pos.push_back(a);
    }
    if (pos.empty()) { usage(); return 1; }
    const string& c = pos[0];
    if (!names.empty() && !load_names(names)) return 1;
    if (c == "names" && pos.size() == 3) return cmd_names(pos[1], pos[2]);
    if (c == "gear" && pos.size() == 2) return cmd_gear(ko, pos[1], chars);
    if (c == "history" && pos.size() > 1) return cmd_history(ko, {pos.begin() + 1, pos.end()}, name, chars);
    if (c == "restore-gear") return cmd_restore_gear(ko, from, to, sets, out, whole, keep);
    if (c == "dump" && pos.size() == 2) return cmd_dump(ko, pos[1]);
    if (c == "diff" && pos.size() == 3) return cmd_diff(ko, pos[1], pos[2]);
    if (c == "records" && pos.size() == 3) return cmd_records(ko, pos[1], pos[2]);
    if (c == "verify" && pos.size() == 2) return cmd_verify(ko, pos[1]);
    if (c == "transplant") return cmd_transplant(ko, from, to, chars, out);
    usage(); return 1;
}
