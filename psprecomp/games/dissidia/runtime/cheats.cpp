// System > Cheats (10 Dec, TODO "cheat menu in Settings", issue #205 "all items unlocked and 99 of all items"): one-time edits of the
// loaded save in RAM; the game writes them to the memory stick at its next save. Every cheat first copies the saves into a backup
// (psp_savebackup, reason "manual": Settings > Saves lists it). Layout (US 012, found by diffing a played save against the
// issue #205 RAM image and matching the JP CWCheat codes, which sit 0x15264 higher):
//   0x08BBE418  equipment:   677 records of 4 bytes (u16 item id, rising; u8 count; u8 flags, 8 = owned), then 0xFFFF fillers
//   0x08BBEEC4  accessories: 590 records, same layout
//   0x08BBFA00  gil (u32);   0x08BBFA0C the table sizes (677, 590, 61, 14) - used to check a save is loaded and the layout matches
// Not done (layout not confirmed): summons, PP catalogue, KP, characters / costumes.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "psp_settings.h"
#include "hle/psp_hle_io.h"
#include "../../../runtime/src/hle/psp_savebackup.h"

namespace {
uint8_t* g_ram = nullptr;
constexpr uint32_t kEquip = 0x08BBE418u, kAcc = 0x08BBEEC4u, kGil = 0x08BBFA00u, kSizes = 0x08BBFA0Cu;
constexpr uint32_t kEquipN = 677u, kAccN = 590u, kGilMax = 9999999u;
uint8_t* at(uint32_t a) { return g_ram + (a & 0x07FFFFFFu); }
uint32_t rd(uint32_t a) { uint32_t v; std::memcpy(&v, at(a), 4); return v; }
void wr(uint32_t a, uint32_t v) { std::memcpy(at(a), &v, 4); }
uint16_t rd16(uint32_t a) { uint16_t v; std::memcpy(&v, at(a), 2); return v; }

bool table_ok(uint32_t base, uint32_t n) { int prev = -1; for (uint32_t k = 0; k < n; k++) { const int id = rd16(base + 4u * k); if (id <= prev || id == 0xFFFF) return false; prev = id; } return rd16(base + 4u * n) == 0xFFFF; }
bool save_loaded() {
    if (!g_ram) return false;
    const uint8_t* c0 = at(0x08BAFC90u);   // the first character record (Warrior of Light): filled only once a save is loaded (the tables exist from boot)
    if (c0[0] != 1 || c0[1] < 1 || c0[1] > 100) return false;
    return rd(kSizes) == kEquipN && rd(kSizes + 4u) == kAccN && table_ok(kEquip, kEquipN) && table_ok(kAcc, kAccN);
}
std::string backup() {
    const std::string ms0 = psp_io_ms0_host_path();
    if (ms0.empty()) return "no save folder";
    std::string id;
    const std::string e = psp_savebackup::snapshot(ms0 + "/PSP/SAVEDATA", ms0 + "/PSP/SAVEDATA_BACKUP", psp_savebackup::kManual, {}, &id);
    std::fprintf(stderr, "[CHEATS] saves backed up%s%s%s\n", id.empty() ? "" : " to ", id.c_str(), e.empty() ? "" : (" - ERROR " + e).c_str());
    return e;
}
std::string fill(uint32_t base, uint32_t n, const char* what) {
    if (!save_loaded()) return "Load a save first";
    if (!std::getenv("PSPRECOMP_NO_SAVE")) { const std::string e = backup(); if (!e.empty()) return "Backup failed: " + e; }
    uint32_t changed = 0;
    for (uint32_t k = 0; k < n; k++) { uint8_t* r = at(base + 4u * k); if (r[2] != 99 || !(r[3] & 8)) { r[2] = 99; r[3] = static_cast<uint8_t>(r[3] | 8); changed++; } }
    std::fprintf(stderr, "[CHEATS] %s: %u of %u set to 99\n", what, changed, n);
    return "Done: " + std::to_string(n) + " x99 - save in game to keep";
}
std::string all_equip() { return fill(kEquip, kEquipN, "equipment"); }
std::string all_acc() { return fill(kAcc, kAccN, "accessories"); }
std::string max_gil() {
    if (!save_loaded()) return "Load a save first";
    if (!std::getenv("PSPRECOMP_NO_SAVE")) { const std::string e = backup(); if (!e.empty()) return "Backup failed: " + e; }
    std::fprintf(stderr, "[CHEATS] gil %u -> %u\n", rd(kGil), kGilMax);
    wr(kGil, kGilMax);
    return "Done: 9,999,999 gil - save in game to keep";
}
bool avail() { return save_loaded(); }
}  // namespace

void dissidia_cheats_register() {
    psp_settings_add_cheat({"All Equipment x99", "Every weapon, shield, helm and armour, 99 of each.", all_equip, avail});
    psp_settings_add_cheat({"All Accessories x99", "Every accessory, 99 of each.", all_acc, avail});
    psp_settings_add_cheat({"Max Gil", "Sets your gil to 9,999,999.", max_gil, avail});
}

// framerate.cpp, every frame end
void dissidia_cheats_frame(uint8_t* rdram) {
    g_ram = rdram;
    // test aids: PSPRECOMP_TEST_RAMDUMP=path[:frames] writes the save's RAM image (0x08BAFC90 + 256 KB) once after frames (default 600);
    // PSPRECOMP_TEST_CHEATS=equip,acc,gil applies those cheats once the save is loaded (then the dump, if asked, shows them)
    static const char* tc = std::getenv("PSPRECOMP_TEST_CHEATS"); static bool tc_done = false; static int tc_tick = 0;
    if (tc && !tc_done && ++tc_tick >= 600 && save_loaded()) {   // (600 frames: the game unpacks the save into these tables a while after reading it)
        tc_done = true; if (std::strstr(tc, "equip")) all_equip(); if (std::strstr(tc, "acc")) all_acc(); if (std::strstr(tc, "gil")) max_gil(); }
    static const char* dump = std::getenv("PSPRECOMP_TEST_RAMDUMP");
    static int tick = 0;
    if (dump && tick >= 0) {
        const char* c = std::strrchr(dump, ':'); const int when = c ? std::atoi(c + 1) : 600;
        if (++tick >= when) { tick = -1; const std::string p(dump, c ? size_t(c - dump) : std::strlen(dump));
            if (FILE* f = std::fopen(p.c_str(), "wb")) { std::fwrite(at(0x08BAFC90u), 1, 0x40000u, f); std::fclose(f); std::fprintf(stderr, "[CHEATS] RAM image written to %s\n", p.c_str()); } }
    }
}
