// RetroAchievements (https://retroachievements.org): the game's existing achievement set, in casual mode. One rcheevos
// client; its web requests run on a worker thread, so a frame never waits for the network. Casual only: their rules do
// not allow hardcore for a recompilation. Off, and no web request at all, until the player has logged in.
//
// Stored: user name and login token (Config::key_path, readable by the owner only). The password is never stored or logged.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace psp_ach {

struct Http { int status = 0; std::string body; };   // status 0 = no answer
using Transport = std::function<Http(const std::string& url, const std::string& post, const std::string& user_agent)>;

struct Config {
    const uint8_t* rdram = nullptr;                // the PSP's 64 MB
    std::string key_path, sfo_path, eboot_path;    // eboot: the disc's encrypted EBOOT.BIN (the hash is made from it)
    std::string version;                           // "vX.Y.Z" for a release, anything else = a development build
    Transport transport;                           // blocking; called on the worker thread
    std::function<void(const std::string&)> notify;   // a short message for the player; any thread
    int retry_s = 60;   // seconds until the next try after a lost connection
};

void init(const Config& c);       // logs in with a saved token
void shutdown();
void login(const std::string& user, const std::string& password);
void logout();                    // forgets the token
bool logged_in();                 // a token is saved and the site has not refused it

// Cloud sync (hle/psp_cloud_service.cpp) carries the login ("user\ntoken\n") to the player's other devices.
std::string key_export(bool* fresh);          // "" = no login here. fresh: typed on this device and not in the cloud yet
void key_exported(const std::string& sent);   // it is in the cloud now
bool key_import(const std::string& text);     // taken only without a login here, or when the site refused ours; not after a log out
void set_enabled(bool on);
bool enabled();
std::string status();             // one line for the settings menu

// Game thread, once per presented game frame. `ticks`: game time passed in 1/60 s. `paused`: why achievements do not run
// now (shown to the player), nullptr when they do.
void frame(float ticks, const char* paused);

// Achievements count 60 Hz frames: how many are due after `ticks` more game time (`acc` carries the rest).
int frames_due(float& acc, float ticks);
// MD5 of PARAM.SFO + EBOOT.BIN, the PSP rule of RetroAchievements. "" when a file cannot be read.
std::string game_hash(const std::string& sfo_path, const std::string& eboot_path);
// `address` as achievements use it (0 = 0x08000000). Returns the bytes read; fewer past the end.
uint32_t read_memory(const uint8_t* rdram, uint32_t address, uint8_t* out, uint32_t n);

}  // namespace psp_ach
