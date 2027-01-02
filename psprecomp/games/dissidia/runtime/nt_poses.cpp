// games/dissidia/runtime/nt_poses.cpp: see nt_poses.h
#include "nt_poses.h"
#include "nt_affine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dissidia {
namespace {
struct Quat { float v[4]; };
Quat quat(const float m[3][3]) {   // of a turn without size
    Quat q;
    const float tr = m[0][0] + m[1][1] + m[2][2];
    if (tr > 0.f) {
        const float s = 2.f * std::sqrt(tr + 1.f);
        q = {{(m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, 0.25f * s}};
    } else {
        const int i = m[0][0] > m[1][1] ? (m[0][0] > m[2][2] ? 0 : 2) : (m[1][1] > m[2][2] ? 1 : 2), j = (i + 1) % 3, k = (i + 2) % 3;
        const float s = 2.f * std::sqrt(std::max(1e-12f, 1.f + m[i][i] - m[j][j] - m[k][k]));
        q.v[i] = 0.25f * s; q.v[j] = (m[j][i] + m[i][j]) / s; q.v[k] = (m[k][i] + m[i][k]) / s; q.v[3] = (m[k][j] - m[j][k]) / s;
    }
    return q;
}
Quat mix(const Quat& a, const Quat& b, float t) {   // the short way round; the steps are small enough for no slerp
    float d = 0.f, n = 0.f;
    for (int i = 0; i < 4; i++) d += a.v[i] * b.v[i];
    Quat o;
    for (int i = 0; i < 4; i++) { o.v[i] = a.v[i] * (1.f - t) + (d < 0.f ? -b.v[i] : b.v[i]) * t; n += o.v[i] * o.v[i]; }
    n = n > 1e-12f ? 1.f / std::sqrt(n) : 0.f;
    for (float& x : o.v) x *= n;
    return o;
}
void turn(const Quat& q, float m[3][3]) {
    const float x = q.v[0], y = q.v[1], z = q.v[2], w = q.v[3];
    const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                           {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                           {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
    std::memcpy(m, r, sizeof r);
}
bool still(const float* q) { return q[0] == 0.f && q[1] == 0.f && q[2] == 0.f && q[3] == 0.f; }   // a bone that stays where 012 has it (Kuja's orbs)
bool finite(const std::vector<float>& v) { return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); }); }
}  // namespace

NtPoses nt_poses(const std::vector<uint8_t>& d) {
    size_t at = 0;
    const auto left = [&](size_t n) { return n <= d.size() - at; };
    const auto u32 = [&] { uint32_t v; std::memcpy(&v, &d[at], 4); at += 4; return v; };
    if (d.size() < 20 || std::memcmp(d.data(), "NTPO", 4) != 0) return {};
    at = 4;
    const uint32_t version = u32(), bones = u32(), posed = u32(), clips = u32();
    if (version != 2 || !bones || bones > 300 || posed > bones || clips > 1000) return {};
    NtPoses p;
    p.parents.resize(bones); p.posed.resize(posed);
    if (!left(2 * (bones + posed) + 2)) return {};
    std::memcpy(p.parents.data(), &d[at], 2 * bones); at += 2 * bones;
    if (posed) std::memcpy(p.posed.data(), &d[at], 2 * posed);
    at += 2 * posed; at = (at + 3) & ~size_t(3);
    for (uint32_t i = 0; i < bones; i++) if (p.parents[i] >= int(i)) return {};   // (a parent comes before its bones)
    for (uint16_t b : p.posed) if (b >= bones) return {};
    for (uint32_t i = 0; i < clips; i++) {
        if (!left(12)) return {};
        NtPoses::Clip c;
        c.kind = u32(); c.frames = u32();
        const uint32_t scripts = u32();
        if (scripts > 1000 || !left(4 * size_t(scripts))) return {};
        for (uint32_t k = 0; k < scripts; k++) p.scripts[u32()] = i;
        const size_t n = size_t(c.frames) * posed * 7;
        if (!c.frames || c.frames > 10000 || !left(4 * n)) return {};
        c.data.resize(n);
        if (n) std::memcpy(c.data.data(), &d[at], 4 * n);
        at += 4 * n;
        if (!finite(c.data)) return {};
        p.clips.push_back(std::move(c));
    }
    if (left(8) && std::memcmp(&d[at], "SHOW", 4) == 0) {
        at += 4;
        const uint32_t n = u32();
        if (n > bones || !left(2 * size_t(n) + 2 * (n & 1u))) return {};
        p.shown.resize(n); if (n) std::memcpy(p.shown.data(), &d[at], 2 * n);
        at += 2 * (n + (n & 1u));
        for (uint16_t b : p.shown) if (b >= bones) return {};
    }
    if (left(4) && std::memcmp(&d[at], "PIVO", 4) == 0) {
        at += 4;
        p.pivots.resize(3 * size_t(posed));
        if (!left(4 * p.pivots.size())) return {};
        if (posed) std::memcpy(p.pivots.data(), &d[at], 4 * p.pivots.size());
        at += 4 * p.pivots.size();
        if (!finite(p.pivots)) return {};
    }
    if (at == d.size()) return p;
    if (!left(12) || std::memcmp(&d[at], "STND", 4) != 0) return {};
    at += 4;
    const uint32_t limbs = u32(), frames = u32();
    if (limbs < 2 || limbs > 100 || !frames || frames > 10000 || !left(2 * limbs + 2)) return {};
    p.limbs.resize(limbs); std::memcpy(p.limbs.data(), &d[at], 2 * limbs);
    at += 2 * limbs; at = (at + 3) & ~size_t(3);
    for (uint16_t b : p.limbs) if (b >= bones) return {};
    p.stance.resize(size_t(frames) * (limbs - 1) * 3);
    if (!left(4 * p.stance.size())) return {};
    std::memcpy(p.stance.data(), &d[at], 4 * p.stance.size());
    return finite(p.stance) ? p : NtPoses{};
}

float NtPoses::settled(const float* world, size_t stride) const {
    if (limbs.empty()) return -1.f;
    const size_t n = (limbs.size() - 1) * 3;
    std::vector<float> at(n);
    for (size_t i = 0; i < n; i++) at[i] = world[stride * limbs[i / 3 + 1] + 12 + i % 3] - world[stride * limbs[0] + 12 + i % 3];
    float best = 1e9f;
    for (size_t f = 0; f < stance.size(); f += n) {
        float d = 0.f;
        for (size_t i = 0; i < n && d < best; i++) d += (at[i] - stance[f + i]) * (at[i] - stance[f + i]);
        best = std::min(best, d);
    }
    const float t = std::clamp((0.30f - std::sqrt(best * 3.f / float(n))) / 0.24f, 0.f, 1.f);      // (m: all of it from 6 cm on, nothing from 30)
    return t * t * (3.f - 2.f * t);
}

float NtPoses::lowest(const float* world, size_t stride) const {
    float y = limbs.size() > 1 ? 1e9f : 0.f;
    for (size_t i = 1; i < limbs.size(); i++) y = std::min(y, world[stride * limbs[i] + 13]);
    return y;
}

void NtPoses::apply(const Clip& c, float frame, float weight, float* world, size_t stride) const {
    const size_t n = parents.size(), k = posed.size();
    const float t = std::clamp(frame, 0.f, float(c.frames - 1));
    const size_t f0 = size_t(t), f1 = std::min(f0 + 1, size_t(c.frames) - 1);
    std::vector<Affine> was(n), now(n);
    std::vector<int> row(n, -1);
    for (size_t i = 0; i < k; i++) row[posed[i]] = int(i);
    for (size_t b = 0; b < n; b++) {
        was[b] = now[b] = load(world + stride * b);
        const int p = parents[b];
        if (row[b] >= 0 && still(&c.data[size_t(row[b]) * 7])) continue;
        Affine inv;
        if (p < 0 ? row[b] < 0 : !invert(was[size_t(p)], &inv)) continue;
        Affine l = p < 0 ? was[b] : mul(inv, was[b]);                  // (the matrices are seen from the fighter's own place)
        if (row[b] >= 0) {
            const float *a = &c.data[(f0 * k + size_t(row[b])) * 7], *e = &c.data[(f1 * k + size_t(row[b])) * 7];
            Quat q = mix({{a[0], a[1], a[2], a[3]}}, {{e[0], e[1], e[2], e[3]}}, t - float(f0));
            float size[3];
            for (int x = 0; x < 3; x++) size[x] = std::sqrt(l.r[0][x] * l.r[0][x] + l.r[1][x] * l.r[1][x] + l.r[2][x] * l.r[2][x]);
            if (std::min({size[0], size[1], size[2]}) > 1e-6f) {
                for (int r = 0; r < 3; r++) for (int x = 0; x < 3; x++) l.r[r][x] /= size[x];
                q = mix(quat(l.r), q, weight);
            }
            turn(q, l.r);
            for (int r = 0; r < 3; r++) {
                for (int x = 0; x < 3; x++) l.r[r][x] *= size[x];
                l.t[r] += (a[4 + r] + (e[4 + r] - a[4 + r]) * (t - float(f0)) - (c.kind && p < 0 ? 0.f : l.t[r])) * weight;
            }
        }
        now[b] = p < 0 ? l : mul(now[size_t(p)], l);
        store(now[b], world + stride * b);
    }
}

NtPoses::Clip NtPoses::taken(const float* world, size_t stride) const {
    Clip c;
    c.frames = 1; c.data.reserve(posed.size() * 7);
    for (size_t i = 0; i < posed.size(); i++) {
        const uint16_t b = posed[i];
        if (!clips.empty() && still(&clips[0].data[i * 7])) { c.data.insert(c.data.end(), 7, 0.f); continue; }
        Affine l = load(world + stride * b), inv;
        if (parents[b] >= 0 && invert(load(world + stride * size_t(parents[b])), &inv)) l = mul(inv, l);
        Quat q{{0.f, 0.f, 0.f, 1.f}};
        float size[3];
        for (int x = 0; x < 3; x++) size[x] = std::sqrt(l.r[0][x] * l.r[0][x] + l.r[1][x] * l.r[1][x] + l.r[2][x] * l.r[2][x]);
        if (std::min({size[0], size[1], size[2]}) > 1e-6f) {
            for (int r = 0; r < 3; r++) for (int x = 0; x < 3; x++) l.r[r][x] /= size[x];
            q = quat(l.r);
        }
        c.data.insert(c.data.end(), q.v, q.v + 4);
        c.data.insert(c.data.end(), l.t, l.t + 3);
    }
    return c;
}

void NtPoses::show(const Clip& c, float frame, float weight, float* world, size_t stride) const {
    const size_t k = posed.size();
    const float t = std::clamp(frame, 0.f, float(c.frames - 1));
    const size_t f0 = size_t(t), f1 = std::min(f0 + 1, size_t(c.frames) - 1);
    for (size_t i = 0; i < k; i++) {
        const float *a = &c.data[(f0 * k + i) * 7], *e = &c.data[(f1 * k + i) * 7], u = t - float(f0);
        const auto there = [](const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]); };       // (as long as the bone is big, 0 0 0 0: not there now)
        const float size = weight * (there(a) * (1.f - u) + there(e) * u);
        Affine m;
        turn(mix({{a[0], a[1], a[2], a[3]}}, {{e[0], e[1], e[2], e[3]}}, u), m.r);
        const float *o = &c.data[f0 * k * 7], *q = &c.data[f1 * k * 7];                 // (it grows from its first bone)
        for (int r = 0; r < 3; r++) {
            const float at = a[4 + r] + (e[4 + r] - a[4 + r]) * u, from = o[4 + r] + (q[4 + r] - o[4 + r]) * u;
            m.t[r] = from + (at - from) * weight;
            for (int x = 0; x < 3; x++) m.r[r][x] *= size;
            if (!pivots.empty()) for (int x = 0; x < 3; x++) m.t[r] -= m.r[r][x] * pivots[3 * i + size_t(x)];
        }
        store(m, world + stride * posed[i]);
    }
}

float nt_getting_up(float ticks, float end) {
    const float t = end > 0.f ? std::clamp((ticks / end - 0.4f) / 0.6f, 0.f, 1.f) : 0.f;
    return t * t * (3.f - 2.f * t);
}

void NtPoseState::step(const NtPoses& p, uint32_t now, float ticks, float settled) {
    const float d = now != was || ticks < last ? 1.f : std::min(ticks - last, 4.f);   // (0: paused, or a hit holds the fighter)
    const bool again = now == was && ticks < last;      // the same move from its beginning
    last = ticks; was = now;
    if (settled >= 0.f) {
        if (weight <= 0.f) { clip = settled > 0.f && !p.clips.empty() ? 0 : -1; frame = 0.f; }
        if (clip < 0) return;
        weight += std::clamp(settled - weight, -d / kEase, d / kEase);
        if (const float end = float(p.clips[0].frames - 1); end > 0.f) frame = std::fmod(frame + 0.5f * d, end);
        return;
    }
    const auto it = p.scripts.find(now);
    const int want = it != p.scripts.end() ? int(it->second) : -1;
    cut = cut || want != clip || again;
    weight = std::clamp(weight + (cut ? -d : d) / kEase, 0.f, 1.f);
    if (weight <= 0.f && cut) {
        clip = want;
        cut = false;
        frame = 0.f;
        if (clip >= 0) weight = p.clips[size_t(clip)].kind == 1 ? 1.f : std::min(1.f, d / kEase);      // (a move brings its own beginning)
    }
    if (clip < 0) { weight = 0.f; return; }
    const NtPoses::Clip& c = p.clips[size_t(clip)];
    const float end = float(c.frames - 1);
    if (c.kind == 1) { if (!cut) frame = std::min(0.5f * ticks, end); }        // (012's motions have 30 frames a second)
    else if (end > 0.f) frame = std::fmod(frame + 0.5f * d, end);                     // (the last frame is the first one again)
}

void NtMoveState::step(const NtPoses& p, uint32_t script, float ticks) {
    const auto it = p.scripts.find(script);
    const int want = it != p.scripts.end() && p.clips[it->second].kind ? int(it->second) : -1;
    const float d = ticks < last ? 1.f : std::min(ticks - last, 4.f);
    last = ticks;
    const bool over = script != was && was >= 10000u && it != p.scripts.end() && want < 0;
    rest = over || (rest && script == was);
    was = script;
    if (want != clip || over) {
        clip = want;
        from = drawn; from_low = low;
        left = from.data.empty() ? 0.f : 1.f;
    }
    left = std::max(0.f, left - d / kEase);
    if (clip < 0) return;
    const float end = float(p.clips[size_t(clip)].frames - 1);
    frame = p.clips[size_t(clip)].kind == 2 && end > 0.f ? std::fmod(0.5f * ticks, end) : std::min(0.5f * ticks, end);
}

}  // namespace dissidia
