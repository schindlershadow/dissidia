// SPDX-License-Identifier: GPL-2.0-or-later
// What differs between Linux and Windows in the helper programs: the connection to the game and the handles it sends.
// channel_posix.cpp, channel_win.cpp. A channel or a received handle is a FgHandle-like intptr_t; -1 = none.
#pragma once
#include <volk.h>
#include "psp_fg_protocol.h"

#include <string>
#include <vector>

extern const VkExternalMemoryHandleTypeFlagBits kMemoryHandle;
extern const VkExternalSemaphoreHandleTypeFlagBits kSemaphoreHandle;
extern const char* const kDeviceExtensions[2];

/// Reads the arguments and connects the control channel. `arg` is the model folder or Lossless.dll, UTF-8. False: bad usage.
bool channel_open(int argc, char** argv, std::string* arg, intptr_t* ctrl);
/// Waits for a request on either channel (ctx may be -1). Returns the one that has something.
intptr_t channel_wait(intptr_t ctrl, intptr_t ctx);
/// One request and the handles that came with it (ours to close). False: the other side is gone.
bool channel_receive(intptr_t channel, FgRequest& q, std::vector<intptr_t>& handles, bool& whole);
/// Whether the game's end is closed: then nothing of ours matters any more.
bool channel_hung_up(intptr_t channel);
void channel_send(intptr_t channel, const FgReply& r, size_t text, intptr_t sync_fd = -1);   // sync_fd: Linux only, stays ours
void close_handle(intptr_t h);   // a channel, or a handle that was not imported
/// Leaves at once, destroying nothing: a submitted batch may wait for a value that will never come.
[[noreturn]] void leave(int code);
/// Imports `handle` as the memory of `image` / into `semaphore`. The handle is used up on success.
bool import_memory(VkDevice dev, VkImage image, VkDeviceSize size, uint32_t type, intptr_t handle, VkDeviceMemory* out);
bool import_semaphore(VkDevice dev, VkSemaphore semaphore, intptr_t handle);
/// Sync-fd mode (kFgSyncFd; Linux only): import `fd` (-1: signalled) into a binary semaphore for one wait; the fd of a
/// binary semaphore with a pending signal (false: not possible).
bool import_sync_fd(VkDevice dev, VkSemaphore semaphore, intptr_t fd);
bool export_sync_fd(VkDevice dev, VkSemaphore semaphore, intptr_t* fd);
