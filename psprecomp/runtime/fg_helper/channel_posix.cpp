// SPDX-License-Identifier: GPL-2.0-or-later
// channel.h on Linux: a SOCK_SEQPACKET control socket as fd 3, one more per context, handles are fds sent with SCM_RIGHTS.
#include "channel.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
constexpr int kMaxFds = 4 + kFgMaxTimes;
constexpr int kCtrl = 3;   // the client's socket
}

const VkExternalMemoryHandleTypeFlagBits kMemoryHandle = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
const VkExternalSemaphoreHandleTypeFlagBits kSemaphoreHandle = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
const char* const kDeviceExtensions[2] = {"VK_KHR_external_memory_fd", "VK_KHR_external_semaphore_fd"};

bool channel_open(int argc, char** argv, std::string* arg, intptr_t* ctrl) {
    if (argc != 2) return false;
    *arg = argv[1];
    *ctrl = kCtrl;
    // The game waits for the process it started to exit: we go on in a second one.
    setenv("DISABLE_LSFGVK", "1", 1);   // the lsfg-vk layer must not generate on top of us
    const pid_t pid = fork();
    if (pid) _exit(pid < 0 ? 1 : 0);
    return true;
}

intptr_t channel_wait(intptr_t ctrl, intptr_t ctx) {
    pollfd p[2] = {{(int)ctrl, POLLIN, 0}, {(int)ctx, POLLIN, 0}};
    while (poll(p, 2, -1) < 0) {}
    return p[0].revents ? ctrl : ctx;
}

bool channel_receive(intptr_t channel, FgRequest& q, std::vector<intptr_t>& handles, bool& whole) {
    iovec io{&q, sizeof q};
    alignas(cmsghdr) char cbuf[CMSG_SPACE(kMaxFds * sizeof(int))];
    msghdr m{};
    m.msg_iov = &io; m.msg_iovlen = 1; m.msg_control = cbuf; m.msg_controllen = sizeof cbuf;
    const ssize_t n = recvmsg((int)channel, &m, MSG_CMSG_CLOEXEC);
    if (n <= 0) return false;
    handles.clear();
    for (cmsghdr* c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c))
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
            std::vector<int> fds((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
            std::memcpy(fds.data(), CMSG_DATA(c), fds.size() * sizeof(int));
            handles.assign(fds.begin(), fds.end());
        }
    whole = n == (ssize_t)sizeof q && !(m.msg_flags & (MSG_TRUNC | MSG_CTRUNC));
    return true;
}

bool channel_hung_up(intptr_t channel) {
    pollfd p{(int)channel, POLLRDHUP, 0};
    return poll(&p, 1, 0) > 0;
}

void channel_send(intptr_t channel, const FgReply& r, size_t text, intptr_t sync_fd) {
    iovec io{const_cast<FgReply*>(&r), kFgReplyMin + text};
    msghdr m{};
    m.msg_iov = &io; m.msg_iovlen = 1;
    alignas(cmsghdr) char cbuf[CMSG_SPACE(sizeof(int))] = {};
    if (sync_fd >= 0) {
        m.msg_control = cbuf; m.msg_controllen = sizeof cbuf;
        cmsghdr* c = CMSG_FIRSTHDR(&m);
        c->cmsg_level = SOL_SOCKET; c->cmsg_type = SCM_RIGHTS; c->cmsg_len = CMSG_LEN(sizeof(int));
        const int fd = (int)sync_fd;
        std::memcpy(CMSG_DATA(c), &fd, sizeof fd);
    }
    sendmsg((int)channel, &m, MSG_NOSIGNAL);
}
bool import_sync_fd(VkDevice dev, VkSemaphore s, intptr_t fd) {
    VkImportSemaphoreFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR};
    imp.semaphore = s; imp.flags = VK_SEMAPHORE_IMPORT_TEMPORARY_BIT;
    imp.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT; imp.fd = (int)fd;
    return vkImportSemaphoreFdKHR(dev, &imp) == VK_SUCCESS;
}
bool export_sync_fd(VkDevice dev, VkSemaphore s, intptr_t* fd) {
    VkSemaphoreGetFdInfoKHR gi{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
    gi.semaphore = s; gi.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
    int out = -1;
    if (vkGetSemaphoreFdKHR(dev, &gi, &out) != VK_SUCCESS) return false;
    *fd = out;
    return true;
}
void close_handle(intptr_t h) { if (h >= 0) close((int)h); }
void leave(int code) { _exit(code); }

bool import_memory(VkDevice dev, VkImage image, VkDeviceSize size, uint32_t type, intptr_t fd, VkDeviceMemory* out) {
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.image = image;
    VkImportMemoryFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
    imp.pNext = &ded; imp.handleType = kMemoryHandle; imp.fd = (int)fd;   // Vulkan's on success
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &imp; ai.allocationSize = size; ai.memoryTypeIndex = type;
    return vkAllocateMemory(dev, &ai, nullptr, out) == VK_SUCCESS;
}

bool import_semaphore(VkDevice dev, VkSemaphore s, intptr_t fd) {
    VkImportSemaphoreFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR};
    imp.semaphore = s; imp.handleType = kSemaphoreHandle; imp.fd = (int)fd;
    return vkImportSemaphoreFdKHR(dev, &imp) == VK_SUCCESS;
}
