// games/dissidia/runtime/skins.cpp - see skins.h.
#include "skins.h"

#include "gim_decode.h"
#include "psp_report.h"
#include "skin_model.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <set>

namespace fs = std::filesystem;

namespace dissidia_skins {
namespace {

const char* const k_official[] = {
#include "dlc_official.inc"
};
constexpr size_t kMaxModel = 3u * 1024 * 1024, kRowFile = 76, kRec = 0x44;

std::string hash16(const Bytes& b) { return psp_report::sha256_hex(b.data(), b.size()).substr(0, 16); }
bool official(const Bytes& b) { return std::binary_search(std::begin(k_official), std::end(k_official), hash16(b), [](const std::string& x, const std::string& y) { return x < y; }); }

Bytes read_file(const fs::path& p, size_t limit) {   // empty: missing, unreadable or larger than `limit`
    std::error_code ec;
    const auto n = fs::file_size(p, ec);
    if (ec || n == 0 || n > limit) return {};
    Bytes b(static_cast<size_t>(n));
    std::ifstream f(p, std::ios::binary);
    f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
    return size_t(f.gcount()) == b.size() ? b : Bytes();
}
bool write_file(const fs::path& p, const void* d, size_t n) {   // whole or not at all; two copies of the game may write the same file
    static const unsigned self = std::random_device{}();
    const fs::path t = p.parent_path() / (p.filename().u8string() + "." + std::to_string(self) + ".part");
    std::error_code ec;
    { std::ofstream f(t, std::ios::binary | std::ios::trunc); f.write(static_cast<const char*>(d), std::streamsize(n)); f.close(); if (!f) { fs::remove(t, ec); return false; } }
    fs::rename(t, p, ec);
    if (ec) { std::error_code e2; fs::remove(t, e2); }
    return !ec;
}
bool write_file(const fs::path& p, const Bytes& b) { return write_file(p, b.data(), b.size()); }

std::string row_asset(int n) { char t[32]; std::snprintf(t, sizeof t, "dlc/obj/dlc_%03doe.bin", n & 255); return t; }

bool is_id(const std::string& s) { return s.size() == 16 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }

// "P_SEV100_4P" / "P_SEV100_4P_A" as in a row file, lower case; "" when it is not such a name
std::string model_name(const Bytes& row) {
    std::string s;
    for (size_t i = 44; i < 60 && row[i]; i++) s += char(std::tolower(row[i]));
    const auto alpha = [&](size_t i) { return std::isalpha((unsigned char)s[i]) != 0; };
    const auto digit = [&](size_t i) { return std::isdigit((unsigned char)s[i]) != 0; };
    if ((s.size() != 11 && s.size() != 13) || s.compare(0, 2, "p_") || !alpha(2) || !alpha(3) || !alpha(4) || !digit(5) || !digit(6) || !digit(7) || s[8] != '_' ||
        !std::isxdigit((unsigned char)s[9]) || s[10] != 'p' || (s.size() == 13 && s.compare(11, 2, "_a")))
        return "";
    return s;
}

bool face_ok(const Bytes& b) { dissidia::GimImage g; return b.size() <= 128 * 1024 && dissidia::gim_decode(b.data(), b.size(), 0, &g) && g.w <= 256 && g.h <= 256; }

// ---- skin.json ------------------------------------------------------------------------------------------------------

int json_int(const std::string& js, const char* key) {
    const size_t k = js.find(std::string("\"") + key + "\":");
    return k == std::string::npos ? 0 : std::atoi(js.c_str() + k + std::strlen(key) + 3);
}
std::string json_str(const std::string& js, const char* key) {   // (written by save() without anything to unescape)
    const size_t k = js.find(std::string("\"") + key + "\": \"");
    if (k == std::string::npos) return "";
    const size_t a = k + std::strlen(key) + 5, e = js.find('"', a);
    return e == std::string::npos ? "" : js.substr(a, e - a);
}
std::mutex g_problem_mu;
std::map<std::string, std::string> g_problems;   // id -> why (skin_problem)
constexpr char kGone[] = "deleted";   // a file in a skin's folder: it goes at the next start
fs::path root(const std::string& mods) { return fs::u8path(mods) / kFolder; }

bool save(const fs::path& dir, const Skin& s) {
    std::string pack;
    for (char c : s.pack) if ((unsigned char)c >= 32 && c != '"' && c != '\\' && pack.size() < 80) pack += c;
    const std::string js = "{\n  \"pack\": \"" + pack + "\",\n  \"fighter\": " + std::to_string(s.fighter) + ",\n  \"costume\": " + std::to_string(s.costume) + ",\n  \"row\": " +
                           std::to_string(s.row) + ",\n  \"assist_row\": " + std::to_string(s.assist_row) + "\n}\n";
    return write_file(dir / "skin.json", js.data(), js.size());
}
bool load(const fs::path& dir, Skin* s) {
    s->id = dir.filename().u8string();
    const Bytes b = read_file(dir / "skin.json", 4096);
    const std::string js(b.begin(), b.end());
    std::error_code ec;
    const auto n = fs::file_size(dir / "model.gmo", ec);
    const int f = json_int(js, "fighter");
    if (!is_id(s->id) || ec || n > kMaxModel || f < 1 || f > 255 || fs::exists(dir / kGone, ec)) return false;
    s->fighter = uint8_t(f); s->pack = json_str(js, "pack"); s->bytes = uint32_t(n);
    s->assist = fs::exists(dir / "assist.gmo", ec);
    s->costume = json_int(js, "costume"); s->row = json_int(js, "row"); s->assist_row = json_int(js, "assist_row");
    const auto row_ok = [](int r) { return r >= kFirstRow && r <= kLastRow; };
    if (s->costume < kFirstCostume || s->costume >= kFirstCostume + kPerFighter || !row_ok(s->row)) s->costume = s->row = s->assist_row = 0;
    if (!s->assist || !row_ok(s->assist_row)) s->assist_row = 0;
    return true;
}

bool turn_on(const std::vector<Skin>& all, Skin* s, std::string* why) {   // takes a free costume number and row
    std::set<int> costumes, rows;
    for (const Skin& o : all) if (o.id != s->id && o.on()) { if (o.fighter == s->fighter) costumes.insert(o.costume); rows.insert(o.row); rows.insert(o.assist_row); }
    if (int(costumes.size()) >= kPerFighter) { *why = "8 of 8 on: turn one off first"; return false; }
    const auto take = [&]() { for (int r = kFirstRow; r <= kLastRow; r++) if (rows.insert(r).second) return r; return 0; };
    const int row = take(), assist = s->assist ? take() : 0;
    if (!row) { *why = "No room: " + std::to_string(kLastRow - kFirstRow + 1) + " skins and assists are on in total. Turn one off first"; return false; }
    int c = kFirstCostume;
    while (costumes.count(c)) c++;
    s->costume = c; s->row = row; s->assist_row = assist;
    return true;
}

}  // namespace

std::string dlc_file_name(const std::string& asset) {
    uint32_t r = 0xFFFFFFFFu;
    for (unsigned char c : asset) {
        r ^= uint32_t(c) << 24;
        for (int i = 0; i < 8; i++) r = (r & 0x80000000u) ? (r << 1) ^ 0x04C11DB7u : r << 1;
    }
    char t[16];
    std::snprintf(t, sizeof t, "%08x.edat", ~r);
    return t;
}

std::string Import::text() const {
    if (!error.empty()) return "Not installed: " + error;
    const auto n = [](int k, const char* what) { return std::to_string(k) + " " + what + (k == 1 ? "" : "s"); };
    std::string t = "Installed " + n(added, "skin") + " (" + std::to_string(turned_on) + (turned_on == 1 ? " is" : " are") + " on, up to 8 per fighter).";
    if (full) t += " All " + std::to_string(kLastRow - kFirstRow + 1) + " places are taken, so the others are off.";
    if (skins > added) t += " " + std::to_string(skins - added) + (skins - added == 1 ? " was" : " were") + " there already.";
    if (other || damaged) t += " Left out: " + (other ? n(other, "other file") : std::string()) + (other && damaged ? ", " : "") + (damaged ? n(damaged, "damaged model") : std::string()) + ".";
    return t;
}

Import skins_import(const std::vector<std::string>& files, const std::string& pack, const std::string& mods_dir, const std::function<void(int done, int of)>& progress) {
    Import r;
    std::map<std::string, fs::path> in;   // lower-case name -> path
    for (const std::string& f : files) {
        std::string n = fs::u8path(f).filename().u8string();
        for (char& c : n) c = char(std::tolower((unsigned char)c));
        in.emplace(n, fs::u8path(f));
    }
    std::set<std::string> used;
    const auto get = [&](const std::string& asset, size_t limit) { const auto it = in.find(dlc_file_name(asset)); if (it == in.end()) return Bytes(); used.insert(it->first); return read_file(it->second, limit); };

    struct Row { std::string name; uint8_t fighter, costume, type; };
    std::vector<Row> rows;
    bool has_official = false;
    for (int n = 1; n <= 255; n++) {
        const Bytes b = get(row_asset(n), kRowFile);
        if (b.size() != kRowFile) continue;
        const Row w{model_name(b), b[14], b[15], b[16]};
        if (official(b) && !w.name.empty() && official(get("obj/" + w.name + ".gmo", kMaxModel + 1))) { has_official = true; continue; }
        if (w.name.empty() || w.fighter < 1 || w.fighter > 32) continue;   // (separate weapons of a costume are rows of fighter 0: the skin shows the fighter's usual ones)
        rows.push_back(w);
    }
    {   // one per fighter, then the second of each ...: when the rows run out every fighter has about as many
        std::map<int, int> n;
        std::vector<std::pair<int, Row>> v;
        for (Row& w : rows) { const int k = n[w.fighter * 256 + w.type]++; v.emplace_back(k, std::move(w)); }
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        rows.clear();
        for (auto& x : v) rows.push_back(std::move(x.second));
    }
    std::vector<Skin> all = skins_list(mods_dir);
    std::set<std::string> have;
    for (const Skin& s : all) have.insert(s.id);
    std::error_code ec;
    const int of = int(std::count_if(rows.begin(), rows.end(), [](const Row& w) { return w.type == 0 || w.type == 16; }));
    int done = 0;
    for (const Row& w : rows) {
        if (w.type != 0 && w.type != 16) continue;   // 8: an assist, taken with its costume below
        if (progress) progress(done++, of);
        const Bytes model = get("obj/" + w.name + ".gmo", kMaxModel + 1);
        std::string why;
        if (!skin_model_check(model, &why)) {
            std::fprintf(stderr, "[SKINS] %s: %s left out: %s\n", pack.c_str(), w.name.c_str(), model.empty() ? "no model in the pack" : why.c_str());
            r.damaged++; r.damaged_names.push_back(w.name);
            continue;
        }
        const Bytes aura = get("obj/" + w.name + ".exex", 4096), face = get("menu/jp/battle/chara_image/" + w.name + ".gim", 128 * 1024);
        get("obj/" + w.name + ".cosx", 0);   // only marks it as known: the disc's is used
        Bytes assist;
        for (const Row& a : rows) if (a.type == 8 && a.fighter == w.fighter && a.costume == w.costume) assist = get("obj/" + a.name + ".gmo", kMaxModel + 1);
        r.skins++;
        Skin s;
        s.id = hash16(model); s.pack = pack; s.fighter = w.fighter; s.bytes = uint32_t(model.size());
        if (!have.insert(s.id).second) continue;
        s.assist = !assist.empty() && skin_model_check(assist, &why);
        const fs::path dir = root(mods_dir) / s.id, tmp = root(mods_dir) / ("." + s.id);
        fs::remove_all(tmp, ec);
        fs::create_directories(tmp, ec);
        if (turn_on(all, &s, &why)) r.turned_on++;
        else r.full = r.full || why[0] == 'N';   // "No room"
        bool ok = write_file(tmp / "model.gmo", model) && (!s.assist || write_file(tmp / "assist.gmo", assist)) && (!skin_aura_check(aura) || write_file(tmp / "aura.exex", aura)) &&
                  (face.empty() || !face_ok(face) || write_file(tmp / "face.gim", face)) && save(tmp, s);
        if (ok) { fs::remove_all(dir, ec); fs::rename(tmp, dir, ec); ok = !ec; }   // (a folder of that name that is no whole skin)
        if (!ok) { fs::remove_all(tmp, ec); r.error = "cannot write to " + root(mods_dir).u8string() + " (disk full?). " + std::to_string(r.added) + " skins were installed."; return r; }
        r.added++;
        all.push_back(s);
    }
    for (const auto& f : in) {
        if (used.count(f.first) && !has_official) continue;
        if (has_official && official(read_file(f.second, 64u << 20))) r.official.push_back(f.second.u8string());
        else if (!used.count(f.first)) r.other++;
    }
    return r;
}

std::vector<Skin> skins_list(const std::string& mods_dir) {
    std::vector<Skin> v;
    std::error_code ec;
    for (auto it = fs::directory_iterator(root(mods_dir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        Skin s;
        if (it->path().filename().u8string()[0] != '.' && load(it->path(), &s)) v.push_back(std::move(s));
    }
    std::sort(v.begin(), v.end(), [](const Skin& a, const Skin& b) { return a.fighter != b.fighter ? a.fighter < b.fighter : a.pack != b.pack ? a.pack < b.pack : a.id < b.id; });
    std::set<int> rows;                             // two folders with the same row or costume (edited or copied by hand): the first keeps it
    std::set<std::pair<int, int>> costumes;
    for (Skin& s : v)
        if (s.on() && (!costumes.insert({s.fighter, s.costume}).second || !rows.insert(s.row).second || (s.assist_row && !rows.insert(s.assist_row).second))) s.costume = s.row = s.assist_row = 0;
    return v;
}

bool skin_set_on(const std::string& mods_dir, const std::string& id, bool on, std::string* why) {
    const std::vector<Skin> all = skins_list(mods_dir);
    for (Skin s : all) {
        if (s.id != id) continue;
        if (s.on() == on) return true;
        if (!on) s.costume = s.row = s.assist_row = 0;
        else if (!turn_on(all, &s, why)) return false;
        if (save(root(mods_dir) / id, s)) return true;
        *why = "Cannot write the skin's folder";
        return false;
    }
    *why = "This skin is no longer there";
    return false;
}

bool skin_delete(const std::string& mods_dir, const std::string& id) {
    std::error_code ec;
    const fs::path dir = root(mods_dir) / id;
    return is_id(id) && fs::is_directory(dir, ec) && write_file(dir / kGone, "1", 1);
}

void skins_clean(const std::string& mods_dir) {
    std::error_code ec, e2;
    std::vector<fs::path> gone;
    for (auto it = fs::directory_iterator(root(mods_dir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) if (is_id(it->path().filename().u8string()) && fs::exists(it->path() / kGone, e2)) gone.push_back(it->path());
    // what a crash in an install left: the unpacked archive (dlc_mod.cpp) and half-written skins. Another copy of the game may be installing: only old ones.
    const auto old = [](const fs::path& p) { std::error_code e; const auto t = fs::last_write_time(p, e); return !e && fs::file_time_type::clock::now() - t > std::chrono::hours(1); };
    for (auto it = fs::directory_iterator(root(mods_dir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) if (const std::string n = it->path().filename().u8string(); n[0] == '.' && is_id(n.substr(1)) && old(it->path())) gone.push_back(it->path());
    if (const fs::path unpack = fs::u8path(mods_dir) / ".dlc_unpack"; old(unpack)) gone.push_back(unpack);
    for (const auto& d : gone) fs::remove_all(d, e2);
}

RetailRows retail_rows(const Bytes& b) {
    RetailRows out;
    if (b.size() < 8) return out;
    uint32_t n; std::memcpy(&n, &b[4], 4);
    for (size_t i = 0; i < n && 8 + (i + 1) * kRec <= b.size(); i++) {
        std::array<uint8_t, kRec> r;
        std::memcpy(r.data(), &b[8 + i * kRec], kRec);
        const std::string name(reinterpret_cast<const char*>(&r[36]), strnlen(reinterpret_cast<const char*>(&r[36]), 16));   // "P_SEV100_1P", the assist "P_SEV100_1P_A" (also there: _W, _PUB)
        if (r[6] && name.size() >= 11 && !name.compare(0, 2, "P_") && !name.compare(8, 3, "_1P") && (name.size() == 11 || name.substr(11) == "_A")) out.emplace(r[6] + (name.size() == 11 ? 0 : 0x100), r);
    }
    return out;
}

std::string row_code(const std::array<uint8_t, 0x44>& row) {
    std::string c;
    for (size_t i = 38; i < 44; i++) c += char(std::tolower(row[i]));
    return c;
}

std::string row_objx(const std::array<uint8_t, 0x44>& row) {
    return "obj/" + std::string(reinterpret_cast<const char*>(&row[52]), strnlen(reinterpret_cast<const char*>(&row[52]), 16)) + ".objx";
}

Bytes skin_row_file(const std::array<uint8_t, 0x44>& retail, int row, int costume, const std::string& code, bool assist) {
    Bytes b(kRowFile, 0);
    b[0] = 12; b[4] = 1;
    std::memcpy(&b[8], retail.data(), kRec);
    const uint16_t id = uint16_t(703 + row);
    std::memcpy(&b[8], &id, 2);
    b[15] = uint8_t(costume); b[17] = uint8_t(row);
    std::string n = "p_" + code + "_" + costume_char(costume) + "p" + (assist ? "_a" : "");
    for (char& c : n) c = char(std::toupper((unsigned char)c));
    std::memset(&b[44], 0, 16);
    std::memcpy(&b[44], n.data(), std::min<size_t>(n.size(), 15));
    return b;
}

std::map<std::string, std::string> skins_net_rows(const std::string& dir) {
    std::map<std::string, std::string> out;
    std::error_code ec;
    fs::remove_all(fs::u8path(dir), ec);
    fs::create_directories(fs::u8path(dir), ec);
    for (int k = 0; k < kNetRows; k++) {
        const std::string f = dlc_file_name(row_asset(kFirstNetRow + k));
        if (!write_file(fs::u8path(dir) / f, skin_row_file({}, kFirstNetRow + k, kFirstNetCostume + k, "net", false))) return {};
        out[f] = (fs::u8path(dir) / f).u8string();
    }
    return out;
}

std::string skin_problem(const std::string& id) {
    std::lock_guard<std::mutex> lk(g_problem_mu);
    const auto it = g_problems.find(id);
    return it == g_problems.end() ? "" : it->second;
}

bool skins_net_room(const std::string& dir, uint64_t bytes) {
    std::error_code ec;
    const auto s = fs::space(fs::u8path(dir), ec);
    if (!ec && s.available < bytes) return false;   // (a system that does not say: the test file decides)
    const fs::path t = fs::u8path(dir) / "room";
    const bool ok = write_file(t, "1", 1);
    fs::remove(t, ec);
    return ok;
}

std::map<std::string, std::string> skins_net_files(const std::string& code, int k, const std::string& file) {
    std::map<std::string, std::string> out;
    const std::string name = "p_" + code + "_" + char(std::tolower(costume_char(kFirstNetCostume + k))) + "p";
    for (const char* x : {"gmo", "cosx", "exex"}) out[dlc_file_name("obj/" + name + "." + x)] = file + "." + x;
    out[dlc_file_name("menu/jp/battle/chara_image/" + name + ".gim")] = file + ".gim";
    std::error_code ec;
    for (auto it = out.begin(); it != out.end();) it = fs::exists(fs::u8path(it->second), ec) ? std::next(it) : out.erase(it);
    return out;
}

std::map<std::string, std::string> skins_dlc_files(const std::string& mods_dir, const RetailRows& rows, const ReadRetail& retail) {
    std::map<std::string, std::string> out;
    const fs::path base = root(mods_dir), gen = base / ".rows";
    std::error_code ec;
    for (const Skin& s : skins_list(mods_dir)) {
        const auto row = rows.find(s.fighter);
        if (!s.on() || row == rows.end()) continue;
        const std::string code = row_code(row->second);
        const fs::path dir = base / s.id;
        const std::string name = "p_" + code + "_" + char(std::tolower(costume_char(s.costume))) + "p", first = "obj/p_" + code + "_1p";
        // the first time: the disc's travel and hits (a "1" is from a version without the hits), and its .cosx next to the model (without one the fighter has no voice)
        const auto prepare = [&](const char* file, const std::string& asset, const std::array<uint8_t, 0x44>& r) {
            const fs::path done = dir / (std::string(file) + ".ok");
            if (read_file(done, 16) == Bytes{'2'}) return true;
            Bytes disc, objx, m = read_file(dir / (std::string(file) + ".gmo"), kMaxModel);
            std::string why;
            if (skin_model_check(m, &why)) {
                if (!retail(asset, &disc)) why = "the disc has no " + asset;
                else if (!retail(row_objx(r), &objx)) why = "the disc has no " + row_objx(r);
                else if (skin_model_travel(&m, disc, &why) && skin_model_hits(&m, disc, skin_hit_bones(objx, disc), &why) && skin_model_check(m, &why)) {
                    if (write_file(dir / (std::string(file) + ".gmo"), m) && write_file(done, "2", 1)) return true;
                    why = "its folder cannot be written";
                }
            }
            std::fprintf(stderr, "[SKINS] %s (%s, %s) not used: %s\n", s.id.c_str(), s.pack.c_str(), file, why.c_str());
            std::lock_guard<std::mutex> lk(g_problem_mu);
            g_problems[s.id] = why;
            return false;
        };
        { std::lock_guard<std::mutex> lk(g_problem_mu); g_problems.erase(s.id); }
        if (!prepare("model", first + ".gmo", row->second)) continue;
        if (!fs::exists(dir / "model.cosx", ec)) { Bytes c; if (retail(first + ".cosx", &c)) write_file(dir / "model.cosx", c); }
        fs::create_directories(gen, ec);
        const auto add = [&](const std::string& asset, const fs::path& p) { if (fs::exists(p, ec)) out[dlc_file_name(asset)] = p.u8string(); };
        const auto add_row = [&](const std::array<uint8_t, 0x44>& r, int n, bool assist) {
            const std::string f = dlc_file_name(row_asset(n));
            if (write_file(gen / f, skin_row_file(r, n, s.costume, code, assist))) out[f] = (gen / f).u8string();
        };
        add_row(row->second, s.row, false);
        add("obj/" + name + ".gmo", dir / "model.gmo");
        add("obj/" + name + ".cosx", dir / "model.cosx");
        add("obj/" + name + ".exex", dir / "aura.exex");
        add("menu/jp/battle/chara_image/" + name + ".gim", dir / "face.gim");
        const auto arow = rows.find(s.fighter + 0x100);
        if (s.assist_row && arow != rows.end() && prepare("assist", first + "_a.gmo", arow->second)) {
            add_row(arow->second, s.assist_row, true);
            add("obj/" + name + "_a.gmo", dir / "assist.gmo");
        }
    }
    return out;
}

}  // namespace dissidia_skins
