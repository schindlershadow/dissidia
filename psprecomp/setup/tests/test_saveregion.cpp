// Importing Dissidia 012 saves of every region into an install of any other region (folder rename only): EU save -> US
// install, US save -> EU install, PSN / JP IDs, other games' saves stay out.
#include "psp_savemgr.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
namespace fs = std::filesystem;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

using Bytes = std::vector<uint8_t>;
static Bytes slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); return Bytes(std::istreambuf_iterator<char>(f), {}); }
static void spit(const fs::path& p, const Bytes& b) { std::ofstream f(p, std::ios::binary); f.write((const char*)b.data(), (std::streamsize)b.size()); }

struct E { const char* key; uint16_t fmt; uint32_t max; Bytes v; };
static Bytes make_sfo(const std::vector<E>& es) {
    Bytes keys; std::vector<uint32_t> kofs;
    for (auto& e : es) { kofs.push_back((uint32_t)keys.size()); for (const char* c = e.key; *c; ++c) keys.push_back((uint8_t)*c); keys.push_back(0); }
    uint32_t kt = 20 + 16 * (uint32_t)es.size(), dt = (kt + (uint32_t)keys.size() + 3) & ~3u;
    Bytes out(dt + 0, 0);
    auto w32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; i++) out[o + i] = uint8_t(v >> (8 * i)); };
    auto w16 = [&](size_t o, uint16_t v) { out[o] = uint8_t(v); out[o + 1] = uint8_t(v >> 8); };
    std::memcpy(out.data(), "\0PSF", 4); w32(4, 0x101); w32(8, kt); w32(12, dt); w32(16, (uint32_t)es.size());
    uint32_t doff = 0;
    for (size_t i = 0; i < es.size(); ++i) {
        w16(20 + 16 * i, (uint16_t)kofs[i]); w16(22 + 16 * i, es[i].fmt); w32(24 + 16 * i, (uint32_t)es[i].v.size());
        w32(28 + 16 * i, es[i].max); w32(32 + 16 * i, doff); doff += es[i].max;
    }
    std::memcpy(out.data() + kt, keys.data(), keys.size());
    for (auto& e : es) { Bytes d = e.v; d.resize(e.max, 0); out.insert(out.end(), d.begin(), d.end()); }
    while (out.size() % 16) out.push_back(0);
    return out;
}
static Bytes str(const std::string& s) { Bytes b(s.begin(), s.end()); b.push_back(0); return b; }

static void make_save(const fs::path& root, const std::string& name, const std::string& title, uint8_t seed) {
    fs::path d = root / name;
    fs::create_directories(d);
    Bytes fl(3168, 0);
    std::memcpy(fl.data(), "DISSIDIA.BIN", 12);
    Bytes params(128, 0);   // flag 0: not encrypted, nothing to sign
    Bytes sfo = make_sfo({{"CATEGORY", 0x204, 4, str("MS")}, {"SAVEDATA_DETAIL", 0x204, 1024, str("detail")},
                          {"SAVEDATA_DIRECTORY", 0x204, 64, str(name)}, {"SAVEDATA_FILE_LIST", 4, 3168, fl},
                          {"SAVEDATA_PARAMS", 4, 128, params}, {"SAVEDATA_TITLE", 0x204, 128, str("Slot")},
                          {"TITLE", 0x204, 128, str(title)}});
    spit(d / "PARAM.SFO", sfo);
    spit(d / "DISSIDIA.BIN", Bytes(300, seed));
}

static std::string import_all(const fs::path& from, const fs::path& to, const std::string& target) {
    std::string log;
    fs::create_directories(to);
    for (auto& s : psp_savemgr::scan(from.string())) {
        std::string dn;
        std::string e = psp_savemgr::copy_save(s, to.string(), target, false, &dn);
        log += dn + (e.empty() ? "" : " (" + e + ")") + ";";
    }
    return log;
}

int main() {
    const std::string T = "DISSIDIA 012 FINAL FANTASY";
    const fs::path base = fs::temp_directory_path() / "saveregion_test";
    fs::remove_all(base);
    const fs::path src = base / "src";
    // every ID of the shared list, under the title a real save has, plus one under an unknown ID with an odd title
    // (the ID list alone must be enough), and another game's save.
    int seed = 1;
    for (const std::string& id : psp_savemgr::dissidia012_ids()) { make_save(src, id + "GameData0" + std::to_string(seed), "Some Other Title", (uint8_t)seed); seed++; }
    make_save(src, "ULUS10437GameData00", "DISSIDIA FINAL FANTASY", 99);   // the first Dissidia: not ours
    make_save(src, "ULES01505FCard00", T, 50);
    const size_t n = psp_savemgr::dissidia012_ids().size();
    CHECK(n >= 6);
    CHECK(psp_savemgr::scan(src.string()).size() == n + 1);   // all IDs + the EU friend card, not Dissidia 1

    // EU save -> US install
    for (const char* target : {"ULUS10566", "ULES01505"}) {
        const fs::path out = base / (std::string("to_") + target);
        import_all(src, out, target);
        CHECK(fs::exists(out / (std::string(target) + "GameData01") / "DISSIDIA.BIN"));
        CHECK(fs::exists(out / (std::string(target) + "GameData02") / "DISSIDIA.BIN"));   // the EU one
        CHECK(fs::exists(out / (std::string(target) + "FCard00") / "PARAM.SFO"));
        CHECK(!fs::exists(out / "ULUS10437GameData00") && !fs::exists(out / (std::string(target) + "GameData99")));
        int dirs = 0;
        for (auto& e : fs::directory_iterator(out)) { (void)e; dirs++; }
        CHECK(dirs >= 2);
        // the renamed save names its new folder in PARAM.SFO
        psp_savemgr::SaveInfo si;
        CHECK(psp_savemgr::read_save((out / (std::string(target) + "FCard00")).string(), &si));
        CHECK(si.disc == target && si.name == std::string(target) + "FCard00");
    }
    // a save whose ID is not in the list but whose title says Dissidia 012 is taken too
    make_save(base / "odd", "ULAS99999GameData00", T, 7);
    CHECK(psp_savemgr::scan((base / "odd").string()).size() == 1);
    make_save(base / "odd2", "ULAS99999GameData00", "Other Game", 8);
    CHECK(psp_savemgr::scan((base / "odd2").string()).empty());
    fs::remove_all(base);
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("saveregion: all passed\n");
    return 0;
}
