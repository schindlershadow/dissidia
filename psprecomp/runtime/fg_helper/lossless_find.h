// SPDX-License-Identifier: GPL-2.0-or-later
// The player's own copy of Lossless Scaling, for the LSFG helper. Reads files only: nothing from it is copied or changed.
#pragma once
#include <string>

struct Lossless { std::string dll, version; bool ok = false; std::string why; };

/// PSPRECOMP_LSFG_DLL, else the Steam libraries of this user. `dll` is set when a file was found, also when it cannot be
/// used (`why` says why). Never throws.
Lossless psp_find_lossless();
