// The client of psp_fg_host.h; what differs on Windows is in psp_fg_host_win.cpp. Linux: a SOCK_SEQPACKET control socket as the host's fd 3, one more per context, fds passed with
// SCM_RIGHTS. Written from the protocol 3 message layout (psp_fg_protocol.h).
#include "psp_fg.h"
#include "psp_fg_host.h"
#include "psp_fg_install.h"

#ifdef PSPRECOMP_HAVE_FG
#include "psp_fg_protocol.h"
#include <cstdio>
#include <cstring>

bool FgHost::schedule(const float* t, int n, float interval_s, int timeout_ms) {
    if (lost_ || pending_ || ctx_ < 0 || n < 0 || n > kFgMaxTimes) return false;
    FgRequest q{};
    q.op = kFgSchedule; q.count = (uint32_t)n; q.interval = interval_s;
    if (n) std::memcpy(q.times, t, n * sizeof(float));
    asked_ = std::chrono::steady_clock::now();
    if (!send_schedule(q, timeout_ms)) {
        std::fprintf(stderr, "[FG] cannot send to the frame generation host\n");
        set_lost();
        return false;
    }
    pending_ = true;
    return collect(timeout_ms);
}

bool FgHost::collect(int timeout_ms) {
    if (!pending_) return !lost_;
    if (lost_) return false;
    FgReply r{};
    const int got = read_reply(r, timeout_ms);
    if (got == 0 && std::chrono::steady_clock::now() - asked_ < std::chrono::seconds(2)) return false;
    if (got == 1 && !r.failed) { pending_ = false; return true; }
    r.text[sizeof r.text - 1] = 0;
    std::fprintf(stderr, "[FG] %s\n", got == 1 ? (r.text[0] ? r.text : "the frame generation host refused the request")
                                               : got == 0 ? "the frame generation host did not answer for 2 s" : "the frame generation host does not answer");
    set_lost();   // the timeline values are out of step now, whatever the reason
    return false;
}

#ifndef _WIN32
#include "vk/vkgl.h"
#include <SDL_filesystem.h>
#include <SDL_stdinc.h>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <poll.h>
#include <spawn.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <dlfcn.h>
#endif
#ifdef __GLIBC__
#include <gnu/libc-version.h>
#endif
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
constexpr int kSetupMs = 120000;   // the first start compiles the model's shaders

bool send_request(int fd, const FgRequest& q, const int* fds = nullptr, int nfds = 0) {
    iovec io{const_cast<FgRequest*>(&q), sizeof q};
    msghdr m{};
    m.msg_iov = &io; m.msg_iovlen = 1;
    alignas(cmsghdr) char cbuf[CMSG_SPACE((4 + kFgMaxTimes) * sizeof(int))] = {};
    if (nfds) {
        m.msg_control = cbuf; m.msg_controllen = CMSG_SPACE(nfds * sizeof(int));
        cmsghdr* c = CMSG_FIRSTHDR(&m);
        c->cmsg_level = SOL_SOCKET; c->cmsg_type = SCM_RIGHTS; c->cmsg_len = CMSG_LEN(nfds * sizeof(int));
        std::memcpy(CMSG_DATA(c), fds, nfds * sizeof(int));
    }
    ssize_t n;
    do n = sendmsg(fd, &m, MSG_NOSIGNAL | MSG_DONTWAIT); while (n < 0 && errno == EINTR);
    return n == (ssize_t)sizeof q;
}

/// 1 = a reply, 0 = none within timeout_ms, -1 = the socket broke. *got: the fd that came with it (sync-fd mode), else -1.
int recv_reply(int fd, FgReply& r, int timeout_ms, int* got = nullptr) {
    using clock = std::chrono::steady_clock;
    const auto end = clock::now() + std::chrono::milliseconds(timeout_ms);
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - clock::now()).count();
        pollfd p{fd, POLLIN, 0};
        const int k = poll(&p, 1, left > 0 ? (int)left : 0);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return k ? -1 : 0;
        r = {};
        iovec io{&r, sizeof r};
        alignas(cmsghdr) char cbuf[CMSG_SPACE(sizeof(int))];
        msghdr m{};
        m.msg_iov = &io; m.msg_iovlen = 1; m.msg_control = cbuf; m.msg_controllen = sizeof cbuf;
        const ssize_t n = recvmsg(fd, &m, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        int passed = -1;
        if (n >= 0)
            if (cmsghdr* c = CMSG_FIRSTHDR(&m); c && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS && c->cmsg_len >= CMSG_LEN(sizeof passed))
                std::memcpy(&passed, CMSG_DATA(c), sizeof passed);
        if (got) *got = passed;
        else if (passed >= 0) close(passed);
        r.text[sizeof r.text - 1] = 0;
        return n >= kFgReplyMin ? 1 : -1;
    }
}

/// Sends q and waits for the reply. 1 = done, 0 = the host said no, -1 = no answer (dead or hung).
int exchange(int fd, const FgRequest& q, FgReply& r, int timeout_ms, std::string* err, const int* fds = nullptr, int nfds = 0, int reply_fd = -1) {
    const bool sent = send_request(fd, q, fds, nfds);
    // reply_fd: fds[0] is its peer, now the host's alone (ours closed), so that a host that dies is seen at once and not after the timeout
    if (reply_fd >= 0) close(fds[0]);
    if (!sent || recv_reply(reply_fd < 0 ? fd : reply_fd, r, timeout_ms) != 1) {
        if (err) *err = "the frame generation host does not answer";
        return -1;
    }
    if (!r.failed) return 1;
    if (err) *err = r.text[0] ? r.text : "the frame generation host refused the request";
    return 0;
}

void close_fd(std::intptr_t& fd) { if (fd >= 0) close((int)fd); fd = -1; }

/// posix_spawn with `child_fd` as fd 3 and nothing above it (not every socket of the game is CLOEXEC), without LD_PRELOAD and the Steam overlay layers (they are meant for the game).
/// `group`: the process group it joins, 0 = a new one of its own.
pid_t spawn(char* const argv[], int child_fd, pid_t group, std::string* err) {
    static const char* const set[] = {"DISABLE_VK_LAYER_VALVE_steam_overlay_1=1", "DISABLE_VK_LAYER_VALVE_steam_fossilize_1=1"};
    std::vector<char*> env;
    for (char** e = environ; *e; e++) {
        bool drop = !std::strncmp(*e, "LD_PRELOAD=", 11);
        for (const char* s : set) drop = drop || !std::strncmp(*e, s, std::strchr(s, '=') + 1 - s);
        if (!drop) env.push_back(*e);
    }
    for (const char* s : set) env.push_back(const_cast<char*>(s));
    env.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, child_fd, 3);
    // Releases target glibc 2.28: no addclosefrom_np (2.34). A close of an fd that is gone by then is ignored by posix_spawn.
    // shortcut: an fd another thread opens between this list and the spawn still gets through; use closefrom once glibc allows.
    if (DIR* d = opendir("/proc/self/fd")) {
        while (dirent* e = readdir(d)) if (const int fd = std::atoi(e->d_name); fd > 3) posix_spawn_file_actions_addclose(&fa, fd);
        closedir(d);
    }
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&at, group);
    pid_t pid = -1;
    const int rc = posix_spawn(&pid, argv[0], &fa, &at, argv, env.data());
    posix_spawnattr_destroy(&at);
    posix_spawn_file_actions_destroy(&fa);
    if (rc) { if (err) *err = std::string("cannot start ") + argv[0] + ": " + std::strerror(rc); return -1; }
    return pid;
}

#ifdef __ANDROID__
constexpr const char* kShell = "/system/bin/sh";
// Our helpers are in the app's library folder, beside libmain.so: Android runs no program from anywhere else.
const char helper_folder_marker = 0;   // an address inside libmain.so
std::string helper(const char* name) {
    Dl_info di;
    if (!dladdr(reinterpret_cast<const void*>(&helper_folder_marker), &di) || !di.dli_fname) return "";
    const std::string self = di.dli_fname;
    return self.substr(0, self.find_last_of('/') + 1) + "lib" + name + ".so";
}
#else
constexpr const char* kShell = "/bin/sh";
#endif

// A host hung in the driver never reads the closed socket and keeps its video memory. A shell in the host's group waits for
// the end of its pipe (stop(), or the game gone in any way: quit, crash, Ctrl+C) and then kills that group, itself included.
// Its membership keeps the group's number from being reused, so `kill 0` can only ever reach what we started.
// Returns the pipe's end to close, or -1.
int spawn_killer(pid_t group) {
    int p[2];
    if (pipe2(p, O_CLOEXEC)) return -1;
    char* argv[] = {const_cast<char*>(kShell), const_cast<char*>("-c"), const_cast<char*>("read x <&3; sleep 1; kill -9 0"), nullptr};
    std::string err;
    const pid_t pid = spawn(argv, p[0], group, &err);
    close(p[0]);
    if (pid < 0) { std::fprintf(stderr, "[FG] no watch over the host: %s\n", err.c_str()); close(p[1]); return -1; }
    std::thread([pid] { while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {} }).detach();
    return p[1];
}
}  // namespace

int fg_exchange(std::intptr_t channel, const FgRequest& q, FgReply& r, int timeout_ms, std::string* err) {
    return exchange((int)channel, q, r, timeout_ms, err);
}

bool FgHost::send_schedule(const FgRequest& q, int) {
    int fd = -1;
    uint64_t released = 0;
    if (vkgl::sync_fd()) vkgl::take_release(&fd, &released);
    owed_ = q.count ? released + q.count : 0;
    const bool sent = send_request((int)ctx_, q, &fd, fd >= 0 ? 1 : 0);
    if (fd >= 0) close(fd);
    return sent;
}
int FgHost::read_reply(FgReply& r, int timeout_ms) {
    int fd = -1;
    const int got = recv_reply((int)ctx_, r, timeout_ms, &fd);
    if (got == 1 && !r.failed && vkgl::sync_fd()) vkgl::host_batch(fd, owed_);
    else if (fd >= 0) close(fd);
    return got;
}

bool FgHost::start(const std::string& program, const std::string& model_dir, const FgGpu& gpu, std::string* err) {
    stop();
    lost_ = false; quit_ = false;
    int sp[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sp)) { if (err) *err = std::strerror(errno); return false; }
    ctrl_ = sp[0];
    char* argv[] = {const_cast<char*>(program.c_str()), const_cast<char*>(model_dir.c_str()), nullptr};
    const pid_t pid = spawn(argv, sp[1], 0, err);
    close(sp[1]);
    if (pid < 0) { stop(); return false; }
    job_ = spawn_killer(pid);   // before the first process is reaped: it still holds the group

    FgRequest q{};
    q.op = kFgHello;
    FgReply r{};
    bool ok = exchange((int)ctrl_, q, r, kSetupMs, err) == 1;
    // The first process exits at once (the host runs on in another one): reap it. One that neither answered nor left is killed.
    if (!ok && waitpid(pid, nullptr, WNOHANG) == 0) kill(pid, SIGKILL);
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
    if (ok && (r.first != fg_expected_protocol(program) || r.second != sizeof(FgRequest))) {
        if (err) *err = "the host speaks protocol " + std::to_string(r.first) + " with " + std::to_string(r.second) + " byte requests, not protocol " + std::to_string(fg_expected_protocol(program));
        ok = false;
    }
    q.op = kFgDevices;
    if (ok && exchange((int)ctrl_, q, r, kSetupMs, err) == 1) {
        device_ = -1;
        const FgDevice* d = reinterpret_cast<const FgDevice*>(r.text);
        for (uint32_t i = 0; i < std::min<uint32_t>(r.first, kFgMaxDevices); i++)
            if (!std::memcmp(d[i].driver_uuid, gpu.driver_uuid, 16) && !std::memcmp(d[i].device_uuid, gpu.device_uuid, 16)) device_ = d[i].index;
        if (device_ < 0) { if (err) *err = "the host does not see the game's GPU"; ok = false; }
    } else ok = false;
    if (ok) { wake_ = eventfd(0, EFD_CLOEXEC); ok = wake_ >= 0; if (!ok && err) *err = std::strerror(errno); }
    if (!ok) { stop(); return false; }
    watch_ = std::thread([this] { watch(); });
    return true;
}

bool FgHost::open(int w, int h, const FgHandle src[2], const FgHandle* out, int n_out, FgHandle timeline, std::string* err, FgTune tune) {
    std::vector<int> fds{-1, (int)src[0], (int)src[1], (int)timeline};   // [0] = the context socket
    for (int i = 0; i < n_out; i++) fds.push_back((int)out[i]);
    auto done = [&](bool ok) { for (size_t i = 1; i < fds.size(); i++) if (fds[i] >= 0) close(fds[i]); return ok; };
    close_context();
    if (ctrl_ < 0 || lost_) { if (err) *err = "the frame generation host is not running"; return done(false); }
    int sp[2];
    if (n_out < 0 || n_out > kFgMaxTimes || std::any_of(fds.begin() + 1, fds.end(), [](int f) { return f < 0; })
        || socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sp)) {
        if (err) *err = "cannot open a frame generation context: bad images";
        return done(false);
    }
    fds[0] = sp[1];
    FgRequest q{};
    q.op = kFgOpen; q.count = (uint32_t)n_out;
    q.device = device_; q.encoding = vkgl::sync_fd() ? kFgSyncFd : kFgTimeline; q.period = tune.period; q.half = 1;
    q.width = (uint32_t)w; q.height = (uint32_t)h; q.flow = tune.flow;
    FgReply r{};
    const int res = exchange((int)ctrl_, q, r, kSetupMs, err, fds.data(), (int)fds.size(), sp[0]);   // closes sp[1]
    if (res == 1) ctx_ = sp[0];
    else { close(sp[0]); if (res < 0) set_lost(); }
    return done(res == 1);
}

void FgHost::set_lost() {
    lost_ = true;
    const uint64_t one = 1;
    if (wake_ >= 0 && write((int)wake_, &one, sizeof one) < 0) {}
}

// The host is not our child (it left the process we started), so its death shows as the control socket hanging up.
void FgHost::watch() {
    for (;;) {
        pollfd p[2] = {{(int)ctrl_, POLLRDHUP, 0}, {(int)wake_, POLLIN, 0}};
        if (poll(p, 2, -1) < 0 && errno == EINTR) continue;
        if (p[0].revents) lost_ = true;
        if (lost_ || quit_) break;
    }
}

void psp_fg_engine(std::string* program, std::string* arg) {
    const std::string dir = psp_fg_dir();
#ifdef __ANDROID__
    *program = helper("psprecomp-fg-mako");   // our helper, the model from the player's download
#else
    *program = dir + "/runtime/x64/bin/mako-fg-host";   // MAKO FG's own host, from the player's files
#endif
    *arg = dir + "/model";
}

FgFail psp_fg_start_fail(bool mako, bool program_there, const std::string& err) {
    const char* glibc = nullptr;
#ifdef __GLIBC__
    if (mako) glibc = gnu_get_libc_version();   // our helpers are built for old ones
    if (glibc && std::getenv("PSPRECOMP_FG_TEST_GLIBC")) glibc = std::getenv("PSPRECOMP_FG_TEST_GLIBC");
#endif
#ifdef __ANDROID__
    const bool downloaded = false;   // the program is in the APK
#else
    const bool downloaded = mako;
#endif
    return fg_start_fail(!mako || psp_fg_installed(psp_fg_manifest()), program_there, downloaded, err, glibc);
}

std::string psp_fg_lsfg_program() {
#ifdef __ANDROID__
    return helper("psprecomp-fg-lsfg");
#else
    char* base = SDL_GetBasePath();
    if (!base) return "";
    const std::string program = std::string(base) + "psprecomp-fg-lsfg";
    SDL_free(base);
    return program;
#endif
}

bool psp_fg_other_generator() {
    static int found = -1;
    if (found < 0) {
        if (!vkgl::active()) return false;
        found = 0;
        std::ifstream maps("/proc/self/maps");
        for (std::string line; !found && std::getline(maps, line);) {
            const size_t at = line.rfind('/');
            if (at != std::string::npos) found = psp_fg_layer_library(line.substr(at + 1));
        }
        if (found) std::fprintf(stderr, "[FG] another frame generation layer is loaded: not generating\n");
    }
    return found == 1;
}

void FgHost::close_context() { close_fd(ctx_); pending_ = false; }

void FgHost::stop() {
    if (watch_.joinable()) {
        quit_ = true;
        const uint64_t one = 1;
        if (write((int)wake_, &one, sizeof one) < 0) {}
        watch_.join();
    }
    close_context();
    close_fd(ctrl_);   // the host leaves when its control socket closes
    close_fd(wake_);
    close_fd(job_);    // and a second later its group is killed, whatever is left of it
}

#endif  // !_WIN32

#else  // no frame generation on this platform

bool FgHost::start(const std::string&, const std::string&, const FgGpu&, std::string* err) { if (err) *err = "frame generation is not built for this platform"; return false; }
bool FgHost::open(int, int, const FgHandle[2], const FgHandle*, int, FgHandle, std::string* err, FgTune) { if (err) *err = "frame generation is not built for this platform"; return false; }
bool FgHost::schedule(const float*, int, float, int) { return false; }
bool FgHost::collect(int) { return false; }
void psp_fg_engine(std::string* program, std::string* arg) { program->clear(); arg->clear(); }
std::string psp_fg_lsfg_program() { return ""; }
FgFail psp_fg_start_fail(bool, bool, const std::string&) { return FgFail::NoStart; }
bool psp_fg_other_generator() { return false; }
void FgHost::close_context() {}
void FgHost::stop() {}

#endif
