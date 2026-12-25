// mod_transfer.h - Settings > Mods: the installed mod folders from the PC to an Android device over the local network. See mod_transfer.cpp.
#pragma once

#include <atomic>
#include <functional>
#include <string>

namespace dissidia_transfer {

struct Control {
    std::atomic<bool> stop{false};      // the player ended it
    std::atomic<bool> go{false};        // send(): the player confirmed the device that was found
};
using Say = std::function<void(const std::string&)>;   // what to show: "short\nlonger"

// Waits for a device that runs get(), asks for `go`, then sends the mod folders of `mods` that are on. Returns the text to show at the end.
std::string send(const std::string& mods, Control& c, const Say& say);
// Announces this device as `name` and takes what the PC sends into `mods`: only files that differ travel.
std::string get(const std::string& mods, const std::string& name, Control& c, const Say& say);

// <mods>/fx_shaders/manifest.json with the draws of the fighters `folders` (named lit/<folder>/...) taken from `from`; "" when `from` is not readable.
std::string merge_fx_manifest(const std::string& mine, const std::string& from, const std::string& folders /* "a\nb\n" */);
bool safe_path(const std::string& rel);   // one that stays inside the folder it is joined to, and is no program

}  // namespace dissidia_transfer
