// games/dissidia/runtime/skins.h - costume packs as added skins (docs/loose-file-mods.md, "Skins").
//
// A costume pack for the PSP game replaces the official DLC's costume slots, so two packs replace each other. Here a pack is taken apart:
//   <mods>/skins/<id>/{skin.json, model.gmo, assist.gmo, aura.exex, face.gim}
// and at start the skins that are on are shown to the game as more DLC: each with a costume number, a row (dlc/obj/dlc_NNNoe.bin) and file
// names of its own. No dependency on the running game (std::filesystem, zlib-free), so the installer wizard uses it too.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace dissidia_skins {

using Bytes = std::vector<uint8_t>;

constexpr const char* kFolder = "skins";                 // <mods>/<this>/
constexpr int kFirstCostume = 5, kPerFighter = 8;        // costumes 5..12 (4 is the official DLC's)
constexpr int kLastCostume = kFirstCostume + kPerFighter - 1;
constexpr int kNetRows = 6, kFirstNetRow = 250, kFirstNetCostume = kLastCostume + 1, kLastNetCostume = kLastCostume + kNetRows;   // of an online match (skin_share.h)
constexpr bool costume_ok(int c) { return c >= 1 && c <= kLastNetCostume; }
constexpr char costume_char(int c) { return char(c < 10 ? '0' + c : 'A' + c - 10); }   // of a row name: P_SEV100_4P, P_SEV100_AP
constexpr int kFirstRow = 55, kLastRow = 249;            // rows 1..54 are the official DLC's, 250..255 are kept for online matches

struct Skin {
    std::string id;             // first 16 hex digits of the pack's model's SHA-256
    std::string pack;           // "Kuro Sephiroth"
    uint8_t fighter = 0;
    int costume = 0, row = 0, assist_row = 0;   // while on; 0 = off / no assist model
    bool assist = false;
    uint32_t bytes = 0;         // the model's size
    bool on() const { return costume != 0; }
};

struct Import {
    bool full = false;                   // some stayed off because all rows are taken
    int skins = 0, added = 0, turned_on = 0, damaged = 0, other = 0;   // skins: rows of the pack that are skins (0: a plain DLC folder)
    std::vector<std::string> damaged_names;
    std::vector<std::string> official;   // files (paths) of official costumes and content, to install as the DLC itself
    std::string error;                   // a file that could not be written
    std::string text() const;            // "Installed 161 skins (90 are on, up to 8 per fighter). Left out: 13 other files, 1 damaged model."
};

/// The game's name hash of an asset (CRC-32/BZIP2); a DLC file is named by it.
std::string dlc_file_name(const std::string& asset);   // "dlc/obj/dlc_001oe.bin" -> "eac7bf53.edat"

/// Takes the DLC files `files` (paths, named <hash>.edat) apart. New skins are turned on while their fighter has room.
/// `progress` (optional): called before each with how many of how many are done.
Import skins_import(const std::vector<std::string>& files, const std::string& pack, const std::string& mods_dir, const std::function<void(int done, int of)>& progress = {});

std::vector<Skin> skins_list(const std::string& mods_dir);   // by fighter, then pack
bool skin_set_on(const std::string& mods_dir, const std::string& id, bool on, std::string* why);
bool skin_delete(const std::string& mods_dir, const std::string& id);   // off the list at once; skins_clean removes the files, which the running game may still use
void skins_clean(const std::string& mods_dir);                          // at start: those, and what a crash in an install left over an hour ago

using ReadRetail = std::function<bool(const std::string& asset, Bytes* out)>;   // a file of the disc's package
using RetailRows = std::map<int, std::array<uint8_t, 0x44>>;                    // fighter -> the disc's row of the first costume (+0x100: the assist's)
std::string row_code(const std::array<uint8_t, 0x44>& row);                     // "P_SEV100_1P" -> "sev100"
std::string row_objx(const std::array<uint8_t, 0x44>& row);                     // the hit volumes: "obj/p_sev100.objx", of an assist "obj/p_sev100_a.objx"
RetailRows retail_rows(const Bytes& objentry);                                  // main.bin's objentry.bin

/// What the game finds as DLC for the skins that are on: file name -> host path. Gives each model the disc's travel and hit bones the first time.
std::map<std::string, std::string> skins_dlc_files(const std::string& mods_dir, const RetailRows& rows, const ReadRetail& retail);

/// Why a skin that is on could not be given to the game the last time, "" = it could.
std::string skin_problem(const std::string& id);

/// The rows kept for online matches, empty (no fighter), written to `dir`: file name -> host path. Every copy has them, so a match can fill them.
/// Whatever else was in `dir` is removed. Empty when it cannot be written.
std::map<std::string, std::string> skins_net_rows(const std::string& dir);
/// Can a match's skins, `bytes` together, be written to `dir`? Asked before the players agree on them.
bool skins_net_room(const std::string& dir, uint64_t bytes);
/// The files of the skin in place `k` of an online match, by the names the game asks for. `file` is the path of one without its ending.
std::map<std::string, std::string> skins_net_files(const std::string& code, int k, const std::string& file);

/// The 76-byte row file of a skin (test hook).
Bytes skin_row_file(const std::array<uint8_t, 0x44>& retail, int row, int costume, const std::string& code, bool assist);

}  // namespace dissidia_skins
