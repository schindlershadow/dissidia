// mod_transfer.h - Settings > Mods > Share Mods: installed mods and texture packs from one device to another over the local network, encrypted.
// See mod_transfer.cpp.
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace dissidia_transfer {

struct Control {
    std::atomic<bool> stop{false};      // the player ended it
    std::atomic<bool> confirm{false};   // the player says that both devices show the same code
    std::atomic<uint64_t> done{0}, total{0};   // bytes copied so far; total 0: not copying
    std::atomic<bool> restart{false};   // receive(): something waits for the next start
    std::function<void(const std::vector<std::pair<uint32_t, std::string>>&)> found;   // several devices wait: their ids and names, for the player to pick one; empty: no choice now
    std::atomic<uint32_t> pick{0};      // the id of the picked one
    std::string scanned;                // receive(): the sender's QR code, read by the camera ("" = look for a sender and compare codes)
    std::function<void(const std::string&)> qr;   // send(): the text to show as a QR code while it waits for the other device
};
using Say = std::function<void(const std::string&)>;   // what to show: "short\nlonger"

// Both look for the other device, wait for `confirm` on both, then copy. `name`: what the other device shows for this one. They return the
// text to show at the end. What arrives waits in <mods>/.transfer_new for apply_pending. `what`: "" = every mod folder that is on, else lines: mod folders' names and "texpacks/<id>".
std::string send(const std::string& mods, const std::string& what, const std::string& name, Control& c, const Say& say);
std::string receive(const std::string& mods, const std::string& name, Control& c, const Say& say);   // only files that differ travel

// <mods>/fx_shaders/manifest.json with the draws of the mods `folders` (named lit/<folder>/...) taken from `from`; "" when `from` is not readable.
std::string merge_fx_manifest(const std::string& mine, const std::string& from, const std::string& folders /* "a\nb\n" */);
// Puts what receive() left waiting into place, each mod whole or not at all. At the start of the game, before the mods are read. -> how many
int apply_pending(const std::string& mods);
bool safe_path(const std::string& rel);   // one that stays inside the folder it is joined to, and is no program
bool list_ok(const std::string& list, std::string* err);   // whether receive() would take this list (tests)

}  // namespace dissidia_transfer
