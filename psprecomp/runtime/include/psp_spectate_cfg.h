// psp_spectate_cfg.h — settings of the spectator-site sharing (docs/SPECTATOR_PROTOCOL.md section 2.4). The state lives here so the
// Settings > Network rows (psp_settings.cpp) and a game module's publisher (games/dissidia/runtime/spectate.cpp) share it; thread safe.
//
// Defaults: sharing ON (opt-out), name = Discord name when available, server = none until one is set (the spectator server's default
// address is filled in kDefaultServer once it exists). Saved in settings.ini as spectate=0|1, spectate_name=discord|save,
// spectate_server=<host[:port]>, exported at start as PSPRECOMP_SPECTATE / _NAME / _SERVER (env wins over the saved value).
// Tests: when PSPRECOMP_NO_SAVE is set (the fast harness) only an explicit PSPRECOMP_SPECTATE_SERVER enables sending.
#pragma once
#include <cstdint>
#include <string>

namespace psp_spectate_cfg {
constexpr const char* kDefaultServer = "dissidia.schindlershadow.com:27610";   // UDP ingest; the web app / API are https://<host>/watch
bool enabled();
void set_enabled(bool on);
int name_mode();            // 0 Discord name (falls back to the save name when Discord is not connected), 1 save data name
void set_name_mode(int m);
std::string server();       // "host[:port]" or "" (= nothing is sent)
void set_server(const std::string& s);

// "Delete my shared matches": the game module registers a function that asks the spectator server to delete everything this install
// published (HTTP DELETE /api/my/matches); it returns a one-line result. delete_matches() runs it on a worker thread.
// ---- identity (publisher id + token + recovery code) ----
// Kept in its own file, NEVER in settings.ini (settings.ini goes into debug logs and issue reports): `spectate.key` next to settings.ini (mode 600 where the
// platform has modes; for a settings file not named settings.ini: "<settings path>.spectate.key"). The report uploader and the crash report exclude
// every path containing "spectate.key" (psp_report.cpp is_forbidden). No log line prints any of it.
struct Key { bool have = false; uint64_t id = 0; uint8_t token[16] = {}; std::string recovery; bool registered = false; };
Key key();                        // the stored identity (have = false before there is one)
void key_store(const Key& k);     // writes the file (mode 600)
std::string key_path();           // for the report exclusion test only
std::string http_base();          // PSPRECOMP_SPECTATE_HTTP, else https://<server host>/watch ("" = no server)
/// Background (worker thread): POST <base>/api/register on first use -> {publisher_id, token, recovery_code}, stored in the key file. No-op when registered.
void register_async(bool force = false);   // force: the server said "register first" (ERROR 6): register again even though a key file exists
/// Background: POST <base>/api/recover {"recovery_code"} (the code alone) -> same id, NEW token and NEW code: replaces all three in the key file.
void recover_async(const std::string& text);
/// Background: POST <base>/api/weblogin with the token -> a short-lived single-use code and a link (result in web_link()).
void weblogin_async();
uint32_t key_generation();           // +1 whenever the key file was rewritten (register / recover): the sender reloads its identity and says HELLO again
bool recovery_notice_pending();   // a new code was issued and not shown yet
bool take_recovery_notice(std::string* code);   // true once after a register / recover: show the recovery code to the player ONCE
std::string registration_status();   // one non-secret line: "" / "registering..." / "registered" / "restored" / error text
struct WebLink { std::string url, code; bool fresh = false; };
WebLink web_link(bool consume);      // the last weblogin result (consume = clear it once read)
std::string web_status();            // "" / "working..." / error text
/// Anyone who needs the credentials as hex (the sender's HELLO, the delete request): publisher id as 16 hex digits, token as 32.
std::string id_hex(const Key& k);
std::string token_hex(const Key& k);

// ---- player identity (docs/SPECTATOR_PROTOCOL.md "Identity and ranking") ----
/// Where the saves live (ms0/PSP/SAVEDATA); set once at start. The sidecar file lives in the main save folder (<disc>GameData00).
void set_saves_root(const std::string& dir);
/// The per-player random UUID kept NEXT TO THE SAVE in `DSPLAYER.UID` (inside the GameData00 save folder: our cloud sync packs it into the
/// save container, so a synced phone and PC share it; the save list's "export" / .zip never includes it). Creates it when the folder exists
/// and has none. "" when there is no save folder yet (or PSPRECOMP_NO_SAVE without PSPRECOMP_SPECTATE_SIDECAR_DIR). `regenerate` replaces it.
std::string sidecar_uuid(bool create = true, bool regenerate = false);
constexpr const char* kSidecarName = "DSPLAYER.UID";
/// Background: POST <base>/api/identity {discord_id?, link_uuid?} (publisher headers). Skips when nothing changed since the last success (re-sent every
/// 30 min); when the server answers {"regenerate":true} (this sidecar was copied between players) a new UUID is made and sent. Env for tests:
/// PSPRECOMP_SPECTATE_DISCORD_ID (mock Discord id), PSPRECOMP_SPECTATE_SIDECAR_DIR (a save folder to use).
void identity_sync_async();
std::string identity_status();   // non-secret one-liner for logs / tests: "" / "sent" / "regenerated" / error text
/// POST /api/my/profile with the publisher headers: erase this install's ratings, names and links (also deletes its matches).
std::string http_erase_profile(const std::string& base, const std::string& id_hex, const std::string& token_hex);

/// HTTP DELETE <base>/api/my/matches with the publisher headers; returns a one-line result (runs the request on the calling thread).
std::string http_delete_matches(const std::string& base, const std::string& id_hex, const std::string& token_hex);
using DeleteFn = std::string (*)();
void set_delete_hook(DeleteFn fn);
bool delete_available();
void delete_matches();
std::string delete_status();   // "" until used, then "working..." / the result line
}  // namespace psp_spectate_cfg
