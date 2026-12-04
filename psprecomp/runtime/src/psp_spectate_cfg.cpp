#include "psp_spectate_cfg.h"
#include "hle/psp_http.h"
#include "psp_discord.h"

#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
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

namespace {
std::string g_reg_status, g_web_status; WebLink g_web; uint32_t g_key_gen = 1; bool g_recov_notice = false; int64_t g_reg_next_ms = 0;
std::string json_str(const std::string& j, const char* key) {   // first "key":"value" (the server's answers are flat)
    const std::string k = std::string("\"") + key + "\""; size_t p = j.find(k); if (p == std::string::npos) return "";
    p = j.find(':', p + k.size()); if (p == std::string::npos) return ""; ++p; while (p < j.size() && (j[p] == ' ' || j[p] == '\t')) ++p;
    if (p < j.size() && j[p] == '"') { const size_t e = j.find('"', p + 1); return e == std::string::npos ? "" : j.substr(p + 1, e - p - 1); }
    size_t e = p; while (e < j.size() && j[e] != ',' && j[e] != '}' && j[e] != ' ') ++e; return j.substr(p, e - p);
}
bool from_hex(const std::string& h, uint8_t* out, size_t n) { if (h.size() != 2 * n) return false; for (size_t i = 0; i < n; i++) { unsigned v; if (std::sscanf(h.substr(2 * i, 2).c_str(), "%2x", &v) != 1) return false; out[i] = uint8_t(v); } return true; }
}  // namespace
static std::string discord_id_for_identity() {   // the connected Discord user id (digits only), or the test mock
    std::string id = psp_discord::user_id();
    if (id.empty()) if (const char* e = std::getenv("PSPRECOMP_SPECTATE_DISCORD_ID")) id = e;
    std::string d; for (char c : id) if (c >= '0' && c <= '9') d += c;
    return d;
}
std::string key_path() {
    const char* sp = std::getenv("PSPRECOMP_SETTINGS"); const std::string s = sp && *sp ? sp : "settings.ini";
    const std::filesystem::path p(s);
    if (p.filename() == "settings.ini") return (p.has_parent_path() ? p.parent_path() / "spectate.key" : std::filesystem::path("spectate.key")).string();
    return s + ".spectate.key";
}
std::string id_hex(const Key& k) { char b[24]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)k.id); return b; }
std::string token_hex(const Key& k) { std::string t; for (int i = 0; i < 16; i++) { char b[4]; std::snprintf(b, sizeof b, "%02x", k.token[i]); t += b; } return t; }
Key key() {
    Key k; FILE* f = std::fopen(key_path().c_str(), "rb"); if (!f) return k;
    char buf[256] = {}; const size_t n = std::fread(buf, 1, sizeof buf - 1, f); std::fclose(f); (void)n;
    const std::string t(buf); const std::string id = json_str(t, "id"), tok = json_str(t, "token");
    uint8_t idb[8];
    if (!from_hex(id, idb, 8) || !from_hex(tok, k.token, 16)) return Key{};
    std::memcpy(&k.id, idb, 8); k.id = 0; for (int i = 0; i < 8; i++) k.id = (k.id << 8) | idb[i];   // printed big endian as 16 hex digits
    k.recovery = json_str(t, "recovery"); k.registered = json_str(t, "registered") == "1"; k.have = true;
    return k;
}
void key_store(const Key& k) {
    const std::string path = key_path(); const std::string tmp = path + ".tmp";
    if (FILE* f = std::fopen(tmp.c_str(), "wb")) {
        std::fprintf(f, "{\"id\":\"%s\",\"token\":\"%s\",\"recovery\":\"%s\",\"registered\":\"%d\"}\n", id_hex(k).c_str(), token_hex(k).c_str(), k.recovery.c_str(), k.registered ? 1 : 0);
        std::fclose(f);
        std::error_code ec; std::filesystem::permissions(tmp, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, std::filesystem::perm_options::replace, ec);
        std::filesystem::rename(tmp, path, ec);
    }
    std::lock_guard<std::mutex> l(g_mu); g_key_gen++;
}
std::string http_base() {
    if (const char* e = std::getenv("PSPRECOMP_SPECTATE_HTTP"); e && *e) return e;
    std::string h = server(); if (h.empty()) return "";
    const size_t c = h.rfind(':'); if (c != std::string::npos && h.find(':') == c) h.resize(c);
    return "https://" + h + "/watch";
}
uint32_t key_generation() { std::lock_guard<std::mutex> l(g_mu); return g_key_gen; }
bool recovery_notice_pending() { std::lock_guard<std::mutex> l(g_mu); return g_recov_notice; }
bool take_recovery_notice(std::string* code) { std::lock_guard<std::mutex> l(g_mu); if (!g_recov_notice) return false; g_recov_notice = false; *code = key().recovery; return true; }
std::string registration_status() { std::lock_guard<std::mutex> l(g_mu); return g_reg_status; }
std::string web_status() { std::lock_guard<std::mutex> l(g_mu); return g_web_status; }
WebLink web_link(bool consume) { std::lock_guard<std::mutex> l(g_mu); WebLink w = g_web; if (consume && g_web.fresh) { g_web = WebLink{}; } return w; }
static void set_reg(const std::string& s) { std::lock_guard<std::mutex> l(g_mu); g_reg_status = s; }
static psp_http::Response post_json(const std::string& url, const std::string& body, const psp_http::Headers& extra = {}) {
    psp_http::Request rq; rq.method = "POST"; rq.url = url; rq.timeout_ms = 10000; rq.headers = extra; rq.headers.push_back({"Content-Type", "application/json"});
    rq.body.assign(body.begin(), body.end()); return psp_http::perform(rq);
}
static void log_http(const char* what, const psp_http::Response& r) {   // one line per request: status + error text, never a body (it holds the token)
    std::fprintf(stderr, "[SPECSITE] %s: %s%s%s\n", what, r.status ? ("HTTP " + std::to_string(r.status)).c_str() : "no answer", r.error.empty() ? "" : " - ", r.error.substr(0, 120).c_str());
}
static void adopt(const std::string& js, const char* done) {   // {publisher_id, token, recovery_code}
    Key k; uint8_t idb[8];
    if (!from_hex(json_str(js, "publisher_id"), idb, 8) || !from_hex(json_str(js, "token"), k.token, 16)) { set_reg("the server's answer was not understood"); return; }
    k.id = 0; for (int i = 0; i < 8; i++) k.id = (k.id << 8) | idb[i];
    k.recovery = json_str(js, "recovery_code"); k.registered = true; k.have = true; key_store(k); set_reg(done);
    std::lock_guard<std::mutex> l(g_mu); g_recov_notice = true;
}
void register_async(bool force) {
    const std::string base = http_base(); if (base.empty()) return;
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    { std::lock_guard<std::mutex> l(g_mu); if (g_reg_status == "registering..." || now < g_reg_next_ms) return; g_reg_next_ms = now + 30000; }   // at most one attempt per 30 s (429: do not loop)
    const Key k = key(); if (!force && k.have && k.registered) return;
    set_reg("registering...");
    std::thread([base] {
        const psp_http::Response r = post_json(base + "/api/register", "{}"); log_http("register", r);
        if (r.ok()) adopt(r.text(), "registered");
        else if (r.status == 429) { std::lock_guard<std::mutex> l(g_mu); g_reg_status = "registration rate limited, retrying later"; g_reg_next_ms += 600000; }
        else set_reg(r.status ? "registration refused (" + std::to_string(r.status) + ")" : "not reached: " + r.error.substr(0, 50));
    }).detach();
}
void recover_async(const std::string& text) {
    const std::string base = http_base(); if (base.empty()) { set_reg("no spectator server set"); return; }
    std::string code = text; const size_t c = text.find(':'); if (c != std::string::npos) code = text.substr(c + 1);
    if (code.empty()) return;
    set_reg("restoring...");
    std::thread([base, code] {
        const psp_http::Response r = post_json(base + "/api/recover", "{\"recovery_code\":\"" + code + "\"}");
        if (r.ok()) adopt(r.text(), "restored");
        else set_reg(r.status == 403 ? "wrong recovery code" : r.status == 429 ? "too many tries, try again later" : r.status ? "restore refused (" + std::to_string(r.status) + ")" : "not reached");
    }).detach();
}
void weblogin_async() {
    const std::string base = http_base(); const Key k = key();
    { std::lock_guard<std::mutex> l(g_mu); if (base.empty()) { g_web_status = "no spectator server set"; return; } if (!k.have) { g_web_status = "nothing shared yet"; return; } g_web_status = "working..."; }
    std::thread([base, k] {
        const psp_http::Response r = post_json(base + "/api/weblogin", "{}", {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}});
        std::lock_guard<std::mutex> l(g_mu);
        if (!r.ok()) { g_web_status = r.status ? "refused (" + std::to_string(r.status) + ")" : "not reached"; return; }
        const std::string js = r.text(); WebLink w; w.code = json_str(js, "code"); w.url = json_str(js, "link");
        if (w.url.empty()) w.url = base + "/#/me?code=" + w.code;
        w.fresh = !w.code.empty(); g_web = w; g_web_status = w.fresh ? "" : "the server's answer was not understood";
    }).detach();
}
std::string http_delete_matches(const std::string& base, const std::string& id_hex, const std::string& token_hex) {
    psp_http::Request rq; rq.method = "DELETE"; rq.url = base + "/api/my/matches"; rq.timeout_ms = 10000;
    rq.headers = {{"X-Spectate-Publisher", id_hex}, {"X-Spectate-Token", token_hex}};
    const psp_http::Response r = psp_http::perform(rq);
    if (r.ok()) return "Deleted " + json_str(r.text(), "deleted") + ", anonymised " + json_str(r.text(), "anonymised");
    return r.status ? "Server answered " + std::to_string(r.status) : "Not reached: " + r.error.substr(0, 60);
}
namespace {
std::string g_saves_root, g_ident_status, g_ident_sent; int64_t g_ident_t = 0; bool g_ident_busy = false;
bool valid_uuid(const std::string& u) {
    if (u.size() != 36) return false;
    for (size_t i = 0; i < 36; i++) { const char c = u[i]; if (i == 8 || i == 13 || i == 18 || i == 23) { if (c != '-') return false; } else if (!std::isxdigit(uint8_t(c))) return false; }
    return true;
}
std::string new_uuid() {
    std::random_device rd; uint8_t b[16]; for (int i = 0; i < 16; i += 4) { const uint32_t r = rd(); std::memcpy(b + i, &r, 4); }
    b[6] = uint8_t((b[6] & 0x0F) | 0x40); b[8] = uint8_t((b[8] & 0x3F) | 0x80);
    char o[40]; std::snprintf(o, sizeof o, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return o;
}
std::filesystem::path sidecar_dir() {   // the main save folder: <disc>GameData00 (smallest name when several discs); empty path = none
    namespace fs = std::filesystem; std::error_code ec;
    if (const char* e = std::getenv("PSPRECOMP_SPECTATE_SIDECAR_DIR"); e && *e) return fs::path(e);
    std::string root; { std::lock_guard<std::mutex> l(g_mu); root = g_saves_root; }
    if (root.empty()) return {};
    if (const char* ns = std::getenv("PSPRECOMP_NO_SAVE"); ns && ns[0] && ns[0] != '0') return {};
    fs::path best;
    for (fs::directory_iterator it(fs::u8path(root), ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = it->path().filename().string();
        if (n.size() < 10 || n.compare(n.size() - 10, 10, "GameData00") != 0 || !it->is_directory(ec)) continue;
        if (!fs::exists(it->path() / "PARAM.SFO", ec)) continue;
        if (best.empty() || n < best.filename().string()) best = it->path();
    }
    return best;
}
}
void set_saves_root(const std::string& dir) { std::lock_guard<std::mutex> l(g_mu); g_saves_root = dir; }
std::string sidecar_uuid(bool create, bool regenerate) {
    namespace fs = std::filesystem; std::error_code ec;
    const fs::path d = sidecar_dir(); if (d.empty()) return "";
    const fs::path f = d / kSidecarName;
    if (!regenerate) {
        if (FILE* fp = std::fopen(f.string().c_str(), "rb")) { char b[64] = {}; const size_t n = std::fread(b, 1, sizeof b - 1, fp); std::fclose(fp); (void)n;
            std::string u(b); while (!u.empty() && (u.back() == '\n' || u.back() == '\r' || u.back() == ' ')) u.pop_back(); if (valid_uuid(u)) return u; }
    }
    if (!create && !regenerate) return "";
    const std::string u = new_uuid(); const fs::path tmp = f.string() + ".tmp";
    if (FILE* fp = std::fopen(tmp.string().c_str(), "wb")) { std::fputs((u + "\n").c_str(), fp); std::fclose(fp); fs::rename(tmp, f, ec); if (ec) return ""; return u; }
    return "";
}
std::string identity_status() { std::lock_guard<std::mutex> l(g_mu); return g_ident_status; }
void identity_sync_async() {
    const std::string base = http_base(); if (base.empty()) return;
    const Key k = key(); if (!k.have || !k.registered) return;
    std::string did = discord_id_for_identity(), uid = sidecar_uuid(true, false);
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const std::string sig = did + "|" + uid;
    { std::lock_guard<std::mutex> l(g_mu); if (g_ident_busy || sig == "|" || (sig == g_ident_sent && now - g_ident_t < 1800000)) return; g_ident_busy = true; }
    std::thread([base, k, did, uid, sig, now] {
        std::string body = "{"; if (!did.empty()) body += "\"discord_id\":\"" + did + "\""; if (!uid.empty()) body += std::string(did.empty() ? "" : ",") + "\"link_uuid\":\"" + uid + "\""; body += "}";
        psp_http::Response r = post_json(base + "/api/identity", body, {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}});
        log_http("identity", r);
        std::string status = r.ok() ? "sent" : r.status ? "refused (" + std::to_string(r.status) + ")" : "not reached";
        std::string sent = sig;
        if (r.ok() && json_str(r.text(), "regenerate") == "true") {   // this sidecar was copied to another player: a new one for this (non-Discord) side
            const std::string nu = sidecar_uuid(true, true);
            if (!nu.empty()) { psp_http::Response r2 = post_json(base + "/api/identity", std::string("{\"link_uuid\":\"") + nu + "\"}", {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}}); log_http("identity", r2); status = r2.ok() ? "regenerated" : "regenerate failed"; sent = did + "|" + nu; }
        }
        std::lock_guard<std::mutex> l(g_mu); g_ident_busy = false; g_ident_status = status; if (r.ok()) { g_ident_sent = sent; g_ident_t = now; }
    }).detach();
}
std::string http_erase_profile(const std::string& base, const std::string& id_hex, const std::string& token_hex) {
    const psp_http::Response r = post_json(base + "/api/my/profile", "{}", {{"X-Spectate-Publisher", id_hex}, {"X-Spectate-Token", token_hex}});
    return r.ok() ? "Profile erased" : r.status ? "Server answered " + std::to_string(r.status) : "Not reached: " + r.error.substr(0, 60);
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
