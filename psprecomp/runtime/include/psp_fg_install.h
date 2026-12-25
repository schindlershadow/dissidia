// psp_fg_install.h: MAKO FG's files (by Eugenio Segala, CC BY-NC 4.0, unchanged), downloaded from the author's own
// repository when the player asks and checked against pinned SHA-256 before first use. None of them is shipped with us.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

struct FgFile { const char* path; uint64_t bytes; const char* sha256; bool exec; };
struct FgManifest { std::string base_url; std::vector<FgFile> files; };

const FgManifest& psp_fg_manifest();   // this platform's
// $PSPRECOMP_MAKO_FG_DIR, else ${XDG_DATA_HOME:-~/.local/share}/psprecomp/mako-fg/1.34; Windows: %LOCALAPPDATA%\psprecomp\mako-fg\1.24
std::string psp_fg_dir();
// Every file right. Cached after the first call, which hashes 24 MB: make that one on a worker thread.
// That call also removes the old <dir>.part-<pid> folders that quit downloads left beside the game's own folder.
bool psp_fg_installed();
void psp_fg_forget_installed();   // a file turned out damaged: the next call looks again
// Blocking: call from a worker thread. In a $PSPRECOMP_MAKO_FG_DIR folder nothing that is there gets replaced.
bool psp_fg_install(std::atomic<int>* pct, std::string* err);
bool psp_fg_installed(const FgManifest& m);                               // the same for a given manifest, not cached
bool psp_fg_install(const FgManifest& m, std::atomic<int>* pct, std::string* err);
