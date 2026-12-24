// Frame generation's download (psp_fg_install.h) against a local server, run by tests/run_fg_install.sh:
// PSPRECOMP_TEST_FG_URL is the server, PSPRECOMP_MAKO_FG_DIR a scratch folder.
#include "psp_fg_install.h"
#include "psp_cloudsync.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)

static std::string g_url;
static fs::path g_dir;

// What the server sends for .../<name>: "<name>\n" 1000 times.
static std::string content(const std::string& name) {
    std::string s;
    for (int i = 0; i < 1000; i++) s += name + "\n";
    return s;
}

static FgManifest manifest(const std::string& route) {
    static std::vector<std::string> hashes;   // kept alive for FgFile's pointers
    hashes.clear();
    hashes.reserve(3);
    FgManifest m{g_url + route, {}};
    for (const char* path : {"runtime/x64/bin/host", "model/weights.bin", "LICENSE"}) {
        const std::string c = content(fs::path(path).filename().string());
        hashes.push_back(psp_cloud::sha256_hex(psp_cloud::Bytes(c.begin(), c.end())));
        m.files.push_back({path, c.size(), hashes.back().c_str(), std::string(path) == "runtime/x64/bin/host"});
    }
    return m;
}

static bool nothing_installed() { return !fs::exists(g_dir) && !fs::exists(g_dir.string() + ".part"); }

static void bad_hash_installs_nothing() {
    FgManifest m = manifest("/fg");
    m.files[1].sha256 = "0000000000000000000000000000000000000000000000000000000000000000";
    std::string err;
    CHECK(!psp_fg_install(m, nullptr, &err));
    CHECK(err.find("model/weights.bin") != std::string::npos);
    CHECK(nothing_installed());
    CHECK(!psp_fg_installed(m));
}

static void cut_connection_then_retry() {
    const FgManifest m = manifest("/fgcut");   // the server cuts the first request of each file short
    std::string err;
    int tries = 0;
    for (; tries < 4; tries++) {
        if (psp_fg_install(m, nullptr, &err)) break;
        CHECK(err.find("download failed") != std::string::npos);
        CHECK(nothing_installed());
    }
    CHECK(tries == 3);                         // one failure per file, then it goes through
    CHECK(psp_fg_installed(m));
    fs::remove_all(g_dir);
}

static void installs_all() {
    const FgManifest m = manifest("/fg");
    std::atomic<int> pct{0};
    std::string err;
    CHECK(psp_fg_install(m, &pct, &err));
    CHECK(pct == 100);
    for (const FgFile& f : m.files) CHECK(fs::exists(g_dir / f.path) && fs::file_size(g_dir / f.path) == f.bytes);
#ifndef _WIN32
    CHECK(fs::status(g_dir / m.files[0].path).permissions() == fs::perms(0755));
#endif
    CHECK(!fs::exists(g_dir.string() + ".part"));
    CHECK(psp_fg_installed(m));
}

static void installed_detects_changed_file() {
    const FgManifest m = manifest("/fg");
    std::ofstream(g_dir / "model/weights.bin", std::ios::binary) << std::string(m.files[1].bytes, 'x');   // same size
    std::ofstream(g_dir / "model/other.txt") << "not ours";
    CHECK(!psp_fg_installed(m));
    std::string err;
    CHECK(!psp_fg_install(manifest("/nowhere"), nullptr, &err));   // offline or gone: the changed file is not kept
    CHECK(!fs::exists(g_dir / "model/weights.bin"));
    CHECK(psp_fg_install(manifest("/fg"), nullptr, &err));         // a second click repairs it
    CHECK(psp_fg_installed(manifest("/fg")));
    CHECK(fs::exists(g_dir / "model/other.txt"));                  // what we did not put there stays
}

int main() {
    const char* url = std::getenv("PSPRECOMP_TEST_FG_URL");
    const char* dir = std::getenv("PSPRECOMP_MAKO_FG_DIR");
    if (!url || !dir) { std::printf("run tests/run_fg_install.sh\n"); return 2; }
    g_url = url;
    g_dir = dir;
    CHECK(psp_fg_dir() == dir);
    CHECK(!psp_fg_installed());   // the real manifest, an empty folder
    bad_hash_installs_nothing();
    cut_connection_then_retry();
    installs_all();
    installed_detects_changed_file();
    if (!g_fail) std::printf("fg_install: all checks passed\n");
    return g_fail != 0;
}
