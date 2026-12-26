// Frame generation's download (psp_fg_install.h) against a local server, run by tests/run_fg_install.sh:
// PSPRECOMP_TEST_FG_URL is the server, PSPRECOMP_MAKO_FG_DIR a scratch folder.
#include "psp_fg_install.h"
#include "psp_cloudsync.h"
#include "psp_download.h"
#include "psp_platform.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#ifndef _WIN32
#include <unistd.h>
#endif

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

// A staging folder of ours beside (or, wrongly, inside) the target.
static bool staging_left() {
    for (const fs::directory_entry& e : fs::recursive_directory_iterator(g_dir.parent_path()))
        if (e.path().filename().u8string().find(".part") != std::string::npos) return true;
    return false;
}

static bool nothing_installed() { return !fs::exists(g_dir) && !staging_left(); }

static std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

static void bad_hash_installs_nothing() {
    FgManifest m = manifest("/fg");
    m.files[1].sha256 = "0000000000000000000000000000000000000000000000000000000000000000";
    std::string err;
    CHECK(!psp_fg_install(m, nullptr, &err));
    CHECK(err == "a downloaded file was damaged");
    CHECK(nothing_installed());
    CHECK(!psp_fg_installed(m));
}

// A server that sends more than the file's size is stopped at it: it cannot fill the disk.
static void too_long_is_stopped() {
    FgManifest m = manifest("/fgbig");
    std::string err;
    CHECK(!psp_fg_install(m, nullptr, &err));
    CHECK(err == "a downloaded file was damaged");
    CHECK(nothing_installed());
    const fs::path to = g_dir.parent_path() / "capped";
    uint64_t seen = 0;
    CHECK(!psp_download_to_file(g_url + "/fgbig/LICENSE", to.string(), [&](uint64_t got) { seen = got; }, &err, m.files[2].bytes));
    CHECK(err.find("more than expected") != std::string::npos);
    CHECK(seen <= m.files[2].bytes);
    CHECK(!fs::exists(to));
    CHECK(psp_download_to_file(g_url + "/fg/LICENSE", to.string(), nullptr, &err, m.files[2].bytes));   // exactly the size passes
    fs::remove(to);
}

static void cut_connection_then_retry() {
    const FgManifest m = manifest("/fgcut");   // the server cuts the first request of each file short
    std::string err;
    int tries = 0;
    for (; tries < 4; tries++) {
        if (psp_fg_install(m, nullptr, &err)) break;
        CHECK(err == "the download was interrupted");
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
    CHECK(!staging_left());
    CHECK(psp_fg_installed(m));
}

// $PSPRECOMP_MAKO_FG_DIR outside ASCII: installed into, and found again.
static void non_ascii_folder() {
    const fs::path dir = g_dir.parent_path() / fs::u8path("\xc3\x9cml\xc3\xa4ut \xe3\x83\x95\xe3\x82\xa9\xe3\x83\xab\xe3\x83\x80") / "mako";
#ifdef _WIN32
    _wputenv_s(L"PSPRECOMP_MAKO_FG_DIR", dir.c_str());
#else
    setenv("PSPRECOMP_MAKO_FG_DIR", dir.c_str(), 1);
#endif
    const FgManifest m = manifest("/fg");
    std::string err;
    CHECK(psp_fg_dir() == dir.u8string());
    CHECK(psp_fg_install(m, nullptr, &err));
    CHECK(psp_fg_installed(m));
    for (const FgFile& f : m.files) CHECK(fs::exists(dir / f.path));
    psp_plat::setenv_("PSPRECOMP_MAKO_FG_DIR", g_dir.string().c_str());
}

// $PSPRECOMP_MAKO_FG_DIR is the user's folder: a file of theirs with one of our names is never deleted or replaced.
static void users_folder_is_left_alone() {
    const FgManifest m = manifest("/fg");
    const std::string mine(m.files[1].bytes, 'x');   // same size as ours
    std::ofstream(g_dir / "model/weights.bin", std::ios::binary) << mine;
    std::ofstream(g_dir / "model/other.txt") << "not ours";
    fs::remove(g_dir / "LICENSE");                   // something to download as well
    CHECK(!psp_fg_installed(m));
    for (const char* route : {"/nowhere", "/fg"}) {
        std::string err;
        CHECK(!psp_fg_install(manifest(route), nullptr, &err));
        CHECK(err.find("PSPRECOMP_MAKO_FG_DIR") != std::string::npos);
        CHECK(read(g_dir / "model/weights.bin") == mine);
        CHECK(!fs::exists(g_dir / "LICENSE") && !staging_left());
    }
    fs::remove(g_dir / "model/weights.bin");         // moved away by the user
    std::string err;
    CHECK(psp_fg_install(manifest("/fg"), nullptr, &err));
    CHECK(psp_fg_installed(manifest("/fg")));
    CHECK(read(g_dir / "model/other.txt") == "not ours");
}

// A trailing slash, a file that already matches without its mode, and another instance's staging folder.
static void odd_cases() {
    fs::remove_all(g_dir);
    const fs::path other = g_dir.string() + ".part";   // not this process's
    fs::create_directories(other);
    std::ofstream(other / "LICENSE") << "theirs";
    psp_plat::setenv_("PSPRECOMP_MAKO_FG_DIR", (g_dir.string() + "/").c_str());
    const FgManifest m = manifest("/fg");
    std::string err;
    CHECK(psp_fg_install(m, nullptr, &err));
    CHECK(psp_fg_installed(m));
    CHECK(read(other / "LICENSE") == "theirs");
    fs::remove_all(other);
    CHECK(!staging_left());
#ifndef _WIN32
    fs::permissions(g_dir / m.files[0].path, fs::perms(0644));
    CHECK(psp_fg_install(m, nullptr, &err));
    CHECK(fs::status(g_dir / m.files[0].path).permissions() == fs::perms(0755));
#endif
    psp_plat::setenv_("PSPRECOMP_MAKO_FG_DIR", g_dir.string().c_str());
}

static void age(const fs::path& p) {
    const auto then = fs::file_time_type::clock::now() - std::chrono::hours(2);
    for (const fs::directory_entry& e : fs::recursive_directory_iterator(p))
        if (!e.is_symlink()) fs::last_write_time(e.path(), then);
    fs::last_write_time(p, then);
}

static fs::path half_download(const fs::path& p) {
    fs::create_directories(p / "model");
    std::ofstream(p / "model/weights.bin") << "half";
    return p;
}

static void set_data_home(const fs::path& data) {
#ifdef _WIN32
    _wputenv_s(L"LOCALAPPDATA", data.c_str());
#else
    setenv("XDG_DATA_HOME", data.c_str(), 1);
#endif
}

// A download cut off by a quit leaves its staging folder: a later start removes it once it is an hour old, but not a
// running game's, and nothing that is not a real folder of ours.
static void dead_staging_is_swept() {
    const fs::path top = g_dir.parent_path() / "sweep";
    set_data_home(top);
    psp_plat::unsetenv_("PSPRECOMP_MAKO_FG_DIR");
    const std::string own = psp_fg_dir();
    const FgManifest m = manifest("/fg");
    const auto part = [&](const std::string& pid) { return fs::u8path(own + ".part-" + pid); };
#ifndef _WIN32
    const fs::path live = half_download(part(std::to_string(getppid())));   // the script running us
#else
    const fs::path live = half_download(part("4"));                         // the System process
#endif
    const fs::path dead = half_download(part("999999999"));                 // above any pid
    const fs::path fresh = half_download(part("999999998"));
    std::ofstream(part("999999997")) << "a file of theirs";
    age(live);
    age(dead);
    fs::last_write_time(part("999999997"), fs::file_time_type::clock::now() - std::chrono::hours(2));
#ifndef _WIN32
    const fs::path linked = half_download(top / "linked"), inner = half_download(top / "inner");
    age(linked);
    age(inner);
    fs::create_directory_symlink(linked, part("999999996"));
    fs::create_directories(part("999999995"));
    fs::create_directory_symlink(inner / "model", part("999999995") / "model");
    age(part("999999995"));
#endif
    psp_fg_installed(m);
    CHECK(!fs::exists(dead));
    CHECK(fs::exists(live / "model/weights.bin"));
    CHECK(fs::exists(fresh / "model/weights.bin"));
    CHECK(read(part("999999997")) == "a file of theirs");
#ifndef _WIN32
    CHECK(fs::exists(linked / "model/weights.bin"));
    CHECK(fs::is_symlink(part("999999996")));
    CHECK(fs::exists(inner / "model/weights.bin"));
    CHECK(fs::is_symlink(part("999999995") / "model"));
#endif
    // beside a folder the player named, nothing is swept
    psp_plat::setenv_("PSPRECOMP_MAKO_FG_DIR", g_dir.string().c_str());
    const fs::path theirs = half_download(g_dir.string() + ".part-999999999");
    age(theirs);
    std::string err;
    CHECK(psp_fg_install(m, nullptr, &err));
    CHECK(fs::exists(theirs / "model/weights.bin"));
    fs::remove_all(theirs);
    fs::remove_all(top);
    fs::remove_all(g_dir);
}

// What the player reads when the server, the disk or the file's permissions are in the way.
static void failures_in_plain_words() {
    fs::remove_all(g_dir);
    std::string err;
    CHECK(!psp_fg_install(manifest("/nowhere"), nullptr, &err));   // HTTP 404
    CHECK(err == "the server refused the request");
    FgManifest m = manifest("/fg");
    m.base_url = "http://127.0.0.1:1";                             // nothing listens there
    CHECK(!psp_fg_install(m, nullptr, &err));
    CHECK(err == "could not download from the server");
    CHECK(nothing_installed());
#ifndef _WIN32
    if (fs::exists("/dev/full")) {
        const fs::path part = g_dir.string() + ".part-" + std::to_string(getpid());
        fs::create_directories(part / "model");
        fs::create_symlink("/dev/full", part / "model/weights.bin");
        CHECK(!psp_fg_install(manifest("/fg"), nullptr, &err));
        CHECK(err == "the files could not be saved; the disk may be full");
        CHECK(nothing_installed());
        // a few bytes only reach the disk when the file is closed
        const fs::path small = g_dir.parent_path() / "small";
        fs::create_symlink("/dev/full", small);
        CHECK(!psp_download_to_file(g_url + "/rel-target", small.string(), [](uint64_t) {}, &err));
        CHECK(err.find("could not write") == 0);
    }
    if (geteuid() != 0 && fs::exists("/etc/hosts")) {               // root's file: right content, chmod refused
        fs::create_directories(g_dir);
        fs::create_symlink("/etc/hosts", g_dir / "host");
        const std::string c = read("/etc/hosts");
        const std::string hash = psp_cloud::sha256_hex(psp_cloud::Bytes(c.begin(), c.end()));
        CHECK(!psp_fg_install({g_url + "/nowhere", {{"host", c.size(), hash.c_str(), true}}}, nullptr, &err));
        CHECK(err == "the frame generation program could not be made runnable");
        fs::remove_all(g_dir);
    }
#endif
}

// A correct folder we may not chmod (read-only, root's): an already executable file is left as it is. Stood in for by a
// link to root's /bin/true, which needs no root to set up.
static void unchangeable_but_correct() {
#ifndef _WIN32
    if (geteuid() == 0 || !fs::exists("/bin/true")) return;
    fs::remove_all(g_dir);
    fs::create_directories(g_dir);
    fs::create_symlink("/bin/true", g_dir / "host");
    const std::string c = read("/bin/true");
    const std::string hash = psp_cloud::sha256_hex(psp_cloud::Bytes(c.begin(), c.end()));
    const FgManifest m{g_url + "/nowhere", {{"host", c.size(), hash.c_str(), true}}};
    std::string err;
    CHECK(psp_fg_install(m, nullptr, &err));
    CHECK(err.empty());
    fs::remove_all(g_dir);
#endif
}

// A program that lost its exec bit is not "installed", so the next install sets it again (nothing is downloaded).
static void lost_exec_bit_is_restored() {
#ifndef _WIN32
    fs::remove_all(g_dir);
    const FgManifest m = manifest("/fg");
    std::string err;
    CHECK(psp_fg_install(m, nullptr, &err));
    fs::permissions(g_dir / "runtime/x64/bin/host", fs::perms(0644));
    CHECK(!psp_fg_installed(m));
    CHECK(psp_fg_install(FgManifest{g_url + "/nowhere", m.files}, nullptr, &err));
    CHECK(psp_fg_installed(m));
    fs::remove_all(g_dir);
#endif
}

// The game's own folder is repaired, by moving a verified file over the wrong one.
static void own_folder_is_repaired() {
    const fs::path data = g_dir.parent_path() / fs::u8path("data J\xc3\xbcrgen \xe3\x83\xa6");   // a user name outside ASCII
    psp_plat::unsetenv_("PSPRECOMP_MAKO_FG_DIR");
#ifdef _WIN32
    _wputenv_s(L"LOCALAPPDATA", data.c_str());
#else
    setenv("XDG_DATA_HOME", data.c_str(), 1);
#endif
    const fs::path own = fs::u8path(psp_fg_dir());
    CHECK(own.u8string().find((data / "psprecomp" / "mako-fg").u8string()) == 0);
    FgManifest m = manifest("/fg");
    std::string err;
    CHECK(psp_fg_install(m, nullptr, &err));
    const std::string bad(m.files[1].bytes, 'x');
    std::ofstream(own / "model/weights.bin", std::ios::binary) << bad;
    CHECK(!psp_fg_installed(m));
    CHECK(!psp_fg_install(manifest("/nowhere"), nullptr, &err));   // no verified replacement: nothing is removed
    CHECK(read(own / "model/weights.bin") == bad);
    CHECK(psp_fg_install(manifest("/fg"), nullptr, &err));         // a second click repairs it
    CHECK(psp_fg_installed(manifest("/fg")));
    CHECK(!staging_left());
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
    too_long_is_stopped();
    lost_exec_bit_is_restored();
    installs_all();
    users_folder_is_left_alone();
    odd_cases();
    dead_staging_is_swept();
    unchangeable_but_correct();
    failures_in_plain_words();
    non_ascii_folder();
    own_folder_is_repaired();
    if (!g_fail) std::printf("fg_install: all checks passed\n");
    return g_fail != 0;
}
