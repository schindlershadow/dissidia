// SPDX-License-Identifier: GPL-2.0-or-later
// The player's own copy of Lossless Scaling, for the LSFG helper. Reads files only: nothing from it is copied or changed.
#pragma once
#include <string>

struct Lossless { std::string dll, version; bool ok = false; std::string why; };

/// PSPRECOMP_LSFG_DLL, else the Steam libraries of this user. `steam_path` (UTF-8) replaces the places Steam is looked for
/// in (its own entry in the registry on Windows, the usual folders under HOME elsewhere). `dll` is set when a file was found,
/// also when it cannot be used (`why` says why). Never throws.
Lossless psp_find_lossless(const std::string& steam_path = {});

/// Moves a picked file (UTF-8 paths) over `dest` if it is a Lossless.dll the engine accepts. "" = moved, else why not;
/// `dest` is then as it was.
std::string psp_take_lossless(const std::string& picked, const std::string& dest);
