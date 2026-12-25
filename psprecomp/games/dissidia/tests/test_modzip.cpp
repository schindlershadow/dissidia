// Host test for runtime/modzip_import.{h,cpp}: the shapes Settings > Mods > Install Mod takes, a refused one, zip-slip.
//   tests/run_modzip_test.sh   (makes its test zips with python3 zipfile)
// argv[1] = scratch dir holding the inputs made by the script (see run_modzip_test.sh).
#include "../runtime/modzip_import.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static bool has(const std::string& p) { std::error_code ec; return fs::exists(fs::u8path(p), ec); }
static std::string tree(const std::string& root) {   // names only, for the failure message
    std::string o;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) o += it->path().string() + "\n";
    return o;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: test_modzip <scratch>\n"); return 2; }
    const std::string in = argv[1], mods = in + "/mods";
    // PACKAGE_INFO.BIN with two entries (magic 0x?, 12-byte entries); the parse is the real one
    const std::string idx = in + "/PACKAGE_INFO.BIN";
    using dissidia_modzip::install;

    // 1. mod folder in a zip, inside one top-level directory
    auto r = install(in + "/folder_mod.zip", mods, idx);
    std::printf("%s\n", r.text.c_str());
    CHECK(r.ok && r.name == "folder_mod");
    CHECK(has(mods + "/folder_mod/mod.json") && has(mods + "/folder_mod/install/obj/p_x.gmo"));
    // update keeps "enabled": false
    { std::ofstream f(mods + "/folder_mod/mod.json"); f << "{\"name\": \"x\", \"enabled\": false}\n"; }
    r = install(in + "/folder_mod.zip", mods, idx);
    CHECK(r.ok && r.text.find("(update)") != std::string::npos);
    CHECK(slurp(mods + "/folder_mod/mod.json").find("false") != std::string::npos);
    CHECK(!has(mods + "/.modzip_old") && !has(mods + "/.modzip_tmp") && !has(mods + "/.modzip_unpack"));

    // 1b. the same mod from a folder
    r = install(in + "/folder_src", mods, idx);
    CHECK(r.ok && r.name == "folder_src" && has(mods + "/folder_src/install/obj/p_x.gmo"));

    // 2. loose-file tree (folder)
    r = install(in + "/tree_src", mods, idx);
    std::printf("%s\n", r.text.c_str());
    CHECK(r.ok && has(mods + "/tree_src/install/obj/p_y.gmo") && has(mods + "/tree_src/install/textures/a.png"));
    CHECK(slurp(mods + "/tree_src/mod.json").find("\"installed_by\": \"game\"") != std::string::npos);
    CHECK(slurp(mods + "/tree_src/mod.json").find("\"enabled\": true") != std::string::npos);

    // 3. CRC-named entries; one is not in the index; leading '_' of the name is dropped
    r = install(in + "/_Crc__Pack-Test.zip", mods, idx);
    std::printf("%s\n", r.text.c_str());
    CHECK(r.ok && r.name == "Crc__Pack-Test");
    CHECK(has(mods + "/Crc__Pack-Test/install/by_crc/9a5fad56.bin") && has(mods + "/Crc__Pack-Test/install/by_crc/0278a0ef.bin"));
    CHECK(!has(mods + "/Crc__Pack-Test/install/by_crc/11111111.bin"));
    CHECK(r.text.find("11111111.edat") != std::string::npos);
    CHECK(slurp(mods + "/Crc__Pack-Test/install/by_crc/9a5fad56.bin") == "AAAA");
    // no index file: everything is taken, with a note
    r = install(in + "/_Crc__Pack-Test.zip", mods, "");
    CHECK(r.ok && has(mods + "/Crc__Pack-Test/install/by_crc/11111111.bin") && r.text.find("not found") != std::string::npos);
    // a CRC zip for another version: nothing matches
    r = install(in + "/other_version.zip", mods, idx);
    CHECK(!r.ok && !has(mods + "/other_version"));

    // 4. refused: a script inside; a character source folder; nothing recognisable
    const std::string before = tree(mods);
    r = install(in + "/script_mod.zip", mods, idx);
    std::printf("%s\n", r.text.c_str());
    CHECK(!r.ok && r.text.find("program or script") != std::string::npos && !has(mods + "/script_mod"));
    r = install(in + "/charsrc.zip", mods, idx);
    std::printf("%s\n", r.text.c_str());
    CHECK(!r.ok && r.text.find("charmod.py build") != std::string::npos && !has(mods + "/charsrc"));
    r = install(in + "/junk.zip", mods, idx);
    CHECK(!r.ok && !has(mods + "/junk"));
    CHECK(tree(mods) == before);   // nothing half-written, no temp folders

    // 4b. DLC files (costume packs) are told from mods by their names alone: they go to the DLC installer, whatever their size
    using dissidia_modzip::is_dlc;
    CHECK(is_dlc(in + "/skins.zip", idx) && is_dlc(in + "/skins_flat.zip", idx) && is_dlc(in + "/skins_dir", idx));
    CHECK(!is_dlc(in + "/_Crc__Pack-Test.zip", idx));   // one unknown name among the disc's entries: a mod
    for (const char* m : {"/folder_mod.zip", "/folder_src", "/tree_src", "/mod_with_dlc.zip", "/tree_with_dlc.zip", "/junk.zip", "/not_an_archive.txt", "/missing.zip"}) CHECK(!is_dlc(in + m, idx));
    CHECK(!is_dlc(in + "/skins_flat.zip", ""));   // no index: cannot tell

    // 5. zip-slip: refused, and nothing lands outside the mods folder
    r = install(in + "/slip.zip", mods, idx);
    std::printf("%s\n", r.text.c_str());
    CHECK(!r.ok);
    CHECK(!has(in + "/evil.txt") && !has(mods + "/../evil.txt") && !has(mods + "/slip"));
    r = install(in + "/not_an_archive.txt", mods, idx);
    CHECK(!r.ok);

    std::printf(g_fail ? "FAILED (%d)\n" : "OK\n", g_fail);
    return g_fail ? 1 : 0;
}
