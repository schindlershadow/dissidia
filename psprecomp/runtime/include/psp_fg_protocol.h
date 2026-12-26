// Messages of the frame generation host, protocol 3 (our own helpers: 4): host byte order, one message per socket packet (Windows: per message of a
// message mode named pipe). Handles travel beside the request: SCM_RIGHTS on Linux; on Windows the client duplicates them into the
// host and appends their values to the request, one uint64_t each, in the same order.
#pragma once
#include <cstdint>
#include <string>

constexpr uint32_t kFgProtocol = 3;         // MAKO FG's mako-fg-host
// Our helpers: the same messages, and the request's flow and period are honoured (protocol 3's LSFG helper ignored flow). The
// number differs so that a helper left from an older install is refused with a message instead of ignoring Frame Gen Mode.
constexpr uint32_t kFgHelperProtocol = 4;
inline uint32_t fg_expected_protocol(const std::string& program) {
    const size_t slash = program.find_last_of("/\\");
    const size_t name = slash == std::string::npos ? 0 : slash + 1;   // (on Android ours are lib<name>.so)
    return program.find("psprecomp-fg", name) != std::string::npos ? kFgHelperProtocol : kFgProtocol;
}
enum : uint32_t { kFgHello = 1, kFgDevices = 2, kFgOpen = 4, kFgSchedule = 5, kFgReady = 6 };
constexpr int kFgMaxTimes = 32, kFgMaxDevices = 8;
// kFgOpen's encoding (the pictures are RGBA8 either way). SyncFd, our helpers on Linux and Android only, for drivers that
// cannot share a timeline semaphore: each kFgSchedule carries a sync fd that signals when the new source is written, each
// successful reply one that signals when the outputs are (no fd: already signalled). The timeline handle is not used.
enum : int32_t { kFgTimeline = 0, kFgSyncFd = 1 };

struct FgRequest {
    uint32_t op, count;
    uint64_t timeout;
    int32_t device, encoding, period;   // period: MAKO FG Mode, one real-frame pair in this many searches motion (fg_tune)
    uint32_t half, width, height;
    float flow, times[kFgMaxTimes], interval;
};
static_assert(sizeof(FgRequest) == 176, "protocol layout");

struct FgReply {          // may arrive shorter, at least kFgReplyMin bytes
    int32_t failed;
    uint32_t first, second;
    char text[4084];
};
static_assert(sizeof(FgReply) == 4096, "protocol layout");
constexpr int kFgReplyMin = 12;

struct FgDevice {         // FgReply::text of kFgDevices holds FgReply::first of these
    int32_t index;
    uint32_t vendor, id;
    char pci[32], name[256];
    uint8_t driver_uuid[16], device_uuid[16];
};
static_assert(sizeof(FgDevice) == 332 && kFgMaxDevices * sizeof(FgDevice) <= sizeof(FgReply::text), "protocol layout");

/// The client's one request and reply, per platform. 1 = done, 0 = the host said no, -1 = no answer (dead or hung).
int fg_exchange(std::intptr_t channel, const FgRequest& q, FgReply& r, int timeout_ms, std::string* err);
