// Save-folder manager: find, list, import and export PSP save folders between regions and between this runtime and
// PPSSPP / a PSP memory stick. Pure library (std::filesystem, no runtime dependency): used by the in-game
// save manager (Settings > Saves, psp_saves_page.cpp), cloud sync and tools/savemgr.
//
// A PSP save is a folder `<DISC_ID><suffix>` (ULUS10566GameData00, ULES01505FCard03 ...) with PARAM.SFO and the
// game's encrypted files. The files are the same for every region (key and format are shared); moving a save to
// another region means renaming the folder, rewriting SAVEDATA_DIRECTORY and signing PARAM.SFO again
// (psp_savedata_crypto, the same signature PPSSPP makes). The data files are copied untouched. A real PSP checks
// PARAM.SFO against its own console key, which cannot be made here.
#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace psp_savemgr {

struct SaveInfo {
    std::string path;       // the save folder
    std::string name;       // folder name, e.g. ULES01505GameData00
    std::string disc;       // ULES01505
    std::string suffix;     // GameData00
    std::string title;      // PARAM.SFO TITLE
    std::string savetitle;  // SAVEDATA_TITLE
    std::string detail;     // SAVEDATA_DETAIL
    time_t mtime = 0;       // PARAM.SFO's modification time
    uint64_t bytes = 0;     // size of the files that travel with the save
    bool d1 = false;        // a first-Dissidia save (read only with `with_d1`): what 012's New Game "Transfer save data" reads
};

struct Source {
    std::string label;      // "PPSSPP", "Memory stick (/media/me/PSP)", ...
    std::string path;       // a SAVEDATA folder
};

// "ULUS10566GameData00" -> disc "ULUS10566", suffix "GameData00". False when the name is not a save folder name.
bool split_name(const std::string& folder, std::string* disc, std::string* suffix);
bool valid_disc_id(const std::string& s);          // "ULUS10566"
const char* region_of(const std::string& disc);    // "US" "EU" "JP" "Asia" "?"
const char* kind_of(const std::string& suffix);    // "game data" "friend card" "quest" "replay" "other"
bool is_dissidia012(const std::string& title);     // PARAM.SFO TITLE of a Dissidia 012 save (English or Japanese title)
// THE list of Dissidia 012 disc IDs (US, EU, JP UMD, PSN; the single source of truth: the save pages, the installer, the
// runtime's shared save folders and the DLC import all use it). Saves of any of them are one set (rename only). A save under one of them is taken whatever its TITLE says.
const std::vector<std::string>& dissidia012_ids();
// The first Dissidia's disc IDs (US, EU, JP; a save of another ID, e.g. the JP Universal Tuning release, is found by its TITLE; PSPRECOMP_SAVE_IDS_D1=ID,.. adds IDs the game's New Game transfer should also look under): its saves are what 012's New Game transfer reads.
const std::vector<std::string>& dissidia1_ids();
bool is_dissidia012_save(const std::string& disc, const std::string& title);
// A first-Dissidia save: one of dissidia1_ids(), or a TITLE that says Dissidia but not 012 / Duodecim.
bool is_dissidia1_save(const std::string& disc, const std::string& title);
std::string one_line(const std::string& detail);   // newlines -> spaces

// The disc ID a first-Dissidia save is stored under: its own when it is one of dissidia1_ids() (kept as it is), else the first one
// (a copy of another release's save, found by its TITLE: the game's transfer asks for the known IDs only).
std::string d1_target_disc(const std::string& disc);

// Reads one save folder (PARAM.SFO must parse). The folder name gives the disc ID and slot; a folder with another name
// (a save copied out as "My save", an archive's root) uses PARAM.SFO's SAVEDATA_DIRECTORY instead. `only_dissidia`: false
// accepts any game's save. `with_d1`: also accept a first-Dissidia save (SaveInfo::d1 set); the first Dissidia's saves are
// the data 012 offers to transfer at New Game, so they are copied as they are (same folder name) and never listed as 012 saves.
bool read_save(const std::string& dir, SaveInfo* out, bool only_dissidia = true, bool with_d1 = false);
// The saves directly inside `root`, sorted by folder name.
// The saves of a SAVEDATA folder. `only_dissidia`: Dissidia 012 saves (by title) and the other saves of the same disc
// IDs (a mod's companion save, e.g. one an xdelta mod writes); false = every save.
std::vector<SaveInfo> scan(const std::string& root, bool only_dissidia = true, bool with_d1 = false);
// The saves anywhere below `root` (root itself included, `max_depth` folder levels, at most `max_dirs` folders looked at):
// a picked folder or an unpacked archive may hold PSP/SAVEDATA/..., a SAVEDATA folder, one save folder or a save's files.
// Sorted by folder name, then path.
std::vector<SaveInfo> find_saves(const std::string& root, int max_depth = 5, int max_dirs = 4000, bool with_d1 = false);

// SAVEDATA folders of other installs of the same kind, existing on this machine: PPSSPP (Linux, flatpak, macOS,
// Windows), PSP memory sticks mounted under /media, /run/media, /mnt (two levels) and Windows drive letters.
// `with_saves`: keep only the folders that hold a Dissidia 012 save (import sources); false lists all (export
// destinations). `exclude`: a folder never listed (the runtime's own).
std::vector<Source> detect_sources(bool with_saves, const std::string& exclude = "");

// Copies `s` into `dest_root/<new_disc><suffix>` with PARAM.SFO retargeted and signed again. An existing target is
// refused ("already exists") unless `replace`; then the old folder is moved into an automatic backup in `backup_root`
// (psp_savebackup: a dated folder per occasion, `backup_reason` says why, e.g. psp_savebackup::kCloudDownload), or, when
// `backup_root` is empty, next to it as `<name>.bak[N]`. Returns "" on success, else an error text. `dest_name` receives
// the folder name written.
std::string copy_save(const SaveInfo& s, const std::string& dest_root, const std::string& new_disc, bool replace,
                      std::string* dest_name, const std::string& backup_root = "", const std::string& backup_reason = "");

// An ISO-patch mod's (Emendatus) saves live under an "EMDT" suffix prefix (the HLE namespace). Copies the save `s` plus its
// companion saves (`<disc>Ext<slot>`, `<disc>EMDTExt<slot>`: the folders of the same disc and set whose suffix is "Ext..." + the slot,
// looked up next to `s`) to the other set: `to_mod` true = vanilla -> EMDT, false = EMDT -> vanilla. Each copy is re-signed and
// backed up like copy_save; companions are always replaced. `dest_name` = the main folder written. "" on success.
std::string copy_save_set(const SaveInfo& s, bool to_mod, const std::string& dest_root, const std::string& new_disc, bool replace,
                          std::string* dest_name, const std::string& backup_root = "", const std::string& backup_reason = "");
// The suffix of the other set for `suffix` ("GameData00" <-> "EMDTGameData00").
std::string mod_suffix(const std::string& suffix, bool to_mod);
// The companion saves of `s` found in `root`.
std::vector<SaveInfo> companions(const SaveInfo& s, const std::string& root);
// Emendatus progress that sits in the normal saves: the vanilla `GameData..` saves that have an `Ext` companion, when `root`
// holds no EMDT save at all. Empty otherwise.
std::vector<SaveInfo> mod_migration_candidates(const std::string& root);

// Changes the name the save list shows for the save in `dir` (PARAM.SFO's SAVEDATA_TITLE, e.g. "GAME DATA"; signed again). The game
// writes its own name back the next time it saves into that slot. "" on success, else an error text.
std::string set_title(const std::string& dir, const std::string& title);

// The file names that travel with the save folder `dir` (PARAM.SFO, the icons and the files PARAM.SFO lists) that
// exist on disk, sorted. Empty when PARAM.SFO is unreadable.
std::vector<std::string> save_files(const std::string& dir);

// A game module's summary of what is in a save, for the cloud conflict screen ("how do the two saves differ"): a callback that reads the
// save folder `dir` and returns "key=value;key=value" (keys the module and conflict_rows() agree on), "" when it cannot (no key yet, not
// that game's save). Stored in the cloud metadata at upload, so the other devices can compare without downloading the save.
using SummaryFn = std::string (*)(const std::string& dir);
void set_summary_hook(SummaryFn fn);
std::string save_summary(const std::string& dir);   // "" without a hook

// DISC_ID of an install's disc0/PSP_GAME/PARAM.SFO ("" when unreadable).
std::string installed_disc_id(const std::string& workdir);

}  // namespace psp_savemgr
