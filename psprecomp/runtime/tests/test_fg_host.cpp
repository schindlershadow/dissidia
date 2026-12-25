// Host client (psp_fg_host.h) against fake_fg_host; with PSPRECOMP_MAKO_FG_DIR=<files of the pinned revision> also against the
// real program, with images shared from the Vulkan layer. That part needs a display for its (hidden) window: xvfb-run works.
// PSPRECOMP_FG_HELPER=<psprecomp-fg-lsfg|-mako> with PSPRECOMP_FG_ARG=<Lossless.dll|model folder> runs it against our own
// helpers (fg_helper/) instead. PSPRECOMP_FG_TIMING=1 adds GPU times. An argument runs only the test of that name, and exits 77 if it
// was skipped (CTest then says so); --no-vulkan runs all but the parts that need Vulkan.
// On Windows the handle count stands in for /proc/self/fd, and a test of the job object is added.
#include "psp_fg_host.h"
#include "psp_fg_logic.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <filesystem>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include "psp_fg_protocol.h"
#include <unistd.h>
#endif
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>
#ifdef TEST_FG_REAL
#include "../src/vk/vkgl.h"
#include "psp_gl.h"
#define SDL_MAIN_HANDLED   // our main(), also on Windows
#include <SDL.h>
#include <cmath>
#include <vector>
#endif

static int g_failed = 0, g_skipped = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_failed++; } } while (0)

static double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// ---- Platform: handles, and looking at the host's process -------------------------------------------------------------------
#ifdef _WIN32
static int fd_count() { DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); return (int)n; }
static FgHandle any_handle() { return reinterpret_cast<FgHandle>(CreateEventW(nullptr, TRUE, FALSE, nullptr)); }
static void close_any(FgHandle h) { CloseHandle(reinterpret_cast<HANDLE>(h)); }

static std::string utf8(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, 0);
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n - 1, nullptr, nullptr);
    return s;
}
// Beside this program: the build folder may have been copied to another machine.
static const std::string& fake_host() {
    static const std::string path = [] {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        return (std::filesystem::path(self).parent_path() / L"fake_fg_host.exe").u8string();
    }();
    return path;
}
static std::string env_utf8(const char* name) {
    const std::wstring w(name, name + std::strlen(name));
    const wchar_t* e = _wgetenv(w.c_str());
    return e ? utf8(e) : "";
}
static std::string base_name(const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); }
// Processes of this program's file name that `parent` started.
static std::vector<DWORD> children(const std::string& program, DWORD parent) {
    std::vector<DWORD> out;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32First(snap, &e); ok; ok = Process32Next(snap, &e))
        if (e.th32ParentProcessID == parent && !_stricmp(e.szExeFile, base_name(program).c_str())) out.push_back(e.th32ProcessID);
    CloseHandle(snap);
    return out;
}
static int running(const std::string& program, const std::string&) { return (int)children(program, GetCurrentProcessId()).size(); }
// Handles open in the one host that is running; 0 = not looked at.
static int host_handles(const std::string& program) {
    const std::vector<DWORD> p = children(program, GetCurrentProcessId());
    DWORD n = 0;
    if (p.size() == 1)
        if (const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p[0])) { GetProcessHandleCount(h, &n); CloseHandle(h); }
    return (int)n;
}
#else
static int fd_count() {
    int n = 0;
    if (DIR* d = opendir("/proc/self/fd")) { while (readdir(d)) n++; closedir(d); }
    return n;
}
static FgHandle any_handle() { return eventfd(0, EFD_CLOEXEC); }
static void close_any(FgHandle h) { close((int)h); }
static int host_handles(const std::string&) { return 0; }   // the host left our process tree
static std::string fake_host() { return FAKE_FG_HOST; }
static std::string env_utf8(const char* name) { const char* e = std::getenv(name); return e ? e : ""; }
static int running(const std::string& program, const std::string& arg) {
    int n = 0;
    const std::string want = program + '\0' + arg + '\0';
    if (DIR* d = opendir("/proc")) {
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
            if (FILE* f = std::fopen(("/proc/" + std::string(e->d_name) + "/cmdline").c_str(), "rb")) {
                std::string got(want.size() + 1, 0);
                got.resize(std::fread(got.data(), 1, got.size(), f));
                std::fclose(f);
                n += got == want;
            }
        }
        closedir(d);
    }
    return n;
}
#endif

static FgGpu test_gpu() { FgGpu g; std::memset(g.driver_uuid, 0x11, 16); std::memset(g.device_uuid, 0x22, 16); return g; }

static bool start_fake(FgHost& h, const char* flags, std::string* err) { return h.start(fake_host(), flags, test_gpu(), err); }

// stand-ins for the images and the timeline: any descriptor can be passed
static bool open_fake(FgHost& h, int w, std::string* err, FgTune tune = {}) {
    const FgHandle src[2] = {any_handle(), any_handle()};
    const FgHandle out[2] = {any_handle(), any_handle()};
    return h.open(w, 720, src, out, 2, any_handle(), err, tune);
}

static void rejects_wrong_protocol() {
    FgHost h; std::string err;
    CHECK(!start_fake(h, "--bad-protocol", &err));
    CHECK(err.find("protocol") != std::string::npos);
#ifdef _WIN32
    CHECK(!h.start("C:\\nonexistent\\fg-host.exe", "", test_gpu(), &err));
    CHECK(!h.start("fake_fg_host.exe", "", test_gpu(), &err));   // never searched for: a full path only
#else
    CHECK(!h.start("/nonexistent/fg-host", "", test_gpu(), &err));
#endif
    CHECK(!err.empty());
    FgGpu other = test_gpu(); other.device_uuid[0] = 0;
    err.clear();
    CHECK(!h.start(fake_host(), "", other, &err));
    CHECK(err.find("GPU") != std::string::npos);
}

// Frame Gen Mode's values travel in the open request (the fake host accepts Balanced and MAKO's Performance, no other)
static void open_carries_the_mode() {
    FgHost h; std::string err;
    CHECK(start_fake(h, "", &err));
    CHECK(open_fake(h, 1280, &err, fg_tune(false, FgQuality::Performance, 720)));
    h.close_context();
    CHECK(!open_fake(h, 1280, &err, FgTune{0.25f, 2}));
    CHECK(!h.lost() && open_fake(h, 1280, &err));
}

// psp_fg.cpp's fallback against a host that refuses a mode's values, and one that dies on them: Balanced opens
static void mode_falls_back_to_balanced() {
    for (const char* flags : {"--refuse-mode", "--die-on-mode"}) {
        FgHost h; std::string err;
        FgFallback f;
        CHECK(start_fake(h, flags, &err));
        const FgTune tried = f.pick(false, FgQuality::Performance, 1280, 720);
        CHECK(!open_fake(h, 1280, &err, tried));
        CHECK(h.lost() == !std::strcmp(flags, "--die-on-mode"));
        CHECK(f.failed(false, tried, 1280, 720));
        if (h.lost()) { h.stop(); CHECK(start_fake(h, flags, &err)); }
        CHECK(open_fake(h, 1280, &err, f.pick(false, FgQuality::Performance, 1280, 720)));
    }
}

// A helper of our name that still speaks protocol 3 (left from an older install) is refused and says so
static void old_helper_is_refused() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("test_fg_host-" + std::to_string(int(now_ms())));
    fs::create_directories(dir);
    const fs::path old = dir / ("psprecomp-fg-lsfg" + fs::path(fake_host()).extension().string());
    fs::copy_file(fake_host(), old, fs::copy_options::overwrite_existing);
    {
        FgHost h; std::string err;
        CHECK(!h.start(old.string(), "", test_gpu(), &err));
        CHECK(err.find("protocol 3") != std::string::npos && err.find("not protocol 4") != std::string::npos);
        CHECK(fg_start_fail(true, true, false, err, nullptr) == FgFail::WrongVersion);
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void reports_loss() {
    FgHost h; std::string err;
    std::atomic<int> calls{0};
    h.set_loss_handler([&] { calls++; });
    CHECK(start_fake(h, "--die-after=3", &err));
    CHECK(open_fake(h, 1280, &err));
    const float t = 0.5f;
    CHECK(h.schedule(nullptr, 0, 1.f / 30));
    CHECK(h.schedule(&t, 1, 1.f / 30));
    CHECK(!h.lost());
    CHECK(h.schedule(&t, 1, 1.f / 30));
    const double t0 = now_ms();
    while (!h.lost() && now_ms() - t0 < 100) sleep_ms(1);
    CHECK(h.lost());
    CHECK(!h.schedule(&t, 1, 1.f / 30));
    sleep_ms(50);
    h.stop();
    CHECK(calls == 1);
}

// A host that stops answering: no call waits longer than it is given, and it is lost 2 s after the request.
static void hang_is_loss() {
    FgHost h; std::string err;
    std::atomic<int> calls{0};
    h.set_loss_handler([&] { calls++; });
    CHECK(start_fake(h, "--hang-after=3", &err));
    CHECK(open_fake(h, 1280, &err));
    for (int i = 0; i < 3; i++) CHECK(h.schedule(nullptr, 0, 1.f / 30));
    const double t0 = now_ms();
    double worst = 0;
    CHECK(!h.schedule(nullptr, 0, 1.f / 30));
    worst = now_ms() - t0;
    CHECK(h.pending() && !h.lost());
    while (!h.lost() && now_ms() - t0 < 6000) {   // one call per real frame
        const double a = now_ms();
        CHECK(!h.schedule(nullptr, 0, 1.f / 30));   // nothing new while one is pending
        CHECK(!h.collect());
        worst = std::max(worst, now_ms() - a);
        sleep_ms(16);
    }
    const double took = now_ms() - t0;
    std::printf("  lost after %.0f ms, longest call %.0f ms\n", took, worst);
    CHECK(h.lost() && took >= 1990 && took < 3000);
    CHECK(worst < 180);   // 100 ms and what a loaded machine adds
    sleep_ms(50);
    CHECK(calls == 1);
}

// A reply after 300 ms is not a loss: the call gives up after its 100 ms, the reply is taken later, scheduling goes on.
static void late_reply_is_not_loss() {
    FgHost h; std::string err;
    CHECK(start_fake(h, "--slow-at=1 --slow-ms=300", &err));
    CHECK(open_fake(h, 1280, &err));
    const float half = 0.5f;
    CHECK(h.schedule(nullptr, 0, 1.f / 30));
    const double t0 = now_ms();
    CHECK(!h.schedule(&half, 1, 1.f / 30, 20));
    CHECK(now_ms() - t0 < 200);
    CHECK(h.pending() && !h.lost());
    CHECK(!h.collect() && !h.schedule(&half, 1, 1.f / 30));
    while (!h.collect() && !h.lost() && now_ms() - t0 < 1500) sleep_ms(5);
    CHECK(now_ms() - t0 >= 290);
    CHECK(!h.lost() && !h.pending());
    CHECK(h.schedule(&half, 1, 1.f / 30));
}

// A reply that is there is taken with no time left (this thread may wake long after the host answered).
static void late_reply_is_taken_without_waiting() {
    FgHost h; std::string err;
    CHECK(start_fake(h, "", &err));
    CHECK(open_fake(h, 1280, &err));
    if (!h.schedule(nullptr, 0, 1.f / 30, 0)) { sleep_ms(200); CHECK(h.collect(0)); }
    CHECK(!h.lost() && !h.pending());
}

// The caller's timeout is the one used: one above the default of 100 ms waits for a 300 ms reply.
static void long_timeout_is_respected() {
    FgHost h; std::string err;
    CHECK(start_fake(h, "--slow-at=1 --slow-ms=300", &err));
    CHECK(open_fake(h, 1280, &err));
    const float half = 0.5f;
    CHECK(h.schedule(nullptr, 0, 1.f / 30));
    CHECK(h.schedule(&half, 1, 1.f / 30, 5000));
    CHECK(!h.pending() && !h.lost());
}

static void stop_with_reply_pending() {
    const int before = fd_count();
    double best = 1e9;   // the shortest of the 5 ms calls: the default of 100 ms would show, a loaded machine's delays do not
    for (int i = 0; i < 20; i++) {
        FgHost h; std::string err;
        CHECK(start_fake(h, "--hang-after=0", &err));
        CHECK(open_fake(h, 1280, &err));
        const double t0 = now_ms();
        CHECK(!h.schedule(nullptr, 0, 1.f / 30, 5));
        best = std::min(best, now_ms() - t0);
        CHECK(h.pending());
        if (i % 2) { h.close_context(); CHECK(!h.pending()); }
        h.stop();
        CHECK(!h.lost());
    }
    CHECK(best < 80);
    std::printf("  handles: %d -> %d\n", before, fd_count());
#ifdef _WIN32
    CHECK(fd_count() <= before + 2);   // the C runtime and the loader keep a few of their own
#else
    CHECK(fd_count() == before);
#endif
}

#ifndef _WIN32
// What the player is told (psp_fg_logic.h) follows from start()'s real errors.
static void start_failures() {
    const auto script = [](const char* body) {
        const std::string path = std::string(FAKE_FG_HOST) + ".fails";
        FILE* f = std::fopen(path.c_str(), "w");
        std::fprintf(f, "#!/bin/sh\n%s\n", body);
        std::fclose(f);
        chmod(path.c_str(), 0755);
        return path;
    };
    auto fail = [](const std::string& program, const char* glibc, bool downloaded = false) {
        FgHost h; std::string err;
        CHECK(!h.start(program, "", test_gpu(), &err));
        std::printf("  %s\n", err.c_str());
        const bool there = access(program.c_str(), F_OK) == 0;
        return fg_start_fail(there || !downloaded, there, downloaded, err, glibc);   // a missing download fails the file check
    };
    CHECK(fail("/nonexistent/fg-host", "2.39") == FgFail::Missing);
    CHECK(fail("/nonexistent/fg-host", "2.39", true) == FgFail::Removed);
    CHECK(fail(script("exit 1"), "2.39") == FgFail::NoStart);
    const std::string loader = script("echo \"$0: /lib/x86_64-linux-gnu/libc.so.6: version \\`GLIBC_2.35' not found\" >&2; exit 1");
    CHECK(fail(loader, "2.31") == FgFail::TooOld);
    unlink((std::string(FAKE_FG_HOST) + ".fails").c_str());
}

// Processes of group `group` that still run (a zombie does not).
static int group_members(int group) {
    int n = 0;
    if (DIR* d = opendir("/proc")) {
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
            if (FILE* f = std::fopen(("/proc/" + std::string(e->d_name) + "/stat").c_str(), "r")) {
                char line[512] = {};
                const char* p = std::fgets(line, sizeof line, f) ? std::strrchr(line, ')') : nullptr;
                std::fclose(f);
                char state = 0;
                int ppid = 0, pgrp = 0;
                n += p && std::sscanf(p + 1, " %c %d %d", &state, &ppid, &pgrp) == 3 && pgrp == group && state != 'Z';
            }
        }
        closedir(d);
    }
    return n;
}
static int group_of_host(const char* arg) {
    int group = 0;
    if (DIR* d = opendir("/proc")) {
        while (dirent* e = readdir(d)) {
            const int pid = std::atoi(e->d_name);
            if (pid <= 0) continue;
            if (FILE* f = std::fopen(("/proc/" + std::string(e->d_name) + "/cmdline").c_str(), "rb")) {
                const std::string want = fake_host() + '\0' + arg + '\0';
                std::string got(want.size() + 1, 0);
                got.resize(std::fread(got.data(), 1, got.size(), f));
                std::fclose(f);
                if (got == want) group = getpgid(pid);
            }
        }
        closedir(d);
    }
    return group;
}

// A host that stays when its socket closes is killed: after stop(), and after a game that crashed or got Ctrl+C.
static void cannot_outlive_the_game() {
    {
        FgHost h; std::string err;
        CHECK(start_fake(h, "--linger", &err));
        const int group = group_of_host("--linger");
        CHECK(group > 0 && group != getpgrp());
        const double t0 = now_ms();
        h.stop();
        CHECK(now_ms() - t0 < 500);   // the grace is not waited for here
        while (group_members(group) && now_ms() - t0 < 5000) sleep_ms(10);
        CHECK(group_members(group) == 0);
        std::printf("  a lingering host: gone %.0f ms after stop()\n", now_ms() - t0);
    }
    for (const int sig : {SIGKILL, SIGINT}) {   // SIGINT to the whole group: what Ctrl+C in a terminal does
        const std::string arg = "--linger --game=" + std::to_string(sig);
        int up[2];
        CHECK(!pipe(up));
        const pid_t game = fork();
        if (game == 0) {
            setpgid(0, 0);
            FgHost h; std::string err;
            const int group = start_fake(h, arg.c_str(), &err) ? group_of_host(arg.c_str()) : 0;
            if (write(up[1], &group, sizeof group) != sizeof group) _exit(1);
            kill(0, sig);
            _exit(1);
        }
        close(up[1]);
        int group = 0, status = 0;
        CHECK(read(up[0], &group, sizeof group) == sizeof group);
        close(up[0]);
        CHECK(waitpid(game, &status, 0) == game && WIFSIGNALED(status) && WTERMSIG(status) == sig);
        CHECK(group > 0 && group != game);
        const double t0 = now_ms();
        while (group > 0 && group_members(group) && now_ms() - t0 < 5000) sleep_ms(10);
        CHECK(group > 0 && group_members(group) == 0);
        std::printf("  a game ended by signal %d: its lingering host gone after %.0f ms\n", sig, now_ms() - t0);
    }
}

// A reply that is already there is taken even with no time left (this thread may wake long after the host answered).
static void waiting_reply_is_taken() {
    int sp[2];
    CHECK(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sp));
    FgReply sent{}, got{};
    CHECK(send(sp[1], &sent, kFgReplyMin, 0) == kFgReplyMin);
    FgRequest q{};
    std::string err;
    CHECK(fg_exchange(sp[0], q, got, 0, &err) == 1);
    close(sp[0]); close(sp[1]);
}
#endif

// stop() right behind the failed schedule must not swallow the handler
static void loss_then_stop() {
    for (int i = 0; i < 20; i++) {
        FgHost h; std::string err;
        std::atomic<int> calls{0};
        h.set_loss_handler([&] { calls++; });
        CHECK(start_fake(h, "--die-on=0", &err));
        CHECK(open_fake(h, 1280, &err));
        CHECK(!h.schedule(nullptr, 0, 1.f / 30));
        CHECK(h.lost());
        h.stop();
        CHECK(calls == 1);
    }
}

static void no_fd_leak() {
    const int before_start = fd_count();
    {
        FgHost h; std::string err;
        CHECK(start_fake(h, "", &err));
        CHECK(open_fake(h, 1280, &err));   // once first: whatever is made only once is there before counting
        h.close_context();
        sleep_ms(50);
        const int before = fd_count(), host_before = host_handles(fake_host());
#ifdef _WIN32
        CHECK(before > 0 && host_before > 0);   // or nothing was measured
#endif
        for (int i = 0; i < 50; i++) { CHECK(open_fake(h, 1280, &err)); h.close_context(); }
        for (int i = 0; i < 50; i++) { err.clear(); CHECK(!open_fake(h, 0, &err)); CHECK(err == "bad size"); }
        sleep_ms(50);   // the host closes a context's pipe after we did
        std::printf("  handles: ours %d -> %d, the host's %d -> %d\n", before, fd_count(), host_before, host_handles(fake_host()));
        CHECK(fd_count() == before);
        // the last refused context's pipe is still open there (it goes with the next open)
        CHECK(host_handles(fake_host()) <= host_before + 1);
        CHECK(!h.lost());   // a refused context is not a lost host
        CHECK(open_fake(h, 1280, &err));
        h.stop();
        CHECK(!open_fake(h, 1280, &err));   // still takes the handles
    }
    CHECK(fd_count() == before_start);
}

#ifdef _WIN32
// A host in a folder with spaces and names outside ASCII, and an argument (the model folder) with names outside ASCII, quotes and
// a trailing backslash. The fake expects the same bytes (UTF-8).
static const char kEchoArg[] = "--echo a \"b\" \xc3\xbc\xc3\xb1 \xe3\x83\x95\xe3\x82\xa9 c\\\\ d\\";
static void odd_paths_and_arguments() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / L"psp fg \u00fc\u00f1 \u30d5\u30a9";
    const fs::path exe = dir / L"host \u00e9 \u30db.exe";
    fs::create_directories(dir);
    fs::copy_file(fs::u8path(fake_host()), exe, fs::copy_options::overwrite_existing);
    FgHost h; std::string err;
    CHECK(h.start(exe.u8string(), kEchoArg, test_gpu(), &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    h.stop();
    std::error_code ec;
    for (const double t0 = now_ms(); !fs::remove_all(dir, ec) || ec;) { if (now_ms() - t0 > 2000) break; sleep_ms(20); }
}

// The job object: a host that stays when its pipe closes still ends with stop(), and with a game that dies without stop().
static void cannot_outlive_the_game() {
    const std::vector<DWORD> before = children(fake_host(), GetCurrentProcessId());
    {
        FgHost h; std::string err;
        CHECK(start_fake(h, "--linger", &err));
        CHECK(running(fake_host(), "") == (int)before.size() + 1);
        const double t0 = now_ms();
        h.stop();
        CHECK(now_ms() - t0 < 500);
        while (running(fake_host(), "") > (int)before.size() && now_ms() - t0 < 5000) sleep_ms(10);
        CHECK(running(fake_host(), "") == (int)before.size());
        std::printf("  a lingering host: stop() took %.0f ms\n", now_ms() - t0);
    }
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" --die-with-a-host";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(self, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    DWORD code = 0;
    WaitForSingleObject(pi.hProcess, 30000);
    GetExitCodeProcess(pi.hProcess, &code);
    CHECK(code == 77);   // it had a host running when it was killed
    const double t0 = now_ms();
    while (!children(fake_host(), pi.dwProcessId).empty() && now_ms() - t0 < 5000) sleep_ms(10);
    CHECK(children(fake_host(), pi.dwProcessId).empty());
    std::printf("  host of a killed game gone after %.0f ms\n", now_ms() - t0);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}
#endif

#ifdef TEST_FG_REAL
constexpr int kSquare = 64, kY = 328, kXa = 400, kXb = 440, kCheckX = 900, kCheckY = 100;

static std::vector<uint8_t> picture(int W, int H, int square_x) {
    std::vector<uint8_t> p((size_t)W * H * 4, 0);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint8_t v = 0;
            if (x >= square_x && x < square_x + kSquare && y >= kY && y < kY + kSquare) v = 255;
            if (x >= kCheckX && x < kCheckX + kSquare && y >= kCheckY && y < kCheckY + kSquare) v = ((x - kCheckX) / 8 + (y - kCheckY) / 8) % 2 ? 220 : 40;
            uint8_t* o = &p[(size_t)(y * W + x) * 4];
            o[0] = o[1] = o[2] = v; o[3] = 255;
        }
    return p;
}

static void upload(unsigned tex, int W, int H, const std::vector<uint8_t>& p) {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
}

// The Vulkan part needs a display for its (hidden) window.
static SDL_Window* g_window = nullptr;
static bool vulkan_up(std::string* why) {
    if (g_window) return true;
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { *why = SDL_GetError(); return false; }
    SDL_Window* win = SDL_CreateWindow("fg test", 0, 0, 64, 64, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    if (!win) { *why = SDL_GetError(); return false; }
    if (!vkgl::init(win, false, why)) { SDL_DestroyWindow(win); return false; }
    g_window = win;
    return true;
}

// Frame generation holds the game one frame behind its GPU work: the wait must really see that work done.
static void waits_for_the_last_frame() {
    // no presenting: a swap to a window without a compositor (Xvfb) returns only when the frame is done
    SDL_setenv("PSPRECOMP_VK_NO_PRESENT", "1", 1);
    std::string why;
    if (!vulkan_up(&why) || !vkgl::fg_supported(&why)) { std::printf("  SKIP waits_for_the_last_frame: %s\n", why.c_str()); g_skipped++; return; }
    CHECK(vkgl::wait_last_frame(0));   // no frame handed over yet
    // a frame the GPU needs far longer for than the CPU: a long loop over every pixel
    const char* vs = "#version 330 core\nvoid main(){ gl_Position = vec4((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1, 0, 1); }\n";
    const char* fs = "#version 330 core\nout vec4 c; void main(){ float a = gl_FragCoord.x; for (int i = 0; i < 1000; i++) a = sin(a) + 1.0001; c = vec4(a); }\n";
    const GLuint prog = glCreateProgram();
    for (const auto& [kind, src] : {std::pair<GLenum, const char*>{GL_VERTEX_SHADER, vs}, {GL_FRAGMENT_SHADER, fs}}) {
        const GLuint s = glCreateShader(kind);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        glAttachShader(prog, s);
    }
    glLinkProgram(prog);
    GLuint vao = 0, fbo = 0, tex = 0;
    glGenVertexArrays(1, &vao);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 512, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &fbo);
    FgHandle timeline = -1;
    vkgl::SharedImage img;
    CHECK(vkgl::create_shared_image(64, 64, &img) && vkgl::create_timeline(&timeline));
    int still_busy = 0;
    for (uint64_t i = 1; i <= 3; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glViewport(0, 0, 512, 512);
        glUseProgram(prog);
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        vkgl::release_to_host(img.tex, i);   // signalled by the work of this frame
        vkgl::swap();
        still_busy += !vkgl::wait_last_frame(0);
        CHECK(vkgl::wait_last_frame(20000));
        CHECK(vkgl::timeline_reached(i, 0));
    }
    CHECK(still_busy > 0);   // or the frame is too light to show that anything was waited for
    vkgl::destroy_timeline();
    close_any(timeline);
    vkgl::destroy_shared_image(&img);
}

// No host at all: nothing ever signals, and nothing of ours may wait for it.
static void unsignalled_timeline_never_blocks() {
    std::string why;
    if (!vulkan_up(&why) || !vkgl::fg_supported(&why)) { std::printf("  SKIP unsignalled_timeline_never_blocks: %s\n", why.c_str()); g_skipped++; return; }
    vkgl::SharedImage img;
    FgHandle timeline = -1;
    CHECK(vkgl::create_shared_image(64, 64, &img) && vkgl::create_timeline(&timeline));
    vkgl::release_to_host(img.tex, 1);
    CHECK(vkgl::timeline_reached(1, 2000));    // our own signal
    double t0 = now_ms();
    CHECK(!vkgl::acquire_from_host(img.tex, 2));
    CHECK(!vkgl::timeline_reached(2, 20));
    CHECK(now_ms() - t0 < 1000);
    t0 = now_ms();
    for (int i = 0; i < 4; i++) { glClear(GL_COLOR_BUFFER_BIT); vkgl::swap(); }
    glFinish();
    vkgl::destroy_timeline();
    CHECK(now_ms() - t0 < 2000);
    CHECK(!vkgl::timeline_reached(1, 0));   // no timeline any more
    if (timeline != -1) close_any(timeline);
    vkgl::destroy_shared_image(&img);
}

// The program under test and its argument: one of our helpers, or MAKO FG's own host.
static bool real_host(std::string* program, std::string* arg) {
    if (const std::string helper = env_utf8("PSPRECOMP_FG_HELPER"); !helper.empty()) {
        *program = helper; *arg = env_utf8("PSPRECOMP_FG_ARG");
        return true;
    }
    const std::string dir = env_utf8("PSPRECOMP_MAKO_FG_DIR");
    if (dir.empty()) return false;
    *program = dir + "/runtime/x64/bin/mako-fg-host"; *arg = dir + "/model";
    return true;
}

// One context with its images; a new one for every size or output count.
struct Ctx {
    int W = 0, H = 0;
    vkgl::SharedImage a, b;
    std::vector<vkgl::SharedImage> out;
    bool open(FgHost& host, int w, int h, int n, std::string* err) {
        W = w; H = h; out.resize(n);
        FgHandle timeline = -1;
        bool ok = vkgl::create_shared_image(W, H, &a) && vkgl::create_shared_image(W, H, &b) && vkgl::create_timeline(&timeline);
        for (auto& o : out) ok = ok && vkgl::create_shared_image(W, H, &o);
        if (!ok) { *err = "cannot create the shared images"; return false; }
        const FgHandle src[2] = {a.handle, b.handle};
        std::vector<FgHandle> handles;
        for (auto& o : out) handles.push_back(o.handle);
        ok = host.open(W, H, src, handles.data(), n, timeline, err);
        a.handle = b.handle = -1;
        for (auto& o : out) o.handle = -1;
        return ok;
    }
    // history (a, value 1), then b (value 2) with the outputs asked for at 3 .. 2+n
    bool first_pair(FgHost& host, const float* t, int n, double* ms) {
        upload(a.tex, W, H, picture(W, H, kXa));
        vkgl::release_to_host(a.tex, 1);
        if (!host.schedule(nullptr, 0, 1.f / 30)) return false;
        upload(b.tex, W, H, picture(W, H, kXb));
        vkgl::release_to_host(b.tex, 2);
        const double t0 = now_ms();
        if (!host.schedule(t, n, 1.f / 30)) return false;
        if (ms) *ms = now_ms() - t0;
        return true;
    }
    ~Ctx() {
        vkgl::destroy_shared_image(&a); vkgl::destroy_shared_image(&b);
        for (auto& o : out) vkgl::destroy_shared_image(&o);
    }
};

// Output i at time t: one square, 40*t to the right of A's, and the static checkerboard unchanged.
static void check_output(unsigned tex, int W, int H, float t, const std::vector<uint8_t>& pa, int moved = 0) {   // moved: the pair's first square, right of kXa
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    std::vector<uint8_t> got((size_t)W * H * 4, 7);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, got.data());
    glDeleteFramebuffers(1, &fbo);
    double sum = 0; int n = 0, x0 = W, x1 = 0;
    for (int y = kY; y < kY + kSquare; y++)
        for (int x = 200; x < 700; x++)
            if (got[(size_t)(y * W + x) * 4] > 128) { sum += x + 0.5; n++; x0 = std::min(x0, x); x1 = std::max(x1, x + 1); }
    const double cx = n ? sum / n : -1, want = 432 + moved + 40 * t;
    int worst = 0;
    for (int y = kCheckY; y < kCheckY + kSquare; y++)
        for (int x = kCheckX; x < kCheckX + kSquare; x++)
            for (int c = 0; c < 3; c++) worst = std::max(worst, std::abs(got[(size_t)(y * W + x) * 4 + c] - pa[(size_t)(y * W + x) * 4 + c]));
    std::printf("  t %.3f: square centre x %.2f (want %.1f, error %+.2f), x %d..%d, %d bright pixels; checkerboard difference %d\n",
                t, cx, want, cx - want, x0, x1, n, worst);
    CHECK(std::fabs(cx - want) <= 4);
    CHECK(x1 - x0 >= kSquare - 8 && x1 - x0 <= kSquare + 8);   // one square, not a blend of both
    CHECK(worst <= 8);
}

static void check_times(FgHost& host, const std::vector<float>& t) {
    const int n = (int)t.size();
    std::printf("  %d output(s)\n", n);
    Ctx c;
    std::string err;
    if (!c.open(host, 1280, 720, n, &err) || !c.first_pair(host, t.data(), n, nullptr)) { std::printf("  FAIL: %s\n", err.c_str()); g_failed++; return; }
    glFinish();
    CHECK(vkgl::timeline_reached(2 + n, 5000));
    const std::vector<uint8_t> pa = picture(c.W, c.H, kXa);
    for (int i = 0; i < n; i++) {
        CHECK(vkgl::acquire_from_host(c.out[i].tex, 3 + i));
        check_output(c.out[i].tex, c.W, c.H, t[i], pa);
    }
}

// GPU time of one batch, the same way for every host: the batch is submitted first and waits for the input's signal; the time
// from that signal to the outputs' is measured. It includes the submission of the signal and the wake-up of this thread.
static void timing(FgHost& host, int w, int h, int n) {
    Ctx c;
    std::string err;
    std::vector<float> t;
    for (int i = 1; i <= n; i++) t.push_back(float(i) / (n + 1));
    if (!c.open(host, w, h, n, &err) || !c.first_pair(host, t.data(), n, nullptr) || !vkgl::timeline_reached(2 + n, 5000)) {
        std::printf("  FAIL: timing %dx%d n=%d: %s\n", w, h, n, err.c_str()); g_failed++; return;
    }
    std::vector<double> ms;
    uint64_t v = 3 + n;
    for (int i = 0; i < 45; i++, v += n + 1) {
        const vkgl::SharedImage& s = i % 2 ? c.b : c.a;
        CHECK(vkgl::acquire_from_host(s.tex, v - 1));
        if (!host.schedule(t.data(), n, 1.f / 30)) { std::printf("  FAIL: timing: schedule\n"); g_failed++; return; }
        sleep_ms(4);
        const double t0 = now_ms();
        vkgl::release_to_host(s.tex, v);
        if (!vkgl::timeline_reached(v + n, 5000)) { std::printf("  FAIL: timing: no signal\n"); g_failed++; return; }
        if (i >= 5) ms.push_back(now_ms() - t0);
    }
    std::sort(ms.begin(), ms.end());
    std::printf("  GPU %dx%d, %d output(s): median %.3f ms, 90%% %.3f ms per real frame\n", w, h, n, ms[ms.size() / 2], ms[ms.size() * 9 / 10]);
}

// Our helpers: times that do not rise, or leave 0..1, are refused.
static void refuses_bad_times(const std::string& program, const std::string& arg, const FgGpu& gpu) {
    const std::vector<std::vector<float>> bad = {{0.5f, 0.5f}, {0.75f, 0.25f}, {-0.1f}, {1.5f}, {NAN}, {0.25f, 0.5f, 0.75f}};
    for (const auto& t : bad) {
        FgHost host; std::string err; Ctx c;
        CHECK(host.start(program, arg, gpu, &err) && c.open(host, 1280, 720, 2, &err));
        CHECK(host.schedule(nullptr, 0, 1.f / 30));
        CHECK(!host.schedule(t.data(), (int)t.size(), 1.f / 30));   // the last one: more times than outputs
    }
}

// A batch that waits for an input nobody will signal: closing the sockets still ends the host.
static void leaves_with_a_wait_pending(const std::string& program, const std::string& arg, const FgGpu& gpu) {
    for (double t = now_ms(); running(program, arg) && now_ms() - t < 5000;) sleep_ms(10);   // the hosts of earlier tests
    FgHost host; std::string err; Ctx c;
    CHECK(host.start(program, arg, gpu, &err) && c.open(host, 1280, 720, 1, &err));
    const float half = 0.5f;
    CHECK(host.schedule(&half, 1, 1.f / 30));   // waits for value 1, never signalled
    CHECK(running(program, arg) == 1);
    const double t0 = now_ms();
    host.stop();
    while (running(program, arg) && now_ms() - t0 < 5000) sleep_ms(10);
    CHECK(!running(program, arg));
    std::printf("  host gone %.0f ms after the sockets closed, with a wait pending\n", now_ms() - t0);
}

// Fewer times than outputs, changing from batch to batch (frame generation's fill mode): the host advances by the times it was
// given, not by the outputs of the context.
static void fewer_times_than_outputs(FgHost& host) {
    Ctx c;
    std::string err;
    if (!c.open(host, 1280, 720, 3, &err)) { std::printf("  FAIL: open: %s\n", err.c_str()); g_failed++; return; }
    const float t[3] = {0.25f, 0.5f, 0.75f};
    uint64_t v = 0;
    int src = 0;
    for (int n : {0, 1, 1, 0, 3, 1, 2, 1}) {
        vkgl::release_to_host((src++ & 1 ? c.b : c.a).tex, ++v);
        CHECK(host.schedule(t, n, 1.f / 30));
        v += n;
        glFinish();
        if (n && !vkgl::timeline_reached(v, 2000)) { std::printf("  FAIL: %d time(s) of 3 outputs: value %llu not reached\n", n, (unsigned long long)v); g_failed++; return; }
    }
    std::printf("  batches of 0, 1, 1, 0, 3, 1, 2, 1 times in a context of 3 outputs: every value reached\n");
}

// Three generating batches in flight at once, each with its own times (one constant buffer per output and batch): each
// gets its input signalled in turn and has to show its own times.
static void three_in_flight(FgHost& host) {
    Ctx c;
    std::string err;
    if (!c.open(host, 1280, 720, 3, &err)) { std::printf("  FAIL: open: %s\n", err.c_str()); g_failed++; return; }
    const std::vector<std::vector<float>> t = {{0.25f}, {0.5f, 0.75f}, {0.125f, 0.5f, 0.875f}};
    upload(c.a.tex, c.W, c.H, picture(c.W, c.H, kXa));
    vkgl::release_to_host(c.a.tex, 1);
    CHECK(host.schedule(nullptr, 0, 1.f / 30));
    for (const auto& times : t) CHECK(host.schedule(times.data(), (int)times.size(), 1.f / 30));
    uint64_t v = 2;   // the input of the first of the three
    for (int k = 0; k < 3; k++) {
        const vkgl::SharedImage& s = k % 2 ? c.a : c.b;
        if (k) CHECK(vkgl::acquire_from_host(s.tex, v - 1));   // given back by the batch before
        upload(s.tex, c.W, c.H, picture(c.W, c.H, kXa + 40 * (k + 1)));
        vkgl::release_to_host(s.tex, v);
        const int n = (int)t[k].size();
        glFinish();
        if (!vkgl::timeline_reached(v + n, 5000)) { std::printf("  FAIL: batch %d of 3: value %llu not reached\n", k + 1, (unsigned long long)(v + n)); g_failed++; return; }
        const std::vector<uint8_t> prev = picture(c.W, c.H, kXa + 40 * k);
        for (int i = 0; i < n; i++) {
            CHECK(vkgl::acquire_from_host(c.out[i].tex, v + 1 + i));
            check_output(c.out[i].tex, c.W, c.H, t[k][i], prev, 40 * k);
        }
        v += n + 1;
    }
}

// The host waits for a free batch (all wait for inputs nobody signals) when the game gives it up: it leaves at once.
static void leaves_while_waiting_for_a_batch(const std::string& program, const std::string& arg, const FgGpu& gpu) {
    for (double t = now_ms(); running(program, arg) && now_ms() - t < 5000;) sleep_ms(10);
    FgHost host; std::string err; Ctx c;
    CHECK(host.start(program, arg, gpu, &err) && c.open(host, 1280, 720, 1, &err));
    const float half = 0.5f;
    CHECK(host.schedule(nullptr, 0, 1.f / 30));
    for (int i = 0; i < 2; i++) CHECK(host.schedule(&half, 1, 1.f / 30));
    CHECK(!host.schedule(&half, 1, 1.f / 30));   // no free batch
    const double t0 = now_ms();
    host.stop();
    while (running(program, arg) && now_ms() - t0 < 5000) sleep_ms(10);
    CHECK(now_ms() - t0 < 500);
    std::printf("  host gone %.0f ms after the sockets closed, while it waited for a batch\n", now_ms() - t0);
}

static void real_host_midpoint() {
    std::string program, arg;
    if (!real_host(&program, &arg)) { std::printf("  SKIP real_host_midpoint: PSPRECOMP_MAKO_FG_DIR / PSPRECOMP_FG_HELPER not set\n"); g_skipped++; return; }
    std::string err;
    const int before = g_failed;   // earlier tests may have failed: only ours stop this one
    if (!vulkan_up(&err)) { std::printf("  FAIL: Vulkan: %s\n", err.c_str()); g_failed++; return; }
    FgGpu gpu{};
    CHECK(vkgl::fg_supported(&err) && vkgl::fg_gpu(&gpu));
    if (!err.empty()) std::printf("  %s\n", err.c_str());

    FgHost host;
    double t0 = now_ms();
    if (g_failed != before || !host.start(program, arg, gpu, &err)) { std::printf("  FAIL: start: %s\n", err.c_str()); g_failed++; return; }
    std::printf("  host started in %.0f ms\n", now_ms() - t0);
    {
        Ctx c;
        const float half = 0.5f;
        t0 = now_ms();
        if (g_failed != before || !c.open(host, 1280, 720, 1, &err)) { std::printf("  FAIL: open: %s\n", err.c_str()); g_failed++; return; }
        std::printf("  context opened in %.0f ms\n", now_ms() - t0);
        const int W = c.W, H = c.H;
        const std::vector<uint8_t> pa = picture(W, H, kXa), pb = picture(W, H, kXb);
        double first_ms = 0;
        if (!c.first_pair(host, &half, 1, &first_ms)) { std::printf("  FAIL: schedule\n"); g_failed++; return; }
        std::printf("  first generating schedule: %.3f ms\n", first_ms);
        if (g_failed != before) return;
        // glFinish: the validation layer retires our own signals before it learns from the wait how far the host has got; without
        // it, it later reports "signaled with value 1 which is smaller than the current value 3" for signals made long before.
        glFinish();
        CHECK(vkgl::timeline_reached(3, 5000));
        CHECK(vkgl::acquire_from_host(c.out[0].tex, 3));
        if (g_failed != before) return;
        check_output(c.out[0].tex, W, H, half, pa);

        // round trip, with the sources handed back and forth as the renderer will: input v, output v+1, next input v+2
        double total = 0, most = 0;
        constexpr int kRounds = 60;
        uint64_t v = 4;
        for (int i = 0; i < kRounds && g_failed == before; i++, v += 2) {
            const vkgl::SharedImage& s = i % 2 ? c.b : c.a;
            CHECK(vkgl::acquire_from_host(s.tex, v - 1));   // reached: the previous round waited for it
            upload(s.tex, W, H, i % 2 ? pb : pa);
            vkgl::release_to_host(s.tex, v);
            t0 = now_ms();
            CHECK(host.schedule(&half, 1, 1.f / 30));
            const double dt = now_ms() - t0;
            total += dt; most = std::max(most, dt);
            glFinish();
            CHECK(vkgl::timeline_reached(v + 1, 5000));
            CHECK(vkgl::acquire_from_host(c.out[0].tex, v + 1));
            std::vector<uint8_t> got(16 * 4);
            GLuint fbo = 0;
            glGenFramebuffers(1, &fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c.out[0].tex, 0);
            glReadPixels(0, 0, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, got.data());
            glDeleteFramebuffers(1, &fbo);
        }
        std::printf("  schedule round trip: mean %.3f ms, worst %.3f ms (%d frames)\n", total / kRounds, most, kRounds);
        CHECK(!host.lost());
    }
    check_times(host, {0.25f});
    check_times(host, {0.75f});
    check_times(host, {0.25f, 0.5f, 0.75f});
    check_times(host, {1.f / 8, 2.f / 8, 3.f / 8, 4.f / 8, 5.f / 8, 6.f / 8, 7.f / 8});
    fewer_times_than_outputs(host);
    if (std::getenv("PSPRECOMP_FG_HELPER")) three_in_flight(host);
    CHECK(!host.lost());
    if (std::getenv("PSPRECOMP_FG_TIMING"))
        for (const auto& [w, h] : {std::pair{1280, 720}, std::pair{2560, 1440}})
            for (int n : {1, 3, 7}) timing(host, w, h, n);
    host.close_context();
    if (std::getenv("PSPRECOMP_FG_TIMING")) sleep_ms(200);   // our helpers print a context's GPU times when it closes
    host.stop();
    if (std::getenv("PSPRECOMP_FG_HELPER")) {
        refuses_bad_times(program, arg, gpu);
        leaves_with_a_wait_pending(program, arg, gpu);
        leaves_while_waiting_for_a_batch(program, arg, gpu);
    }
    vkgl::destroy_timeline();
}
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1 && !std::strcmp(argv[1], "--die-with-a-host")) {
        FgHost h; std::string err;
        const bool ok = start_fake(h, "--linger", &err);
        TerminateProcess(GetCurrentProcess(), ok ? 77 : 1);   // no destructor, no stop(): as a crash
    }
    // an inheritable handle of ours that the host must not get (the fake sets it if it did)
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    const HANDLE stray = CreateEventW(&inherit, TRUE, FALSE, nullptr);
    _putenv_s("PSP_TEST_STRAY", std::to_string(reinterpret_cast<intptr_t>(stray)).c_str());
#else
    setenv("LD_PRELOAD", "/nonexistent-preload.so", 1);   // must not reach the host (the fake checks)
    const int stray = fcntl(open("/dev/null", O_RDONLY), F_DUPFD, 100);   // no O_CLOEXEC, above 3: must not reach it either
#endif
    const struct { const char* name; void (*fn)(); } tests[] = {
        {"rejects_wrong_protocol", rejects_wrong_protocol}, {"reports_loss", reports_loss},
        {"hang_is_loss", hang_is_loss}, {"late_reply_is_not_loss", late_reply_is_not_loss},
        {"late_reply_is_taken_without_waiting", late_reply_is_taken_without_waiting}, {"stop_with_reply_pending", stop_with_reply_pending},
        {"long_timeout_is_respected", long_timeout_is_respected},
        {"loss_then_stop", loss_then_stop}, {"open_carries_the_mode", open_carries_the_mode},
        {"mode_falls_back_to_balanced", mode_falls_back_to_balanced}, {"old_helper_is_refused", old_helper_is_refused}, {"no_fd_leak", no_fd_leak},
#ifdef _WIN32
        {"odd_paths_and_arguments", odd_paths_and_arguments}, {"cannot_outlive_the_game", cannot_outlive_the_game},
#else
        {"waiting_reply_is_taken", waiting_reply_is_taken}, {"start_failures", start_failures},
        {"cannot_outlive_the_game", cannot_outlive_the_game},
#endif
#ifdef TEST_FG_REAL
        {"waits_for_the_last_frame", waits_for_the_last_frame}, {"unsignalled_timeline_never_blocks", unsignalled_timeline_never_blocks}, {"real_host_midpoint", real_host_midpoint},
#endif
    };
    const bool no_vulkan = argc > 1 && !std::strcmp(argv[1], "--no-vulkan");
    for (auto& t : tests) {
        if (argc > 1 && !no_vulkan && std::strcmp(argv[1], t.name)) continue;
        if (no_vulkan && (!std::strcmp(t.name, "waits_for_the_last_frame") || !std::strcmp(t.name, "unsignalled_timeline_never_blocks") || !std::strcmp(t.name, "real_host_midpoint"))) continue;
        const int before = g_failed;
        std::printf("%s\n", t.name);
        std::fflush(stdout);
        t.fn();
        std::printf("%s %s\n", g_failed == before ? "PASS" : "FAIL", t.name);
    }
#ifdef _WIN32
    if (WaitForSingleObject(stray, 0) == WAIT_OBJECT_0) { std::printf("FAIL: a host inherited a handle it was not given\n"); g_failed++; }
    CloseHandle(stray);
#else
    close(stray);
#endif
#ifdef TEST_FG_REAL
    if (g_window) { vkgl::shutdown(); SDL_DestroyWindow(g_window); SDL_Quit(); }
#endif
    return g_failed ? 1 : g_skipped && argc > 1 ? 77 : 0;
}
