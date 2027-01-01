// games/dissidia/runtime/nt_cloth.cpp: see nt_cloth.h. The same cloth as tools/ntmod/drape.py's, in the game's time.
#include "nt_cloth.h"

#include <algorithm>
#include <array>

namespace dissidia {
namespace {
constexpr uint32_t kBall = 16;
constexpr int kSub = 3, kRounds = 6, kNear = 4;               // steps per tick, rounds in each; points of the skin that make the plane a point lies on
constexpr float kShear = 0.05f, kBend = 0.01f, kWide = 0.5f, kPush = 0.004f, kDeep = 0.20f, kFast = 6.f, kLeap = 1.f, kAir = 5.f, kFold = 0.93f, kSwing = 0.34f;    // kSwing: cos of 70 degrees, how far it swings from where it hangs on his back
constexpr float kJump = 0.08f, kThrough = 0.12f, kHangs = 0.4f, kSkin = 0.05f;   // m: a move cuts in where the skin goes this far in one step and ends this deep in the cape; how near it the cape goes all the way along (half as far again: not at all); what still counts as outside
constexpr uint32_t kWarm = 60, kLook = 10;                    // ticks until a new one hangs still; ticks between two looks at the skin meanwhile (he stands still)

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
    c.keyed = version == 1;
    if (version < 1 || version > 2 || !bones || bones > 300 || c.columns < 2 || c.columns > 100 || c.rows < 3 || c.rows > 100 || !skin || skin > 20000 || !chains || chains > 30 || lifts > 30 || c.chest >= bones) return {};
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
    const bool anew = x.size() != 3 * N || size(at(next.data()) - at(top.data())) > kLeap;
    if (anew) {                                               // as at rest, behind him
        x.resize(3 * N); v.assign(3 * N, 0.f); top = next;
        for (uint32_t i = 0; i < N; i++) put(&x[3 * i], on(M[c.chest], at(&c.rest[3 * i])));
    }
    const V3 fall = at(down) * 9.8f, wind = anew ? V3{} : at(air);
    if (yaw != 0.f && !anew) {                                // he turns, the cloth comes after
        const Affine t = spin({0, 1, 0}, -yaw);
        for (uint32_t i = 0; i < N; i++) if (i % R) { put(&x[3 * i], way(t, at(&x[3 * i]))); put(&v[3 * i], way(t, at(&v[3 * i]))); }
    }
    struct Point { V3 p, n; };
    std::vector<Point> body; std::vector<uint32_t> of;        // of: which point of the skin each is
    body.reserve(c.skin.size()); of.reserve(c.skin.size());
    const auto put_on = [&](uint32_t i) {
        const auto& s = c.skin[i];
        V3 p{}, n{};
        for (int k = 0; k < 3; k++) if (s.w[k] > 0.f) { p = p + on(M[s.bone[k]], at(s.p)) * s.w[k]; n = n + way(M[s.bone[k]], at(s.n)) * s.w[k]; }
        const float l = size(n);
        return Point{p, l > 0.1f ? n * (1.f / l) : V3{}};      // (no way out: a part the game hides by a size of 0)
    };
    for (uint32_t i = 0; i < c.skin.size(); i++) if (const Point q = put_on(i); dot(q.n, q.n) > 0.f) { body.push_back(q); of.push_back(i); }
    // a move that begins turns his back 70 degrees in one tick, through the cape, and what is deep inside is not pushed out below: the cape goes along with
    // the skin it lay on, less the farther it hung from it, and stays on its outer side
    std::vector<Point> next_to;
    bool cut = false;
    if (!anew && by.size() == N && c.follows) for (uint32_t i = 0; i < N; i++) {
        next_to.push_back(put_on(by[i]));
        const Point& s = next_to[i]; const V3 was = at(&skin[3 * i]), q = at(&x[3 * i]);
        cut = cut || (i % R && off[i] > -kSkin && size(q - was) < kHangs && size(s.p - was) > kJump && dot(q - s.p, s.n) < -kThrough);
    }
    if (cut) for (uint32_t i = 0; i < N; i++) if (i % R) {
        const Point& s = next_to[i]; const V3 was = at(&skin[3 * i]), q = at(&x[3 * i]);
        const V3 now = q + (s.p - was) * std::clamp(1.5f - size(q - was) / kHangs, 0.f, 1.f);
        const float deep = dot(now - s.p, s.n);
        put(&x[3 * i], off[i] > -kSkin && deep < 0.f ? now + s.n * (c.gap[i] - deep) : now);
    }
    by.assign(N, 0); off.assign(N, -1.f); skin.assign(3 * N, 0.f);
    struct Ball { V3 mid; float wide; };                      // round every kBall points of the skin, which lie close together: most need no look
    std::vector<Ball> balls;
    for (size_t k = 0; k < body.size(); k += kBall) {
        const size_t end = std::min(k + kBall, body.size());
        Ball b{{}, 0.f};
        for (size_t j = k; j < end; j++) b.mid = b.mid + body[j].p * (1.f / float(end - k));
        for (size_t j = k; j < end; j++) b.wide = std::max(b.wide, size(body[j].p - b.mid));
        balls.push_back(b);
    }
    struct Plane { V3 p, n; bool on; };
    std::vector<Plane> plane(N);
    const auto look = [&] { for (uint32_t i = 0; i < N; i++) {
        const V3 q = at(&x[3 * i]);
        float d[kNear]; uint32_t who[kNear]; int have = 0;
        const auto scan = [&](uint32_t b) { for (uint32_t k = b * kBall; k < std::min(uint32_t(body.size()), (b + 1) * kBall); k++) {
            const V3 g = body[k].p - q; const float e = dot(g, g);
            if (have == kNear && e >= d[kNear - 1]) continue;
            int j = have < kNear ? have++ : kNear - 1;
            for (; j > 0 && d[j - 1] > e; j--) { d[j] = d[j - 1]; who[j] = who[j - 1]; }
            d[j] = e; who[j] = k;
        } };
        float close = 1e30f; uint32_t first = 0;           // the ball next to it
        for (uint32_t b = 0; b < balls.size(); b++) { const V3 g = balls[b].mid - q; if (const float e = dot(g, g); e < close) { close = e; first = b; } }
        if (!balls.empty()) scan(first);
        float reach = have == kNear ? std::sqrt(d[kNear - 1]) : 1e15f;
        for (uint32_t b = 0; b < balls.size(); b++) {
            const V3 g = balls[b].mid - q; const float far = reach + balls[b].wide;
            if (b == first || dot(g, g) > far * far) continue;
            scan(b);
            if (have == kNear) reach = std::sqrt(d[kNear - 1]);
        }
        V3 p{}, n{}; float sum = 0.f;
        for (int j = 0; j < have; j++) { const float f = 1.f / (std::sqrt(d[j]) + 0.01f); p = p + body[who[j]].p * f; n = n + body[who[j]].n * f; sum += f; }
        if (have) by[i] = of[who[0]];
        plane[i] = {p * (1.f / std::max(sum, 1e-9f)), unit(n), have > 0};
    } };
    const bool floor = /* (Golbez rises out of the ground) */ down[1] < -0.9f && [&] { for (uint32_t i = 0; i < C; i++) if (next[3 * i + 1] <= 0.f) return false; return true; }();
    const float h = (anew ? 1.f : std::max(ticks, 0.1f)) / 60.f / kSub, drag = 1.f - std::exp(-kAir * h);
    std::vector<float> old(3 * N); std::vector<uint8_t> touch(N);
    for (uint32_t u = 0; u < (anew ? kWarm : 1) * kSub; u++) {
        if (u % (kLook * kSub) == 0) look();
        for (uint32_t i = 0; i < N; i++) {
            V3 s = at(&v[3 * i]);
            s = s + (wind - s) * drag + fall * h;
            const V3 q = at(&x[3 * i]);
            put(&old[3 * i], q);
            put(&x[3 * i], i % R ? q + s * h : at(&top[3 * (i / R)]) + (at(&next[3 * (i / R)]) - at(&top[3 * (i / R)])) * std::min(1.f, float(u + 1) / kSub));
        }
        std::fill(touch.begin(), touch.end(), uint8_t(0));
        for (int round = 0; round < kRounds; round++) {
            for (const auto& t : c.threads) {
                const float wa = t.a % R ? 1.f : 0.f, wb = t.b % R ? 1.f : 0.f;
                if (wa + wb == 0.f) continue;
                const V3 a = at(&x[3 * t.a]), b = at(&x[3 * t.b]), g = b - a;
                const float s = size(g) + 1e-9f, fold = kFold * t.len;
                const float k = (c.follows && t.b == t.a + 2 && s < fold ? 0.3f * (s - fold) : t.soft * (s - t.len)) / s / (wa + wb);     // downwards it bends, it does not fold
                put(&x[3 * t.a], a + g * (k * wa)); put(&x[3 * t.b], b - g * (k * wb));
            }
            for (uint32_t i = 0; i < N; i++) if (i % R) {     // never farther from the top than the cloth is long
                const V3 a = at(&x[3 * (i - i % R)]), g = at(&x[3 * i]) - a; const float s = size(g);
                if (s > c.far[i]) put(&x[3 * i], a + g * (c.far[i] / s));
                // nor over his head or round to his front: a landing threw it up there, and it came down on his shoulder and stayed
                const V3 hung = unit(way(M[c.chest], at(&c.rest[3 * i]) - at(&c.rest[3 * (i - i % R)]))), now = at(&x[3 * i]) - a;
                const float l = size(now), low = dot(now, hung);
                if (low < kSwing * l) put(&x[3 * i], a + (hung * kSwing + unit(now - hung * low) * std::sqrt(1.f - kSwing * kSwing)) * l);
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
                    const V3 out = plane[i].n * (cut ? c.gap[i] - deep : std::min(c.gap[i] - deep, kPush + 0.3f * std::max(-deep, 0.f)));
                    q = q + out; put(&old[3 * i], at(&old[3 * i]) + out);       // (what brings it out of the body gives it no speed)
                    touch[i] = 1;
                }
                if (floor && q[1] < ground) { q[1] = ground; touch[i] = 1; }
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
    if (!body.empty()) for (uint32_t i = 0; i < N; i++) { const Point s = put_on(by[i]); off[i] = dot(at(&x[3 * i]) - s.p, s.n); put(&skin[3 * i], s.p); }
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
            const float y = (ground - J[i][1]) / k.size[i];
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

NtStrands nt_strands(const std::vector<uint8_t>& d) {
    size_t p = 4;
    bool good = d.size() >= 16 && std::memcmp(d.data(), "NTST", 4) == 0;
    const auto u32 = [&] { uint32_t v = 0; if (d.size() < p + 4) good = false; else { std::memcpy(&v, &d[p], 4); p += 4; } return v; };
    const auto f32 = [&] { const uint32_t u = u32(); float v; std::memcpy(&v, &u, 4); if (!std::isfinite(v)) good = false; return v; };
    NtStrands s;
    const uint32_t version = u32(), bones = u32(), n = u32();
    if (!good || version != 1 || !bones || bones > 300 || n > 30) return {};
    const auto bone = [&] { const uint32_t b = u32(); if (b >= bones) good = false; return b; };
    for (uint32_t i = 0; i < n; i++) {
        NtStrands::Strand r{};
        r.holder = bone();
        const uint32_t pieces = u32();
        if (!good || !pieces || pieces > 30) return {};
        for (float& v : r.top) v = f32();
        for (float& v : r.side) v = f32();
        for (uint32_t k = 0; k < pieces; k++) {
            NtStrands::Piece q{};
            q.bone = bone(); q.len = f32();
            for (float& v : q.way) v = f32();
            for (auto& row : q.rest.r) for (float& v : row) v = f32();
            if (!good || !(q.len > 1e-3f)) return {};
            r.pieces.push_back(q);
        }
        s.strands.push_back(std::move(r));
    }
    if (p != d.size()) return {};
    s.bones = bones;
    return s;
}

void NtStrandState::step(const NtStrands& s, const float* bones, size_t stride, const float down[3], const float air[3], float yaw, float ticks) {
    constexpr int kSteps = 4, kTimes = 10;
    constexpr float kHold = 6.f, kWind = 0.5f, kQuick = 4.f, kFar = 0.5f;      // how much the air slows it (1/s) and takes it along; the most a point moves (m/s: faster it went once over the top after a landing); a jump of the hand that is a cut (m)
    ropes.resize(s.strands.size());
    for (size_t i = 0; i < ropes.size(); i++) {
        const NtStrands::Strand& t = s.strands[i];
        Rope& r = ropes[i];
        const Affine h = load(bones + stride * t.holder);
        const V3 top = on(h, at(t.top)), along = way(h, at(t.pieces[0].way));
        const size_t n = t.pieces.size() + 1;
        if (size(along) < 0.5f) { r.x.clear(); continue; }        // (the weapon is away: a size of 0)
        const bool anew = r.x.size() != 3 * n;
        if (anew) {
            r.x.resize(3 * n); r.v.assign(3 * n, 0.f);
            put(&r.x[0], top);
            for (size_t k = 1; k < n; k++) put(&r.x[3 * k], at(&r.x[3 * k - 3]) + unit(way(h, at(t.pieces[k - 1].way))) * t.pieces[k - 1].len);
            put(r.way, unit(along)); put(r.side, unit(way(h, at(t.side))));
        }
        const V3 from = at(&r.x[0]);
        if (size(top - from) > kFar) for (size_t k = 0; k < n; k++) put(&r.x[3 * k], at(&r.x[3 * k]) + (top - from));
        else if (yaw != 0.f) {
            const Affine q = spin({0, 1, 0}, -yaw);
            for (size_t k = 1; k < n; k++) { put(&r.x[3 * k], way(q, at(&r.x[3 * k]))); put(&r.v[3 * k], way(q, at(&r.v[3 * k]))); }
            put(r.way, way(q, at(r.way))); put(r.side, way(q, at(r.side)));
        }
        const V3 start = at(&r.x[0]), fall = at(down) * 9.8f, wind = at(air) * kWind, grip = unit(along) * -1.f;
        float all = 0.f;
        for (const auto& q : t.pieces) all += q.len;
        const float thick = std::min(0.05f, 0.25f * all);         // of the handle and the hand on it
        const float dt = std::max(ticks, 0.1f) / 60.f / float(kSteps), drag = 1.f - std::exp(-kHold * dt);
        std::vector<float> old(3 * n);
        for (int u = 0, steps = anew ? 60 * kSteps : kSteps; u < steps; u++) {      // (a new one hangs still at once)
            const float along_step = std::min(1.f, float(u + 1) / float(kSteps));
            put(&r.x[0], start + (top - start) * along_step);
            for (size_t k = 1; k < n; k++) {
                V3 w = at(&r.v[3 * k]);
                w = w + ((anew ? V3{} : wind) - w) * drag + fall * dt;
                put(&old[3 * k], at(&r.x[3 * k]));
                put(&r.x[3 * k], at(&r.x[3 * k]) + w * dt);
            }
            for (int round = 0; round < kTimes; round++) {
                for (size_t k = 1; k < n; k++) {
                    const V3 g = at(&r.x[3 * k]) - at(&r.x[3 * k - 3]); const float l = size(g) + 1e-9f, e = (l - t.pieces[k - 1].len) / l, up = k > 1 ? 0.5f : 0.f;
                    if (up > 0.f) put(&r.x[3 * k - 3], at(&r.x[3 * k - 3]) + g * (e * up));
                    put(&r.x[3 * k], at(&r.x[3 * k]) - g * (e * (1.f - up)));
                }
                for (size_t k = 2; k < n; k++) {                  // it bends, it does not fold
                    const V3 g = at(&r.x[3 * k]) - at(&r.x[3 * k - 6]); const float l = size(g) + 1e-9f, less = 0.8f * (t.pieces[k - 1].len + t.pieces[k - 2].len) - l;
                    if (less > 0.f) { put(&r.x[3 * k], at(&r.x[3 * k]) + g * (0.3f * less / l)); if (k > 2) put(&r.x[3 * k - 6], at(&r.x[3 * k - 6]) - g * (0.3f * less / l)); }
                }
                for (size_t k = 1; k < n; k++) {
                    V3 q = at(&r.x[3 * k]);
                    const V3 g = q - top; const float a = dot(g, grip);
                    const V3 off = g - grip * a; const float l = size(off);
                    if (a > 0.f && a < 0.35f && l < thick) q = top + grip * a + (l > 1e-4f ? off * (1.f / l) : at(r.side)) * thick;
                    if (down[1] < -0.9f && top[1] > ground) q[1] = std::max(q[1], ground);
                    put(&r.x[3 * k], q);
                }
            }
            for (size_t k = 1; k < n; k++) {
                V3 w = (at(&r.x[3 * k]) - at(&old[3 * k])) * (1.f / dt);
                if (const float l = size(w); l > kQuick) w = w * (kQuick / l);
                put(&r.v[3 * k], w);
            }
        }
        const V3 now = unit(at(&r.x[3]) - at(&r.x[0]));
        const V3 side = way(arc(at(r.way), now), at(r.side));
        put(r.way, now); put(r.side, unit(side - now * dot(side, now)));
        for (float f : r.x) if (!std::isfinite(f)) { r.x.clear(); break; }
    }
}

void NtStrandState::pose(const NtStrands& s, float* bones, size_t stride) const {
    for (size_t i = 0; i < ropes.size() && i < s.strands.size(); i++) {
        const auto& pieces = s.strands[i].pieces;
        const Rope& r = ropes[i];
        if (r.x.size() != 3 * (pieces.size() + 1)) continue;
        V3 a = at(r.way), z = at(r.side);
        for (size_t k = 0; k < pieces.size(); k++) {
            const V3 next = unit(at(&r.x[3 * k + 3]) - at(&r.x[3 * k]));
            z = way(arc(a, next), z); z = unit(z - next * dot(z, next)); a = next;
            Affine m = mul(axes(a, cross(z, a), z), pieces[k].rest);
            put(m.t, at(&r.x[3 * k]));
            store(m, bones + stride * pieces[k].bone);
        }
    }
}

}  // namespace dissidia
