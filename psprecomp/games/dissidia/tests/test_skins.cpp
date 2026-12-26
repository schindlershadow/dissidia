// Host test of skins.cpp with made-up packs (run_skins_test.sh). With more arguments: test_skins <work> <folder of .edat files>... imports real packs.
#include "../runtime/skins.h"
#include "../runtime/skin_model.h"
#include "skin_model_fixture.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;
using namespace dissidia_skins;
static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); g_bad++; } } while (0)

// Stands in for the runtime's SHA-256: a file starting with "official" gets the hash of a real official DLC file.
static const char* const k_official[] = {
#include "../runtime/dlc_official.inc"
};
namespace psp_report { std::string sha256_hex(const uint8_t* d, size_t n) {
    if (n >= 8 && !std::memcmp(d, "official", 8)) return std::string(k_official[3]) + std::string(48, '0');
    uint64_t a = 1469598103934665603ull; for (size_t i = 0; i < n; i++) a = (a ^ d[i]) * 1099511628211ull;
    char t[65]; std::snprintf(t, sizeof t, "%016llx%048d", (unsigned long long)a, 0); return t; } }

static void save(const fs::path& p, const B& b) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())); }
static B load(const fs::path& p) { std::ifstream f(p, std::ios::binary); return B(std::istreambuf_iterator<char>(f), {}); }
static std::vector<std::string> files_of(const fs::path& d) { std::vector<std::string> v; for (auto& e : fs::directory_iterator(d)) v.push_back(e.path().string()); return v; }
static B row(int n, int fighter, int costume, int type, const std::string& name) {
    B b(76, 0xFF); const uint32_t h[2] = {12, 1}; std::memcpy(b.data(), h, 8); const uint16_t id = uint16_t(703 + n); std::memcpy(&b[8], &id, 2);
    b[14] = uint8_t(fighter); b[15] = uint8_t(costume); b[16] = uint8_t(type); std::memset(&b[44], 0, 32); std::memcpy(&b[44], name.data(), name.size()); return b;
}
static std::string rowname(int n) { char t[32]; std::snprintf(t, sizeof t, "dlc/obj/dlc_%03doe.bin", n); return dlc_file_name(t); }
static B exex() { B b = words({2, 1}); b.resize(88, 0); return b; }
struct Item { int row, fighter, costume; std::string code; Opt o; bool assist = false; };
static void pack(const fs::path& d, const std::vector<Item>& items) {
    fs::create_directories(d);
    for (const Item& i : items) {
        const std::string c = i.costume < 10 ? std::to_string(i.costume) : std::string(1, char('a' + i.costume - 10)), n = "p_" + i.code + "_" + c + "p";
        std::string up = n; for (char& ch : up) ch = char(std::toupper((unsigned char)ch));
        save(d / rowname(i.row), row(i.row, i.fighter, i.costume, 0, up)); save(d / dlc_file_name("obj/" + n + ".gmo"), model(i.o));
        save(d / dlc_file_name("obj/" + n + ".exex"), exex()); save(d / dlc_file_name("menu/jp/battle/chara_image/" + n + ".gim"), gim(16, 16));
        if (i.assist) { save(d / rowname(i.row + 1), row(i.row + 1, i.fighter, i.costume, 8, up + "_A")); save(d / dlc_file_name("obj/" + n + "_a.gmo"), model(i.o)); }
    }
}
static Opt look(float v) { Opt o; o.other = v; o.travel = 9.f; return o; }   // another picture, and another travel than the disc's

int main(int argc, char** argv) {
    const fs::path W = argv[1]; const std::string mods = (W / "mods").string();
    if (argc > 2) {
        for (int i = 2; i < argc; i++) { const Import r = skins_import(files_of(argv[i]), fs::path(argv[i]).filename().string(), mods); std::printf("%s\n", r.text().c_str()); for (auto& n : r.damaged_names) std::printf("  damaged: %s\n", n.c_str()); }
        std::map<int, int> on; int all = 0; for (const Skin& s : skins_list(mods)) { all++; on[s.fighter] += s.on(); } int t = 0; for (auto& x : on) t += x.second;
        std::printf("%d skins, %d on, %zu fighters\n", all, t, on.size()); return 0;
    }
    CHECK(dlc_file_name("dlc/obj/dlc_001oe.bin") == "eac7bf53.edat");
    const B disc = model();
    RetailRows rows; for (int f : {13, 14}) { std::array<uint8_t, 0x44> a{}; a[2] = uint8_t(f + 40); a[6] = uint8_t(f); a[7] = 1; const char* c = f == 13 ? "P_SEV100_1P" : "P_SEV200_1P"; std::memcpy(&a[36], c, 11); std::memcpy(&a[52], f == 13 ? "p_sev100" : "p_sev200", 8); rows[f] = a; a[8] = 8; std::memcpy(&a[36 + 11], "_A", 2); std::memcpy(&a[52 + 8], "_a", 2); rows[f + 0x100] = a; }
    const ReadRetail read = [&](const std::string& n, Bytes* o) { if (n.size() > 5 && n.substr(n.size() - 5) == ".cosx") { *o = B(68, 7); return true; } if (n == "obj/p_sev100_1p.gmo" || n == "obj/p_sev200_1p.gmo" || n == "obj/p_sev100_1p_a.gmo") { *o = disc; return true; } if (n == "obj/p_sev100.objx" || n == "obj/p_sev200.objx" || n == "obj/p_sev100_a.objx") { *o = objx(1); return true; } return false; };

    // two packs that use the same row and costume: both are there, with rows, costumes and names of their own
    pack(W / "one", {{1, 13, 4, "sev100", look(1), true}}); pack(W / "two", {{1, 13, 4, "sev100", look(2)}, {7, 14, 4, "sev200", look(3)}});
    save(W / "two" / "00112233.edat", B(100, 1));   // music
    Import r = skins_import(files_of(W / "one"), "one", mods); CHECK(r.added == 1 && r.turned_on == 1 && r.skins == 1 && r.other == 0 && r.damaged == 0 && r.official.empty());
    r = skins_import(files_of(W / "two"), "two", mods); CHECK(r.added == 2 && r.turned_on == 2 && r.other == 1);
    CHECK(r.text().find("Installed 2 skins") == 0 && r.text().find("1 other file") != std::string::npos);
    auto L = skins_list(mods); CHECK(L.size() == 3); std::set<int> rr; std::set<std::pair<int, int>> cc;
    for (const Skin& s : L) { CHECK(s.on() && s.costume >= 5 && s.costume <= 12 && s.row >= 55 && s.row <= 249); rr.insert(s.row); if (s.assist) rr.insert(s.assist_row); cc.insert({s.fighter, s.costume}); }
    CHECK(rr.size() == 4 && cc.size() == 3); CHECK(L[0].fighter == 13 && L[2].fighter == 14);
    r = skins_import(files_of(W / "two"), "two again", mods); CHECK(r.added == 0 && r.skins == 2 && skins_list(mods).size() == 3);   // no second copy

    // what the game finds
    auto F = skins_dlc_files(mods, rows, read); std::set<std::string> taken;
    for (int n = 1; n <= 255; n++) if (n < 55 || n > 249) taken.insert(rowname(n));
    for (const char* c : {"sev100", "sev200"}) for (int k = 1; k <= 4; k++) taken.insert(dlc_file_name(std::string("obj/p_") + c + "_" + std::to_string(k) + "p.gmo"));
    for (auto& f : F) { CHECK(!taken.count(f.first)); CHECK(fs::exists(f.second)); }
    for (const Skin& s : L) {
        const std::string n = std::string(s.fighter == 13 ? "p_sev100_" : "p_sev200_") + (s.costume < 10 ? std::to_string(s.costume) : std::string(1, char('a' + s.costume - 10))) + "p";
        CHECK(F.count(rowname(s.row)) && F.count(dlc_file_name("obj/" + n + ".gmo")) && F.count(dlc_file_name("obj/" + n + ".cosx")) && F.count(dlc_file_name("obj/" + n + ".exex")) && F.count(dlc_file_name("menu/jp/battle/chara_image/" + n + ".gim")));
        const B b = load(F[rowname(s.row)]); CHECK(b.size() == 76 && b[14] == s.fighter && b[15] == s.costume && b[16] == 0 && b[10] == s.fighter + 40 && (b[8] | b[9] << 8) == 703 + s.row);
        std::string up = n; for (char& c : up) c = char(std::toupper((unsigned char)c)); CHECK(!std::strcmp(reinterpret_cast<const char*>(&b[44]), up.c_str()));
        const B m = load(F[dlc_file_name("obj/" + n + ".gmo")]); CHECK(skin_model_same_travel(m, disc)); CHECK(skin_model_same_hits(m, disc, {1}));   // the disc's travel and hits, the pack's look
        CHECK(m != disc);
        if (s.assist) { CHECK(F.count(rowname(s.assist_row)) && F.count(dlc_file_name("obj/" + n + "_a.gmo"))); const B a = load(F[rowname(s.assist_row)]); CHECK(a[16] == 8 && !std::strcmp(reinterpret_cast<const char*>(&a[44]), (up + "_A").c_str()) && !std::strcmp(reinterpret_cast<const char*>(&a[60]), "p_sev100_a")); CHECK(skin_model_same_hits(load(F[dlc_file_name("obj/" + n + "_a.gmo")]), disc, {1})); }
    }
    CHECK(skins_dlc_files(mods, rows, read) == F);
    {   // one that an older version prepared (travel only) is done again
        const fs::path d = fs::path(mods) / "skins" / L[0].id; const B now = load(d / "model.gmo"); B old = model(look(1)); std::string w; CHECK(skin_model_travel(&old, disc, &w)); CHECK(now != old);
        save(d / "model.gmo", old); save(d / "model.ok", {'1'}); skins_dlc_files(mods, rows, read); CHECK(skin_model_same_hits(load(d / "model.gmo"), disc, {1}));
    }

    {   // the disc's rows: the first costume itself, not its other objects (fighter 29's weapon comes before the assist and the player is type 16)
        B t; put<uint32_t>(t, 12); put<uint32_t>(t, 5);
        for (auto& x : std::vector<std::pair<int, std::string>>{{8, "P_GST110_1P_W"}, {0, "P_GST110_1P_PUB"}, {16, "P_GST110_1P"}, {8, "P_GST110_1P_A"}, {0, "P_GST110_2P"}}) { B r(0x44, 0); r[6] = 29; r[7] = 1; r[8] = uint8_t(x.first); std::memcpy(&r[36], x.second.data(), x.second.size()); t = cat({t, r}); }
        const RetailRows q = retail_rows(t); CHECK(q.size() == 2 && q.at(29)[8] == 16 && q.at(29 + 0x100)[47] == '_' && q.at(29 + 0x100)[48] == 'A'); CHECK(skin_row_file(q.at(29), 60, 6, "gst110", false)[16] == 16);
        t.resize(t.size() - 30); CHECK(retail_rows(t).size() == 2); CHECK(retail_rows({}).empty());
    }

    // eight per fighter
    std::vector<Item> many; for (int i = 0; i < 8; i++) many.push_back({20 + i, 13, 4 + i, "sev100", look(float(10 + i))});
    pack(W / "many", many); r = skins_import(files_of(W / "many"), "many", mods); CHECK(r.added == 8 && r.turned_on == 6);
    L = skins_list(mods); int on = 0; std::string off_id, on_id; for (auto& s : L) if (s.fighter == 13) { on += s.on(); (s.on() ? on_id : off_id) = s.id; } CHECK(on == 8);
    std::string why; CHECK(!skin_set_on(mods, off_id, true, &why) && why.find("8 of 8") != std::string::npos);
    CHECK(skin_set_on(mods, on_id, false, &why) && skin_set_on(mods, off_id, true, &why)); CHECK(!skin_set_on(mods, "../../x", true, &why));
    CHECK(skin_delete(mods, off_id) && skins_list(mods).size() == L.size() - 1);
    { const auto d = fs::path(mods) / "skins" / off_id; CHECK(fs::exists(d / "model.gmo")); skins_clean(mods); CHECK(!fs::exists(d)); }   // the running game may still wear it: the files go at the next start
    CHECK(!skin_delete(mods, "..") && !skin_delete(mods, "") && fs::exists(mods));

    {   // every row taken: the rest is installed and off
        const std::string m2 = (W / "mods2").string(); int n = 0;
        for (int f = 1; f <= 26; f++) { std::vector<Item> it; for (int i = 0; i < 8; i++) it.push_back({1 + i, f, 4 + i, "sev100", look(float(1000 + n++))}); const fs::path d = W / ("full" + std::to_string(f)); pack(d, it); r = skins_import(files_of(d), "p", m2); }
        CHECK(r.full && r.turned_on == 0 && r.added == 8 && r.text().find("195 places") != std::string::npos); on = 0; for (auto& s : skins_list(m2)) on += s.on(); CHECK(on == 195);
        std::vector<Item> it; for (int f = 1; f <= 31; f++) for (int i = 0; i < 8; i++) it.push_back({1 + 8 * (f - 1) + i, f, 4 + i, "sev100", look(float(1))}); for (auto& x : it) { x.code = std::string(1, char('a' + x.fighter / 26)) + char('a' + x.fighter % 26) + "x100"; x.o.other = float(5000 + n++); }
        pack(W / "even", it); r = skins_import(files_of(W / "even"), "even", (W / "mods3").string()); std::map<int, int> per; for (auto& s : skins_list((W / "mods3").string())) per[s.fighter] += s.on(); for (auto& x : per) CHECK(x.second >= 6);
    }

    // damaged and hostile files: left out and named, the rest installs
    pack(W / "bad", {{1, 14, 5, "sev200", look(30)}, {2, 14, 6, "sev200", look(31)}}); { const fs::path p = W / "bad" / dlc_file_name("obj/p_sev200_5p.gmo"); B b = load(p); b.resize(b.size() / 2); save(p, b); }
    { B b = row(3, 14, 7, 0, "../../../EVIL"); save(W / "bad" / rowname(3), b); b = row(4, 99, 7, 0, "P_SEV200_7P"); save(W / "bad" / rowname(4), b); save(W / "bad" / rowname(5), B(10, 0)); }
    r = skins_import(files_of(W / "bad"), "bad\"\n\\", mods); CHECK(r.added == 1 && r.damaged == 1 && r.damaged_names.size() == 1 && r.damaged_names[0] == "p_sev200_5p");
    CHECK(skins_list(mods).size() == L.size());   // (one deleted, one added)

    // the official DLC goes the way it always went; a pack without skins is not touched
    { fs::create_directories(W / "dlc"); B b = row(1, 13, 4, 0, "P_SEV100_4P"); b.insert(b.begin(), {'o', 'f', 'f', 'i', 'c', 'i', 'a', 'l'}); b.resize(76); save(W / "dlc" / rowname(1), b); save(W / "dlc" / "00112233.edat", B(9, 9));
      r = skins_import(files_of(W / "dlc"), "dlc", mods); CHECK(r.skins == 0 && r.added == 0); }

    // a damaged skin.json or a missing model: not shown to the game, no crash
    L = skins_list(mods); save(fs::path(mods) / "skins" / L[0].id / "skin.json", B(5, '{')); fs::remove(fs::path(mods) / "skins" / L[1].id / "model.gmo"); skins_list(mods); skins_dlc_files(mods, rows, read);
    {   // a skin that cannot be prepared: the Skins page can say why; no longer once it works
        const std::string m = (W / "mods4").string(); pack(W / "p4", {{1, 13, 4, "sev100", look(70)}}); skins_import(files_of(W / "p4"), "p4", m); const std::string id = skins_list(m)[0].id;
        const ReadRetail none = [&](const std::string& n, Bytes* o) { return n != "obj/p_sev100_1p.gmo" && read(n, o); };
        CHECK(skin_problem(id).empty()); CHECK(skins_dlc_files(m, rows, none).empty()); CHECK(skin_problem(id) == "the disc has no obj/p_sev100_1p.gmo");
        CHECK(!skins_dlc_files(m, rows, read).empty()); CHECK(skin_problem(id).empty());
    }
    {   // what a crash during an install leaves behind goes at a later start; an install that another copy of the game is doing now stays
        const fs::path m = W / "mods5", a = m / ".dlc_unpack", b = m / "skins" / ".0123456789abcdef", mine = m / "skins" / ".rows", other = m / ".picked";
        for (const auto& d : {a, b, mine, other}) save(d / "x", B(9, 1));
        skins_clean(m.string()); CHECK(fs::exists(a) && fs::exists(b));
        for (const auto& d : {a, b, mine, other}) fs::last_write_time(d, fs::file_time_type::clock::now() - std::chrono::hours(2));
        skins_clean(m.string()); CHECK(!fs::exists(a) && !fs::exists(b) && fs::exists(mine / "x") && fs::exists(other / "x"));
        fs::remove_all(m / "skins"); save(a / "x", B(9, 1)); fs::last_write_time(a, fs::file_time_type::clock::now() - std::chrono::hours(2)); skins_clean(m.string()); CHECK(!fs::exists(a));   // no skin was ever installed
    }
    {   // is there room for a match's skins
        const fs::path d = W / "room"; fs::create_directories(d);
        CHECK(skins_net_room(d.string(), 1000) && fs::is_empty(d)); CHECK(!skins_net_room(d.string(), UINT64_MAX)); CHECK(!skins_net_room((d / "none").string(), 1000));
    }
    {   // the places kept for online matches
        const fs::path d = W / ".net_skins";
        fs::create_directories(d); std::ofstream(d / "left.gmo") << "x";
        const auto rows = skins_net_rows(d.u8string());
        CHECK(rows.size() == 6 && !fs::exists(d / "left.gmo") && rows.count(dlc_file_name("dlc/obj/dlc_250oe.bin")) && rows.count(dlc_file_name("dlc/obj/dlc_255oe.bin")));
        for (const auto& [n, p] : rows) CHECK(fs::file_size(fs::u8path(p)) == 76);
        std::ofstream(d / "2.gmo") << "x"; std::ofstream(d / "2.gim") << "x";
        const auto f = skins_net_files("sev100", 2, (d / "2").u8string());
        CHECK(f.size() == 2 && f.count(dlc_file_name("obj/p_sev100_fp.gmo")) && f.count(dlc_file_name("menu/jp/battle/chara_image/p_sev100_fp.gim")));
        CHECK(costume_ok(18) && !costume_ok(19));
    }
    std::printf("skins: %s\n", g_bad ? "FAILED" : "ok");
    return g_bad != 0;
}
