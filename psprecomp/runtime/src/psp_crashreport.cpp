// psp_crashreport.cpp - see psp_crashreport.h
#include "psp_crashreport.h"

#include <SDL.h>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include <chrono>
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#if defined(__GLIBC__)
#include <execinfo.h>
#endif
#else
#include <process.h>
#endif
#if defined(__ANDROID__)
#include "psp_android.h"
#endif

std::string psp_release_version();   // psp_ge_draw.cpp

namespace psp_crash {
namespace {

const char* kMarker = "running.marker";
Previous g_prev;
std::atomic<bool> g_tracking{false};
std::atomic<bool> g_bg{false};
std::time_t g_start = 0;
char g_crash_name[64] = {};   // crash-<start>.txt of this run (named at start: the signal handler formats as little as possible)
char g_version[64] = {};

long self_pid() {
#if defined(_WIN32)
    return long(_getpid());
#else
    return long(getpid());
#endif
}

std::string read_all(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::map<std::string, std::string> parse(const std::string& s) {
    std::map<std::string, std::string> m;
    std::istringstream is(s);
    std::string line;
    while (std::getline(is, line)) {
        const size_t eq = line.find('=');
        if (eq != std::string::npos) m[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return m;
}

// Another copy of this program still runs with that pid (two copies in one folder, or a second start while the first still shuts down).
bool other_copy_running(long pid) {
#if defined(__linux__)
    if (pid <= 0 || pid == self_pid()) return false;
    if (kill(pid_t(pid), 0) != 0 && errno != EPERM) return false;
    auto comm = [](const std::string& p) { std::string s = read_all(p); while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back(); return s; };
    const std::string theirs = comm("/proc/" + std::to_string(pid) + "/comm");
    return !theirs.empty() && theirs == comm("/proc/self/comm");   // a reused pid belongs to some other program
#else
    (void)pid;
    return false;
#endif
}

void write_marker() {
    if (!g_tracking.load()) return;
    const std::string tmp = std::string(kMarker) + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return;
        f << "pid=" << self_pid() << "\nstart=" << long(g_start) << "\nstate=" << (g_bg.load() ? "bg" : "fg")
          << "\nversion=" << g_version << "\ncrash_file=" << g_crash_name << "\n";
    }
    std::remove(kMarker);
    std::rename(tmp.c_str(), kMarker);
}

#if !defined(_WIN32)
const char* sig_name(int s) {
    switch (s) {
    case SIGSEGV: return "SIGSEGV"; case SIGABRT: return "SIGABRT"; case SIGBUS: return "SIGBUS";
    case SIGFPE: return "SIGFPE"; case SIGILL: return "SIGILL"; default: return "signal";
    }
}
// Fatal signal: leave a small crash file (signal, fault address, host backtrace on glibc), then let the default action finish the process.
// SA_RESETHAND restores the default first, so returning re-runs the fault (or the abort) and the system's own crash handling still happens.
struct sigaction g_old[NSIG];
bool g_have_old[NSIG];
void crash_handler(int sig, siginfo_t* si, void* uc) {
    char buf[512];
    const int fd = open(g_crash_name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        const int n = std::snprintf(buf, sizeof buf, "signal=%d %s\nfault_address=%p\ntime=%ld\nstart=%ld\nversion=%s\n", sig, sig_name(sig),
                                    si ? si->si_addr : nullptr, long(std::time(nullptr)), long(g_start), g_version);
        if (n > 0) (void)!write(fd, buf, size_t(n));
#if defined(__GLIBC__)
        void* bt[48];
        const int k = backtrace(bt, 48);
        (void)!write(fd, "backtrace:\n", 11);
        backtrace_symbols_fd(bt, k, fd);
#endif
        close(fd);
    }
    // The process must end here, whatever the platform does with a returning handler (Android's runtime / Berberis did not re-fault, the
    // process lived on after the crash file was written). First let the previously installed handler (Android's debuggerd, libsigchain) see the
    // signal so the system keeps its own tombstone; then default action, re-raise, and as the last resort _exit.
    if (sig > 0 && sig < NSIG && g_have_old[sig]) {
        const struct sigaction& o = g_old[sig];
        if ((o.sa_flags & SA_SIGINFO) && o.sa_sigaction) o.sa_sigaction(sig, si, uc);
        else if (!(o.sa_flags & SA_SIGINFO) && o.sa_handler && o.sa_handler != SIG_DFL && o.sa_handler != SIG_IGN) o.sa_handler(sig);
    }
    signal(sig, SIG_DFL);
    raise(sig);
    _exit(128 + sig);
}
void install_crash_handler() {
    struct sigaction sa;
    std::memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) g_have_old[s] = sigaction(s, &sa, &g_old[s]) == 0;
}
#endif

bool test_run() {
    const char* e = std::getenv("PSPRECOMP_CRASHPOPUP");
    if (e && e[0]) return e[0] == '0';
    const char* ns = std::getenv("PSPRECOMP_NO_SAVE");
    return ns && ns[0] && ns[0] != '0';   // the fast start / test harness: killed runs are normal there
}

}  // namespace

void begin() {
    g_start = std::time(nullptr);
    std::snprintf(g_crash_name, sizeof g_crash_name, "crash-%ld.txt", long(g_start));
    std::snprintf(g_version, sizeof g_version, "%s", psp_release_version().c_str());
    bool track = true;
    const std::string old = read_all(kMarker);
    if (!old.empty()) {
        const auto m = parse(old);
        auto get = [&](const char* k) { auto it = m.find(k); return it == m.end() ? std::string() : it->second; };
        const long pid = std::atol(get("pid").c_str());
        if (pid == self_pid()) {
            // the same process started itself again (exec restart): normal
        } else if (other_copy_running(pid)) {
            track = false;   // another copy owns the marker; this one stays out of it
            std::fprintf(stderr, "[CRASHREPORT] another copy (pid %ld) runs in this folder: not tracking this run\n", pid);
        } else {
            Previous p;
            p.start = std::time_t(std::atol(get("start").c_str()));
            const bool bg = get("state") == "bg";
            p.abnormal = true;
            p.reason = "no clean exit (killed, frozen or power loss)";
            p.detail = "previous_run_version=" + get("version") + "\nprevious_run_state=" + (bg ? "background" : "foreground");
            const std::string cf = get("crash_file");   // a crash file the handler wrote during that run
            if (!cf.empty()) {
                const std::string c = read_all(cf);
                if (!c.empty() || (!cf.empty() && std::ifstream(cf).good())) {   // an empty file still means the handler started (it was cut short)
                    const auto cm = parse(c);
                    auto sg = cm.find("signal");
                    p.crash_file = cf;
                    std::string sn = sg == cm.end() ? std::string("fatal signal") : sg->second;
                    if (const size_t sp = sn.find(' '); sp != std::string::npos) sn = sn.substr(sp + 1);   // "11 SIGSEGV" -> "SIGSEGV"
                    p.reason = "crash (" + sn + ")";
                    p.detail += "\ncrash_file=" + cf;
                }
            }
#if defined(__ANDROID__)
            {   // Android ends background apps by itself; only its own crash verdicts (or a kill while playing) count there
                const std::string ex = psp_android_last_exit();
                if (!ex.empty() && !p.crash_file.empty()) {
                    p.detail += "\nandroid_exit_reason(ignored, our crash file wins)=" + ex;   // a force-stop after the crash must not hide it
                } else if (!ex.empty()) {
                    std::vector<std::string> f;
                    std::istringstream is(ex);
                    std::string t;
                    while (std::getline(is, t, '|')) f.push_back(t);
                    f.resize(4);
                    const int r = std::atoi(f[0].c_str());
                    p.detail += "\nandroid_exit_reason=" + f[1] + (f[2].empty() ? std::string() : " (" + f[2] + ")");
                    const bool crash = r == 4 || r == 5 || r == 6 || r == 7;
                    const bool benign = r == 1 || r == 8 || r == 10 || r == 11 || r == 15 || r == 16;
                    if (crash) p.reason = "Android: " + f[1];
                    else if (benign) p.abnormal = false;
                    else if (bg && p.crash_file.empty()) p.abnormal = false;   // ended in the background (low memory, freezer, ...): not something the player saw
                    else if (!bg) p.reason = "ended while playing (Android: " + f[1] + ")";
                } else if (bg && p.crash_file.empty()) {
                    p.abnormal = false;
                }
            }
#endif
            std::string d = p.detail;
            for (char& c : d) if (c == '\n') c = ' ';
            std::fprintf(stderr, "[CRASHREPORT] previous run: %s: %s (%s)\n", p.abnormal ? "ended abnormally" : "not a crash", p.reason.c_str(), d.c_str());
            g_prev = p;
        }
    }
    if (track) {
        g_tracking = true;
        write_marker();
        std::atexit(mark_clean_exit);
#if !defined(_WIN32)
        install_crash_handler();
#endif
        // test switch: PSPRECOMP_TEST_CRASH=<seconds> makes this run segfault after that many seconds (=abort: SIGABRT)
        if (const char* tc = std::getenv("PSPRECOMP_TEST_CRASH"); tc && std::atoi(tc) > 0) {
            const int sec = std::atoi(tc);
            const bool ab = std::strstr(tc, "abort") != nullptr;
            std::thread([sec, ab] {
                std::this_thread::sleep_for(std::chrono::seconds(sec));
                std::fprintf(stderr, "[CRASHREPORT] PSPRECOMP_TEST_CRASH: crashing now\n");
                if (ab) std::abort();
                *static_cast<volatile int*>(nullptr) = 1;
            }).detach();
        }
    }
}

const Previous& previous() { return g_prev; }

void mark_clean_exit() {
    if (!g_tracking.exchange(false)) return;
    std::remove(kMarker);
}

void set_background(bool bg) {
    if (g_bg.exchange(bg) == bg) return;
    write_marker();
}

void install_event_watch() {
    static bool done = false;
    if (done) return;
    done = true;
    SDL_AddEventWatch([](void*, SDL_Event* ev) -> int {
        switch (ev->type) {
        case SDL_APP_WILLENTERBACKGROUND: case SDL_APP_DIDENTERBACKGROUND: set_background(true); break;
        case SDL_APP_WILLENTERFOREGROUND: case SDL_APP_DIDENTERFOREGROUND: set_background(false); break;
        default: break;
        }
        return 1;
    }, nullptr);
}

bool popup_wanted() { return g_prev.abnormal && !test_run(); }

}  // namespace psp_crash
