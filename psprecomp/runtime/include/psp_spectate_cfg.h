// psp_spectate_cfg.h — settings of the spectator-site sharing (docs/SPECTATOR_PROTOCOL.md section 2.4). The state lives here so the
// Settings > Network rows (psp_settings.cpp) and a game module's publisher (games/dissidia/runtime/spectate.cpp) share it; thread safe.
//
// Defaults: sharing ON (opt-out), name = Discord name when available, server = none until one is set (the spectator server's default
// address is filled in kDefaultServer once it exists). Saved in settings.ini as spectate=0|1, spectate_name=discord|save,
// spectate_server=<host[:port]>, exported at start as PSPRECOMP_SPECTATE / _NAME / _SERVER (env wins over the saved value).
// Tests: when PSPRECOMP_NO_SAVE is set (the fast harness) only an explicit PSPRECOMP_SPECTATE_SERVER enables sending.
#pragma once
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
/// HTTP DELETE <base>/api/my/matches with the publisher headers; returns a one-line result (runs the request on the calling thread).
std::string http_delete_matches(const std::string& base, const std::string& id_hex, const std::string& token_hex);
/// HTTP POST <url> with an empty JSON body object; returns the HTTP status (0 = not reached) and the answer text / error in `out` (registration, protocol v2).
int http_post_json(const std::string& url, std::string& out);
using DeleteFn = std::string (*)();
void set_delete_hook(DeleteFn fn);
bool delete_available();
void delete_matches();
std::string delete_status();   // "" until used, then "working..." / the result line
}  // namespace psp_spectate_cfg
