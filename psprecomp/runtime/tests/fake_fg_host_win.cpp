// fake_fg_host.cpp on Windows: the same protocol 3 over the named pipe the client made (argv[2]); handle values follow the
// request. argv[1] (the model dir) carries the same test flags, plus --linger (stay after the pipe closed, like a hung host).
// The arguments are read from the wide command line and checked as UTF-8, as channel_win.cpp does.
// It refuses Hello if it was given a console or inherited a handle it should not have.
#include "psp_fg_protocol.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>   // CommandLineToArgvW
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int flag(const char* args, const char* name) {
    const char* p = std::strstr(args, name);
    return p ? std::atoi(p + std::strlen(name)) : -1;
}

struct Channel { HANDLE pipe = nullptr; OVERLAPPED ov{}; unsigned char buf[1024]; bool failed = false; };

static void start_read(Channel& c) {
    const HANDLE event = c.ov.hEvent;
    c.ov = {};
    c.ov.hEvent = event;
    ResetEvent(event);
    c.failed = !ReadFile(c.pipe, c.buf, sizeof c.buf, nullptr, &c.ov) && GetLastError() != ERROR_IO_PENDING;
    if (c.failed) SetEvent(event);
}

static void reply(HANDLE pipe, int failed, uint32_t first, uint32_t second, const void* text, size_t n) {
    static FgReply r;
    r = {};
    r.failed = failed; r.first = first; r.second = second;
    if (n) std::memcpy(r.text, text, n);
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD sent = 0;
    if (WriteFile(pipe, &r, DWORD(kFgReplyMin + n), nullptr, &ov) || GetLastError() == ERROR_IO_PENDING)
        GetOverlappedResult(pipe, &ov, &sent, TRUE);
    CloseHandle(ov.hEvent);
}
static void refuse(HANDLE pipe, const char* why) { reply(pipe, 1, 0, 0, why, std::strlen(why) + 1); }

int main() {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc != 3) return 2;
    static char args[4096];
    if (!WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, args, sizeof args, nullptr, nullptr)) return 2;
    const bool bad = std::strstr(args, "--bad-protocol") != nullptr, linger = std::strstr(args, "--linger") != nullptr;
    const int die_after = flag(args, "--die-after="), hang_after = flag(args, "--hang-after=");
    const int die_on = flag(args, "--die-on="), slow_at = flag(args, "--slow-at="), slow_ms = flag(args, "--slow-ms=");
    // The test's inheritable event: setting it through the same value only works if we inherited it.
    if (const char* stray = std::getenv("PSP_TEST_STRAY")) SetEvent(reinterpret_cast<HANDLE>(static_cast<intptr_t>(std::strtoll(stray, nullptr, 10))));

    Channel chan[2];
    chan[0].pipe = CreateFileW(argv[2], GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (chan[0].pipe == INVALID_HANDLE_VALUE || !SetNamedPipeHandleState(chan[0].pipe, &mode, nullptr, nullptr)) return 1;
    for (Channel& c : chan) c.ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    start_read(chan[0]);

    int schedules = 0;
    for (;;) {
        const HANDLE w[2] = {chan[0].ov.hEvent, chan[1].ov.hEvent};
        const DWORD got = WaitForMultipleObjects(chan[1].pipe ? 2 : 1, w, FALSE, 60000);
        if (got > WAIT_OBJECT_0 + 1) return 0;   // a test that forgot us
        Channel& c = chan[got - WAIT_OBJECT_0];
        DWORD n = 0;
        if (c.failed || !GetOverlappedResult(c.pipe, &c.ov, &n, FALSE)) {
            if (&c == &chan[0]) { if (linger) Sleep(INFINITE); return 0; }
            CloseHandle(c.pipe);
            c.pipe = nullptr;
            ResetEvent(c.ov.hEvent);
            continue;
        }
        FgRequest q{};
        HANDLE handles[64];
        int nh = 0;
        if (n >= sizeof q) {
            std::memcpy(&q, c.buf, sizeof q);
            for (size_t at = sizeof q; at + 8 <= n && nh < 64; at += 8) {
                uint64_t v;
                std::memcpy(&v, c.buf + at, 8);
                handles[nh++] = reinterpret_cast<HANDLE>(static_cast<intptr_t>(v));
            }
        }
        const HANDLE pipe = c.pipe;
        start_read(c);
        if (n < sizeof q) { refuse(pipe, "bad request size"); continue; }
        if (q.op == kFgHello) {
            const char* v1 = std::getenv("DISABLE_VK_LAYER_VALVE_steam_overlay_1");
            const char* v2 = std::getenv("DISABLE_VK_LAYER_VALVE_steam_fossilize_1");
            if (!v1 || std::strcmp(v1, "1") || !v2 || std::strcmp(v2, "1")) refuse(pipe, "wrong environment");
            else if (GetConsoleWindow()) refuse(pipe, "has a console window");
            else if (!std::strncmp(args, "--echo ", 7) && std::strcmp(args, "--echo a \"b\" \xc3\xbc\xc3\xb1 \xe3\x83\x95\xe3\x82\xa9 c\\\\ d\\")) refuse(pipe, "the argument arrived changed");
            else reply(pipe, 0, bad ? 2 : kFgProtocol, sizeof(FgRequest), nullptr, 0);
        } else if (q.op == kFgDevices) {
            FgDevice d[2] = {};
            for (int i = 0; i < 2; i++) { d[i].index = i; std::memset(d[i].driver_uuid, 0x11, 16); std::memset(d[i].device_uuid, 0x22, 16); }
            d[0].device_uuid[15] = 0;   // another GPU: index 1 is the test's
            reply(pipe, 0, 2, 0, d, sizeof d);
        } else if (q.op == kFgOpen) {
            bool ok = nh == int(4 + q.count) && q.device == 1 && q.encoding == 0 && q.half == 1 &&
                       ((q.period == 2 && q.flow == 0.8f) || (q.period == 3 && q.flow == 0.6f));   // Frame Gen Mode: Balanced, Performance
            const bool balanced = q.period == 2;
            if (!balanced && std::strstr(args, "--die-on-mode")) return 0;
            DWORD info;
            for (int i = 0; i < nh; i++) ok = ok && GetHandleInformation(handles[i], &info);   // every value is a handle of ours
            if (chan[1].pipe) { CancelIo(chan[1].pipe); CloseHandle(chan[1].pipe); }
            chan[1].pipe = nh ? handles[0] : nullptr;
            for (int i = 1; i < nh; i++) CloseHandle(handles[i]);
            if (!chan[1].pipe) continue;
            start_read(chan[1]);
            if (!ok || q.width == 0 || (!balanced && std::strstr(args, "--refuse-mode"))) refuse(chan[1].pipe, ok ? "bad size" : "bad open request");
            else reply(chan[1].pipe, 0, 0, 0, nullptr, 0);
        } else if (q.op == kFgSchedule) {
            if (hang_after >= 0 && schedules >= hang_after) continue;
            if (schedules == die_on) return 0;
            if (schedules == slow_at) Sleep(slow_ms);
            schedules++;
            reply(pipe, 0, 0, 0, nullptr, 0);
            if (die_after >= 0 && schedules >= die_after) return 0;
        } else refuse(pipe, "unknown op");
    }
}
