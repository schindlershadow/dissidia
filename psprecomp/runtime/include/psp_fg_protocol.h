// Messages of the frame generation host, protocol 3: host byte order, one message per socket packet.
#pragma once
#include <cstdint>

constexpr uint32_t kFgProtocol = 3;
enum : uint32_t { kFgHello = 1, kFgDevices = 2, kFgOpen = 4, kFgSchedule = 5, kFgReady = 6 };
constexpr int kFgMaxTimes = 32, kFgMaxDevices = 8;

struct FgRequest {
    uint32_t op, count;
    uint64_t timeout;
    int32_t device, encoding, period;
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
