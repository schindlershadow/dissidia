// The console's reverb: the PlayStation sound chip's (the PSP's sound library kept it, with the same presets), run at half
// the output rate. Formula, presets and the resampling filter: https://psx-spx.consoledev.net/soundprocessingunitspu/
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

class PspReverb {
public:
    /// __sceSasRevType: -1 off, 0 room, 1-3 studio, 4 hall, 5 space, 6 echo, 7 delay, 8 pipe. A new type starts silent.
    void set_type(int type) {
        if (type < 0 || type >= int(sizeof kPreset / sizeof *kPreset)) type = -1;
        if (type == type_) return;
        type_ = type;
        pos_ = 0; phase_ = 0;
        std::fill(std::begin(in_), std::end(in_), Tap{});
        std::fill(std::begin(up_), std::end(up_), Tap{});
        buf_.assign(type < 0 ? 0 : size_t(kPreset[type].bytes) / 2, 0);
    }
    /// 44.1 kHz in and out, 16-bit range; the output is the reverb alone.
    void process(const int32_t* in_l, const int32_t* in_r, int32_t* out_l, int32_t* out_r, int frames) {
        for (int i = 0; i < frames; i++) {
            if (type_ < 0) { out_l[i] = out_r[i] = 0; continue; }
            push(in_, {sat(in_l[i]), sat(in_r[i])});
            Tap wet{};
            if (phase_ ^= 1) wet = step(filter(in_));
            push(up_, wet);
            const Tap o = filter(up_);   // every other sample is 0: twice the level
            out_l[i] = o.l * 2; out_r[i] = o.r * 2;
        }
    }

private:
    struct Tap { int32_t l = 0, r = 0; };
    struct Preset { int bytes; uint16_t reg[32]; };
    // Register order of the document: dAPF1 dAPF2 vIIR vCOMB1..4 vWALL vAPF1 vAPF2, then the buffer offsets in units of 8 bytes.
    static constexpr Preset kPreset[9] = {
    {0x26c0, {0x007d, 0x005b, 0x6d80, 0x54b8, 0xbed0, 0x0000, 0x0000, 0xba80, 0x5800, 0x5300, 0x04d6, 0x0333, 0x03f0, 0x0227, 0x0374, 0x01ef,
      0x0334, 0x01b5, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x01b4, 0x0136, 0x00b8, 0x005c, 0x8000, 0x8000}},   // Room
    {0x1f40, {0x0033, 0x0025, 0x70f0, 0x4fa8, 0xbce0, 0x4410, 0xc0f0, 0x9c00, 0x5280, 0x4ec0, 0x03e4, 0x031b, 0x03a4, 0x02af, 0x0372, 0x0266,
      0x031c, 0x025d, 0x025c, 0x018e, 0x022f, 0x0135, 0x01d2, 0x00b7, 0x018f, 0x00b5, 0x00b4, 0x0080, 0x004c, 0x0026, 0x8000, 0x8000}},   // Studio Small
    {0x4840, {0x00b1, 0x007f, 0x70f0, 0x4fa8, 0xbce0, 0x4510, 0xbef0, 0xb4c0, 0x5280, 0x4ec0, 0x0904, 0x076b, 0x0824, 0x065f, 0x07a2, 0x0616,
      0x076c, 0x05ed, 0x05ec, 0x042e, 0x050f, 0x0305, 0x0462, 0x02b7, 0x042f, 0x0265, 0x0264, 0x01b2, 0x0100, 0x0080, 0x8000, 0x8000}},   // Studio Medium
    {0x6fe0, {0x00e3, 0x00a9, 0x6f60, 0x4fa8, 0xbce0, 0x4510, 0xbef0, 0xa680, 0x5680, 0x52c0, 0x0dfb, 0x0b58, 0x0d09, 0x0a3c, 0x0bd9, 0x0973,
      0x0b59, 0x08da, 0x08d9, 0x05e9, 0x07ec, 0x04b0, 0x06ef, 0x03d2, 0x05ea, 0x031d, 0x031c, 0x0238, 0x0154, 0x00aa, 0x8000, 0x8000}},   // Studio Large
    {0xade0, {0x01a5, 0x0139, 0x6000, 0x5000, 0x4c00, 0xb800, 0xbc00, 0xc000, 0x6000, 0x5c00, 0x15ba, 0x11bb, 0x14c2, 0x10bd, 0x11bc, 0x0dc1,
      0x11c0, 0x0dc3, 0x0dc0, 0x09c1, 0x0bc4, 0x07c1, 0x0a00, 0x06cd, 0x09c2, 0x05c1, 0x05c0, 0x041a, 0x0274, 0x013a, 0x8000, 0x8000}},   // Hall
    {0xf6c0, {0x033d, 0x0231, 0x7e00, 0x5000, 0xb400, 0xb000, 0x4c00, 0xb000, 0x6000, 0x5400, 0x1ed6, 0x1a31, 0x1d14, 0x183b, 0x1bc2, 0x16b2,
      0x1a32, 0x15ef, 0x15ee, 0x1055, 0x1334, 0x0f2d, 0x11f6, 0x0c5d, 0x1056, 0x0ae1, 0x0ae0, 0x07a2, 0x0464, 0x0232, 0x8000, 0x8000}},   // Space Echo
    {0x18040, {0x0001, 0x0001, 0x7fff, 0x7fff, 0x0000, 0x0000, 0x0000, 0x8100, 0x0000, 0x0000, 0x1fff, 0x0fff, 0x1005, 0x0005, 0x0000, 0x0000,
      0x1005, 0x0005, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x1004, 0x1002, 0x0004, 0x0002, 0x8000, 0x8000}},   // Chaos Echo
    {0x18040, {0x0001, 0x0001, 0x7fff, 0x7fff, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x1fff, 0x0fff, 0x1005, 0x0005, 0x0000, 0x0000,
      0x1005, 0x0005, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x1004, 0x1002, 0x0004, 0x0002, 0x8000, 0x8000}},   // Delay
    {0x3c00, {0x0017, 0x0013, 0x70f0, 0x4fa8, 0xbce0, 0x4510, 0xbef0, 0x8500, 0x5f80, 0x54c0, 0x0371, 0x02af, 0x02e5, 0x01df, 0x02b0, 0x01d7,
      0x0358, 0x026a, 0x01d6, 0x011e, 0x012d, 0x00b1, 0x011f, 0x0059, 0x01a0, 0x00e3, 0x0058, 0x0040, 0x0028, 0x0014, 0x8000, 0x8000}},   // Half Echo
    };
    static constexpr int kFir[39] = {-1, 0, 2, 0, -10, 0, 35, 0, -103, 0, 266, 0, -616, 0, 1332, 0, -2960, 0, 10246, 16384,
                                     10246, 0, -2960, 0, 1332, 0, -616, 0, 266, 0, -103, 0, 35, 0, -10, 0, 2, 0, -1};
    static int32_t sat(int64_t v) { return int32_t(std::clamp<int64_t>(v, -32768, 32767)); }
    static void push(Tap (&h)[39], Tap v) { std::copy(h + 1, h + 39, h); h[38] = v; }
    static Tap filter(const Tap (&h)[39]) {
        int64_t l = 0, r = 0;
        for (int i = 0; i < 39; i++) { l += int64_t(h[i].l) * kFir[i]; r += int64_t(h[i].r) * kFir[i]; }
        return {sat(l >> 15), sat(r >> 15)};
    }
    int vol(int i) const { return int16_t(kPreset[type_].reg[i]); }
    size_t at(int reg, int back) const {   // `back` samples before the offset in register `reg`
        const size_t n = buf_.size();
        return (pos_ + size_t(kPreset[type_].reg[reg]) * 4 + n * 2 - size_t(back)) % n;
    }
    int32_t rd(int reg, int back = 0) const { return buf_[at(reg, back)]; }
    static int64_t mul(int64_t a, int v) { return (a * v) >> 15; }

    int32_t side(int in, int m, int d) {   // a reflection from the same or the other side's wall
        const int32_t old = rd(m, 1);
        const int32_t v = sat(mul(in + mul(rd(d), vol(7)) - old, vol(2)) + old);
        buf_[at(m, 0)] = int16_t(v);
        return v;
    }
    int32_t allpass(int32_t x, int m, int d, int v) {
        const int back = kPreset[type_].reg[d] * 4;
        const int32_t old = rd(m, back), in = sat(x - mul(old, vol(v)));
        buf_[at(m, 0)] = int16_t(in);
        return sat(mul(in, vol(v)) + old);
    }
    Tap step(Tap in) {
        in = {sat(mul(in.l, vol(30))), sat(mul(in.r, vol(31)))};
        side(in.l, 10, 16); side(in.r, 11, 17);
        side(in.l, 18, 25); side(in.r, 19, 24);
        auto comb = [&](int s) { return sat(mul(rd(12 + s), vol(3)) + mul(rd(14 + s), vol(4)) + mul(rd(20 + s), vol(5)) + mul(rd(22 + s), vol(6))); };
        Tap o{comb(0), comb(1)};
        o = {allpass(o.l, 26, 0, 8), allpass(o.r, 27, 0, 8)};
        o = {allpass(o.l, 28, 1, 9), allpass(o.r, 29, 1, 9)};
        pos_ = (pos_ + 1) % buf_.size();
        return o;
    }

    int type_ = -1, phase_ = 0;
    size_t pos_ = 0;
    std::vector<int16_t> buf_;
    Tap in_[39], up_[39];
};
