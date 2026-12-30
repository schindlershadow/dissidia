// games/dissidia/runtime/nt_creature.cpp: see nt_creature.h.
#include "nt_creature.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dissidia {

const char* nt_creature_of(uint32_t stone) {
    switch (stone) {   // 0 .. 11: called by themselves, 12 ..: by R + Circle (docs/nt-models.md)
        case 0: case 12: return "ifr";
        case 1: case 13: return "siv";
        case 2: case 14: return "ram";
        case 7: case 19: return "odi";
        case 9: case 21: return "ale";
        case 10: case 22: return "lev";
        case 11: case 23: return "bah";
        default: return "";
    }
}

NtCreature nt_creature(const std::vector<uint8_t>& f, size_t size) {
    size_t o = 4;
    bool good = f.size() >= 72 && !std::memcmp(f.data(), "NTCR", 4);
    const auto get = [&](void* to, size_t n) { if (good && o + n <= f.size()) { std::memcpy(to, f.data() + o, n); o += n; } else good = false; };
    uint32_t h[7] = {};
    NtCreature c;
    get(h, sizeof h);
    if (!good || h[0] != 1 || h[1] > size || h[1] > f.size() || !h[2] || h[2] > 1024 || !h[3] || h[3] > 4096 || h[4] > 64 || !h[5] || h[5] > 10000 || !h[6] || h[6] > 240) return {};
    c.blob = h[1]; c.bones = h[2]; c.frames = h[5]; c.rate = h[6];
    const size_t blob = size - c.blob;
    get(&c.half, 4); get(c.mid, 12); get(c.uv0, 8); get(c.uv1, 8); get(&c.up, 4); get(&c.rise, 4);
    std::vector<NtCreature::Draw> draws(h[3]);
    c.tex.resize(h[4]);
    for (auto& d : draws) {
        get(&d.tex, 2); get(&d.bones, 2); get(d.bone, 16); get(&d.vt, 4); get(&d.count, 4); get(&d.at, 4);
        const uint64_t stride = (d.bones + 1u) / 2u * 2u + 14u;
        if (!good || d.tex >= c.tex.size() || !d.bones || d.bones > 8 || d.vt != (0x322u | uint32_t(d.bones - 1u) << 14) || d.count > 65535u || d.count % 3 || d.at + stride * d.count > blob) return {};
        for (uint16_t b : d.bone) if (b >= c.bones) return {};
    }
    for (auto& t : c.tex) {
        get(&t, 16);
        const auto two = [](uint32_t v) { return v >= 8 && v <= 512 && !(v & (v - 1)); };
        if (!good || !two(t.w) || !two(t.h) || uint64_t(t.texels) + t.w * t.h > blob || uint64_t(t.clut) + 1024u > blob) return {};
    }
    c.poses.resize(size_t(c.frames) * c.bones * 7);
    get(c.poses.data(), 4 * c.poses.size());
    if (!good) return {};
    c.draws = std::move(draws);
    return c;
}

void NtCreature::pose(float t, const float place[3], float yaw, std::vector<float>& out) const {
    out.resize(12u * bones);
    const float at = std::clamp(t * float(rate), 0.f, float(frames - 1)), s = std::sin(yaw), c = std::cos(yaw);
    const size_t f0 = size_t(at), f1 = std::min<size_t>(f0 + 1, frames - 1);
    const float k = at - float(f0);
    for (uint32_t b = 0; b < bones; b++) {
        const float *p = &poses[(f0 * bones + b) * 7], *q = &poses[(f1 * bones + b) * 7];
        float v[7], n = 0.f;
        for (int i = 0; i < 7; i++) v[i] = p[i] + (q[i] - p[i]) * k;
        for (int i = 0; i < 4; i++) n += v[i] * v[i];
        n = n > 0.f ? 1.f / std::sqrt(n) : 0.f;
        const float x = v[0] * n, y = v[1] * n, z = v[2] * n, w = v[3] * n;
        const float R[4][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)}, {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
                               {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}, {0, 0, 0}};
        float* m = &out[12u * b];
        for (int r = 0; r < 4; r++) {
            float a[3];
            for (int i = 0; i < 3; i++) a[i] = r < 3 ? half * R[r][i] : mid[0] * R[0][i] + mid[1] * R[1][i] + mid[2] * R[2][i] + v[4 + i];
            m[3 * r] = a[0] * c + a[2] * s;
            m[3 * r + 1] = a[1];
            m[3 * r + 2] = a[2] * c - a[0] * s;
            if (r == 3) for (int i = 0; i < 3; i++) m[9 + i] += place[i];
        }
    }
}

void NtCreatureState::step(bool running, bool fight, float dt, float length) {
    starts = false;
    if (running && !was && !on) { waits = true; held = false; waited = 0.f; }
    was = running;
    if (!running || !fight) waits = false;
    if (on) {
        t += dt;
        if ((!running || !fight) && left <= 0.f) left = kFade;
        else if (left > 0.f && (left -= fight ? dt : std::max(dt, 1.f / 60.f)) <= 0.f) on = false;       // (a fight that is over may stand still)
        if (t >= length) on = false;
    } else if (waits) {
        waited += dt;
        held |= dt <= 0.f;
        if (dt > 0.f && (held || waited > 0.5f)) { waits = false; on = starts = true; t = left = 0.f; }      // (the hold shows a few frames late)
    }
}

float NtCreatureState::alpha(float length) const {
    if (!on) return 0.f;
    return std::clamp(std::min({t / kFade, (length - t) / kFade, left > 0.f ? left / kFade : 1.f}), 0.f, 1.f);
}

}  // namespace dissidia
