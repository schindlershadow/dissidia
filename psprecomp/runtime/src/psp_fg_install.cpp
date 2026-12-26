#include "psp_fg_install.h"

#include "psp_download.h"
#include "hle/psp_cloudsync.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <process.h>
#else
#include <cerrno>
#include <csignal>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr uint64_t kSpaceNeeded = 60ull * 1000 * 1000;

std::string env(const char* name) {   // UTF-8
#ifdef _WIN32
    const std::wstring w(name, name + std::char_traits<char>::length(name));
    const wchar_t* e = _wgetenv(w.c_str());
    return e ? fs::path(e).u8string() : "";
#else
    const char* e = std::getenv(name);
    return e ? e : "";
#endif
}

std::string process_suffix() {
#ifdef _WIN32
    return std::to_string(_getpid());
#else
    return std::to_string(getpid());
#endif
}

bool file_ok(const fs::path& p, const FgFile& f) {
    std::error_code ec;
    if (fs::file_size(p, ec) != f.bytes || ec) return false;
    std::ifstream in(p, std::ios::binary);
    psp_cloud::Bytes b(size_t(f.bytes), 0);
    if (!in.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()))) return false;
    return psp_cloud::sha256_hex(b) == f.sha256;
}

// A folder itself, not a link (or a Windows junction, which symlink_status calls a folder) to one elsewhere.
bool real_dir(const fs::path& p) {
#ifdef _WIN32
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    std::error_code ec;
    return fs::is_directory(fs::symlink_status(p, ec));
#endif
}

// Removes the manifest's files under root and the folders that leaves empty; anything else stays, and nothing is
// reached through a link.
void remove_ours(const fs::path& root, const FgManifest& m) {
    if (!real_dir(root)) return;
    std::error_code ec;
    const auto real = [&](fs::path d) {
        for (; !d.empty(); d = d.parent_path())
            if (!real_dir(root / d)) return false;
        return true;
    };
    for (const FgFile& f : m.files) {
        const fs::path parent = fs::path(f.path).parent_path();
        if (real(parent)) fs::remove(root / f.path, ec);
        for (fs::path d = parent; !d.empty(); d = d.parent_path())
            if (real(d)) fs::remove(root / d, ec);
    }
    fs::remove(root, ec);
}

bool process_alive(unsigned long pid) {
#ifdef _WIN32
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid));
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED;
    const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
#else
    return kill(pid_t(pid), 0) == 0 || errno == EPERM;
#endif
}

}  // namespace

const FgManifest& psp_fg_manifest() {
    static const FgManifest m = {
#if defined(_WIN32) || defined(__ANDROID__)
        // V1.24: the model only, for our own helper program
        "https://huggingface.co/eugeniosegala/MAKO-FG/resolve/18d7d690515a658c993f84029b245cb710cb83f2",
        {
            {"model/weights.bin", 914, "08ed3acfefa71a6d29a208e9a64c73d6593bfc2e83eb0230fe4f8d62ff7ea781", false},
            {"model/ops.spv", 53432, "431ec6d0224111435a62e9e1235d844cc9180083e9e5c79461b47d46a2b950ea", false},
            {"model/transport.spv", 24412, "d2285a08b046fcb40ef63254589df3e1defa43e11e8f1026dd9a10c922db992d", false},
            {"model/mixture.spv", 22392, "f5395a370e03783273c68295c1b11215e8c0c7c978e07299b68d7e843d6c0e8e", false},
            {"LICENSE", 2071, "e990112837dcd5af880065d292f22f394f87c69912f957eabc54dc0285c6a7fc", false},
        }
#else
        // V1.34
        "https://huggingface.co/eugeniosegala/MAKO-FG/resolve/6de4b10a2d43ed7fd05b57137fb0456187038fc3",
        {
            {"runtime/x64/bin/mako-fg-host", 23808648, "9eb1e1e5ee7690d1698faa7c9f7f0377ac81aac3c5919fbba80b49194ac70aa0", true},
            {"model/weights.bin", 914, "0169b959f5d09789fb920bd5c0fbade8df560afdf1f9b580d01770bdb0b4f85f", false},
            {"model/ops.spv", 53432, "431ec6d0224111435a62e9e1235d844cc9180083e9e5c79461b47d46a2b950ea", false},
            {"model/transport.spv", 74224, "e3538ff85fec5c4d2adb45964419e7960cb90456b2315fff26456d0506c94f9c", false},
            {"model/mixture.spv", 59752, "df16a8b4391df3c0bb9e30cb688b5573ee6cec832fedc655ec2039a110cfab94", false},
            {"LICENSE", 2218, "3634faf23612826538e333fc64565f42b54f1b22a06d801f58b4b9c2a943efe5", false},
            {"runtime/THIRD_PARTY_NOTICES", 61528, "8595328bc0da204886179891b277fcf305b7cb7194f7e7672c929a1e2cd2ce10", false},
        }
#endif
    };
    return m;
}

std::string psp_fg_dir() {
    const std::string over = env("PSPRECOMP_MAKO_FG_DIR");
    if (!over.empty()) return over;
#ifdef _WIN32
    const std::string base = env("LOCALAPPDATA");
    const char* version = "1.24";
#elif defined(__ANDROID__)
    const std::string base = env("PSPRECOMP_FG_DATA");   // the app's internal storage (psp_android.cpp)
    const char* version = "1.24";
#else
    std::string base = env("XDG_DATA_HOME");
    if (base.empty() && !env("HOME").empty()) base = env("HOME") + "/.local/share";
    const char* version = "1.34";
#endif
    if (base.empty()) return "";
    return (fs::u8path(base) / "psprecomp" / "mako-fg" / version).u8string();
}

namespace {

// A running download writes every few seconds. The pid alone is not enough: a game in another pid namespace looks dead.
bool idle_for_an_hour(const fs::path& root, const FgManifest& m) {
    const auto before = fs::file_time_type::clock::now() - std::chrono::hours(1);
    std::error_code ec;
    if (fs::last_write_time(root, ec) > before || ec) return false;
    for (const FgFile& f : m.files)
        if (fs::last_write_time(root / f.path, ec) > before && !ec) return false;
    return true;
}

// The <dir>.part-<pid> folders of downloads whose game has quit or was killed. Only beside the game's own folder:
// what is next to a folder the player named is not ours.
void sweep_staging(const FgManifest& m) {
    if (!env("PSPRECOMP_MAKO_FG_DIR").empty()) return;
    const std::string d = psp_fg_dir();
    if (d.empty()) return;
    const fs::path dir = fs::u8path(d);
    const std::string prefix = dir.filename().u8string() + ".part-";
    std::vector<fs::path> dead;
    std::error_code ec;
    for (fs::directory_iterator it(dir.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        if (name.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string pid = name.substr(prefix.size());
        if (pid.empty() || pid.size() > 9 || pid.find_first_not_of("0123456789") != std::string::npos) continue;
        if (real_dir(it->path()) && !process_alive(std::stoul(pid)) && idle_for_an_hour(it->path(), m)) dead.push_back(it->path());
    }
    for (const fs::path& p : dead) remove_ours(p, m);
}

}  // namespace

bool psp_fg_installed(const FgManifest& m) {
    sweep_staging(m);   // here too: once installed, no later download runs
    const std::string dir = psp_fg_dir();
    if (dir.empty()) return false;
    std::error_code ec;
    for (const FgFile& f : m.files) {
        const fs::path p = fs::u8path(dir) / f.path;
        if (!file_ok(p, f)) return false;
        // a program that lost its exec bit counts as not installed, so that psp_fg_install() runs and sets it again
        if (f.exec && (fs::status(p, ec).permissions() & fs::perms(0111)) == fs::perms::none) return false;
    }
    return true;
}

// Downloads what is missing into a staging folder, checks it there, and only then moves it into place.
bool psp_fg_install(const FgManifest& m, std::atomic<int>* pct, std::string* err) {
    static std::mutex one_at_a_time;
    std::lock_guard<std::mutex> lock(one_at_a_time);
    // plain words for the player; the technical reason goes to the log
    const auto fail = [&](const std::string& why, const std::string& detail = std::string()) {
        if (!detail.empty()) std::fprintf(stderr, "[FG] download: %s\n", detail.c_str());
        if (err) *err = why;
        return false;
    };
    const char* unsaved = "the files could not be saved on this device";
    const char* unrunnable = "the frame generation program could not be made runnable";
    const std::string d = psp_fg_dir();
    if (d.empty()) return fail("no folder to install into (the home folder is unknown)");
    fs::path dir = fs::u8path(d);
    if (!dir.has_filename()) dir = dir.parent_path();   // a trailing slash
    fs::path part = dir;
    part += ".part-" + process_suffix();
    const bool users_dir = !env("PSPRECOMP_MAKO_FG_DIR").empty();
    std::error_code ec;
    sweep_staging(m);

    const auto make_exec = [&](const fs::path& p) {
#ifndef _WIN32
        if (access(p.c_str(), X_OK) == 0) return true;   // left alone: a read-only or root-owned folder refuses chmod
#endif
        fs::permissions(p, fs::perms(0755), ec);
        // a mount without exec bits takes the chmod and changes nothing
        return !ec && (fs::status(p, ec).permissions() & fs::perms(0111)) != fs::perms::none;
    };

    std::vector<const FgFile*> missing;
    uint64_t total = 0, done = 0;
    for (const FgFile& f : m.files) {
        if (file_ok(dir / f.path, f)) {
            if (f.exec && !make_exec(dir / f.path)) return fail(unrunnable, std::string(f.path) + ": could not make it executable: " + ec.message());
            continue;
        }
        // In a folder the user named, a file that is not ours to the byte may be theirs: never replace it.
        if (users_dir && fs::exists(fs::symlink_status(dir / f.path, ec)))
            return fail("your PSPRECOMP_MAKO_FG_DIR folder holds a different file",
                        (dir / f.path).u8string() + " is not the expected file; move it away, or unset PSPRECOMP_MAKO_FG_DIR");
        missing.push_back(&f);
        total += f.bytes;
    }
    if (pct) *pct = 0;
    if (!missing.empty()) {
        const auto give_up = [&](const std::string& why, const std::string& detail = std::string()) { remove_ours(part, m); return fail(why, detail); };
        fs::create_directories(part, ec);
        if (ec) return fail(unsaved, "could not create " + part.u8string() + ": " + ec.message());
        const fs::space_info space = fs::space(part, ec);
        if (!ec && space.available < kSpaceNeeded) return give_up("not enough free disk space (60 MB needed)");
        for (const FgFile* f : missing) {
            const fs::path to = part / f->path;
            fs::create_directories(to.parent_path(), ec);
            std::string why;
            uint64_t received = 0;
            const auto progress = [&](uint64_t got) { received = got; if (pct) *pct = int(std::min<uint64_t>(99, (done + got) * 100 / total)); };
            if (!psp_download_to_file(m.base_url + "/" + f->path, to.u8string(), progress, &why, f->bytes))
                return give_up(why.compare(0, 15, "could not write") == 0 ? "the files could not be saved; the disk may be full"
                               : why.find("failed: HTTP ") != std::string::npos ? "the server refused the request"
                               : why.find("more than expected") != std::string::npos ? "a downloaded file was damaged"
                               : received ? "the download was interrupted" : "could not download from the server",
                               std::string(f->path) + ": " + why);
            if (!file_ok(to, *f)) return give_up("a downloaded file was damaged", std::string(f->path) + ": the downloaded file does not match (changed or damaged)");
            if (f->exec && !make_exec(to)) return give_up(unrunnable, std::string(f->path) + ": could not make it executable: " + ec.message());
            done += f->bytes;
        }
        if (!fs::exists(dir, ec)) {
            fs::rename(part, dir, ec);
            if (ec) return give_up(unsaved, "could not move the files into " + dir.u8string() + ": " + ec.message());
        } else {   // a repair: keep the folder and what else is in it
            for (const FgFile* f : missing) {
                fs::create_directories((dir / f->path).parent_path(), ec);
                fs::rename(part / f->path, dir / f->path, ec);
                if (ec) return give_up(unsaved, "could not move " + std::string(f->path) + " into " + dir.u8string() + ": " + ec.message());
            }
            remove_ours(part, m);
        }
    }
    if (pct) *pct = 100;
    return true;
}

namespace {
std::mutex g_cache_mutex;
int g_cached = -1;   // -1: not looked yet
}

bool psp_fg_installed() {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    if (g_cached < 0) g_cached = psp_fg_installed(psp_fg_manifest());
    return g_cached == 1;
}

void psp_fg_forget_installed() {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    g_cached = -1;
}

bool psp_fg_install(std::atomic<int>* pct, std::string* err) {
    const bool ok = psp_fg_install(psp_fg_manifest(), pct, err);
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    g_cached = ok ? 1 : -1;
    return ok;
}
