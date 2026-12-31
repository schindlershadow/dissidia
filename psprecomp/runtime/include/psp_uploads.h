#pragma once
// Where a picture in video memory was copied from. The game keeps the pictures of its effects in main memory and copies them, as they are needed, to a
// few places in video memory. With many pictures one place holds another picture from frame to frame, and one picture lies in another place: it is the
// source that tells a draw of this frame from the same one of the frame before (ip_key, psp_ge_draw.cpp).

#include <cstdint>
#include <unordered_map>

class PspUploads {
    std::unordered_map<uint32_t, uint32_t> from_;
    static bool vram(uint32_t a) { return (a & 0x07E00000u) == 0x04000000u; }
public:
    /// The GE copied a picture from `src` to `dst`.
    void note(uint32_t dst, uint32_t src) { if (vram(dst)) from_[dst & 0x1FFFFFu] = src; }
    /// What tells the picture at `addr` from others: its source; its address, if it was not copied there.
    uint32_t of(uint32_t addr) const {
        if (!vram(addr)) return addr;
        const auto it = from_.find(addr & 0x1FFFFFu);
        return it == from_.end() ? addr : it->second;
    }
};
inline PspUploads g_psp_uploads;
