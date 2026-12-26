// The client of psp_fg_host.h on Windows: a message mode named pipe for the control channel and one per context, the images and
// the timeline as NT handles duplicated into the helper. The helper runs in a job object that ends it when the game's handle to
// the job closes, so it cannot outlive the game. No GL.
#include "psp_fg.h"
#include "psp_fg_host.h"
#include "psp_fg_install.h"
#include <SDL_filesystem.h>
#include <SDL_stdinc.h>

#if defined(PSPRECOMP_HAVE_FG) && defined(_WIN32)
#include "psp_fg_protocol.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#include <ntsecapi.h>   // RtlGenRandom
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <vector>

namespace {
constexpr int kSetupMs = 120000;   // the first start compiles the model's shaders
constexpr int kStopMs = 100;       // the game never waits longer for the helper

HANDLE H(std::intptr_t h) { return reinterpret_cast<HANDLE>(h); }
std::intptr_t I(HANDLE h) { return h && h != INVALID_HANDLE_VALUE ? reinterpret_cast<std::intptr_t>(h) : -1; }
void close_handle(std::intptr_t& h) { if (h != -1) CloseHandle(H(h)); h = -1; }

std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string last_error(const char* what) { return std::string(what) + " failed (error " + std::to_string(GetLastError()) + ")"; }

/// One argument as the C runtime splits a command line: quotes, and backslashes doubled only before a quote.
std::wstring command_arg(const std::wstring& a) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (const wchar_t c : a) {
        if (c == L'\\') { slashes++; continue; }
        out.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(2 * slashes, L'\\');
    return out + L"\"";
}

/// Access for the user the game runs as, and nobody else.
struct OwnerOnly {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, FALSE};
    OwnerOnly() {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return;
        alignas(TOKEN_USER) char buf[512];
        DWORD n = 0;
        wchar_t* sid = nullptr;
        if (GetTokenInformation(token, TokenUser, buf, sizeof buf, &n) && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf)->User.Sid, &sid)) {
            ConvertStringSecurityDescriptorToSecurityDescriptorW((L"D:P(A;;GA;;;" + std::wstring(sid) + L")").c_str(), SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr);
            LocalFree(sid);
        }
        CloseHandle(token);
    }
    ~OwnerOnly() { if (sa.lpSecurityDescriptor) LocalFree(sa.lpSecurityDescriptor); }
};

/// The one server end of a new pipe with an unguessable name: local clients of this user only.
HANDLE pipe_server(std::wstring* name) {
    unsigned char random[16];
    OwnerOnly owner;
    if (!owner.sa.lpSecurityDescriptor || !RtlGenRandom(random, sizeof random)) return INVALID_HANDLE_VALUE;
    *name = L"\\\\.\\pipe\\psprecomp-fg-";
    for (const unsigned char c : random) { *name += L"0123456789abcdef"[c >> 4]; *name += L"0123456789abcdef"[c & 15]; }
    return CreateNamedPipeW(name->c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                            1 << 16, 1 << 16, 0, &owner.sa);
}

/// The end the helper gets for a context: opened here and duplicated into it, as Linux does with one end of a socket pair.
HANDLE pipe_client(const std::wstring& name) {
    const HANDLE h = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (h == INVALID_HANDLE_VALUE || SetNamedPipeHandleState(h, &mode, nullptr, nullptr)) return h;
    CloseHandle(h);
    return INVALID_HANDLE_VALUE;
}

/// An overlapped call that was started: waits `ms` for it (or for `other`), and cancels it for good if it does not finish.
bool finish(HANDLE file, OVERLAPPED& ov, BOOL started, DWORD ms, DWORD* n, HANDLE other = nullptr) {
    if (!started && GetLastError() != ERROR_IO_PENDING) return false;
    const HANDLE w[2] = {ov.hEvent, other};
    if (WaitForMultipleObjects(other ? 2 : 1, w, FALSE, ms) != WAIT_OBJECT_0) {
        CancelIoEx(file, &ov);
        return GetOverlappedResult(file, &ov, n, TRUE);   // the buffer is ours again; done before the cancel counts
    }
    return GetOverlappedResult(file, &ov, n, FALSE);
}

/// q and the helper's handle values, then the reply. -1 = no answer; *sent says whether the request left.
int exchange(HANDLE pipe, const FgRequest& q, const uint64_t* handles, int n_handles, FgReply& r, int timeout_ms, std::string* err,
             HANDLE reply_pipe = nullptr, bool* sent = nullptr) {
    unsigned char out[sizeof q + (4 + kFgMaxTimes) * sizeof(uint64_t)];
    const DWORD size = DWORD(sizeof q + n_handles * sizeof(uint64_t));
    std::memcpy(out, &q, sizeof q);
    if (n_handles) std::memcpy(out + sizeof q, handles, n_handles * sizeof(uint64_t));
    const ULONGLONG end = GetTickCount64() + timeout_ms;
    const auto left = [&] { const ULONGLONG now = GetTickCount64(); return now < end ? DWORD(end - now) : 0; };
    const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!reply_pipe) reply_pipe = pipe;
    r = {};
    DWORD n = 0;
    OVERLAPPED ov{};
    ov.hEvent = event;
    bool ok = event && finish(pipe, ov, WriteFile(pipe, out, size, nullptr, &ov), left(), &n) && n == size;
    if (sent) *sent = ok;
    if (ok) {
        ov = {};
        ov.hEvent = event;
        ok = finish(reply_pipe, ov, ReadFile(reply_pipe, &r, sizeof r, nullptr, &ov), left(), &n) && n >= kFgReplyMin;
    }
    if (event) CloseHandle(event);
    r.text[sizeof r.text - 1] = 0;
    if (!ok) {
        if (err) *err = "the frame generation host does not answer";
        return -1;
    }
    if (!r.failed) return 1;
    if (err) *err = r.text[0] ? r.text : "the frame generation host refused the request";
    return 0;
}

/// Our environment without the Steam overlay's layers (they are meant for the game).
std::wstring environment() {
    static const wchar_t* const set[] = {L"DISABLE_VK_LAYER_VALVE_steam_overlay_1=1", L"DISABLE_VK_LAYER_VALVE_steam_fossilize_1=1"};
    std::wstring block;
    if (wchar_t* all = GetEnvironmentStringsW()) {
        for (const wchar_t* e = all; *e; e += std::wcslen(e) + 1) {
            bool drop = false;
            for (const wchar_t* s : set) drop = drop || !_wcsnicmp(e, s, std::wcschr(s, L'=') + 1 - s);
            if (!drop) block.append(e).push_back(0);
        }
        FreeEnvironmentStringsW(all);
    }
    for (const wchar_t* s : set) block.append(s).push_back(0);
    block.push_back(0);
    return block;
}

/// The helper, in `job` from its first instant: no console window, and of our handles only copies of stdout / stderr (its messages
/// reach our log).
bool spawn_helper(const std::wstring& program, std::wstring command, HANDLE job, PROCESS_INFORMATION* pi, std::string* err) {
    HANDLE std_handles[2] = {};
    DWORD n_std = 0;
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    const DWORD ids[2] = {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    HANDLE* const slots[2] = {&si.StartupInfo.hStdOutput, &si.StartupInfo.hStdError};
    for (int i = 0; i < 2; i++) {
        const HANDLE mine = GetStdHandle(ids[i]);
        HANDLE copy = nullptr;
        if (mine && mine != INVALID_HANDLE_VALUE && DuplicateHandle(GetCurrentProcess(), mine, GetCurrentProcess(), &copy, 0, TRUE, DUPLICATE_SAME_ACCESS))
            std_handles[n_std++] = *slots[i] = copy;
    }
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 2, 0, &bytes);
    std::vector<unsigned char> list(bytes);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list.data());
    bool ok = InitializeProcThreadAttributeList(si.lpAttributeList, 2, 0, &bytes);
    const bool made = ok;
    ok = ok && UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job, sizeof job, nullptr, nullptr);
    if (ok && n_std) {
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, std_handles, n_std * sizeof(HANDLE), nullptr, nullptr);
    }
    std::wstring env = environment();
    ok = ok && CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, n_std ? TRUE : FALSE,
                              CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                              env.data(), nullptr, &si.StartupInfo, pi);
    if (!ok && err) *err = last_error("starting the frame generation helper");
    if (made) DeleteProcThreadAttributeList(si.lpAttributeList);
    for (DWORD i = 0; i < n_std; i++) CloseHandle(std_handles[i]);
    return ok;
}
}  // namespace

// A schedule's reply may come long after the call that asked for it, so the read and its buffer live in FgHost.
struct FgRead {
    OVERLAPPED ov{};
    FgReply r{};
    bool in_flight = false;
    FgRead() { ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    ~FgRead() { if (ov.hEvent) CloseHandle(ov.hEvent); }
};

bool FgHost::send_schedule(const FgRequest& q, int timeout_ms) {
    const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    OVERLAPPED ov{};
    ov.hEvent = event;
    DWORD n = 0;
    // the write itself completes at once unless the helper has stopped reading; the floor keeps a spent budget from cancelling it
    const bool ok = event && finish(H(ctx_), ov, WriteFile(H(ctx_), &q, sizeof q, nullptr, &ov), DWORD(std::max(timeout_ms, 10)), &n) && n == sizeof q;
    if (event) CloseHandle(event);
    return ok;
}

int FgHost::read_reply(FgReply& r, int timeout_ms) {
    if (!read_) read_ = std::make_shared<FgRead>();
    FgRead& f = *read_;
    if (!f.in_flight) {
        const HANDLE event = f.ov.hEvent;
        if (!event) return -1;
        f.ov = {};
        f.ov.hEvent = event;
        f.r = {};
        ResetEvent(event);
        if (!ReadFile(H(ctx_), &f.r, sizeof f.r, nullptr, &f.ov) && GetLastError() != ERROR_IO_PENDING) return -1;
        f.in_flight = true;
    }
    if (WaitForSingleObject(f.ov.hEvent, DWORD(timeout_ms)) == WAIT_TIMEOUT) return 0;
    DWORD n = 0;
    f.in_flight = false;
    if (!GetOverlappedResult(H(ctx_), &f.ov, &n, FALSE) || n < kFgReplyMin) return -1;
    r = f.r;
    return 1;
}

int fg_exchange(std::intptr_t channel, const FgRequest& q, FgReply& r, int timeout_ms, std::string* err) {
    return exchange(H(channel), q, nullptr, 0, r, timeout_ms, err);
}

bool FgHost::start(const std::string& program, const std::string& model_dir, const FgGpu& gpu, std::string* err) {
    stop();
    lost_ = false; quit_ = false;
    const auto fail = [&](const std::string& why) { if (err) *err = why; stop(); return false; };
    const std::wstring exe = wide(program);
    if (!std::filesystem::path(exe).is_absolute()) return fail("cannot start " + program + ": not a full path");
    std::wstring name;
    ctrl_ = I(pipe_server(&name));
    if (ctrl_ < 0) return fail(last_error("creating the pipe"));
    job_ = I(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job_ < 0 || !SetInformationJobObject(H(job_), JobObjectExtendedLimitInformation, &limit, sizeof limit))
        return fail(last_error("creating the job object"));

    PROCESS_INFORMATION pi{};
    std::string why;
    if (!spawn_helper(exe, command_arg(exe) + L" " + command_arg(wide(model_dir)) + L" " + command_arg(name), H(job_), &pi, &why)) return fail("cannot start " + program + ": " + why);
    proc_ = I(pi.hProcess);
    CloseHandle(pi.hThread);

    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD ignored = 0;
    const BOOL now = ConnectNamedPipe(H(ctrl_), &ov);
    const bool connected = ov.hEvent && (now || GetLastError() == ERROR_PIPE_CONNECTED || finish(H(ctrl_), ov, FALSE, kSetupMs, &ignored, H(proc_)));
    if (ov.hEvent) CloseHandle(ov.hEvent);
    ULONG client = 0;
    if (!connected) return fail("the frame generation host does not answer");
    if (!GetNamedPipeClientProcessId(H(ctrl_), &client) || client != pi.dwProcessId) return fail("another program answered instead of the frame generation host");

    FgRequest q{};
    q.op = kFgHello;
    FgReply r{};
    if (exchange(H(ctrl_), q, nullptr, 0, r, kSetupMs, err) != 1) { stop(); return false; }
    if (r.first != fg_expected_protocol(program) || r.second != sizeof(FgRequest))
        return fail("the host speaks protocol " + std::to_string(r.first) + " with " + std::to_string(r.second) + " byte requests, not protocol " + std::to_string(fg_expected_protocol(program)));
    q.op = kFgDevices;
    if (exchange(H(ctrl_), q, nullptr, 0, r, kSetupMs, err) != 1) { stop(); return false; }
    device_ = -1;
    const FgDevice* d = reinterpret_cast<const FgDevice*>(r.text);
    for (uint32_t i = 0; i < std::min<uint32_t>(r.first, kFgMaxDevices); i++)
        if (!std::memcmp(d[i].driver_uuid, gpu.driver_uuid, 16) && !std::memcmp(d[i].device_uuid, gpu.device_uuid, 16)) device_ = d[i].index;
    if (device_ < 0) return fail("the host does not see the game's GPU");
    wake_ = I(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (wake_ < 0) return fail(last_error("creating an event"));
    watch_ = std::thread([this] { watch(); });
    return true;
}

bool FgHost::open(int w, int h, const FgHandle src[2], const FgHandle* out, int n_out, FgHandle timeline, std::string* err, FgTune tune) {
    std::vector<FgHandle> mine{-1, src[0], src[1], timeline};   // [0] = the context pipe
    for (int i = 0; i < n_out; i++) mine.push_back(out[i]);
    std::vector<uint64_t> theirs;
    std::intptr_t server = -1;
    bool sent = false;
    auto done = [&](bool ok) {
        for (std::intptr_t& m : mine) close_handle(m);
        if (!sent)   // the helper never heard of its copies: take them back
            for (const uint64_t t : theirs) DuplicateHandle(H(proc_), H((std::intptr_t)t), nullptr, nullptr, 0, FALSE, DUPLICATE_CLOSE_SOURCE);
        if (ok) ctx_ = server;
        else close_handle(server);
        return ok;
    };
    close_context();
    if (ctrl_ < 0 || lost_) { if (err) *err = "the frame generation host is not running"; return done(false); }
    std::wstring name;
    if (n_out >= 0 && n_out <= kFgMaxTimes && std::none_of(mine.begin() + 1, mine.end(), [](FgHandle f) { return f == -1; })) {
        server = I(pipe_server(&name));
        if (server >= 0) mine[0] = I(pipe_client(name));
    }
    for (const std::intptr_t m : mine) {
        HANDLE copy = nullptr;
        if (mine[0] < 0 || !DuplicateHandle(GetCurrentProcess(), H(m), H(proc_), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS)) break;
        theirs.push_back((uint64_t)reinterpret_cast<std::intptr_t>(copy));
    }
    if (theirs.size() != mine.size()) { if (err) *err = "cannot open a frame generation context: bad images"; return done(false); }
    close_handle(mine[0]);   // only the helper holds its end now, so its death breaks the pipe
    FgRequest q{};
    q.op = kFgOpen; q.count = (uint32_t)n_out;
    q.device = device_; q.encoding = 0 /* RGBA8 */; q.period = tune.period; q.half = 1;
    q.width = (uint32_t)w; q.height = (uint32_t)h; q.flow = tune.flow;
    FgReply r{};
    const int res = exchange(H(ctrl_), q, theirs.data(), (int)theirs.size(), r, kSetupMs, err, H(server), &sent);
    if (res < 0) set_lost();
    return done(res == 1);
}

void FgHost::set_lost() {
    lost_ = true;
    if (wake_ >= 0) SetEvent(H(wake_));
}

void FgHost::watch() {
    for (;;) {
        const HANDLE w[2] = {H(proc_), H(wake_)};
        if (WaitForMultipleObjects(2, w, FALSE, INFINITE) == WAIT_OBJECT_0) lost_ = true;
        if (lost_ || quit_) break;
    }
}

void psp_fg_engine(std::string* program, std::string* arg) {   // our helper beside the game, on the player's model files
    program->clear();
    if (char* base = SDL_GetBasePath()) { *program = std::string(base) + "psprecomp-fg-mako.exe"; SDL_free(base); }
    *arg = psp_fg_dir() + "/model";
}

FgFail psp_fg_start_fail(bool mako, bool program_there, const std::string& err) {   // our helpers, shipped with the game
    return fg_start_fail(!mako || psp_fg_installed(psp_fg_manifest()), program_there, false, err, nullptr);
}

std::string psp_fg_lsfg_program() {
    char* base = SDL_GetBasePath();
    if (!base) return "";
    const std::string program = std::string(base) + "psprecomp-fg-lsfg.exe";
    SDL_free(base);
    return program;
}

bool psp_fg_other_generator() { return false; }   // lsfg-vk and MAKO's layer are Linux projects

void FgHost::close_context() {
    if (read_ && read_->in_flight) {   // the buffer is ours again once the cancel is through
        DWORD n = 0;
        CancelIoEx(H(ctx_), &read_->ov);
        GetOverlappedResult(H(ctx_), &read_->ov, &n, TRUE);
    }
    read_.reset();
    pending_ = false;
    close_handle(ctx_);
}

void FgHost::stop() {
    if (watch_.joinable()) {
        quit_ = true;
        SetEvent(H(wake_));
        watch_.join();
    }
    close_context();
    close_handle(ctrl_);   // the helper leaves when its control pipe closes
    // One that does not (hung, or already given up on) ends with the job.
    if (proc_ >= 0 && !lost_) WaitForSingleObject(H(proc_), kStopMs);
    close_handle(job_);
    close_handle(proc_);
    close_handle(wake_);
}

#endif
