// modzip_import.h - Settings > Mods > Install Mod (folder / .zip): the install itself, without the settings menu (host-testable,
// tests/run_modzip_test.sh). See modzip_import.cpp.
#pragma once

#include <string>

namespace dissidia_modzip {

struct Result {
    bool ok = false;
    std::string text;   // "Installed <name> ..." or "Not installed: <why>"
    std::string name;   // the mod folder written (ok only)
};

// Installs the mod at `src` (a folder, or a .zip / .tar / .tar.gz) into <mods>/<name>/. Shapes: a mod folder (mod.json
// + install/), a loose-file tree (obj/, by_crc/, menu/ ...), a PACKAGE.BIN entries zip (<8 hex>.edat / .bin; only CRCs
// of `index_file` when readable). Nothing is written when refused. `progress` may be null.
Result install(const std::string& src, const std::string& mods, const std::string& index_file, void (*progress)(const std::string&) = nullptr);

// Whether `src` (a folder or a .zip) holds DLC files, e.g. a costume pack: <8 hex>.edat files, none of them an entry of the disc's
// index, and nothing of a mod. Reads the names only.
bool is_dlc(const std::string& src, const std::string& index_file);

// Shared with mod_transfer.cpp: a program or script by its name, and a mod.json's "enabled".
bool bad_ext(const std::string& name);
bool json_is_off(const std::string& js);
std::string json_set_off(const std::string& js);

}  // namespace dissidia_modzip
