#include "psp_spectate_cfg.h"
#include "hle/psp_http.h"

#include <cstdlib>
#include <mutex>
#include <thread>

namespace psp_spectate_cfg {
namespace {
std::mutex g_mu;
bool g_init = false, g_on = true;
int g_name = 0;
std::string g_server;
bool env_flag(const char* n, bool* out) { const char* e = std::getenv(n); if (!e || !*e) return false; *out = !(e[0] == '0' || e[0] == 'n' || e[0] == 'N' || e[0] == 'f' || e[0] == 'F'); return true; }
void init_locked() {
    if (g_init) return;
    g_init = true;
    g_server = kDefaultServer;
    env_flag("PSPRECOMP_SPECTATE", &g_on);
    if (const char* n = std::getenv("PSPRECOMP_SPECTATE_NAME")) { if (n[0] == 's' || n[0] == 'S') g_name = 1; else if (n[0] == 'd' || n[0] == 'D') g_name = 0; }
    if (const char* s = std::getenv("PSPRECOMP_SPECTATE_SERVER")) g_server = s;
}
}  // namespace
bool enabled() { std::lock_guard<std::mutex> l(g_mu); init_locked(); return g_on; }
void set_enabled(bool on) { std::lock_guard<std::mutex> l(g_mu); init_locked(); g_on = on; }
int name_mode() { std::lock_guard<std::mutex> l(g_mu); init_locked(); return g_name; }
void set_name_mode(int m) { std::lock_guard<std::mutex> l(g_mu); init_locked(); g_name = m ? 1 : 0; }
std::string server() {
    std::lock_guard<std::mutex> l(g_mu); init_locked();
    const bool explicit_env = std::getenv("PSPRECOMP_SPECTATE_SERVER") && *std::getenv("PSPRECOMP_SPECTATE_SERVER");
    if (!explicit_env && std::getenv("PSPRECOMP_NO_SAVE")) return "";   // tests never send unless the server is named in the environment
    return g_server;
}
void set_server(const std::string& s) { std::lock_guard<std::mutex> l(g_mu); init_locked(); g_server = s; }
std::string http_delete_matches(const std::string& base, const std::string& id_hex, const std::string& token_hex) {
    psp_http::Request rq; rq.method = "DELETE"; rq.url = base + "/api/my/matches"; rq.timeout_ms = 10000;
    rq.headers = {{"X-Spectate-Publisher", id_hex}, {"X-Spectate-Token", token_hex}};
    const psp_http::Response r = psp_http::perform(rq);
    if (r.ok()) return "Deleted: " + r.text().substr(0, 60);
    return r.status ? "Server answered " + std::to_string(r.status) : "Not reached: " + r.error.substr(0, 60);
}
int http_post_json(const std::string& url, std::string& out) {
    psp_http::Request rq; rq.method = "POST"; rq.url = url; rq.timeout_ms = 10000; rq.headers = {{"Content-Type", "application/json"}}; rq.body = {'{', '}'};
    const psp_http::Response r = psp_http::perform(rq);
    out = r.status ? r.text() : r.error.substr(0, 60);
    return r.status;
}
namespace {
DeleteFn g_del = nullptr; std::string g_del_status; bool g_del_busy = false;
}
void set_delete_hook(DeleteFn fn) { std::lock_guard<std::mutex> l(g_mu); g_del = fn; }
bool delete_available() { std::lock_guard<std::mutex> l(g_mu); return g_del != nullptr; }
std::string delete_status() { std::lock_guard<std::mutex> l(g_mu); return g_del_status; }
void delete_matches() {
    DeleteFn fn;
    { std::lock_guard<std::mutex> l(g_mu); if (!g_del || g_del_busy) return; g_del_busy = true; g_del_status = "working..."; fn = g_del; }
    std::thread([fn] { const std::string r = fn(); std::lock_guard<std::mutex> l(g_mu); g_del_status = r; g_del_busy = false; }).detach();
}
}  // namespace psp_spectate_cfg
