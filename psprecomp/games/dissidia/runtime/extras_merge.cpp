// games/dissidia/runtime/extras_merge.cpp — see extras_merge.h.
#include "extras_merge.h"
#include "psp_env_hot.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>

#include "ability_merge.h"
#include "package_mods.h"
#include "roster_max.h"

std::string dissidia_mods_dir();                   // hooks_io.cpp
std::vector<std::string> dissidia_mod_roots();     // hooks_io.cpp: <mods>/<folder>/install of the folders that are on

namespace dissidia {
namespace {

using Bytes = std::vector<uint8_t>;

constexpr int kFirstExtraCharId = DISSIDIA_RETAIL_SLOTS;   // 35: the first charId a runtime-assigned character may take
constexpr int kG3Retail = 130;                      // entries of menu_pk_free_battle_gim_3 on the disc
constexpr int kCustRetail = 146, kStoryRetail = 24 + 48, kWmRetail = 44, kCharaTextRetail = 122, kExTextRetail = 82, kExPicsRetail = 74, kLevelPicsRetail = 81, kLabyPicsRetail = 40;
constexpr int kFirstNew = DISSIDIA_FIRST_NEW;       // customize / story / world map entries count from charId 33
constexpr int kStoryStride = DISSIDIA_STORY_STRIDE;
const char* const kLangs[] = {"en", "fr", "de", "it", "es", "jp"};

const char* kG3 = "menu/menu_pk_free_battle_gim_3.bin";
const char* kCsel = "menu/menu_pk_upper_chara_select_gim_1.bin";
const char* kCust = "menu/menu_pk_customize_gim_0.bin";
const char* kExPics = "menu/menu_pk_exmode_gim_0.bin";
const char* kLevelPics = "menu/menu_pk_level_adjust_gim_0.bin";
const char* kLabyPics = "menu/menu_pk_colosseum_gim_1.bin";   // the Labyrinth's
// the extras' Story pictures go to the small gim_2 pack (base 0x74B5, 24 entries): gim_1 (970 KB) and gim_0 are read through a 1 MB staging buffer,
// so a bigger gim_1 hangs the Story screen after ~5 characters. Entry j = entity 0x74B5 + j; the block starts past the legacy gim_1 zone.
const char* kStory = "menu/menu_pk_upper_story_mode_gim_2.bin";
const char* kWm = "menu/menu_pk_world_map_gim_0.bin";
const char* kCharaText = "text/%s/mess_pk_chara_select_0.bin";
const char* kExText = "text/%s/mess_pk_exmode_0.bin";
const char* kStoryText = "text/%s/mess_pk_story_mode_0.bin";

std::vector<ExtraPlan> g_plan;
std::vector<std::string> g_skipped;
bool g_planned = false;

std::string slurp(const std::string& p, bool* ok = nullptr) {
    std::ifstream f(p, std::ios::binary);
    if (ok) *ok = bool(f);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
bool read_bytes(const std::string& p, Bytes* out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out->assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return !out->empty();
}
std::vector<std::string> split_ws(const std::string& s) {
    std::vector<std::string> v;
    std::istringstream in(s);
    std::string t;
    while (in >> t) v.push_back(t);
    return v;
}
// a loose file of one root by game path (path form, then by_crc/<crc>[.bin])
bool read_loose(const std::string& root, const std::string& asset, Bytes* out) {
    const std::string norm = normalize_asset_path(asset);
    char hex[32];
    std::snprintf(hex, sizeof hex, "by_crc/%08x", package_crc(norm));
    for (const std::string& rel : {norm, std::string(hex), std::string(hex) + ".bin"})
        if (read_bytes(root + "/" + rel, out)) return true;
    return false;
}
std::string lang_path(const char* fmt, const char* lang) { char b[128]; std::snprintf(b, sizeof b, fmt, lang); return b; }

// highest used entry + 1 of a loose menu pack of the mods dir and of every folder that is on
int loose_pack_end(const std::vector<std::string>& roots, const char* asset) {
    int end = 0;
    for (const std::string& r : roots) {
        Bytes d;
        MenuPak p;
        if (!read_loose(r, asset, &d) || !menu_pak_parse(d, &p, nullptr)) continue;
        for (int i = int(p.blobs.size()) - 1; i >= 0; i--) if (!p.blobs[i].empty()) { end = std::max(end, i + 1); break; }
    }
    return end;
}
int loose_text_count(const std::vector<std::string>& roots, const char* lang) {
    int n = 0;
    for (const std::string& r : roots) {
        Bytes d;
        MenuPak p;
        std::vector<std::u16string> recs;
        if (!read_loose(r, lang_path(kCharaText, lang), &d) || !menu_pak_parse(d, &p, nullptr) || p.blobs.empty()) continue;
        if (mess_text_records(p.blobs[0], &recs, nullptr)) n = std::max(n, int(recs.size()));
    }
    return n;
}

std::u16string unesc(const std::string& raw) {   // ASCII with \n, \\ and \uXXXX (abilities.add rules)
    std::u16string u;
    for (size_t i = 0; i < raw.size();) {
        if (raw[i] != '\\' || i + 1 >= raw.size()) { u.push_back(char16_t((unsigned char)raw[i])); i++; continue; }
        if (raw[i + 1] == 'n') { u.push_back(u'\n'); i += 2; }
        else if (raw[i + 1] == '\\') { u.push_back(u'\\'); i += 2; }
        else if (raw[i + 1] == 'u' && i + 6 <= raw.size()) { u.push_back(char16_t(std::strtol(raw.substr(i + 2, 4).c_str(), nullptr, 16))); i += 6; }
        else { u.push_back(char16_t((unsigned char)raw[i])); i++; }
    }
    return u;
}

MenuAdd read_menu_add(const std::string& install, const std::string& code) {
    MenuAdd m;
    const std::string dir = install + "/menu_add/" + code;
    bool ok = false;
    const std::string txt = slurp(dir + "/menu.txt", &ok);
    if (!ok) return m;
    std::istringstream in(txt);
    std::string ln;
    std::map<std::string, std::string> alias;
    while (std::getline(in, ln)) {
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        if (ln.empty() || ln[0] == '#') continue;
        const std::vector<std::string> t = split_ws(ln);
        if (t.empty()) continue;
        if (t[0] == "logo" && t.size() >= 2) m.retail_logo = std::atoi(t[1].c_str());
        else if (t[0] == "pic" && t.size() >= 3) {
            if (t[2][0] == '@') alias[t[1]] = t[2].substr(1); else m.pic[t[1]] = dir + "/" + t[2];
        } else if ((t[0] == "name" || t[0] == "about") && t.size() >= 3) {
            const size_t s = ln.find(t[1], t[0].size()) + t[1].size() + 1;
            (t[0] == "name" ? m.name : m.about)[t[1]] = unesc(ln.substr(s));
        } else if (t[0] == "ex" && t.size() >= 3) {      // ex <language> <name>|<text>: in the page's order
            const size_t s = ln.find(t[1], t[0].size()) + t[1].size() + 1, bar = ln.find('|', s);
            std::vector<std::u16string>& v = m.ex[t[1]];
            if (bar != std::string::npos && v.size() < 8) { v.push_back(unesc(ln.substr(s, bar - s))); v.push_back(unesc(ln.substr(bar + 1))); }
        }
    }
    for (const auto& a : alias) { auto it = m.pic.find(a.second); if (it != m.pic.end()) m.pic[a.first] = it->second; }
    return m;
}

int built_charid(const std::string& install) {
    bool ok = false;
    const std::string t = slurp(install + "/abilities.add", &ok);
    if (!ok) return 0;
    const size_t p = t.find("\nbuilt-charid ");
    return p == std::string::npos ? 0 : std::atoi(t.c_str() + p + 14);
}

std::map<std::string, int> read_slots(const std::string& path) {
    std::map<std::string, int> m;
    const std::string t = slurp(path);
    size_t p = 0;
    while ((p = t.find('"', p)) != std::string::npos) {
        const size_t q = t.find('"', p + 1);
        if (q == std::string::npos) break;
        const size_t c = t.find(':', q);
        if (c == std::string::npos) break;
        m[t.substr(p + 1, q - p - 1)] = std::atoi(t.c_str() + c + 1);
        p = t.find_first_of(",\n}", c);
        if (p == std::string::npos) break;
    }
    return m;
}
void write_slots(const std::string& path, const std::map<std::string, int>& m) {
    std::string s = "{\n";
    for (auto it = m.begin(); it != m.end(); ++it) s += "  \"" + it->first + "\": " + std::to_string(it->second) + (std::next(it) == m.end() ? "\n" : ",\n");
    s += "}\n";
    if (slurp(path) == s) return;
    std::ofstream o(path, std::ios::binary | std::ios::trunc);
    o << s;
}

struct RawLine { std::string folder, install; std::vector<std::string> tok; bool guest = false; };

void plan_all() {
    if (g_planned) return;
    g_planned = true;
    const std::string mods = dissidia_mods_dir();
    const std::vector<std::string> roots = dissidia_mod_roots();
    std::set<int> used;
    std::set<std::string> codes;
    auto scan_baked = [&](const std::string& path) {
        std::istringstream in(slurp(path));
        std::string ln;
        while (std::getline(in, ln)) {
            const size_t h = ln.find('#');
            if (h != std::string::npos) ln.resize(h);
            const std::vector<std::string> t = split_ws(ln);
            if (t.size() >= 2 && std::isdigit((unsigned char)t[0][0])) { used.insert(std::atoi(t[0].c_str())); codes.insert(t[1]); }
        }
    };
    scan_baked(mods + "/roster.txt");
    std::vector<RawLine> fresh;                      // slot-less lines
    std::vector<ExtraPlan> baked;
    for (const std::string& r : roots) {
        const size_t sl = r.find_last_of('/');
        const std::string folder = sl == std::string::npos ? r : r.substr(0, sl);
        const std::string name = folder.substr(folder.find_last_of('/') + 1);
        std::istringstream in(slurp(r + "/roster.txt"));
        std::string ln;
        while (std::getline(in, ln)) {
            const size_t h = ln.find('#');
            if (h != std::string::npos) ln.resize(h);
            const std::vector<std::string> t = split_ws(ln);
            if (t.size() < 2) continue;
            if (t[0] == "*") { fresh.push_back({name, r, t, r.find("/.guests/") != std::string::npos}); continue; }
            if (!std::isdigit((unsigned char)t[0][0])) continue;
            ExtraPlan p;
            p.folder = name; p.install = r; p.baked = true; p.charId = std::atoi(t[0].c_str()); p.code = t[1];
            std::string rest;
            for (size_t i = 2; i < t.size(); i++) rest += (rest.empty() ? "" : " ") + t[i];
            p.rest = rest;
            baked.push_back(p);
        }
    }
    for (const ExtraPlan& b : baked) {   // a baked line another one already took is skipped by parse_spec; here it only reserves
        if (!used.count(b.charId) && !codes.count(b.code)) { used.insert(b.charId); codes.insert(b.code); }
    }
    // charIds of the slot-less lines
    const std::string slots_path = mods + "/.slots.json";
    const std::map<std::string, int> remembered = read_slots(slots_path);
    std::map<std::string, int> assigned;
    std::set<int> taken = used;
    const int maxid = DISSIDIA_ROSTER_MAX;
    std::vector<int> order(fresh.size());
    for (size_t i = 0; i < fresh.size(); i++) order[i] = int(i);
    std::set<std::string> present;
    for (const RawLine& f : fresh) if (!f.guest) present.insert(f.tok[1]);
    for (size_t i = 0; i < fresh.size(); i++) {   // pass 1: a character keeps the charId it had
        const std::string& code = fresh[i].tok[1];
        if (fresh[i].guest) continue;
        auto it = remembered.find(code);
        if (it != remembered.end() && it->second >= kFirstExtraCharId && it->second < maxid && !taken.count(it->second) && !codes.count(code)) {
            assigned[code] = it->second;
            taken.insert(it->second);
        }
    }
    std::set<int> reserved_absent;                // charIds of characters that are off / gone: avoided while there is room
    for (const auto& kv : remembered) if (!present.count(kv.first) && kv.second >= kFirstExtraCharId) reserved_absent.insert(kv.second);
    for (size_t i = 0; i < fresh.size(); i++) {   // pass 2: new ones take the lowest free charId
        const std::string& code = fresh[i].tok[1];
        if (fresh[i].guest || assigned.count(code) || codes.count(code)) continue;
        int id = 0;
        for (int c = kFirstExtraCharId; c < maxid && !id; c++) if (!taken.count(c) && !reserved_absent.count(c)) id = c;
        for (int c = kFirstExtraCharId; c < maxid && !id; c++) if (!taken.count(c)) id = c;
        if (!id) {
            std::fprintf(stderr, "[EXTRAS] %s (%s): no free charId (%d..%d are all used): not loaded\n", fresh[i].folder.c_str(), code.c_str(), kFirstExtraCharId, maxid - 1);
            g_skipped.push_back(fresh[i].folder);
            continue;
        }
        assigned[code] = id;
        taken.insert(id);
    }
    std::map<std::string, int> keep = assigned;
    for (const auto& kv : remembered) {
        bool clash = false;
        for (const auto& a : assigned) clash = clash || a.second == kv.second;
        if (!assigned.count(kv.first) && !clash && !codes.count(kv.first)) keep[kv.first] = kv.second;
    }
    if (!present.empty() || !remembered.empty()) write_slots(slots_path, keep);
    for (const RawLine& f : fresh)                // another player's fighter: after all of this player's own, only at the number he is listed with, never remembered
        if (const std::string& code = f.tok[1]; f.guest && !assigned.count(code) && !codes.count(code) && taken.insert(kFirstExtraCharId).second) assigned[code] = kFirstExtraCharId;

    // menu entries
    const int g3_first = std::max({kG3Retail, loose_pack_end(roots, kG3), loose_pack_end({mods}, kG3)});
    int g3_next = g3_first;
    int text_next = kCharaTextRetail;
    for (const char* l : kLangs) text_next = std::max(text_next, loose_text_count(roots, l));
    text_next = std::max(text_next, loose_text_count({mods}, "en"));
    int ex_next = kExTextRetail;
    std::map<std::string, int> logo_entry;           // identical logo pictures share one entry
    std::vector<ExtraPlan> out;
    for (const RawLine& f : fresh) {
        const std::string& code = f.tok[1];
        auto it = assigned.find(code);
        if (it == assigned.end()) continue;
        ExtraPlan p;
        p.folder = f.folder; p.install = f.install; p.code = code; p.charId = it->second; p.guest = f.guest;
        p.like = f.tok.size() > 2 && f.tok[2].find('=') == std::string::npos ? std::atoi(f.tok[2].c_str()) : 9;
        std::string rest;
        for (size_t i = f.tok.size() > 2 && f.tok[2].find('=') == std::string::npos ? 3 : 2; i < f.tok.size(); i++) rest += (rest.empty() ? "" : " ") + f.tok[i];
        p.rest = rest;
        p.built = built_charid(f.install);
        p.menu = read_menu_add(f.install, code);
        const MenuAdd& m = p.menu;
        if (m.pic.count("tile")) p.g3_tile = g3_next++;
        if (m.pic.count("art")) { p.g3_art = g3_next++; p.g3_artl = g3_next++; }
        if (m.pic.count("name")) p.g3_name = g3_next++;
        if (m.pic.count("logo")) {
            const std::string& file = m.pic.at("logo");
            Bytes d;
            std::string key = read_bytes(file, &d) ? std::string(d.begin(), d.end()) : file;
            auto l = logo_entry.find(key);
            if (l == logo_entry.end()) l = logo_entry.emplace(key, g3_next++).first;
            p.g3_logo = l->second;
        }
        if (!m.name.empty()) p.text = text_next++;
        size_t nex = 0;
        for (const auto& l : m.ex) nex = std::max(nex, l.second.size() / 2);
        if (nex) { p.ex_first = ex_next; ex_next += int(nex); }
        out.push_back(p);
    }
    for (const ExtraPlan& b : baked) out.push_back(b);
    // folder order is kept: baked lines are parsed in file order as before, fresh ones after their folder's position
    std::stable_sort(out.begin(), out.end(), [](const ExtraPlan& a, const ExtraPlan& b) { return a.folder < b.folder; });
    g_plan = std::move(out);
    for (const ExtraPlan& p : g_plan)
        if (!p.baked) std::fprintf(stderr, "[EXTRAS] %s (%s): charId %d (built at %d)%s\n", p.folder.c_str(), p.code.c_str(), p.charId, p.built, p.menu.any() ? ", menu pictures merged at start" : "");
}

}  // namespace

std::string ExtraPlan::line() const {
    std::string s = std::to_string(charId) + " " + code + " " + std::to_string(like);
    auto tok = [&](const char* k, int v) { if (v >= 0) s += std::string(" ") + k + "=" + std::to_string(v); };
    if (!baked) {
        tok("tile", g3_tile >= 0 ? g3_tile + 0x50 : -1);
        tok("art", g3_art >= 0 ? g3_art + 0x73 : -1);
        tok("artl", g3_artl >= 0 ? g3_artl + 0x73 : -1);
        tok("name", g3_name >= 0 ? g3_name + 0x30 : -1);
        tok("logo", g3_logo >= 0 ? g3_logo + 0x10 : menu.retail_logo);
        tok("text", text);
        tok("about", menu.about.empty() ? -1 : charId);
        if (ex_first >= 0) { size_t n = 0; for (const auto& l : menu.ex) n = std::max(n, l.second.size() / 2); s += " ex=" + std::to_string(ex_first) + "," + std::to_string(n); }
    }
    if (!baked) s += " sfmt=2";
    if (guest) s += " guest=1";
    if (!rest.empty()) s += " " + rest;
    return s;
}

const std::vector<ExtraPlan>& extras_plan() { plan_all(); return g_plan; }
const std::vector<std::string>& extras_skipped() { plan_all(); return g_skipped; }
int extras_charid_of(const std::string& code) { for (const ExtraPlan& p : extras_plan()) if (p.code == code) return p.charId; return 0; }
int extras_folder_charid(const std::string& install) {
    for (const ExtraPlan& p : extras_plan()) if (p.install == install && !p.baked) return p.charId;
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------- pack merge
namespace {

bool pic_bytes(const MenuAdd& m, const char* kind, Bytes* out) {
    auto it = m.pic.find(kind);
    return it != m.pic.end() && read_bytes(it->second, out);
}
void set_blob(MenuPak& pk, size_t k, const Bytes& d) {
    if (pk.blobs.size() <= k) pk.blobs.resize(k + 1);
    pk.blobs[k] = d;
}
bool load_pak(const ReadAssetFn& rd, const std::string& asset, MenuPak* pk, std::string* log) {
    Bytes d;
    std::string err;
    if (!rd(asset, &d) || !menu_pak_parse(d, pk, &err)) { *log += "[EXTRAS] cannot read " + asset + (err.empty() ? "" : ": " + err) + "\n"; return false; }
    return true;
}
std::string crc_path(const std::string& asset) { char b[40]; std::snprintf(b, sizeof b, "by_crc/%08x.bin", package_crc(normalize_asset_path(asset))); return b; }

}  // namespace

std::vector<std::pair<std::string, std::string>> extras_guest_pictures(const std::string& code, const std::string& dir) {
    plan_all();
    for (ExtraPlan& p : g_plan) if (p.guest && p.code == code) p.menu = read_menu_add(p.install, code);
    for (ExtraPlan& p : g_plan) if (p.guest && p.code == code) for (auto& pic : p.menu.pic) pic.second = dir + pic.second.substr(p.install.size());
    std::vector<std::pair<std::string, std::string>> o;
    for (const char* a : {kG3, kCsel, kCust, kExPics, kLevelPics, kStory, kWm}) o.push_back({a, crc_path(a)});
    return o;
}

int extras_merge_menus(const ReadAssetFn& rd, const PutFileFn& put, std::string* log) {
    std::vector<const ExtraPlan*> ch;
    for (const ExtraPlan& p : extras_plan()) if (!p.baked && p.menu.any()) ch.push_back(&p);
    if (ch.empty()) return 0;
    int files = 0;
    std::string lg;
    const std::string skip = ENV_HOT("PSPRECOMP_EXTRAS_SKIP") ? ENV_HOT("PSPRECOMP_EXTRAS_SKIP") : "";   // debug: g3,csel,cust,story,wm,text
    auto skipped = [&](const char* k) { return skip.find(k) != std::string::npos; };
    auto done = [&](const std::string& rel, const Bytes& b, const char* what) {
        put(rel, b);
        files++;
        char s[160];
        std::snprintf(s, sizeof s, "[EXTRAS] merged %s: %s (%zu B)\n", what, rel.c_str(), b.size());
        lg += s;
    };
    {   // Quick Battle select pack: tile, slide-in (+ its copy for the setup panel), name plate, logo plate
        MenuPak pk;
        if (!skipped("g3") && load_pak(rd, kG3, &pk, &lg)) {
            int n = 0;
            for (const ExtraPlan* p : ch) {
                Bytes d;
                struct { int k; const char* kind; } e[] = {{p->g3_tile, "tile"}, {p->g3_art, "art"}, {p->g3_artl, "art"}, {p->g3_name, "name"}, {p->g3_logo, "logo"}};
                for (const auto& x : e) if (x.k >= 0 && pic_bytes(p->menu, x.kind, &d)) { set_blob(pk, size_t(x.k), d); n++; }
            }
            done(crc_path(kG3), menu_pak_build(pk), "Quick Battle select pack");
        }
    }
    {   // the same four pictures for Customization's Character Select, which has a pack of its own
        MenuPak pk;
        if (!skipped("csel") && load_pak(rd, kCsel, &pk, &lg)) {
            const char* kinds[4] = {"tile", "art", "name", "logo"};
            for (const ExtraPlan* p : ch)
                for (int k = 0; k < 4; k++) { Bytes d; if (pic_bytes(p->menu, kinds[k], &d)) set_blob(pk, size_t(DISSIDIA_CSEL_RETAIL + 4 * (p->charId - kFirstNew) + k), d); }
            done(crc_path(kCsel), menu_pak_build(pk), "Character Select pack");
        }
    }
    {   // Customization pack: 146 + 3 * (charId - 33) + kind (strip, plate, tile)
        MenuPak pk;
        if (!skipped("cust") && load_pak(rd, kCust, &pk, &lg)) {
            for (const ExtraPlan* p : ch) {
                const char* kinds[3] = {"cust_strip", "cust_plate", "cust_tile"};
                for (int k = 0; k < 3; k++) { Bytes d; if (pic_bytes(p->menu, kinds[k], &d)) set_blob(pk, size_t(kCustRetail + 3 * (p->charId - kFirstNew) + k), d); }
            }
            done(crc_path(kCust), menu_pak_build(pk), "Customization pack");
        }
    }
    // Customization's EX Mode and Adjust Level pages have packs of their own: the same strip and plate, retail entries + 2 * (charId - 33) + kind
    struct { const char* pak; int retail; const char* what; } pages[] = {{kExPics, kExPicsRetail, "EX Mode page pack"}, {kLevelPics, kLevelPicsRetail, "Adjust Level page pack"}};
    for (const auto& page : pages) {
        MenuPak pk;
        if (!skipped("cust") && load_pak(rd, page.pak, &pk, &lg)) {
            const char* kinds[2] = {"cust_strip", "cust_plate"};
            for (const ExtraPlan* p : ch)
                for (int k = 0; k < 2; k++) { Bytes d; if (pic_bytes(p->menu, kinds[k], &d)) set_blob(pk, size_t(page.retail + 2 * (p->charId - kFirstNew) + k), d); }
            done(crc_path(page.pak), menu_pak_build(pk), page.what);
        }
    }
    {   // The Labyrinth: 40 + 2 * (charId - 33) + kind: card face (on the disc the same pictures as the VS screen's) and the party's name bar
        MenuPak pk;
        if (!skipped("laby") && load_pak(rd, kLabyPics, &pk, &lg)) {
            for (const ExtraPlan* p : ch) {
                const size_t at = size_t(kLabyPicsRetail + 2 * (p->charId - kFirstNew));
                Bytes d;
                if (read_bytes(p->install + "/menu/jp/story_mode/chara2/p_" + p->code + "_1p.gim", &d) || pic_bytes(p->menu, "tile", &d)) set_blob(pk, at, d);
                if (pic_bytes(p->menu, "cust_strip", &d)) set_blob(pk, at + 1, d);
            }
            done(crc_path(kLabyPics), menu_pak_build(pk), "Labyrinth pack");
        }
    }
    {   // Story pictures (gim_2): 72 + stride * kind + (charId - 33) = entity 0x74CD + 48 + stride * kind + (charId - 33)
        MenuPak pk;
        if (!skipped("story") && load_pak(rd, kStory, &pk, &lg)) {
            const char* kinds[4] = {"story_tile", "story_strip", "story_plate", "story_logo"};
            for (const ExtraPlan* p : ch)
                for (int k = 0; k < 4; k++) { Bytes d; if (pic_bytes(p->menu, kinds[k], &d)) set_blob(pk, size_t(kStoryRetail + kStoryStride * k + p->charId - kFirstNew), d); }
            done(crc_path(kStory), menu_pak_build(pk), "Story pack");
        }
    }
    {   // World map faces: 44 + (charId - 33)
        MenuPak pk;
        if (!skipped("wm") && load_pak(rd, kWm, &pk, &lg)) {
            for (const ExtraPlan* p : ch) { Bytes d; if (pic_bytes(p->menu, "wm_face", &d)) set_blob(pk, size_t(kWmRetail + p->charId - kFirstNew), d); }
            done(crc_path(kWm), menu_pak_build(pk), "World map pack");
        }
    }
    // The style texts: record charId of entry 2 of the chara select text pack and of entry 1 of the story one (retail: 33 records)
    auto in_lang = [](const auto& m, const char* lang) { auto n = m.find(lang); if (n == m.end()) n = m.find("en"); return n == m.end() ? m.begin() : n; };
    auto put_about = [&](MenuPak& pk, size_t entry, const char* lang) {
        std::vector<std::u16string> r;
        std::string err;
        if (pk.blobs.size() <= entry || !mess_text_records(pk.blobs[entry], &r, &err)) return;
        for (const ExtraPlan* p : ch) {
            if (p->menu.about.empty()) continue;
            if (int(r.size()) <= p->charId) r.resize(size_t(p->charId) + 1);
            r[size_t(p->charId)] = in_lang(p->menu.about, lang)->second;
        }
        pk.blobs[entry] = mess_text_build(r);
    };
    // Names: entry 0 of the chara select text pack (record = text=), the same records appended to entry 10 of the story text pack
    int last_text = -1;
    for (const ExtraPlan* p : ch) last_text = std::max(last_text, p->text);
    if (last_text >= 0 && !skipped("text")) {
        for (const char* lang : kLangs) {
            MenuPak cs;
            const std::string cpath = lang_path(kCharaText, lang);
            Bytes d;
            std::string err;
            std::vector<std::u16string> recs;
            if (!rd(cpath, &d) || !menu_pak_parse(d, &cs, &err) || cs.blobs.empty() || !mess_text_records(cs.blobs[0], &recs, &err)) continue;
            if (int(recs.size()) <= last_text) recs.resize(size_t(last_text) + 1);
            for (const ExtraPlan* p : ch) {
                if (p->text < 0) continue;
                recs[size_t(p->text)] = in_lang(p->menu.name, lang)->second;
            }
            cs.blobs[0] = mess_text_build(recs);
            put_about(cs, 2, lang);
            done(crc_path(cpath), menu_pak_build(cs), (std::string("chara select names (") + lang + ")").c_str());
            MenuPak st;
            std::vector<std::u16string> have;
            const std::string spath = lang_path(kStoryText, lang);
            if (rd(spath, &d) && menu_pak_parse(d, &st, &err) && st.blobs.size() > 10 && mess_text_records(st.blobs[10], &have, &err) && have.size() < recs.size()) {
                have.insert(have.end(), recs.begin() + long(have.size()), recs.end());
                st.blobs[10] = mess_text_build(have);
                put_about(st, 1, lang);
                done(crc_path(spath), menu_pak_build(st), (std::string("story names (") + lang + ")").c_str());
            }
        }
    }
    // Customization's EX Mode page: names appended to entry 2, texts to entry 3 (roster.cpp exmode_page_wrap gives him the row that names them)
    if (std::any_of(ch.begin(), ch.end(), [](const ExtraPlan* p) { return p->ex_first >= 0; }))
        for (const char* lang : kLangs) {
            MenuPak pk;
            Bytes d;
            std::vector<std::u16string> r[2];
            const std::string path = lang_path(kExText, lang);
            if (!rd(path, &d) || !menu_pak_parse(d, &pk, nullptr) || pk.blobs.size() < 4 || !mess_text_records(pk.blobs[2], &r[0], nullptr) || !mess_text_records(pk.blobs[3], &r[1], nullptr)) continue;
            for (const ExtraPlan* p : ch) {
                if (p->ex_first < 0) continue;
                const std::vector<std::u16string>& t = in_lang(p->menu.ex, lang)->second;
                for (size_t k = 0; k < t.size(); k++) {
                    std::vector<std::u16string>& v = r[k & 1];
                    const size_t at = size_t(p->ex_first) + k / 2;
                    if (v.size() <= at) v.resize(at + 1);
                    v[at] = t[k];
                }
            }
            for (int k = 0; k < 2; k++) pk.blobs[size_t(2 + k)] = mess_text_build(r[k]);
            done(crc_path(path), menu_pak_build(pk), (std::string("EX Mode page (") + lang + ")").c_str());
        }
    if (log) *log += lg;
    return files;
}

}  // namespace dissidia
