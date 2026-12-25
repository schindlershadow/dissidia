// Stand-in for mako-fg-host in test_fg_host: protocol 3 from include/psp_fg_protocol.h. Like the real one it gets the control
// socket as fd 3 and its first process exits at once. argv[1] (the model dir) carries the test flags:
// --bad-protocol, --die-after=N (exit after N schedules), --hang-after=N (no reply after N schedules),
// --linger (stays when its control socket closes, like a host hung in the driver), --die-on=N (exit on schedule number N, from 0, without a reply),
// --refuse-mode / --die-on-mode (refuse, or exit on, an open that is not Balanced's), --slow-at=N --slow-ms=M (reply to schedule number N after M ms).
#include "psp_fg_protocol.h"
#include <dirent.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int flag(const char* args, const char* name) {
    const char* p = std::strstr(args, name);
    return p ? std::atoi(p + std::strlen(name)) : -1;
}

static void reply(int fd, int failed, uint32_t first, uint32_t second, const void* text, size_t n) {
    static FgReply r;
    r = {};
    r.failed = failed; r.first = first; r.second = second;
    if (n) std::memcpy(r.text, text, n);
    send(fd, &r, kFgReplyMin + n, MSG_NOSIGNAL);
}
static void usleep_ms(int ms) { usleep(ms * 1000); }
static void refuse(int fd, const char* why) { reply(fd, 1, 0, 0, why, std::strlen(why) + 1); }

// The client hands over fd 3 and nothing else above it.
static bool stray_fds() {
    bool stray = false;
    if (DIR* d = opendir("/proc/self/fd")) {
        while (dirent* e = readdir(d)) { const int fd = std::atoi(e->d_name); stray = stray || (fd > 3 && fd != dirfd(d)); }
        closedir(d);
    }
    return stray;
}

int main(int argc, char** argv) {
    const char* args = argc > 1 ? argv[1] : "";
    const bool bad = std::strstr(args, "--bad-protocol") != nullptr;
    const int die_after = flag(args, "--die-after="), hang_after = flag(args, "--hang-after=");
    const int die_on = flag(args, "--die-on="), slow_at = flag(args, "--slow-at="), slow_ms = flag(args, "--slow-ms=");
    const bool stray = stray_fds();
    if (fork() != 0) _exit(0);

    int ctx = -1, schedules = 0;
    for (;;) {
        pollfd p[2] = {{3, POLLIN, 0}, {ctx, POLLIN, 0}};
        if (poll(p, 2, 60000) <= 0) return 0;   // a test that forgot us
        const int fd = p[0].revents ? 3 : ctx;
        FgRequest q{};
        iovec io{&q, sizeof q};
        alignas(cmsghdr) char cbuf[CMSG_SPACE(64 * sizeof(int))];
        msghdr m{};
        m.msg_iov = &io; m.msg_iovlen = 1; m.msg_control = cbuf; m.msg_controllen = sizeof cbuf;
        const ssize_t n = recvmsg(fd, &m, 0);
        if (n <= 0 && fd == 3 && std::strstr(args, "--linger")) { alarm(60); for (;;) pause(); }
        if (n <= 0) { if (fd == 3) return 0; close(ctx); ctx = -1; continue; }
        int fds[64], nfds = 0;
        for (cmsghdr* c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c))
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
                nfds = int((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
                std::memcpy(fds, CMSG_DATA(c), nfds * sizeof(int));
            }
        if (n != sizeof q) { refuse(fd, "bad request size"); continue; }
        if (q.op == kFgHello) {
            const char* v1 = std::getenv("DISABLE_VK_LAYER_VALVE_steam_overlay_1");
            const char* v2 = std::getenv("DISABLE_VK_LAYER_VALVE_steam_fossilize_1");
            if (std::getenv("LD_PRELOAD") || !v1 || std::strcmp(v1, "1") || !v2 || std::strcmp(v2, "1")) refuse(fd, "wrong environment");
            else if (stray) refuse(fd, "inherited file descriptors");
            else reply(fd, 0, bad ? 2 : kFgProtocol, sizeof(FgRequest), nullptr, 0);
        } else if (q.op == kFgDevices) {
            FgDevice d[2] = {};
            for (int i = 0; i < 2; i++) { d[i].index = i; std::memset(d[i].driver_uuid, 0x11, 16); std::memset(d[i].device_uuid, 0x22, 16); }
            d[0].device_uuid[15] = 0;   // another GPU: index 1 is the test's
            reply(fd, 0, 2, 0, d, sizeof d);
        } else if (q.op == kFgOpen) {
            const bool ok = nfds == int(4 + q.count) && q.device == 1 && q.encoding == 0 && q.half == 1 &&
                       ((q.period == 2 && q.flow == 0.8f) || (q.period == 3 && q.flow == 0.6f));   // Frame Gen Mode: Balanced, Performance
            const bool balanced = q.period == 2;
            if (!balanced && std::strstr(args, "--die-on-mode")) return 0;
            if (ctx >= 0) close(ctx);
            ctx = nfds ? fds[0] : -1;
            for (int i = 1; i < nfds; i++) close(fds[i]);
            if (!ok || q.width == 0 || (!balanced && std::strstr(args, "--refuse-mode"))) refuse(ctx, ok ? "bad size" : "bad open request");
            else reply(ctx, 0, 0, 0, nullptr, 0);
        } else if (q.op == kFgSchedule) {
            if (hang_after >= 0 && schedules >= hang_after) continue;
            if (schedules == die_on) return 0;
            if (schedules == slow_at) usleep_ms(slow_ms);
            schedules++;
            reply(fd, 0, 0, 0, nullptr, 0);
            if (die_after >= 0 && schedules >= die_after) return 0;
        } else refuse(fd, "unknown op");
    }
}
