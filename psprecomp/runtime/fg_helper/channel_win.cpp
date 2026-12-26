// SPDX-License-Identifier: GPL-2.0-or-later
// channel.h on Windows: the control pipe's name is the second argument (psp_fg_host_win.cpp); a context's pipe and the images
// and timeline are handles the game has duplicated into us, their values appended to the request.
#include "channel.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>   // CommandLineToArgvW
#include <cstdio>
#include <cstring>
#include <map>

namespace {
/// The one read that is always pending on a channel.
struct Read {
    OVERLAPPED ov{};
    unsigned char buf[sizeof(FgRequest) + (4 + kFgMaxTimes) * sizeof(uint64_t)];
    bool failed = false;
    void start(HANDLE h) {
        const HANDLE event = ov.hEvent;
        ov = {};
        ov.hEvent = event;
        ResetEvent(event);
        if (!ReadFile(h, buf, sizeof buf, nullptr, &ov) && GetLastError() != ERROR_IO_PENDING) {
            failed = GetLastError() != ERROR_MORE_DATA;   // too long: the result says so
            SetEvent(event);
        }
    }
};
std::map<intptr_t, Read> g_reads;

HANDLE H(intptr_t h) { return reinterpret_cast<HANDLE>(h); }

Read& reader(intptr_t channel) {
    Read& r = g_reads[channel];
    if (!r.ov.hEvent) {
        r.ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        r.start(H(channel));
    }
    return r;
}

std::string utf8(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, 0);
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n - 1, nullptr, nullptr);
    return s;
}
}  // namespace

const VkExternalMemoryHandleTypeFlagBits kMemoryHandle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
const VkExternalSemaphoreHandleTypeFlagBits kSemaphoreHandle = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
const char* const kDeviceExtensions[2] = {"VK_KHR_external_memory_win32", "VK_KHR_external_semaphore_win32"};

bool channel_open(int, char**, std::string* arg, intptr_t* ctrl) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);   // argv of main() is not UTF-8
    if (!argv || argc != 3) return false;
    *arg = utf8(argv[1]);
    const HANDLE pipe = CreateFileW(argv[2], GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    LocalFree(argv);
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (pipe == INVALID_HANDLE_VALUE || !SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr)) return false;
    *ctrl = reinterpret_cast<intptr_t>(pipe);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);   // a crash ends us without a dialog
    return true;
}

intptr_t channel_wait(intptr_t ctrl, intptr_t ctx) {
    HANDLE w[2] = {reader(ctrl).ov.hEvent, nullptr};
    if (ctx != -1) w[1] = reader(ctx).ov.hEvent;
    return WaitForMultipleObjects(ctx != -1 ? 2 : 1, w, FALSE, INFINITE) == WAIT_OBJECT_0 + 1 ? ctx : ctrl;
}

bool channel_receive(intptr_t channel, FgRequest& q, std::vector<intptr_t>& handles, bool& whole) {
    Read& r = reader(channel);
    DWORD n = 0;
    const bool got = !r.failed && GetOverlappedResult(H(channel), &r.ov, &n, TRUE);
    if (!got && (r.failed || GetLastError() != ERROR_MORE_DATA)) return false;
    handles.clear();
    whole = got && n >= sizeof q && (n - sizeof q) % sizeof(uint64_t) == 0;
    if (whole) {
        std::memcpy(&q, r.buf, sizeof q);
        for (size_t at = sizeof q; at < n; at += sizeof(uint64_t)) {
            uint64_t v;
            std::memcpy(&v, r.buf + at, sizeof v);
            handles.push_back(static_cast<intptr_t>(v));
        }
    }
    r.start(H(channel));
    return true;
}

bool channel_hung_up(intptr_t channel) { return !PeekNamedPipe(H(channel), nullptr, 0, nullptr, nullptr, nullptr); }

void channel_send(intptr_t channel, const FgReply& r, size_t text, intptr_t) {
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD n = 0;
    // The pipe holds far more than one reply, so this does not wait for the game.
    if (WriteFile(H(channel), &r, DWORD(kFgReplyMin + text), nullptr, &ov) || GetLastError() == ERROR_IO_PENDING)
        GetOverlappedResult(H(channel), &ov, &n, TRUE);
    CloseHandle(ov.hEvent);
}

void close_handle(intptr_t h) {
    if (h == -1) return;
    if (const auto it = g_reads.find(h); it != g_reads.end()) {
        DWORD n;
        if (CancelIoEx(H(h), &it->second.ov)) GetOverlappedResult(H(h), &it->second.ov, &n, TRUE);
        CloseHandle(it->second.ov.hEvent);
        g_reads.erase(it);
    }
    CloseHandle(H(h));
}

void leave(int code) {
    std::fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), code);   // no DLL teardown: the driver must not wait for our pending batch
    for (;;) {}
}

// An NT handle stays ours after an import: closed here once Vulkan has its own reference.
bool import_memory(VkDevice dev, VkImage image, VkDeviceSize size, uint32_t type, intptr_t handle, VkDeviceMemory* out) {
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.image = image;
    VkImportMemoryWin32HandleInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};
    imp.pNext = &ded; imp.handleType = kMemoryHandle; imp.handle = H(handle);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &imp; ai.allocationSize = size; ai.memoryTypeIndex = type;
    if (vkAllocateMemory(dev, &ai, nullptr, out) != VK_SUCCESS) return false;
    CloseHandle(H(handle));
    return true;
}

bool import_sync_fd(VkDevice, VkSemaphore, intptr_t) { return false; }
bool export_sync_fd(VkDevice, VkSemaphore, intptr_t*) { return false; }
bool import_semaphore(VkDevice dev, VkSemaphore s, intptr_t handle) {
    VkImportSemaphoreWin32HandleInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
    imp.semaphore = s; imp.handleType = kSemaphoreHandle; imp.handle = H(handle);
    if (vkImportSemaphoreWin32HandleKHR(dev, &imp) != VK_SUCCESS) return false;
    CloseHandle(H(handle));
    return true;
}
