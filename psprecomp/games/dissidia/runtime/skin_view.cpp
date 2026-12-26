// games/dissidia/runtime/skin_view.cpp - see skin_view.h.
#include "skin_view.h"

#include "gim_decode.h"
#include "gmo_chunks.h"
#include "skin_model.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dissidia_skins {
using namespace gmo;
namespace {

using Mat = std::array<float, 12>;
Mat mul(const Mat& a, const Mat& b) {
    Mat o;
    for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) o[size_t(r * 4 + c)] = a[size_t(r * 4)] * b[size_t(c)] + a[size_t(r * 4 + 1)] * b[size_t(4 + c)] + a[size_t(r * 4 + 2)] * b[size_t(8 + c)] + (c == 3 ? a[size_t(r * 4 + 3)] : 0.f);
    return o;
}
void apply(const Mat& m, const float* v, float w, float k, float* o) { for (int r = 0; r < 3; r++) o[r] += k * (m[size_t(r * 4)] * v[0] + m[size_t(r * 4 + 1)] * v[1] + m[size_t(r * 4 + 2)] * v[2] + w * m[size_t(r * 4 + 3)]); }

constexpr uint32_t MOVE = 0x48, TURN_ZYX = 0x49, TURN_YXZ = 0x4A, TURN = 0x4B, SIZE = 0x4D, SHOW = 0x42;
void qmul(const float* a, const float* b, float* o) {
    o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1]; o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3]; o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}
void euler(const float* e, bool zyx, float* q) {   // radians about x, y, z
    const float x[4] = {std::sin(e[0] / 2), 0, 0, std::cos(e[0] / 2)}, y[4] = {0, std::sin(e[1] / 2), 0, std::cos(e[1] / 2)}, z[4] = {0, 0, std::sin(e[2] / 2), std::cos(e[2] / 2)};
    float t[4];
    if (zyx) { qmul(z, y, t); qmul(t, x, q); } else { qmul(y, x, t); qmul(t, z, q); }
}

float component(const uint8_t* p, uint32_t kind, bool is_signed) {   // 1 byte, 2 half word, 3 float
    if (kind == 3) { float v; std::memcpy(&v, p, 4); return std::isfinite(v) ? v : 0.f; }
    if (kind == 1) return is_signed ? float(int8_t(*p)) / 128.f : float(*p) / 128.f;
    uint16_t v; std::memcpy(&v, p, 2);
    return is_signed ? float(int16_t(v)) / 32768.f : float(v) / 32768.f;
}

}  // namespace

bool SkinView::load(const Bytes& gmo) {
    *this = SkinView();
    Chunk file;
    if (!skin_model_check(gmo, nullptr) || !parse_file(gmo, &file, nullptr)) return false;   // (every index below is in range after this)
    const Chunk *mesh = nullptr, *anim = nullptr;
    for (auto& m : file.kids) if (m.type == MODEL) { if (!mesh && m.first(PART)) mesh = &m; if (!anim && m.first(MOTION)) anim = &m; }
    if (!mesh) return false;

    float po[3] = {0, 0, 0}, ps[3] = {1, 1, 1}, to[2] = {0, 0}, ts[2] = {1, 1};   // how the vertices are packed
    for (auto& c : mesh->kids) {
        if (c.type != 0x8015 || c.data.size() < 20) continue;
        if (u32(c.data, 0) == 0x180 && c.data.size() >= 28) for (size_t i = 0; i < 3; i++) { po[i] = f32(c.data, 4 + 4 * i); ps[i] = f32(c.data, 16 + 4 * i); }
        if (u32(c.data, 0) == 3) for (size_t i = 0; i < 2; i++) { to[i] = f32(c.data, 4 + 4 * i); ts[i] = f32(c.data, 12 + 4 * i); }
    }

    // bones: the place of a channel that some motion moves comes from the model with the motions, any other from the one with the mesh
    const auto bones = mesh->all(BONE);
    const auto anim_bones = anim ? anim->all(BONE) : bones;
    const auto channel = [](uint32_t t) { t &= 0xFF; return t == TURN_ZYX || t == TURN_YXZ ? TURN : t; };
    std::vector<uint8_t> moved(bones.size() * 3, 0);
    const auto slot = [](uint32_t ch) { return ch == MOVE ? 0 : ch == TURN ? 1 : 2; };
    if (anim) for (auto* m : anim->all(MOTION)) for (auto& c : m->kids) {
        if (c.type != ANIMATE || u32(c.data, 0) >> 16 != BONE) continue;
        const size_t b = u32(c.data, 0) & 0xFFFu; const uint32_t ch = channel(u32(c.data, 4));
        if (b < bones.size() && (ch == MOVE || ch == TURN || ch == SIZE)) moved[b * 3 + size_t(slot(ch))] = 1;
    }
    const auto place = [&](const Chunk& b, size_t i, bool from_anim, Place* p) {
        for (auto& c : b.kids) {
            const uint32_t t = c.type & 0xFF, ch = channel(t);
            if ((c.type & 0xFF00) != 0x8000 || (ch != MOVE && ch != TURN && ch != SIZE) || bool(moved[i * 3 + size_t(slot(ch))]) != from_anim || c.data.size() < (t == TURN ? 16u : 12u)) continue;
            float v[4] = {0, 0, 0, 0};
            for (size_t k = 0; k < (t == TURN ? 4u : 3u); k++) v[k] = f32(c.data, 4 * k);
            if (t == TURN_ZYX || t == TURN_YXZ) { const float e[3] = {v[0], v[1], v[2]}; euler(e, t == TURN_ZYX, v); }
            if (ch == TURN) std::copy(v, v + 4, p->q); else std::copy(v, v + 3, ch == MOVE ? p->t : p->s);
        }
    };
    std::vector<int> owner(mesh->all(PART).size(), -1);
    std::vector<uint8_t> hidden(bones.size(), 0);
    for (size_t i = 0; i < bones.size(); i++) {
        int par = -1;
        for (auto& c : bones[i]->kids) {
            if (c.type == PARENT) par = u32(c.data, 0) == kNone ? -1 : int(u32(c.data, 0) & 0xFFFu);
            if (c.type == DRAW_PART && c.data.size() >= 4 && u32(c.data, 0) != kNone && !owner.empty()) owner[u32(c.data, 0) & 0xFFFu] = int(i);
            if (c.type == VISIBILITY && c.data.size() >= 4 && u32(c.data, 0) == 0) hidden[i] = 1;
        }
        parent_.push_back(par);
        Place p;
        place(*bones[i], i, false, &p);
        if (i < anim_bones.size()) place(*anim_bones[i], i, true, &p);
        place_.push_back(p);
        if (bones[i]->name().compare(0, 3, "wep") == 0) hidden[i] = 1;   // the game shows a weapon only while a move uses it
    }

    if (anim) {   // the first motion is the standing one
        const Chunk& m = *anim->first(MOTION);
        for (auto* c : m.all(FCURVE)) {
            Curve k; const uint32_t fmt = u32(c->data, 0); const size_t n = u32(c->data, 8), unit = fmt & 0x80 ? 2 : 4;
            k.kind = int(fmt & 0x7F); k.dims = int(u32(c->data, 4));
            const size_t total = n * size_t(1 + k.dims * (k.kind == 2 ? 3 : 1));
            for (size_t i = 0; i < total; i++) k.keys.push_back(unit == 2 ? half(u16(c->data, 16 + 2 * i)) : f32(c->data, 16 + 4 * i));
            curves_.push_back(std::move(k));
        }
        for (auto& c : m.kids) {
            if (c.type == FRAME_LOOP) { start_ = f32(c.data, 0); end_ = f32(c.data, 4); }
            else if (c.type == FRAME_RATE) rate_ = f32(c.data, 0);
            else if (c.type == ANIMATE && u32(c.data, 0) >> 16 == BONE) {
                const Line l{int(u32(c.data, 0) & 0xFFFu), int(u32(c.data, 4)), int(u32(c.data, 12) & 0xFFFu)};
                const Curve& k = curves_[size_t(l.curve)];
                if (size_t(l.bone) >= bones.size()) continue;
                if (l.channel == int(SHOW)) { if (k.keys[1] == 0.f) hidden[size_t(l.bone)] = 1; }
                else if (k.dims >= (l.channel == int(TURN) ? 4 : 3)) lines_.push_back(l);
            }
        }
    }

    for (auto* t : mesh->all(TEXTURE)) {
        Tex x;
        if (const Chunk* im = t->first(IMAGE)) { dissidia::GimImage g; if (dissidia::gim_decode(&im->data[4], u32(im->data, 0), 0, &g)) { x.w = g.w; x.h = g.h; x.px = std::move(g.rgba); } }
        tex_.push_back(std::move(x));
    }
    std::vector<int> mat;
    for (auto* m : mesh->all(MATERIAL)) {
        int t = -1;
        if (const Chunk* l = m->first(LAYER)) if (const Chunk* s = l->first(SET_TEXTURE); s && u32(s->data, 0) != kNone) t = int(u32(s->data, 0) & 0xFFFu);
        mat.push_back(t >= 0 && tex_[size_t(t)].w > 0 ? t : -1);
    }

    const auto parts = mesh->all(PART);
    for (size_t pi = 0; pi < parts.size(); pi++) {
        if (owner[pi] < 0 || hidden[size_t(owner[pi])]) continue;
        const Chunk& own = *bones[size_t(owner[pi])];
        std::vector<int> blend; std::vector<Mat> offs;
        for (auto& c : own.kids) {
            if (c.type == BLEND_BONES) for (uint32_t i = 0; i < u32(c.data, 0); i++) { const uint32_t r = u32(c.data, 4 + 4 * i); blend.push_back(r == kNone ? owner[pi] : int(r & 0xFFFu)); }
            if (c.type == BLEND_OFFSETS) for (uint32_t i = 0; i < u32(c.data, 0); i++) { Mat m; for (size_t r = 0; r < 3; r++) for (size_t k = 0; k < 4; k++) m[r * 4 + k] = f32(c.data, 4 + 64 * i + 4 * (k * 4 + r)); offs.push_back(m); }
        }
        const auto bone_of = [&](size_t b) {   // the b-th of the bones the owner offers, or the owner itself
            Skin s{b < blend.size() ? blend[b] : owner[pi], Mat{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
            if (b < offs.size()) s.offset = offs[b];
            skins_.push_back(s);
            return uint16_t(skins_.size() - 1);
        };
        const auto arrays = parts[pi]->all(ARRAYS);
        for (auto* ms : parts[pi]->all(MESH)) {
            int tex = -1;
            std::vector<uint16_t> skin;   // of this mesh, into skins_
            std::vector<std::vector<uint32_t>> made(arrays.size());   // the vertices this mesh has already: + 1, into verts_
            for (auto& c : ms->kids) {
                if (c.type == SET_MATERIAL) tex = u32(c.data, 0) == kNone ? -1 : mat[u32(c.data, 0) & 0xFFFu];
                else if (c.type == BLEND_SUBSET) {
                    for (uint32_t i = 0; i < u32(c.data, 0); i++) skin.push_back(bone_of(u32(c.data, 4 + 4 * i)));
                } else if (c.type == DRAW_ARRAYS) {
                    if (skins_.size() > 60000 || verts_.size() > 400000 || tris_.size() > 400000) return false;
                    const size_t ai = u32(c.data, 0) & 0xFFFu;
                    const Bytes& a = arrays[ai]->data;
                    made[ai].resize(u32(a, 4));
                    const uint32_t f = u32(a, 0), prim = u32(c.data, 4), per = u32(c.data, 8), n = u32(c.data, 12), stride = f >> 24;
                    const uint32_t wk = f >> 9 & 3, nw = wk ? (f >> 14 & 7) + 1 : 0, tk = f & 3, ck = f >> 2 & 7, nk = f >> 5 & 3, pk = f >> 7 & 3;
                    if (skin.empty()) for (uint32_t k = 0; k < std::max(1u, nw); k++) skin.push_back(bone_of(k));   // no choice named: the first ones
                    static const size_t sz[4] = {0, 1, 2, 4}, csz[8] = {0, 0, 0, 0, 2, 2, 2, 4};
                    const auto vert = [&](size_t i) {
                        const uint8_t* b = &a[16 + i * stride];
                        size_t o = 0;
                        const auto next = [&](size_t count, size_t s) { o = (o + s - 1) / s * s; const size_t at = o; o += count * s; return at; };
                        Vert v{}; v.c[0] = v.c[1] = v.c[2] = v.c[3] = 1.f;
                        if (nw) { const size_t at = next(nw, sz[wk]); for (uint32_t k = 0; k < nw && k < skin.size(); k++) if (const float w = component(b + at + k * sz[wk], wk, false); w > 0.f) { v.skin[v.nw] = skin[k]; v.w[v.nw++] = w; } }
                        if (!v.nw) { v.nw = 1; v.skin[0] = skin[0]; v.w[0] = 1.f; }
                        if (tk) { const size_t at = next(2, sz[tk]); for (size_t k = 0; k < 2; k++) v.uv[k] = component(b + at + k * sz[tk], tk, false) * ts[k] + to[k]; }
                        if (csz[ck]) {
                            const size_t at = next(1, csz[ck]); uint32_t c4 = 0; std::memcpy(&c4, b + at, csz[ck]);
                            static const int bits[4][4] = {{5, 6, 5, 0}, {5, 5, 5, 1}, {4, 4, 4, 4}, {8, 8, 8, 8}};
                            for (int k = 0; k < 4; k++) if (const int q = bits[ck - 4][k]) { const uint32_t top = (1u << q) - 1; v.c[k] = float(c4 & top) / float(top); c4 >>= q; }
                        }
                        if (nk) { const size_t at = next(3, sz[nk]); for (size_t k = 0; k < 3; k++) v.n[k] = component(b + at + k * sz[nk], nk, true); }
                        const size_t at = next(3, sz[pk]);
                        for (size_t k = 0; k < 3; k++) v.p[k] = component(b + at + k * sz[pk], pk, true) * ps[k] + po[k];
                        return v;
                    };
                    for (uint32_t s = 0; s < n; s++) {
                        const auto index = [&](uint32_t i) {
                            const size_t at = prim & 0x100 ? size_t(u16(c.data, 16)) + size_t(s) * per + i : u16(c.data, 16 + 2 * (size_t(s) * per + i));
                            if (!made[ai][at]) { verts_.push_back(vert(at)); made[ai][at] = uint32_t(verts_.size()); }
                            return made[ai][at] - 1;
                        };
                        const auto tri = [&](uint32_t x, uint32_t y, uint32_t z) {
                            const Tri t{{index(x), index(y), index(z)}, tex};
                            if (t.v[0] != t.v[1] && t.v[1] != t.v[2] && t.v[0] != t.v[2]) tris_.push_back(t);
                        };
                        if ((prim & 0xFF) == 3) for (uint32_t i = 0; i + 2 < per; i += 3) tri(i, i + 1, i + 2);
                        else if ((prim & 0xFF) == 4) for (uint32_t i = 0; i + 2 < per; i++) { if (i & 1) tri(i + 1, i, i + 2); else tri(i, i + 1, i + 2); }
                        else if ((prim & 0xFF) == 5) for (uint32_t i = 1; i + 1 < per; i++) tri(0, i, i + 1);
                    }
                }
            }
        }
    }
    if (tris_.empty()) return false;

    // the frame: all of the height, and nearly all of the width, however it is turned (a long cape or wing may leave it)
    pose(0);
    std::vector<float> ys, xs, zs, rs;
    for (auto& o : out_) { xs.push_back(o.p[0]); ys.push_back(o.p[1]); zs.push_back(o.p[2]); }
    const auto at = [](std::vector<float>& v, double q) { const size_t i = std::min(v.size() - 1, size_t(double(v.size()) * q)); std::nth_element(v.begin(), v.begin() + long(i), v.end()); return v[i]; };
    mid_[0] = at(xs, 0.5); mid_[2] = at(zs, 0.5);
    const float lo = at(ys, 0.002), hi = at(ys, 0.998);
    mid_[1] = (lo + hi) / 2; half_h_ = std::max(1e-3f, (hi - lo) / 2);
    for (auto& o : out_) rs.push_back(std::hypot(o.p[0] - mid_[0], o.p[2] - mid_[2]));
    half_w_ = std::max(1e-3f, at(rs, 0.95));
    return std::isfinite(half_h_ + half_w_ + mid_[0] + mid_[1] + mid_[2]);
}

void SkinView::pose(double seconds) {
    std::vector<Place> now = place_;
    const double len = double(end_) - double(start_);
    const float t = start_ + (len > 0 ? float(std::fmod(std::max(0.0, seconds) * double(rate_), len)) : 0.f);
    for (const Line& l : lines_) {
        const Curve& c = curves_[size_t(l.curve)];
        const size_t step = size_t(1 + c.dims * (c.kind == 2 ? 3 : 1)), n = c.keys.size() / step, w = c.kind == 2 ? 3 : 1, d = l.channel == int(TURN) ? 4 : 3;
        size_t i = 0;
        while (i + 1 < n && c.keys[(i + 1) * step] <= t) i++;
        const float *a = &c.keys[i * step], *b = &c.keys[std::min(i + 1, n - 1) * step];
        const float gap = b[0] - a[0], u = c.kind == 0 || gap <= 0.f ? 0.f : std::clamp((t - a[0]) / gap, 0.f, 1.f);
        float v[4];
        float sign = 1.f;
        if (l.channel == int(TURN)) { float dot = 0; for (size_t k = 0; k < 4; k++) dot += a[1 + k * w] * b[1 + k * w]; sign = dot < 0 ? -1.f : 1.f; }
        for (size_t k = 0; k < d; k++) v[k] = a[1 + k * w] + (sign * b[1 + k * w] - a[1 + k * w]) * u;   // (straight between two keys: enough for a picture)
        Place& p = now[size_t(l.bone)];
        if (l.channel == int(MOVE)) std::copy(v, v + 3, p.t);
        else if (l.channel == int(SIZE)) std::copy(v, v + 3, p.s);
        else if (l.channel == int(TURN)) std::copy(v, v + 4, p.q);
        else if (l.channel == int(TURN_ZYX) || l.channel == int(TURN_YXZ)) euler(v, l.channel == int(TURN_ZYX), p.q);
    }
    std::vector<Mat> world(now.size());
    for (size_t i = 0; i < now.size(); i++) {
        const Place& p = now[i];
        const float len2 = p.q[0] * p.q[0] + p.q[1] * p.q[1] + p.q[2] * p.q[2] + p.q[3] * p.q[3], k = len2 > 1e-12f ? 2.f / len2 : 0.f;
        const float x = p.q[0], y = p.q[1], z = p.q[2], w = p.q[3];
        const Mat m = {(1 - k * (y * y + z * z)) * p.s[0], k * (x * y - z * w) * p.s[1], k * (x * z + y * w) * p.s[2], p.t[0],
                       k * (x * y + z * w) * p.s[0], (1 - k * (x * x + z * z)) * p.s[1], k * (y * z - x * w) * p.s[2], p.t[1],
                       k * (x * z - y * w) * p.s[0], k * (y * z + x * w) * p.s[1], (1 - k * (x * x + y * y)) * p.s[2], p.t[2]};
        world[i] = parent_[i] >= 0 ? mul(world[size_t(parent_[i])], m) : m;
    }
    std::vector<Mat> skin;
    for (auto& s : skins_) skin.push_back(mul(world[size_t(s.bone)], s.offset));
    out_.resize(verts_.size());
    for (size_t i = 0; i < verts_.size(); i++) {
        const Vert& v = verts_[i]; Out o{};
        for (int k = 0; k < v.nw; k++) { apply(skin[v.skin[k]], v.p, 1.f, v.w[k], o.p); apply(skin[v.skin[k]], v.n, 0.f, v.w[k], o.n); }
        out_[i] = o;
    }
}

void SkinView::render(float yaw, double seconds, int w, int h, Bytes* rgba, bool smooth) {
    rgba->clear();
    if (w < 1 || h < 1 || w > 4096 || h > 4096 || verts_.empty()) return;
    pose(seconds);
    const int fine = smooth ? 2 : 1, W = w * fine, H = h * fine;   // twice as many points each way, then averaged: smooth edges
    const float zoom = std::min(float(H) * 0.47f / half_h_, float(W) * 0.47f / half_w_), cs = std::cos(yaw), sn = std::sin(yaw);
    struct P { float x, y, z, l; };
    std::vector<P> pt(out_.size());
    for (size_t i = 0; i < out_.size(); i++) {
        const Out& o = out_[i];
        const float x = o.p[0] - mid_[0], z = o.p[2] - mid_[2];
        const float nx = o.n[0] * cs + o.n[2] * sn, nz = -o.n[0] * sn + o.n[2] * cs, len = std::sqrt(nx * nx + o.n[1] * o.n[1] + nz * nz);
        pt[i] = {float(W) / 2 + (x * cs + z * sn) * zoom, float(H) / 2 - (o.p[1] - mid_[1]) * zoom, (-x * sn + z * cs) * zoom, 1.f};
        if (len > 1e-6f) pt[i].l = 0.66f + 0.34f * std::max(0.f, (-0.35f * nx + 0.55f * o.n[1] + 0.76f * std::fabs(nz)) / len);   // a light from the upper left of the viewer
        if (!std::isfinite(pt[i].x + pt[i].y + pt[i].z)) pt[i] = {-1e6f, -1e6f, 0, 1.f};
    }
    std::vector<float> depth(size_t(W) * size_t(H), -1e30f);
    std::vector<uint32_t> px(size_t(W) * size_t(H), 0);
    for (const Tri& t : tris_) {
        const P &a = pt[t.v[0]], &b = pt[t.v[1]], &c = pt[t.v[2]];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(area) < 1e-4f) continue;
        const float fx0 = std::max(0.f, std::floor(std::min({a.x, b.x, c.x}))), fx1 = std::min(float(W - 1), std::ceil(std::max({a.x, b.x, c.x})));
        const float fy0 = std::max(0.f, std::floor(std::min({a.y, b.y, c.y}))), fy1 = std::min(float(H - 1), std::ceil(std::max({a.y, b.y, c.y})));
        if (fx0 > fx1 || fy0 > fy1) continue;
        const Vert &va = verts_[t.v[0]], &vb = verts_[t.v[1]], &vc = verts_[t.v[2]];
        const Tex* tx = t.tex >= 0 ? &tex_[size_t(t.tex)] : nullptr;
        const float inv = 1.f / area, db = (c.y - a.y) * inv, dc = (a.y - b.y) * inv;
        const bool plain = std::min({va.c[0], va.c[1], va.c[2], va.c[3], vb.c[0], vb.c[1], vb.c[2], vb.c[3], vc.c[0], vc.c[1], vc.c[2], vc.c[3]}) >= 1.f;
        const bool wrapped = tx && std::fabs(va.uv[0]) + std::fabs(vb.uv[0]) + std::fabs(vc.uv[0]) + std::fabs(va.uv[1]) + std::fabs(vb.uv[1]) + std::fabs(vc.uv[1]) < 1e4f;   // (else the number would not fit below)
        const float u0 = wrapped ? std::floor(std::min({va.uv[0], vb.uv[0], vc.uv[0]})) : 0.f, v0 = wrapped ? std::floor(std::min({va.uv[1], vb.uv[1], vc.uv[1]})) : 0.f;
        const float tw = tx ? float(tx->w) : 0.f, th = tx ? float(tx->h) : 0.f;
        for (int y = int(fy0); y <= int(fy1); y++) {
            const float X0 = fx0 + 0.5f - a.x, Y = float(y) + 0.5f - a.y;
            const float b0 = X0 * db - Y * (c.x - a.x) * inv, c0 = Y * (b.x - a.x) * inv + X0 * dc;
            float lo = 0.f, hi = fx1 - fx0;   // the part of the line inside all three edges
            const auto edge = [&](float v, float d) { if (d > 0.f) lo = std::max(lo, -v / d); else if (d < 0.f) hi = std::min(hi, -v / d); else if (v < 0.f) hi = -1.f; };
            edge(b0, db); edge(c0, dc); edge(1.f - b0 - c0, -db - dc);
            if (!(lo <= hi)) continue;
            for (int i = int(std::ceil(lo)); i <= int(hi); i++) {
                const float kb = b0 + db * float(i), kc = c0 + dc * float(i), ka = 1.f - kb - kc;
                const size_t at = size_t(y) * size_t(W) + size_t(int(fx0) + i);
                const float z = ka * a.z + kb * b.z + kc * c.z;
                if (z <= depth[at]) continue;
                uint32_t q = 0xFFFFFFFFu;
                if (wrapped) {
                    int u = std::max(0, int((ka * va.uv[0] + kb * vb.uv[0] + kc * vc.uv[0] - u0) * tw)) % tx->w, v = std::max(0, int((ka * va.uv[1] + kb * vb.uv[1] + kc * vc.uv[1] - v0) * th)) % tx->h;
                    q = tx->px[size_t(v) * size_t(tx->w) + size_t(u)];
                }
                float col[4] = {float(q & 255), float(q >> 8 & 255), float(q >> 16 & 255), float(q >> 24)};
                if (!plain) for (int k = 0; k < 4; k++) col[k] *= std::clamp(ka * va.c[k] + kb * vb.c[k] + kc * vc.c[k], 0.f, 1.f);
                if (col[3] < 25.f) continue;
                const float l = std::clamp(ka * a.l + kb * b.l + kc * c.l, 0.f, 1.f), al = col[3] / 255.f;
                const uint32_t old = px[at];
                if (al > 0.99f || !old) px[at] = uint32_t(col[0] * l) | uint32_t(col[1] * l) << 8 | uint32_t(col[2] * l) << 16 | uint32_t(col[3]) << 24;
                else {
                    uint32_t out = std::max(uint32_t(col[3]), old >> 24) << 24;
                    for (int k = 0; k < 3; k++) out |= uint32_t(col[k] * l * al + float(old >> (8 * k) & 255) * (1.f - al)) << (8 * k);
                    px[at] = out;
                }
                if (al > 0.5f) depth[at] = z;
            }
        }
    }
    rgba->assign(size_t(w) * size_t(h) * 4, 0);
    if (!smooth) { std::memcpy(rgba->data(), px.data(), rgba->size()); return; }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t* p = &px[size_t(y) * 2 * size_t(W) + size_t(x) * 2];
            const uint32_t four[4] = {p[0], p[1], p[W], p[W + 1]};
            if (!(four[0] | four[1] | four[2] | four[3])) continue;
            uint32_t s[4] = {0, 0, 0, 0};
            for (uint32_t q : four) { const uint32_t al = q >> 24; for (int j = 0; j < 3; j++) s[j] += (q >> (8 * j) & 255) * al; s[3] += al; }
            uint8_t* o = &(*rgba)[(size_t(y) * size_t(w) + size_t(x)) * 4];
            for (int j = 0; j < 3; j++) o[j] = uint8_t(s[j] / s[3]);
            o[3] = uint8_t(s[3] / 4);
        }
}

}  // namespace dissidia_skins
