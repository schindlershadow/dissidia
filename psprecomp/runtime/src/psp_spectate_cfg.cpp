#include "psp_spectate_cfg.h"
#include "psp_env_hot.h"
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

std::string psp_release_version();   // psp_ge_draw.cpp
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
    if (const char* n = ENV_HOT("PSPRECOMP_SPECTATE_NAME")) { if (n[0] == 's' || n[0] == 'S') g_name = 1; else if (n[0] == 'd' || n[0] == 'D') g_name = 0; }
    if (const char* s = ENV_HOT("PSPRECOMP_SPECTATE_SERVER")) g_server = s;
}
}  // namespace
bool enabled() { std::lock_guard<std::mutex> l(g_mu); init_locked(); return g_on; }
void set_enabled(bool on) { std::lock_guard<std::mutex> l(g_mu); init_locked(); g_on = on; }
int name_mode() { std::lock_guard<std::mutex> l(g_mu); init_locked(); return g_name; }
void set_name_mode(int m) { std::lock_guard<std::mutex> l(g_mu); init_locked(); g_name = m ? 1 : 0; }
std::string server() {
    std::lock_guard<std::mutex> l(g_mu); init_locked();
    const bool explicit_env = ENV_HOT("PSPRECOMP_SPECTATE_SERVER") && *ENV_HOT("PSPRECOMP_SPECTATE_SERVER");
    if (!explicit_env && ENV_HOT("PSPRECOMP_NO_SAVE")) return "";   // tests never send unless the server is named in the environment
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
    if (id.empty()) if (const char* e = ENV_HOT("PSPRECOMP_SPECTATE_DISCORD_ID")) id = e;
    std::string d; for (char c : id) if (c >= '0' && c <= '9') d += c;
    return d;
}
bool release_build() {   // only an official release (built with -DPSPRECOMP_RELEASE_VERSION=x.y.z by release/build_release.py) is allowed to publish to the real site
    const std::string v = psp_release_version();   // a git-describe string ("v0.1.26-3-gabc"), "dev" or anything else is a development build
    int dots = 0; if (v.empty()) return false;
    for (char c : v) { if (c == '.') dots++; else if (c < '0' || c > '9') return false; }
    return dots == 2 && v.front() != '.' && v.back() != '.' && v.find("..") == std::string::npos;
}
bool debug_mode() {   // a non-release build is ALWAYS debug (the env flag cannot make it publish for real); a release build: explicit flag wins (=0 opts out), unset: any PSPRECOMP_NO_SAVE (automated test) run counts as debug too
    if (!release_build()) return true;
    const char* e = ENV_HOT("PSPRECOMP_SPECTATE_DEBUG");
    if (!e || !*e) { const char* ns = ENV_HOT("PSPRECOMP_NO_SAVE"); return ns && ns[0] && ns[0] != '0'; }
    return !(e[0] == '0' || e[0] == 'n' || e[0] == 'N' || e[0] == 'f' || e[0] == 'F');
}
std::string key_path() {
    const char* sp = std::getenv("PSPRECOMP_SETTINGS"); const std::string s = sp && *sp ? sp : "settings.ini";
    const std::filesystem::path p(s);
    const char* nm = debug_mode() ? "spectate_debug.key" : "spectate.key";   // test runs get their own identity: registered as a debug publisher, never the real one
    if (p.filename() == "settings.ini") return (p.has_parent_path() ? p.parent_path() / nm : std::filesystem::path(nm)).string();
    return s + (debug_mode() ? ".spectate_debug.key" : ".spectate.key");
}
std::string id_hex(const Key& k) { char b[24]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)k.id); return b; }
std::string token_hex(const Key& k) { std::string t; for (int i = 0; i < 16; i++) { char b[4]; std::snprintf(b, sizeof b, "%02x", k.token[i]); t += b; } return t; }
Key parse_key(const std::string& t) {
    Key k; const std::string id = json_str(t, "id"), tok = json_str(t, "token");
    uint8_t idb[8];
    if (!from_hex(id, idb, 8) || !from_hex(tok, k.token, 16)) return Key{};
    std::memcpy(&k.id, idb, 8); k.id = 0; for (int i = 0; i < 8; i++) k.id = (k.id << 8) | idb[i];   // printed big endian as 16 hex digits
    k.recovery = json_str(t, "recovery"); k.registered = json_str(t, "registered") == "1"; k.have = true;
    return k;
}
Key key() {
    FILE* f = std::fopen(key_path().c_str(), "rb"); if (!f) return Key{};
    char buf[256] = {}; const size_t n = std::fread(buf, 1, sizeof buf - 1, f); std::fclose(f); (void)n;
    return parse_key(std::string(buf));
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
std::string key_export() {
    if (debug_mode()) return "";   // a test run's identity never leaves the machine
    FILE* f = std::fopen(key_path().c_str(), "rb"); if (!f) return "";
    char buf[256] = {}; const size_t n = std::fread(buf, 1, sizeof buf - 1, f); std::fclose(f); (void)n;
    const std::string t(buf); return parse_key(t).have ? t : "";
}
bool key_import(const std::string& text) {
    if (debug_mode() || key().have) return false;   // never replaces an identity this device already has
    const Key k = parse_key(text); if (!k.have) return false;
    key_store(k); return true;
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
static void register_now(const std::string& base) {   // blocking: on a worker thread, with g_reg_status = "registering..." set by the caller
    const psp_http::Response r = post_json(base + "/api/register", debug_mode() ? "{\"debug\":1}" : "{}"); log_http("register", r);
    if (r.ok()) adopt(r.text(), "registered");
    else if (r.status == 429) { std::lock_guard<std::mutex> l(g_mu); g_reg_status = "registration rate limited, retrying later"; g_reg_next_ms += 600000; }
    else set_reg(r.status ? "registration refused (" + std::to_string(r.status) + ")" : "not reached: " + r.error.substr(0, 50));
}
static bool ensure_registered(const std::string& base) {   // blocking: the player pressed a button that needs an identity, so no online match has to come first
    Key k = key(); if (k.have && k.registered) return true;
    { std::lock_guard<std::mutex> l(g_mu); if (g_reg_status == "registering...") return false; g_reg_status = "registering..."; }
    register_now(base); k = key(); return k.have && k.registered;
}
void register_async(bool force) {
    const std::string base = http_base(); if (base.empty()) return;
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    { std::lock_guard<std::mutex> l(g_mu); if (g_reg_status == "registering..." || now < g_reg_next_ms) return; g_reg_next_ms = now + 30000; }   // at most one attempt per 30 s (429: do not loop)
    const Key k = key(); if (!force && k.have && k.registered) return;
    set_reg("registering...");
    std::thread([base] { register_now(base); }).detach();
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
void weblogin_async(bool discord) {
    const std::string base = http_base();
    { std::lock_guard<std::mutex> l(g_mu); if (base.empty()) { g_web_status = "no spectator server set"; return; } if (g_web_status == "working...") return; g_web_status = "working..."; }
    std::thread([base, discord] {
        if (!ensure_registered(base)) { std::lock_guard<std::mutex> l(g_mu); g_web_status = g_reg_status; return; }
        const Key k = key();
        const psp_http::Response r = post_json(base + "/api/weblogin", "{}", {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}});
        std::lock_guard<std::mutex> l(g_mu);
        if (!r.ok()) { g_web_status = r.status ? "refused (" + std::to_string(r.status) + ")" : "not reached"; return; }
        const std::string js = r.text(); WebLink w; w.code = json_str(js, "code"); w.url = json_str(js, "link");
        if (w.url.empty()) w.url = base + "/#/me?code=" + w.code;
        if (discord) w.url += "&link=discord";
        w.discord = discord; w.fresh = !w.code.empty(); g_web = w; g_web_status = w.fresh ? "" : "the server's answer was not understood";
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
    if (const char* e = ENV_HOT("PSPRECOMP_SPECTATE_SIDECAR_DIR"); e && *e) return fs::path(e);
    std::string root; { std::lock_guard<std::mutex> l(g_mu); root = g_saves_root; }
    if (root.empty()) return {};
    if (const char* ns = ENV_HOT("PSPRECOMP_NO_SAVE"); ns && ns[0] && ns[0] != '0') return {};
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
std::string discord_link_state() {   // the Network page's "Link My Discord" row
    const std::string did = discord_id_for_identity();
    std::lock_guard<std::mutex> l(g_mu);
    if (did.empty()) return g_web_status.empty() ? "Press Cross" : g_web_status;
    if (g_ident_status == "sent" || g_ident_status == "regenerated") return g_ident_sent.rfind(did + "|", 0) == 0 ? "Linked" : "Press Cross";   // (sent before Discord was up: not linked yet)
    return g_ident_status.empty() ? "Press Cross" : g_ident_status;
}
bool discord_running() { return !discord_id_for_identity().empty(); }
// The one-time "link your Discord?" offer: a marker file next to the key says it was shown.
static std::string offer_marker() { return key_path() + ".discord_offered"; }
bool discord_offer_pending() {   // (debug builds get the offer too: their own debug identity can be linked)
    const Key k = key(); if (!k.have || !k.registered) return false;
    std::error_code ec; if (std::filesystem::exists(offer_marker(), ec)) return false;
    return discord_link_state() != "Linked";
}
void discord_offer_done() { if (FILE* f = std::fopen(offer_marker().c_str(), "wb")) { std::fputs("1\n", f); std::fclose(f); } }
std::string identity_status() { std::lock_guard<std::mutex> l(g_mu); return g_ident_status; }
void identity_sync_async(bool force) {
    const std::string base = http_base(); if (base.empty()) return;
    const Key k = key(); if (!k.have || !k.registered) return;
    std::string did = discord_id_for_identity(), uid = sidecar_uuid(true, false);
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const std::string sig = did + "|" + uid;
    { std::lock_guard<std::mutex> l(g_mu); if (g_ident_busy || sig == "|" || (!force && sig == g_ident_sent && now - g_ident_t < 1800000)) return; g_ident_busy = true; }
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
void discord_link_async() {
    discord_offer_done();   // asked for: the one-time offer has nothing left to say
    if (!discord_running()) { weblogin_async(true); return; }
    const std::string base = http_base();
    { std::lock_guard<std::mutex> l(g_mu); if (g_ident_busy) return; if (base.empty()) { g_ident_status = "no spectator server set"; return; } g_ident_status = "working..."; }
    std::thread([base] {
        if (ensure_registered(base)) { identity_sync_async(true); return; }
        std::lock_guard<std::mutex> l(g_mu); g_ident_status = g_reg_status;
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

// ---- rank-change notifications ----
namespace {
int g_rank_mode = -1; RankInfo g_rank_ready; bool g_rank_has = false, g_rank_busy = false, g_rank_hint = false; int64_t g_rank_poll_t = 0;
std::string json_obj(const std::string& j, const char* key) {   // the {...} text of "key":{...}
    const std::string k = std::string("\"") + key + "\""; size_t p = j.find(k); if (p == std::string::npos) return "";
    p = j.find('{', p + k.size()); if (p == std::string::npos) return "";
    int d = 0; for (size_t i = p; i < j.size(); i++) { if (j[i] == '{') d++; else if (j[i] == '}' && --d == 0) return j.substr(p, i - p + 1); }
    return "";
}
int jint(const std::string& j, const char* key) { const std::string v = json_str(j, key); if (v.empty() || v == "null") return 0; return std::atoi(v.c_str()); }
void rank_init_locked() {
    if (g_rank_mode >= 0) return;
    g_rank_mode = 0;
    if (const char* e = ENV_HOT("PSPRECOMP_SPECTATE_RANK")) { if (e[0] == 'a' || e[0] == 'A') g_rank_mode = 1; else if (e[0] == 'o' || e[0] == 'O') g_rank_mode = 2; }
}
bool rank_fake(RankInfo* o) {   // PSPRECOMP_TEST_RANK=kind:old:new
    const char* e = ENV_HOT("PSPRECOMP_TEST_RANK"); if (!e || !*e) return false;
    char kind[16] = {}; int a = 0, b = 0; if (std::sscanf(e, "%15[a-z0-9]:%d:%d", kind, &a, &b) != 3) return false;
    RankInfo r; r.ok = true; r.has_event = true; r.notify = true; r.seq = 1; r.rank = b; r.total = 40; r.old_rank = a; r.new_rank = b;
    const std::string k = kind;
    r.kind = k == "down" ? "down" : (a == 0 ? "ranked" : "up"); r.new_top3 = r.kind != "down" && b >= 1 && b <= 3; r.top3 = b >= 1 && b <= 3;
    *o = r; return true;
}
}  // namespace
int rank_mode() { std::lock_guard<std::mutex> l(g_mu); rank_init_locked(); return g_rank_mode; }
bool rank_push_mode(const std::string& base, const Key& k, int mode) {
    const std::string body = std::string("{\"notify_all\":") + (mode == 1 ? "true" : "false") + ",\"notify_off\":" + (mode == 2 ? "true" : "false") + "}";
    const psp_http::Response r = post_json(base + "/api/my/rank/settings", body, {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}});
    log_http("rank settings", r); return r.ok();
}
void set_rank_mode(int m) {
    { std::lock_guard<std::mutex> l(g_mu); rank_init_locked(); g_rank_mode = std::max(0, std::min(2, m)); }
    const std::string base = http_base(); const Key k = key();
    if (base.empty() || !k.have || !k.registered || ENV_HOT("PSPRECOMP_NO_SAVE")) return;
    std::thread([base, k, m] { rank_push_mode(base, k, std::max(0, std::min(2, m))); }).detach();
}
bool rank_poll(const std::string& base, const Key& k, RankInfo* out, std::string* err) {
    psp_http::Request rq; rq.method = "GET"; rq.url = base + "/api/my/rank"; rq.timeout_ms = 10000;
    rq.headers = {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}};
    const psp_http::Response r = psp_http::perform(rq); log_http("rank", r);
    if (!r.ok()) { if (err) *err = r.status ? "HTTP " + std::to_string(r.status) : r.error.substr(0, 60); return false; }
    const std::string js = r.text(); RankInfo o; o.ok = true;
    o.rank = jint(js, "rank"); o.total = jint(js, "total_ranked"); o.top3 = json_str(js, "top3") == "true"; o.seq = jint(js, "seq");
    const std::string st = json_obj(js, "settings"); o.notify_all = json_str(st, "notify_all") == "true"; o.notify_off = json_str(st, "notify_off") == "true";
    const std::string sm = json_obj(js, "summary");
    if (!sm.empty()) { o.has_event = true; o.kind = json_str(sm, "kind"); o.old_rank = jint(sm, "old"); o.new_rank = jint(sm, "new"); o.new_top3 = json_str(sm, "top3") == "true"; o.notify = json_str(sm, "notify") == "true"; }
    *out = o; return true;
}
bool rank_ack(const std::string& base, const Key& k, int seq) {
    const psp_http::Response r = post_json(base + "/api/my/rank/ack", "{\"upto\":" + std::to_string(seq) + "}", {{"X-Spectate-Publisher", id_hex(k)}, {"X-Spectate-Token", token_hex(k)}});
    log_http("rank ack", r); return r.ok();
}
void rank_poll_async() {
    RankInfo fake; if (rank_fake(&fake)) { std::lock_guard<std::mutex> l(g_mu); static bool used = false; if (!used) { used = true; g_rank_ready = fake; g_rank_has = true; } return; }
    const std::string base = http_base(); if (base.empty()) return;
    const Key k = key(); if (!k.have || !k.registered || !enabled()) return;
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    int mode;
    { std::lock_guard<std::mutex> l(g_mu); rank_init_locked(); if (g_rank_busy || now - g_rank_poll_t < 15000) return; g_rank_busy = true; g_rank_poll_t = now; mode = g_rank_mode; }
    std::thread([base, k, mode] {
        RankInfo r; const bool ok = rank_poll(base, k, &r);
        if (ok) {   // the server keeps the setting; this install's choice wins when they differ (set offline, or a reinstall)
            const int srv = r.notify_off ? 2 : r.notify_all ? 1 : 0;
            if (srv != mode && !ENV_HOT("PSPRECOMP_NO_SAVE")) { if (rank_push_mode(base, k, mode)) { r.notify_off = mode == 2; r.notify_all = mode == 1; } }
        }
        std::lock_guard<std::mutex> l(g_mu); g_rank_busy = false;
        if (ok && r.has_event) { g_rank_ready = r; g_rank_has = true; }
    }).detach();
}
bool rank_take(RankInfo* out) { std::lock_guard<std::mutex> l(g_mu); if (!g_rank_has) return false; *out = g_rank_ready; g_rank_has = false; return true; }
void rank_ack_async(int seq) {
    const std::string base = http_base(); const Key k = key(); if (base.empty() || !k.have || seq <= 0 || ENV_HOT("PSPRECOMP_TEST_RANK")) return;
    std::thread([base, k, seq] { rank_ack(base, k, seq); }).detach();
}
void rank_hint_set() { std::lock_guard<std::mutex> l(g_mu); g_rank_hint = true; }
bool rank_hint_take() { std::lock_guard<std::mutex> l(g_mu); const bool h = g_rank_hint; g_rank_hint = false; return h; }
}  // namespace psp_spectate_cfg
