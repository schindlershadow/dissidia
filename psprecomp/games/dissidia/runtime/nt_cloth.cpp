// games/dissidia/runtime/nt_cloth.cpp: see nt_cloth.h. The same cloth as tools/ntmod/drape.py's, in the game's time.
#include "nt_cloth.h"

#include <algorithm>
#include <array>

namespace dissidia {
namespace {
constexpr int kSub = 3, kRounds = 6, kNear = 4;               // steps per tick, rounds in each; points of the skin that make the plane a point lies on
constexpr float kShear = 0.05f, kBend = 0.01f, kWide = 0.5f, kPush = 0.004f, kDeep = 0.20f, kFast = 6.f, kAir = 5.f, kFloor = 0.012f;
constexpr uint32_t kWarm = 60;                                // ticks until a new one hangs still

using V3 = std::array<float, 3>;
V3 at(const float* p) { return {p[0], p[1], p[2]}; }
V3 operator+(V3 a, V3 b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 operator-(V3 a, V3 b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 operator*(V3 a, float k) { return {a[0] * k, a[1] * k, a[2] * k}; }
float dot(V3 a, V3 b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 a, V3 b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
float size(V3 a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 a) { return a * (1.f / std::max(size(a), 1e-9f)); }
void put(float* p, V3 a) { p[0] = a[0]; p[1] = a[1]; p[2] = a[2]; }
V3 on(const Affine& m, V3 p) { V3 o; for (int r = 0; r < 3; r++) o[size_t(r)] = m.r[r][0] * p[0] + m.r[r][1] * p[1] + m.r[r][2] * p[2] + m.t[r]; return o; }
V3 way(const Affine& m, V3 p) { V3 o; for (int r = 0; r < 3; r++) o[size_t(r)] = m.r[r][0] * p[0] + m.r[r][1] * p[1] + m.r[r][2] * p[2]; return o; }
Affine axes(V3 x, V3 y, V3 z) { Affine m{}; for (size_t r = 0; r < 3; r++) { m.r[r][0] = x[r]; m.r[r][1] = y[r]; m.r[r][2] = z[r]; } return m; }
Affine flip(const Affine& a) { Affine o{}; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o.r[r][c] = a.r[c][r]; return o; }
Affine spin(V3 k, float angle) {                              // about the unit vector k
    const float s = std::sin(angle), c = std::cos(angle), t = 1.f - c;
    return axes({t * k[0] * k[0] + c, t * k[0] * k[1] + s * k[2], t * k[0] * k[2] - s * k[1]}, {t * k[0] * k[1] - s * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] + s * k[0]},
                {t * k[0] * k[2] + s * k[1], t * k[1] * k[2] - s * k[0], t * k[2] * k[2] + c});
}
Affine arc(V3 a, V3 b) { const V3 v = cross(a, b); const float s = size(v); return s < 1e-6f ? spin({0, 1, 0}, 0.f) : spin(v * (1.f / s), std::atan2(s, dot(a, b))); }
Affine more(const Affine& m, float k) {                       // the turn m, k times as far
    const V3 v{m.r[2][1] - m.r[1][2], m.r[0][2] - m.r[2][0], m.r[1][0] - m.r[0][1]};
    const float s = size(v), a = std::atan2(s, m.r[0][0] + m.r[1][1] + m.r[2][2] - 1.f);
    return s < 1e-6f ? m : spin(v * (1.f / s), a * k);
}
/// The places and turns of a chain's pieces on the sheet x; one more place than bones.
void frames(const NtCloth& c, const NtCloth::Chain& k, const float* x, std::vector<V3>* joint, std::vector<Affine>* turn) {
    const uint32_t R = c.rows, lo = k.column >= 2 ? k.column - 2 : 0, hi = std::min(k.column + 2, c.columns - 1);
    const auto line = [&](uint32_t col, float r) {
        const uint32_t i = std::min(uint32_t(std::max(r, 0.f)), R - 2); const float f = std::clamp(r - float(i), 0.f, 1.f);
        return at(x + 3 * (col * R + i)) * (1.f - f) + at(x + 3 * (col * R + i + 1)) * f;
    };
    joint->clear(); turn->clear();
    for (float r : k.joint) joint->push_back(line(k.column, r));
    for (size_t i = 0; i < k.bones.size(); i++) {
        const V3 a = unit((*joint)[i + 1] - (*joint)[i]);
        const float r = 0.5f * (k.joint[i] + k.joint[i + 1]);
        const V3 z = unit(cross(a, line(hi, r) - line(lo, r)));
        turn->push_back(axes(a, cross(z, a), z));
    }
}
}  // namespace

NtCloth nt_cloth(const std::vector<uint8_t>& d) {
    size_t p = 0;
    bool good = true;
    const auto u32 = [&] { uint32_t v = 0; if (d.size() - p < 4) good = false; else { std::memcpy(&v, &d[p], 4); p += 4; } return v; };
    const auto f32 = [&] { const uint32_t u = u32(); float v; std::memcpy(&v, &u, 4); if (!std::isfinite(v)) good = false; return v; };
    if (d.size() < 36 || std::memcmp(d.data(), "NTCL", 4) != 0) return {};
    p = 4;
    NtCloth c;
    const uint32_t version = u32(), bones = u32(); c.columns = u32(); c.rows = u32();
    const uint32_t skin = u32(), chains = u32(), lifts = u32(); c.chest = u32();
    if (version != 1 || !bones || bones > 300 || c.columns < 2 || c.columns > 100 || c.rows < 3 || c.rows > 100 || !skin || skin > 20000 || !chains || chains > 30 || lifts > 30 || c.chest >= bones) return {};
    const auto bone = [&] { const uint32_t b = u32(); if (b >= bones) good = false; return b; };
    c.bind.resize(bones); c.inv.resize(bones);
    for (uint32_t i = 0; i < bones; i++) {
        for (int r = 0; r < 3; r++) { for (float& v : c.bind[i].r[r]) v = f32(); c.bind[i].t[r] = f32(); }
        if (!invert(c.bind[i], &c.inv[i])) good = false;
    }
    c.pins.resize(c.columns);
    for (auto& q : c.pins) { for (int k = 0; k < 2; k++) { q.bone[k] = bone(); for (float& v : q.at[k]) v = f32(); } q.mix = f32(); }
    const uint32_t C = c.columns, R = c.rows, N = C * R;
    c.rest.resize(3 * N); for (float& v : c.rest) v = f32();
    c.gap.resize(N); for (float& v : c.gap) v = f32();
    if (!good) return {};
    c.skin.resize(skin);
    for (auto& s : c.skin) { for (float& v : s.p) v = f32(); for (float& v : s.n) v = f32(); for (uint32_t& b : s.bone) b = bone(); for (float& v : s.w) v = f32(); }
    std::vector<NtCloth::Chain> all(chains);
    std::vector<V3> J;
    for (auto& k : all) {
        k.column = u32(); const uint32_t n = u32();
        if (!good || k.column >= C || !n || n > 30) return {};
        for (uint32_t i = 0; i < n; i++) k.bones.push_back(bone());
        for (uint32_t i = 0; i <= n; i++) k.joint.push_back(f32());
        for (uint32_t i = 0; i < n; i++) k.share.push_back(std::max(f32(), 0.01f));
        for (float j : k.joint) if (!(j >= 0.f && j <= float(R - 1))) return {};
        frames(c, k, c.rest.data(), &J, &k.rest);
        for (uint32_t i = 0; i < n; i++) { put(k.rest[i].t, J[i]); k.size.push_back(std::max(size(J[i + 1] - J[i]), 1e-3f)); }
    }
    c.lifts.resize(lifts);
    for (auto& l : c.lifts) { l.bone = bone(); for (float& v : l.top) v = f32(); }
    if (!good) return {};
    const auto X = [&](uint32_t col, uint32_t row) { return at(&c.rest[3 * (col * R + row)]); };
    const struct { uint32_t dc; int dr; float soft; } kinds[] = {{0, 1, 1.f}, {1, 0, 1.f}, {1, 1, kShear}, {1, -1, kShear}, {0, 2, kBend}, {2, 0, kBend}};
    for (const auto& k : kinds) for (uint32_t col = 0; col + k.dc < C; col++) for (uint32_t row = k.dr < 0 ? 1 : 0; row < R && int(row) + k.dr < int(R); row++) {
        const uint32_t e = uint32_t(int(row) + k.dr);
        c.threads.push_back({col * R + row, (col + k.dc) * R + e, size(X(col, row) - X(col + k.dc, e)), k.soft});
    }
    for (uint32_t col = 0; col < C; col++) for (uint32_t row = 0; row < R; row++) c.far.push_back(row ? c.far.back() + size(X(col, row) - X(col, row - 1)) : 0.f);
    for (uint32_t row = 0; row < R; row++) c.wide.push_back(kWide * size(X(C - 1, row) - X(0, row)));
    c.chains = std::move(all);
    return c;
}

void NtClothState::step(const NtCloth& c, const float* bones, size_t stride, const float down[3], const float air[3], float yaw, float ticks) {
    const uint32_t C = c.columns, R = c.rows, N = C * R;
    std::vector<Affine> M(c.bind.size());                     // each bone's way since rest
    for (size_t i = 0; i < M.size(); i++) M[i] = mul(load(bones + stride * i), c.inv[i]);
    std::vector<float> next(3 * C);
    for (uint32_t i = 0; i < C; i++) {
        const NtCloth::Pin& q = c.pins[i];
        put(&next[3 * i], on(load(bones + stride * q.bone[0]), at(q.at[0])) * (1.f - q.mix) + on(load(bones + stride * q.bone[1]), at(q.at[1])) * q.mix);
    }
    if (x.size() != 3 * N) {                                  // as at rest, behind him
        x.resize(3 * N); v.assign(3 * N, 0.f); top = next;
        for (uint32_t i = 0; i < N; i++) put(&x[3 * i], on(M[c.chest], at(&c.rest[3 * i])));
        const float still[3] = {0.f, 0.f, 0.f};
        for (uint32_t i = 0; i < kWarm; i++) step(c, bones, stride, down, still, 0.f, 1.f);
    }
    const V3 fall = at(down) * 9.8f, wind = at(air);
    if (yaw != 0.f) {                                         // he turns, the cloth comes after
        const Affine t = spin({0, 1, 0}, -yaw);
        for (uint32_t i = 0; i < N; i++) if (i % R) { put(&x[3 * i], way(t, at(&x[3 * i]))); put(&v[3 * i], way(t, at(&v[3 * i]))); }
    }
    struct Point { V3 p, n; };
    std::vector<Point> body;
    body.reserve(c.skin.size());
    for (const auto& s : c.skin) {
        V3 p{}, n{};
        for (int k = 0; k < 3; k++) if (s.w[k] > 0.f) { p = p + on(M[s.bone[k]], at(s.p)) * s.w[k]; n = n + way(M[s.bone[k]], at(s.n)) * s.w[k]; }
        if (const float l = size(n); l > 0.1f) body.push_back({p, n * (1.f / l)});      // (else a part the game hides by a size of 0)
    }
    struct Plane { V3 p, n; bool on; };
    std::vector<Plane> plane(N);
    for (uint32_t i = 0; i < N; i++) {
        // shortcut: every point against all the skin, about 0.1 ms a cape; a grid when all six fighters of a 3v3 have one on a phone
        const V3 q = at(&x[3 * i]);
        float d[kNear]; uint32_t who[kNear]; int have = 0;
        for (uint32_t k = 0; k < body.size(); k++) {
            const V3 g = body[k].p - q; const float e = dot(g, g);
            if (have == kNear && e >= d[kNear - 1]) continue;
            int j = have < kNear ? have++ : kNear - 1;
            for (; j > 0 && d[j - 1] > e; j--) { d[j] = d[j - 1]; who[j] = who[j - 1]; }
            d[j] = e; who[j] = k;
        }
        V3 p{}, n{}; float sum = 0.f;
        for (int j = 0; j < have; j++) { const float f = 1.f / (std::sqrt(d[j]) + 0.01f); p = p + body[who[j]].p * f; n = n + body[who[j]].n * f; sum += f; }
        plane[i] = {p * (1.f / std::max(sum, 1e-9f)), unit(n), have > 0};
    }
    const bool floor = /* (Golbez rises out of the ground) */ down[1] < -0.9f && [&] { for (uint32_t i = 0; i < C; i++) if (next[3 * i + 1] <= 0.f) return false; return true; }();
    const float h = std::max(ticks, 0.1f) / 60.f / kSub, drag = 1.f - std::exp(-kAir * h);
    std::vector<float> old(3 * N); std::vector<uint8_t> touch(N);
    for (int u = 0; u < kSub; u++) {
        for (uint32_t i = 0; i < N; i++) {
            V3 s = at(&v[3 * i]);
            s = s + (wind - s) * drag + fall * h;
            const V3 q = at(&x[3 * i]);
            put(&old[3 * i], q);
            put(&x[3 * i], i % R ? q + s * h : at(&top[3 * (i / R)]) + (at(&next[3 * (i / R)]) - at(&top[3 * (i / R)])) * (float(u + 1) / kSub));
        }
        std::fill(touch.begin(), touch.end(), uint8_t(0));
        for (int round = 0; round < kRounds; round++) {
            for (const auto& t : c.threads) {
                const float wa = t.a % R ? 1.f : 0.f, wb = t.b % R ? 1.f : 0.f;
                if (wa + wb == 0.f) continue;
                const V3 a = at(&x[3 * t.a]), b = at(&x[3 * t.b]), g = b - a;
                const float s = size(g) + 1e-9f, k = t.soft * (s - t.len) / s / (wa + wb);
                put(&x[3 * t.a], a + g * (k * wa)); put(&x[3 * t.b], b - g * (k * wb));
            }
            for (uint32_t i = 0; i < N; i++) if (i % R) {     // never farther from the top than the cloth is long
                const V3 a = at(&x[3 * (i - i % R)]), g = at(&x[3 * i]) - a; const float s = size(g);
                if (s > c.far[i]) put(&x[3 * i], a + g * (c.far[i] / s));
            }
            const V3 side = unit(at(&x[3 * (C - 1) * R]) - at(&x[0]));      // its edges neither meet nor cross
            for (uint32_t r = 1; r < R; r++) {
                const float less = 0.25f * (c.wide[r] - dot(at(&x[3 * ((C - 1) * R + r)]) - at(&x[3 * r]), side));
                if (less > 0.f) for (uint32_t k = 0; k < C; k++) put(&x[3 * (k * R + r)], at(&x[3 * (k * R + r)]) + side * (less * (2.f * float(k) / float(C - 1) - 1.f)));
            }
            for (uint32_t i = 0; i < N; i++) if (i % R) {
                V3 q = at(&x[3 * i]);
                const V3 g = q - plane[i].p; const float deep = dot(g, plane[i].n), aside = std::sqrt(std::max(dot(g, g) - deep * deep, 0.f));
                if (plane[i].on && aside < 0.10f && deep > -kDeep && deep < c.gap[i]) {
                    const V3 out = plane[i].n * std::min(c.gap[i] - deep, kPush + 0.3f * std::max(-deep, 0.f));
                    q = q + out; put(&old[3 * i], at(&old[3 * i]) + out);       // (what brings it out of the body gives it no speed)
                    touch[i] = 1;
                }
                if (floor && q[1] < kFloor) { q[1] = kFloor; touch[i] = 1; }
                put(&x[3 * i], q);
            }
        }
        for (uint32_t i = 0; i < N; i++) {
            V3 s = (at(&x[3 * i]) - at(&old[3 * i])) * (1.f / h);
            if (touch[i]) s = (s - plane[i].n * dot(s, plane[i].n)) * 0.6f;
            if (const float l = size(s); l > kFast) s = s * (kFast / l);
            put(&v[3 * i], s);
        }
    }
    top = next;
    for (float f : x) if (!std::isfinite(f)) { x.clear(); return; }      // (starts anew)
}

void NtClothState::pose(const NtCloth& c, float* bones, size_t stride) const {
    if (x.empty()) return;
    const Affine body = mul(load(bones + stride * c.chest), c.inv[c.chest]);
    for (const auto& l : c.lifts) {                           // what is drawn between a shoulder and the cape's low top reaches from the one to the other
        Affine m = load(bones + stride * l.bone);
        const V3 was = way(body, at(l.top) - at(c.bind[l.bone].t)), now = on(body, at(l.top)) - at(m.t);
        const Affine t = mul(arc(unit(was), unit(now)), mul(body, c.bind[l.bone]));
        std::memcpy(m.r, t.r, sizeof m.r);
        store(m, bones + stride * l.bone);
    }
    std::vector<V3> J; std::vector<Affine> T;
    for (const auto& k : c.chains) {
        frames(c, k, x.data(), &J, &T);
        Affine up{};
        for (size_t i = 0; i < k.bones.size(); i++) {
            Affine D = mul(T[i], flip(k.rest[i]));
            if (i) D = mul(more(mul(D, flip(up)), std::min(1.7f, 1.f / k.share[i])), up);      // what goes with the bone above as well has to be turned that much farther
            const V3 a = way(D, {k.rest[i].r[0][0], k.rest[i].r[1][0], k.rest[i].r[2][0]});
            const float y = (kFloor - J[i][1]) / k.size[i];
            if (J[i][1] > 0.f && a[1] < y && y < 1.f) {       // the cloth folds up on the floor, a bone would go through it: it lies down
                const float low = std::min(y, 0.f); V3 flat = unit({a[0], 0.f, a[2]}) * std::sqrt(std::max(1.f - low * low, 0.f));
                flat[1] = low;
                if (low > -1.f) D = mul(arc(a, flat), D);
            }
            up = D;
            const Affine& b = c.bind[k.bones[i]];
            Affine m = mul(D, b);
            put(m.t, J[i] + way(D, at(b.t) - at(k.rest[i].t)));
            store(m, bones + stride * k.bones[i]);
        }
    }
}

}  // namespace dissidia
