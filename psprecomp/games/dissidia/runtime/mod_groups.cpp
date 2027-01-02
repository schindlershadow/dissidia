// Settings > Mods: which group an installed mod is in, what it is called there, and the portraits of the fighters (PspModGroups, psp_settings.h).
#include "psp_settings.h"
#include "psp_tex_pack.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

std::string dissidia_mods_dir();   // hooks_io.cpp

namespace fs = std::filesystem;

namespace {
enum Group { NtFighters, Added, Moves, Sound, Stages, Costumes, Other };

std::string str_of(const std::string& js, const char* key, size_t from = 0) {   // the text of "key": "...", or ""
    size_t at = js.find("\"" + std::string(key) + "\"", from);
    if (at == std::string::npos) return "";
    at = js.find_first_not_of(" \t\r\n:", at + std::strlen(key) + 2);
    if (at == std::string::npos || js[at] != '"') return "";
    const size_t e = js.find('"', at + 1);
    return e == std::string::npos ? "" : js.substr(at + 1, e - at - 1);
}
bool ends(const std::string& s, const char* t) { const size_t n = std::strlen(t); return s.size() > n && s.compare(s.size() - n, n, t) == 0; }

PspModSort sort(const PspModEntry& m) {
    PspModSort s;
    const auto added = [&](const std::string& name) {
        s.group = Added; s.name = name;
        s.help_on = name + " can be picked as a fighter. Select to switch " + name + " off.";
        s.help_off = name + " is switched off. Select to have this fighter in the game.";
    };
    if (m.from == PspModEntry::Character) { added(m.name); return s; }
    if (m.from == PspModEntry::Moves) {
        s.group = Moves;
        s.help_on = "You can equip the new moves in the Abilities menu.";
        s.help_off = "The new moves are hidden. Select to equip them in the Abilities menu.";
        return s;
    }
    const std::string kind = str_of(m.json, "kind"), about = str_of(m.json, "about");
    const size_t ch = m.json.find("\"character\"");
    const std::string who = ch == std::string::npos ? "" : str_of(m.json, "name", ch);
    if (kind == "retail" && ends(m.folder, "-nt")) {
        s.group = NtFighters;
        if (!who.empty()) s.name = who;
        s.help_on = "The model from Dissidia NT is on. Select to go back to the original model.";
        s.help_off = "The original model is on. Select to use the one from Dissidia NT.";
    } else if (kind == "dlc") {
        s.group = Costumes;
        s.help_on = s.help_off = about;
    } else if (!who.empty() && kind != "retail") added(who);
    else {
        static const struct { const char* folder; Group group; const char* name; } kNt[] = {
            {"nt-music", Sound, "Music"}, {"nt-hits", Sound, "Hit Sounds"}, {"nt-sounds", Sound, "Footsteps"}, {"nt-sky", Stages, "Skies"}, {"nt-stages", Stages, "Stage Surfaces"}};
        s.group = Other;
        s.help_on = s.help_off = str_of(m.json, "description").empty() ? about : "";
        for (const auto& n : kNt) if (m.folder == n.folder) { s.group = n.group; s.name = n.name; }
        int tracks = 0;
        if (s.group == Sound && std::sscanf(about.c_str(), "%d tracks", &tracks) == 1 && tracks > 0) s.note = std::to_string(tracks) + " tracks";
    }
    return s;
}

// A fighter mod's portrait is its one texture of 1536 x 1536 (tools/ntmod/portraits.py): a PNG, or an .astc on phones.
constexpr int kPortrait = 1536, kSmall = 256;
bool portrait_of(const fs::path& dir, std::vector<uint8_t>* rgba, int* w, int* h, std::string* name) {
    std::error_code ec;
    std::vector<std::pair<uintmax_t, fs::path>> all;       // the biggest first: 1900 files of 27 fighters took 12 s to open from a hard disk
    for (const auto& f : fs::directory_iterator(dir / "install" / "textures", ec)) {
        const std::string ext = f.path().extension().u8string();
        if (ext == ".png" || ext == ".astc") { std::error_code e2; const uintmax_t n = f.file_size(e2); if (!e2) all.emplace_back(n, f.path()); }
    }
    std::sort(all.rbegin(), all.rend());
    for (const auto& [bytes, path] : all) {
        const bool png = path.extension() == ".png";
        std::ifstream in(path, std::ios::binary);
        unsigned char b[24] = {};
        if (!in.read(reinterpret_cast<char*>(b), sizeof b)) continue;
        const int fw = png ? b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19] : b[7] | b[8] << 8 | b[9] << 16;
        const int fh = png ? b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23] : b[10] | b[11] << 8 | b[12] << 16;
        if (fw != kPortrait || fh != kPortrait) continue;
        in.seekg(0);
        const std::string d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::string err;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(d.data());
        if ((png ? psp_png_decode_rgba(p, d.size(), *rgba, *w, *h, &err) : psp_astc_decode_rgba(p, d.size(), *rgba, *w, *h, &err)) && *w == kPortrait && *h == kPortrait) { *name = path.filename().u8string() + " " + std::to_string(bytes); return true; }
        std::fprintf(stderr, "[MODS] portrait %s: %s\n", path.u8string().c_str(), err.c_str());
    }
    return false;
}

// The small picture is kept in <mods>/.portraits/<folder>: a line with the texture's name and size, then the pixels. Read again when that texture is gone or has another size.
fs::path kept(const fs::path& dir) { return fs::u8path(dissidia_mods_dir()) / ".portraits" / dir.filename(); }
bool kept_read(const fs::path& dir, std::vector<uint8_t>* rgba) {
    std::ifstream in(kept(dir), std::ios::binary);
    std::string line;
    if (!std::getline(in, line)) return false;
    const size_t sp = line.rfind(' ');
    std::error_code ec;
    if (sp == std::string::npos || std::to_string(fs::file_size(dir / "install" / "textures" / fs::u8path(line.substr(0, sp)), ec)) != line.substr(sp + 1) || ec) return false;
    rgba->resize(size_t(kSmall) * kSmall * 4);
    return bool(in.read(reinterpret_cast<char*>(rgba->data()), std::streamsize(rgba->size())));
}
void kept_write(const fs::path& dir, const std::string& name, const std::vector<uint8_t>& rgba) {
    std::error_code ec;
    fs::path to = kept(dir), part = to;
    part += ".part";
    fs::create_directories(to.parent_path(), ec);
    { std::ofstream o(part, std::ios::binary | std::ios::trunc); o << name << '\n'; o.write(reinterpret_cast<const char*>(rgba.data()), std::streamsize(rgba.size())); o.close(); if (!o) { fs::remove(part, ec); return; } }
    fs::rename(part, to, ec);
}

// Read on three threads, in the order asked for. Never destroyed: they may still read when the game quits.
// shortcut: kept for the session (256 KB each), free them when the menu closes if a mods folder ever has hundreds of fighters.
struct Portraits {
    std::mutex mu;
    std::condition_variable cv;
    int threads = 0;
    size_t read = 0;
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    std::deque<std::string> todo;
    std::map<std::string, std::shared_ptr<const PspModPicture>> done;   // null: on its way

    void run() {
        std::vector<uint8_t> px;
        for (;;) {
            std::string dir;
            {
                std::unique_lock<std::mutex> lk(mu);
                cv.wait(lk, [&] { return !todo.empty(); });
                dir = todo.front(); todo.pop_front();
            }
            auto p = std::make_shared<PspModPicture>();
            int w = 0, h = 0;
            std::string name;
            const fs::path at = fs::u8path(dir);
            if (kept_read(at, &p->rgba)) p->w = p->h = kSmall;
            else if (p->rgba.clear(); portrait_of(at, &px, &w, &h, &name)) {
                constexpr int k = kPortrait / kSmall;
                p->w = p->h = kSmall; p->rgba.assign(size_t(kSmall) * kSmall * 4, 0);
                for (int y = 0; y < kSmall; y++) for (int x = 0; x < kSmall; x++) {
                    unsigned s[4] = {};
                    for (int v = 0; v < k; v++) for (int u = 0; u < k; u++) { const uint8_t* q = &px[(size_t(y * k + v) * size_t(w) + size_t(x * k + u)) * 4]; for (int c = 0; c < 3; c++) s[c] += unsigned(q[c]) * q[3]; s[3] += q[3]; }
                    uint8_t* o = &p->rgba[size_t(y * kSmall + x) * 4];
                    if (s[3]) { for (int c = 0; c < 3; c++) o[c] = uint8_t(s[c] / s[3]); o[3] = uint8_t(s[3] / unsigned(k * k)); }
                }
                kept_write(at, name, p->rgba);
            }
            std::lock_guard<std::mutex> lk(mu);
            done[dir] = std::move(p);
            if (++read == done.size()) std::fprintf(stderr, "[MODS] %zu portraits read, %lld ms after the first was asked for\n", read, static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()));
        }
    }
};
std::shared_ptr<const PspModPicture> portrait(const std::string& dir) {
    static Portraits* const g = new Portraits;
    std::lock_guard<std::mutex> lk(g->mu);
    const auto [it, fresh] = g->done.try_emplace(dir);
    if (fresh) {
        g->todo.push_back(dir);
        if (g->threads < 3) { g->threads++; std::thread([] (Portraits* x) { x->run(); }, g).detach(); }
        g->cv.notify_one();
    }
    return it->second;
}
}  // namespace

// hooks_io.cpp
void dissidia_mod_groups_register() {
    PspModGroups g;
    g.groups = {
        {"Dissidia NT Fighters", "The fighters with their models from Dissidia NT.", true},
        {"Added Fighters", "Fighters the original game does not have.", true},
        {"Fighter Moves", "New moves for fighters of the game."},
        {"Sound and Music", "Music, hit sounds and footsteps."},
        {"Stages", "Skies and surfaces of the stages."},
        {"Costumes and Skins", "More looks for the fighters: DLC costumes and the skins of costume packs.", false, true},
        {"Other Mods", "Everything else that is installed."},
    };
    g.sort = sort;
    g.picture = portrait;
    psp_settings_set_mod_groups(g);
}
