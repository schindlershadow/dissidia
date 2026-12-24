// games/dissidia/runtime/stage_models.cpp - see stage_models.h. Each triangle of a model becomes a cubic patch (as in "curved PN
// triangles") whose edge curves are worked out once per edge from both of its sides, so neighbours always agree and nothing opens up.
#include "stage_models.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace {
struct V3 { float x, y, z; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float len(V3 a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 a) { const float l = len(a); return l > 1e-12f ? a * (1 / l) : V3{0, 0, 0}; }

constexpr float k_weld = 0.002f;       // world units: the same point in two draws (16-bit positions with their own scale)
constexpr float k_relax_most = 0.10f;   // `relax` moves one of the game's points by no more than this
constexpr float k_relief_gain = 4;      // `relief`: a quarter of the way from black to white against its surroundings is the whole depth
constexpr float k_straight = 0.0005f;  // an edge whose curve stays this near its line is left as it is

struct Points {   // the vertices of every draw, welded by place
    std::vector<V3> p;
    std::unordered_map<uint64_t, std::vector<int>> cells;
    static uint64_t key(long x, long y, long z) { return (uint64_t(x & 0x1FFFFF) << 42) | (uint64_t(y & 0x1FFFFF) << 21) | uint64_t(z & 0x1FFFFF); }
    int add(V3 q) {
        const float c = k_weld * 2; const long cx = std::lround(q.x / c), cy = std::lround(q.y / c), cz = std::lround(q.z / c);
        int best = -1; float bd = k_weld;
        for (long x = cx - 1; x <= cx + 1; x++) for (long y = cy - 1; y <= cy + 1; y++) for (long z = cz - 1; z <= cz + 1; z++) {
            const auto it = cells.find(key(x, y, z)); if (it == cells.end()) continue;
            for (const int i : it->second) { const float d = len(p[size_t(i)] - q); if (d < bd) { bd = d; best = i; } }
        }
        if (best >= 0) return best;
        p.push_back(q); cells[key(cx, cy, cz)].push_back(int(p.size()) - 1); return int(p.size()) - 1;
    }
};
uint64_t edge_key(int a, int b) { return (uint64_t(uint32_t(std::min(a, b))) << 32) | uint32_t(std::max(a, b)); }

struct Face { int draw; size_t first; int v[3]; V3 n; int style; };
enum Kind { SMOOTH, SHARP, FIXED };
struct Edge { int a, b; int f[2] = {-1, -1}; int faces = 0; bool flipped = false; Kind kind = FIXED; V3 ca, cb; bool straight = true; };

float dist_to_segment(V3 q, V3 a, V3 b) { const V3 d = b - a; const float t = std::clamp(dot(q - a, d) / std::max(dot(d, d), 1e-20f), 0.0f, 1.0f); return len(q - (a + d * t)); }
}   // namespace

int stage_model_refine(std::vector<StageModelDraw>& draws, const StageModelStyle& style, const std::function<bool(const StageModelDraw&, size_t, const float*)>& pick) {
    return stage_model_refine(draws, &style, 1, [&](const StageModelDraw& d, size_t first, const float* mid) { return !pick || pick(d, first, mid) ? 0 : -1; });
}

int stage_model_refine(std::vector<StageModelDraw>& draws, const StageModelStyle* styles, int nstyles, const StageModelPick& pick) {
    Points pts; std::vector<Face> faces; std::vector<std::pair<int, int>> others;   // others: the edges of every triangle that is not chosen
    for (size_t d = 0; d < draws.size(); d++) {
        const auto& D = draws[d]; const float* m = D.world;
        for (size_t i = 0; i + 2 < D.tris.size(); i += 3) {
            V3 w[3]; int id[3];
            for (int k = 0; k < 3; k++) { const float* p = D.tris[i + size_t(k)].pos; w[k] = {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]}; id[k] = pts.add(w[k]); }
            const V3 c = (w[0] + w[1] + w[2]) * (1 / 3.0f); const float mid[3] = {c.x, c.y, c.z};
            const V3 n = cross(w[1] - w[0], w[2] - w[0]);
            const int style = id[0] != id[1] && id[1] != id[2] && id[0] != id[2] && len(n) > 1e-9f ? pick(D, i, mid) : -1;
            if (style >= 0 && style < nstyles) faces.push_back({int(d), i, {id[0], id[1], id[2]}, unit(n), style});
            else for (int k = 0; k < 3; k++) if (id[k] != id[(k + 1) % 3]) others.push_back({id[k], id[(k + 1) % 3]});
        }
    }
    if (faces.empty()) return 0;
    const auto& P = pts.p;

    // the edges and what kind each is
    std::vector<Edge> edges; std::unordered_map<uint64_t, int> edge_of;
    std::vector<int> fe(faces.size() * 3);   // face corner k -> the edge from corner k to k + 1
    for (size_t f = 0; f < faces.size(); f++) for (int k = 0; k < 3; k++) {
        const int a = faces[f].v[k], b = faces[f].v[(k + 1) % 3];
        auto [it, fresh] = edge_of.try_emplace(edge_key(a, b), int(edges.size()));
        if (fresh) { Edge e; e.a = a; e.b = b; edges.push_back(e); }
        Edge& e = edges[size_t(it->second)];
        if (e.faces < 2) e.f[e.faces] = int(f);
        if (e.faces == 1 && e.a == a) e.flipped = true;   // both sides go the same way round: two sheets, not one surface
        e.faces++; fe[f * 3 + size_t(k)] = it->second;
    }
    const auto style_of = [&](const Edge& e) -> const StageModelStyle& { return styles[faces[size_t(e.f[0])].style]; };
    V3 lo = P[size_t(faces[0].v[0])], hi = lo;   // where the models are: only triangles near them matter
    for (const auto& f : faces) for (const int v : f.v) { const V3 q = P[size_t(v)]; lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)}; hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)}; }
    const auto away = [&](V3 a, V3 b, V3 l, V3 h) { return std::max(a.x, b.x) < l.x - 0.01f || std::max(a.y, b.y) < l.y - 0.01f || std::max(a.z, b.z) < l.z - 0.01f || std::min(a.x, b.x) > h.x + 0.01f || std::min(a.y, b.y) > h.y + 0.01f || std::min(a.z, b.z) > h.z + 0.01f; };
    others.erase(std::remove_if(others.begin(), others.end(), [&](const std::pair<int, int>& o) { return away(P[size_t(o.first)], P[size_t(o.second)], lo, hi); }), others.end());
    for (auto& e : edges) {
        e.kind = SHARP;
        if (e.faces != 2 || e.flipped) continue;
        if (faces[size_t(e.f[0])].style != faces[size_t(e.f[1])].style) e.kind = FIXED;   // two models meet: a line
        else if (style_of(e).flat_tops && (std::fabs(faces[size_t(e.f[0])].n.y) > 0.98f) != (std::fabs(faces[size_t(e.f[1])].n.y) > 0.98f)) continue;   // a level top keeps its rim
        else if (dot(faces[size_t(e.f[0])].n, faces[size_t(e.f[1])].n) >= std::cos(style_of(e).smooth_deg * 0.0174533f)) e.kind = SMOOTH;
    }
    for (auto& e : edges) {   // a triangle outside the model lies along it: it stays the line it is
        if (e.kind != SHARP) continue;
        const V3 a = P[size_t(e.a)], b = P[size_t(e.b)], dir = unit(b - a);
        for (const auto& o : others) {
            const V3 oa = P[size_t(o.first)], ob = P[size_t(o.second)];
            if (away(oa, ob, {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}, {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)})) continue;
            if (std::fabs(dot(unit(ob - oa), dir)) < 0.999f) continue;
            bool on = false; for (const float t : {0.25f, 0.5f, 0.75f}) on = on || dist_to_segment(a + (b - a) * t, oa, ob) < k_weld * 1.5f;
            if (on) { e.kind = FIXED; break; }
        }
    }

    // `relax`: the game's own points inside a smooth surface move toward the middle of their neighbours (a box of a knee loses its corners)
    const std::vector<V3> P0 = pts.p;
    {
        std::vector<V3> sum(P.size(), V3{0, 0, 0}); std::vector<int> cnt(P.size()); std::vector<float> much(P.size(), -1);
        for (const auto& o : others) much[size_t(o.first)] = much[size_t(o.second)] = 0;   // shared with something that is not the model
        for (const auto& e : edges) for (int i = 0; i < 2; i++) {
            const size_t v = size_t(i ? e.b : e.a); const float r = e.kind == SMOOTH ? style_of(e).relax : 0;
            much[v] = much[v] < 0 ? r : std::min(much[v], r); sum[v] = sum[v] + P0[size_t(i ? e.a : e.b)]; cnt[v]++;
        }
        bool any = false;
        for (size_t v = 0; v < P.size(); v++) if (much[v] > 0 && cnt[v] >= 3) {
            V3 d = (sum[v] * (1 / float(cnt[v])) - P0[v]) * much[v]; const float l = len(d); if (l > k_relax_most) d = d * (k_relax_most / l);
            pts.p[v] = P0[v] + d; any = true;
        }
        if (any) for (auto& f : faces) f.n = unit(cross(P[size_t(f.v[1])] - P[size_t(f.v[0])], P[size_t(f.v[2])] - P[size_t(f.v[0])]));
    }

    // A point of the model that lies on another of its triangles rides on it: it goes where that triangle's surface goes (the planks of the
    // stairs end on the side of the rail, between the rail's own points). An edge with such an end that lies on that surface rides too.
    const auto on_face = [&](V3 x, const Face& F, float* vw) {   // vw: the steps toward the triangle's second and third corner
        const V3 a = P[size_t(F.v[0])], e1 = P[size_t(F.v[1])] - a, e2 = P[size_t(F.v[2])] - a, d = x - a;
        if (std::fabs(dot(F.n, d)) > k_weld * 1.5f) return false;
        const float d11 = dot(e1, e1), d12 = dot(e1, e2), d22 = dot(e2, e2), x1 = dot(d, e1), x2 = dot(d, e2), den = d11 * d22 - d12 * d12;
        vw[0] = (d22 * x1 - d12 * x2) / den; vw[1] = (d11 * x2 - d12 * x1) / den;
        return vw[0] > -1e-3f && vw[1] > -1e-3f && vw[0] + vw[1] < 1.001f;
    };
    const auto host_of = [&](V3 x, int v0, int v1, float* vw) {   // the triangle x lies on, but none that has both points
        for (size_t h = 0; h < faces.size(); h++) {
            const int* v = faces[h].v;
            if ((v[0] == v0 || v[1] == v0 || v[2] == v0) && (v[0] == v1 || v[1] == v1 || v[2] == v1)) continue;
            if (on_face(x, faces[h], vw)) return int(h);
        }
        return -1;
    };
    std::vector<int> phost(P.size(), -1); std::vector<char> eride(edges.size()); float vw_[2];
    for (const auto& f : faces) for (const int v : f.v) if (phost[size_t(v)] == -1) { const int h = host_of(P[size_t(v)], v, v, vw_); phost[size_t(v)] = h < 0 ? -2 : h; }
    for (size_t r = 0; r < edges.size(); r++) if (phost[size_t(edges[r].a)] >= 0 || phost[size_t(edges[r].b)] >= 0)
        eride[r] = host_of((P[size_t(edges[r].a)] + P[size_t(edges[r].b)]) * 0.5f, edges[r].a, edges[r].b, vw_) >= 0;

    // one normal per smooth part of the surface around a vertex (corner = face * 3 + k)
    std::vector<int> root(faces.size() * 3); for (size_t i = 0; i < root.size(); i++) root[i] = int(i);
    const auto find = [&](int i) { while (root[size_t(i)] != i) i = root[size_t(i)] = root[size_t(root[size_t(i)])]; return i; };
    const auto corner = [&](int f, int v) { for (int k = 0; k < 3; k++) if (faces[size_t(f)].v[k] == v) return f * 3 + k; return f * 3; };
    for (const auto& e : edges) if (e.kind == SMOOTH) for (const int v : {e.a, e.b}) { const int x = find(corner(e.f[0], v)), y = find(corner(e.f[1], v)); root[size_t(std::max(x, y))] = std::min(x, y); }
    std::vector<V3> nrm(faces.size() * 3, V3{0, 0, 0});
    for (size_t f = 0; f < faces.size(); f++) for (int k = 0; k < 3; k++) {
        const V3 o = P[size_t(faces[f].v[k])], a = unit(P[size_t(faces[f].v[(k + 1) % 3])] - o), b = unit(P[size_t(faces[f].v[(k + 2) % 3])] - o);
        const size_t r = size_t(find(int(f) * 3 + k)); nrm[r] = nrm[r] + faces[f].n * std::acos(std::clamp(dot(a, b), -1.0f, 1.0f));
    }
    // the sharp edges that leave each vertex: exactly two that go on nearly straight make a line that is rounded
    std::vector<std::vector<int>> sharp(P.size());
    const auto chains = [&] { for (auto& c : sharp) c.clear(); for (size_t i = 0; i < edges.size(); i++) if (edges[i].kind != SMOOTH && !eride[i]) { sharp[size_t(edges[i].a)].push_back(int(i)); sharp[size_t(edges[i].b)].push_back(int(i)); } };

    // the direction in which edge e leaves its end v (zero: no wish)
    const auto leave = [&](const Edge& e, int v) -> V3 {
        const int w = e.a == v ? e.b : e.a; const V3 chord = P[size_t(w)] - P[size_t(v)];
        if (e.kind == SMOOTH) {
            const V3 n = unit(nrm[size_t(find(corner(e.f[0], v)))]);
            if (dot(n, faces[size_t(e.f[0])].n) < 0.5f || dot(n, faces[size_t(e.f[1])].n) < 0.5f) return {0, 0, 0};   // the tip of a spike stays a tip
            return unit(chord - n * dot(n, chord));
        }
        const auto& s = sharp[size_t(v)]; if (s.size() != 2) return {0, 0, 0};
        const Edge& o = edges[size_t(&edges[size_t(s[0])] == &e ? s[1] : s[0])];
        const V3 back = P[size_t(v)] - P[size_t(o.a == v ? o.b : o.a)];   // from the point before to v
        if (dot(unit(back), unit(chord)) < std::cos(style_of(e).corner_deg * 0.0174533f)) return {0, 0, 0};
        return unit(back * (len(chord) / len(back)) + chord * (len(back) / len(chord)));   // along the circle through the three points
    };
    const auto curves = [&] { chains(); for (auto& e : edges) {
        const V3 a = P[size_t(e.a)], b = P[size_t(e.b)], chord = b - a; const float c = len(chord); const V3 dir = chord * (1 / c);
        e.ca = a + chord * (1 / 3.0f); e.cb = b - chord * (1 / 3.0f); e.straight = true;
        if (e.kind == FIXED || eride[size_t(&e - edges.data())]) continue;
        V3 ta = leave(e, e.a), tb = leave(e, e.b);
        if (dot(ta, dir) < 0.1f) ta = {0, 0, 0};
        if (dot(tb, dir) > -0.1f) tb = {0, 0, 0};
        if (len(ta) == 0 && len(tb) == 0) continue;
        if (len(ta) == 0) ta = (tb - dir * (2 * dot(tb, dir))) * -1.0f;   // one end has no wish: the arc that fits the other end
        if (len(tb) == 0) tb = (ta - dir * (2 * dot(ta, dir))) * -1.0f;
        const auto reach = [&](float cosine) { return 2 * c / (3 * (1 + std::max(cosine, 0.5f))); };   // a round shape's corners give its circle back
        e.ca = a + ta * reach(dot(ta, dir)); e.cb = b + tb * reach(-dot(tb, dir));
        if (style_of(e).level) { e.ca.y = a.y + chord.y / 3; e.cb.y = b.y - chord.y / 3; }
        e.straight = dist_to_segment(e.ca, a, b) < k_straight && dist_to_segment(e.cb, a, b) < k_straight;
        if (e.straight) { e.ca = a + chord * (1 / 3.0f); e.cb = b - chord * (1 / 3.0f); }
    } };
    curves();

    std::vector<V3> at = P;   // where each point is drawn: the points that ride go along, the game's other points stay
    const auto patch = [&](int f, float v, float w) -> V3 {   // a place on a triangle's curved surface
        const Face& F = faces[size_t(f)]; const StageModelStyle& st = styles[F.style]; const float u = 1 - v - w;
        const V3 A = at[size_t(F.v[0])], B = at[size_t(F.v[1])], C = at[size_t(F.v[2])];
        V3 cp[3][2];   // edge k (corner k to k + 1): the control point near k, then the one near k + 1
        for (int i = 0; i < 3; i++) { const Edge& e = edges[size_t(fe[size_t(f) * 3 + size_t(i)])]; const bool fwd = e.a == F.v[i]; cp[i][0] = fwd ? e.ca : e.cb; cp[i][1] = fwd ? e.cb : e.ca; }
        const V3 E = (cp[0][0] + cp[0][1] + cp[1][0] + cp[1][1] + cp[2][0] + cp[2][1]) * (1 / 6.0f), M = (A + B + C) * (1 / 3.0f), mid = E + (E - M) * 0.5f, flat = A * u + B * v + C * w;
        const V3 q = A * (u * u * u) + B * (v * v * v) + C * (w * w * w) + cp[0][0] * (3 * u * u * v) + cp[0][1] * (3 * u * v * v) + cp[1][0] * (3 * v * v * w) + cp[1][1] * (3 * v * w * w) +
                     cp[2][0] * (3 * w * w * u) + cp[2][1] * (3 * w * u * u) + mid * (6 * u * v * w);
        V3 off = (q - flat) * st.strength; const float l = len(off); if (l > st.max_out) off = off * (st.max_out / l);
        return flat + off;
    };
    // It rides where what it lies on leaves its plane (a rail's side that bows out) or where the border it lies on moves; on a surface that only
    // slides along itself (the foot of a step on the round step below) it keeps its own shape
    const auto lifts = [&](V3 x, int v0, int v1) {
        float vw[2]; const int h = host_of(x, v0, v1, vw); if (h < 0) return false;
        const V3 d = patch(h, vw[0], vw[1]) - x; if (std::fabs(dot(faces[size_t(h)].n, d)) > k_straight) return true;
        const float b[3] = {vw[1], 1 - vw[0] - vw[1], vw[0]};   // near 0: on the edge from corner 0, 1, 2
        for (int k = 0; k < 3; k++) if (b[k] < 2e-3f && edges[size_t(fe[size_t(h) * 3 + size_t(k)])].kind != SMOOTH && len(d) > k_straight) return true;
        return false;
    };
    bool fewer = false;
    for (size_t v = 0; v < P.size(); v++) if (phost[v] >= 0 && !lifts(P[v], int(v), int(v))) phost[v] = -2;
    for (size_t r = 0; r < edges.size(); r++) if (eride[r]) {
        const int a = edges[r].a, b = edges[r].b; eride[r] = false;
        for (const float t : {0.25f, 0.5f, 0.75f}) eride[r] = eride[r] || lifts(P[size_t(a)] + (P[size_t(b)] - P[size_t(a)]) * t, a, b);
        fewer = fewer || !eride[r];
    }
    if (fewer) curves();   // those that do not ride after all have a shape of their own
    // `relief`: the picture's own light and dark as shape (light stands out), along the surface's normal. Each point's move is worked out from
    // the point alone (a corner from all its triangles, an edge point from both sides), so neighbours agree and nothing opens.
    struct Height { int w = 0, h = 0; std::vector<float> v; };
    std::unordered_map<const uint8_t*, Height> heights;
    const auto height_of = [&](const StageModelDraw& D) -> const Height* {
        if (!D.luma || D.luma_w < 4 || D.luma_h < 4) return nullptr;
        auto [it, fresh] = heights.try_emplace(D.luma); Height& H = it->second; if (!fresh) return &H;
        const int k = std::max(1, std::max(D.luma_w, D.luma_h) / 128); H.w = D.luma_w / k; H.h = D.luma_h / k;   // a small picture: the shape's detail is no finer
        std::vector<float> a(size_t(H.w * H.h)), b(a.size());
        for (int y = 0; y < H.h; y++) for (int x = 0; x < H.w; x++) { int t = 0; for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) t += D.luma[(y * k + j) * D.luma_w + x * k + i]; a[size_t(y * H.w + x)] = float(t) / float(k * k * 255); }
        const int r = std::max(2, H.w / 8);   // light against the light around it: a bright part of the picture as a whole does not swell
        for (int y = 0; y < H.h; y++) for (int x = 0; x < H.w; x++) { float t = 0; for (int i = -r; i <= r; i++) t += a[size_t(y * H.w + ((x + i) % H.w + H.w) % H.w)]; b[size_t(y * H.w + x)] = t / float(2 * r + 1); }
        H.v.resize(a.size());
        for (int y = 0; y < H.h; y++) for (int x = 0; x < H.w; x++) { float t = 0; for (int i = -r; i <= r; i++) t += b[size_t(((y + i) % H.h + H.h) % H.h * H.w + x)]; H.v[size_t(y * H.w + x)] = a[size_t(y * H.w + x)] - t / float(2 * r + 1); }
        return &H;
    };
    const auto bump = [&](int f, const float* bary) -> float {   // -1..1 at a place of a triangle
        const Face& F = faces[size_t(f)]; const StageModelDraw& D = draws[size_t(F.draw)]; const Height* H = height_of(D); if (!H) return 0;
        const GeGpuVertex* g = &D.tris[F.first];
        const float x = ((g[0].uv[0] * bary[0] + g[1].uv[0] * bary[1] + g[2].uv[0] * bary[2]) * D.uvxf[0] + D.uvxf[2]) * float(H->w) - 0.5f, y = ((g[0].uv[1] * bary[0] + g[1].uv[1] * bary[1] + g[2].uv[1] * bary[2]) * D.uvxf[1] + D.uvxf[3]) * float(H->h) - 0.5f;
        const float fx = std::floor(x), fy = std::floor(y), ax = x - fx, ay = y - fy;
        const auto px = [&](float i, float j) { return H->v[size_t(((int(j) % H->h) + H->h) % H->h * H->w + ((int(i) % H->w) + H->w) % H->w)]; };
        return std::clamp((px(fx, fy) * (1 - ax) * (1 - ay) + px(fx + 1, fy) * ax * (1 - ay) + px(fx, fy + 1) * (1 - ax) * ay + px(fx + 1, fy + 1) * ax * ay) * k_relief_gain, -1.0f, 1.0f);
    };
    const auto wedge = [&](int f, int k) { return unit(nrm[size_t(find(f * 3 + k))]); };
    std::vector<V3> vmove(P.size(), V3{0, 0, 0});   // the corners
    {
        std::vector<V3> n(P.size(), V3{0, 0, 0}); std::vector<float> h(P.size(), 0); std::vector<int> cnt(P.size()); std::vector<char> no(P.size());
        for (size_t i = 0; i < edges.size(); i++) if (edges[i].kind == FIXED || edges[i].faces > 2 || eride[i]) no[size_t(edges[i].a)] = no[size_t(edges[i].b)] = 1;
        for (size_t f = 0; f < faces.size(); f++) for (int k = 0; k < 3; k++) {
            const size_t v = size_t(faces[f].v[k]); float bary[3] = {0, 0, 0}; bary[k] = 1;
            if (styles[faces[f].style].relief <= 0 || phost[v] >= 0) { no[v] = 1; continue; }
            n[v] = n[v] + wedge(int(f), k); h[v] += bump(int(f), bary) * styles[faces[f].style].relief; cnt[v]++;
        }
        for (size_t v = 0; v < P.size(); v++) if (cnt[v] && !no[v]) vmove[v] = unit(n[v]) * (h[v] / float(cnt[v]));
    }
    const auto emove = [&](const Edge& e, float t) -> V3 {   // a point of an edge, t from its first end
        if (e.kind == FIXED || e.faces > 2 || eride[size_t(&e - edges.data())] || style_of(e).relief <= 0) return {0, 0, 0};
        V3 n = {0, 0, 0}; float h = 0;
        for (int i = 0; i < e.faces; i++) {
            const int f = e.f[i]; int ka = 0, kb = 0; for (int k = 0; k < 3; k++) { if (faces[size_t(f)].v[k] == e.a) ka = k; if (faces[size_t(f)].v[k] == e.b) kb = k; }
            float bary[3] = {0, 0, 0}; bary[ka] = 1 - t; bary[kb] = t;
            n = n + unit(wedge(f, ka) * (1 - t) + wedge(f, kb) * t); h += bump(f, bary);
        }
        return unit(n) * (h / float(e.faces) * style_of(e).relief);
    };
    const auto bent = [&](size_t f) { return !(edges[size_t(fe[f * 3])].straight && edges[size_t(fe[f * 3 + 1])].straight && edges[size_t(fe[f * 3 + 2])].straight); };
    for (size_t r = 0; r < edges.size(); r++) if (eride[r]) edges[r].straight = false;
    std::vector<char> curved(faces.size()); std::vector<size_t> ncurved(size_t(nstyles), 0), nflat(size_t(nstyles), 0); std::vector<int> pieces(size_t(nstyles), 1);
    for (size_t f = 0; f < faces.size(); f++) { curved[f] = bent(f); (curved[f] ? ncurved : nflat)[size_t(faces[f].style)]++; }
    for (int k = 0; k < nstyles; k++) {
        int& n = pieces[size_t(k)]; n = std::max(styles[k].n, 1);
        while (n > 1 && ncurved[size_t(k)] * size_t(n) * size_t(n) + nflat[size_t(k)] > size_t(std::max(styles[k].budget, 0))) n--;
    }

    using Step = std::pair<int, int>;   // a place in a triangle's grid: steps toward its second and its third corner, of `pieces`
    const auto snap = [&](int f, Step s) -> Step {   // a straight edge gets no points of its own: the triangle beside it may be a single one
        const int N = pieces[size_t(faces[size_t(f)].style)], a = s.first, b = s.second, u = N - a - b; const int* e = &fe[size_t(f) * 3];
        if (b == 0 && a && u && edges[size_t(e[0])].straight) return {a * 2 >= N ? N : 0, 0};
        if (u == 0 && a && b && edges[size_t(e[1])].straight) return a * 2 >= N ? Step{N, 0} : Step{0, N};
        if (a == 0 && b && u && edges[size_t(e[2])].straight) return {0, b * 2 >= N ? N : 0};
        return s;
    };
    std::function<V3(int, float, float)> surface;
    const auto place = [&](V3 x, int v0, int v1, V3 or_else) -> V3 {   // where the place x of the game's flat triangle is drawn
        float vw[2]; const int h = host_of(x, v0, v1, vw); if (h < 0) return or_else;
        return surface(h, vw[0], vw[1]);
    };
    const auto world = [&](int f, Step s, bool rides = true) -> V3 {   // a grid point of a triangle, in the world (rides false: as what it is, for those that ride on it)
        const Face& F = faces[size_t(f)]; const int N = pieces[size_t(F.style)];
        if (s.first == N) return at[size_t(F.v[1])] + vmove[size_t(F.v[1])];
        if (s.second == N) return at[size_t(F.v[2])] + vmove[size_t(F.v[2])];
        if (s.first == 0 && s.second == 0) return at[size_t(F.v[0])] + vmove[size_t(F.v[0])];
        const float v = float(s.first) / float(N), w = float(s.second) / float(N), u = 1 - v - w;
        const int k = s.second == 0 ? 0 : s.first + s.second == N ? 1 : s.first == 0 ? 2 : -1;   // the edge it is on
        if (styles[F.style].relief > 0) {
            if (k >= 0) { const Edge& e = edges[size_t(fe[size_t(f) * 3 + size_t(k)])]; const float t = k == 0 ? v : k == 1 ? w : u; return patch(f, v, w) + emove(e, e.a == F.v[k] ? t : 1 - t); }
            const float bary[3] = {u, v, w};
            return patch(f, v, w) + unit(wedge(f, 0) * u + wedge(f, 1) * v + wedge(f, 2) * w) * (bump(f, bary) * styles[F.style].relief);
        }
        if (rides && k >= 0 && eride[size_t(fe[size_t(f) * 3 + size_t(k)])]) {
            const int a = F.v[k], b = F.v[(k + 1) % 3]; const float t = k == 0 ? v : k == 1 ? w : u;
            return place(P[size_t(a)] + (P[size_t(b)] - P[size_t(a)]) * t, a, b, at[size_t(a)] + (at[size_t(b)] - at[size_t(a)]) * t);
        }
        return patch(f, v, w);
    };
    surface = [&](int h, float v, float w) -> V3 {   // a place on a triangle as it is drawn: on its flat pieces, so what rides on it lies on them
        const Face& F = faces[size_t(h)]; const int N = pieces[size_t(F.style)];
        if (!curved[size_t(h)] || N < 2) return at[size_t(F.v[0])] * (1 - v - w) + at[size_t(F.v[1])] * v + at[size_t(F.v[2])] * w;
        const float x = std::clamp(v, 0.0f, 1.0f) * float(N), y = std::clamp(w, 0.0f, 1.0f) * float(N);
        const int a = std::min(int(x), N - 1), b = std::max(std::min(int(y), N - 1 - a), 0); const float fa = x - float(a), fb = y - float(b);
        const V3 p10 = world(h, snap(h, {a + 1, b}), false), p01 = world(h, snap(h, {a, b + 1}), false);
        if (fa + fb <= 1 || a + b >= N - 1) return world(h, snap(h, {a, b}), false) * (1 - fa - fb) + p10 * fa + p01 * fb;
        return p10 * (1 - fb) + world(h, snap(h, {a + 1, b + 1}), false) * (fa + fb - 1) + p01 * (1 - fa);
    };
    // shortcut: what rides on a triangle whose own corner or edge rides is placed by that triangle's own shape; more passes when a model needs it
    for (size_t v = 0; v < P.size(); v++) if (phost[v] >= 0) { const V3 q = place(P[v], int(v), int(v), P[v]); if (len(q - P[v]) > 1e-5f) at[v] = q; }
    std::vector<char> gone(P.size()); for (size_t v = 0; v < P.size(); v++) gone[v] = std::memcmp(&at[v], &P0[v], sizeof(V3)) != 0 || len(vmove[v]) > 0;   // not where the game has it
    for (auto& e : edges) {   // the other edges of a point that went along
        const V3 da = at[size_t(e.a)] - P[size_t(e.a)], db = at[size_t(e.b)] - P[size_t(e.b)];
        e.ca = e.ca + da * (2 / 3.0f) + db * (1 / 3.0f); e.cb = e.cb + da * (1 / 3.0f) + db * (2 / 3.0f);
    }
    for (size_t f = 0; f < faces.size(); f++) for (const int v : faces[f].v) if (gone[size_t(v)]) curved[f] = 1;

    // every draw that holds a triangle that changed is written out whole
    std::vector<std::vector<int>> of_draw(draws.size());
    for (size_t f = 0; f < faces.size(); f++) of_draw[size_t(faces[f].draw)].push_back(int(f));
    int made = 0;
    for (size_t d = 0; d < draws.size(); d++) {
        if (std::none_of(of_draw[d].begin(), of_draw[d].end(), [&](int f) { return curved[size_t(f)] && pieces[size_t(faces[size_t(f)].style)] > 1; })) continue;
        auto& D = draws[d]; const float* m = D.world;
        const float det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[3] * (m[1] * m[8] - m[2] * m[7]) + m[6] * (m[1] * m[5] - m[2] * m[4]);
        if (std::fabs(det) < 1e-20f) continue;
        const float inv[9] = {(m[4] * m[8] - m[5] * m[7]) / det, (m[2] * m[7] - m[1] * m[8]) / det, (m[1] * m[5] - m[2] * m[4]) / det,
                              (m[5] * m[6] - m[3] * m[8]) / det, (m[0] * m[8] - m[2] * m[6]) / det, (m[2] * m[3] - m[0] * m[5]) / det,
                              (m[3] * m[7] - m[4] * m[6]) / det, (m[1] * m[6] - m[0] * m[7]) / det, (m[0] * m[4] - m[1] * m[3]) / det};   // column k = inv[3k..]
        std::vector<GeGpuVertex> out; out.reserve(D.tris.size());
        size_t next = 0;   // the chosen faces of a draw come in the order of its triangles
        for (size_t i = 0; i + 2 < D.tris.size(); i += 3) {
            const int f = next < of_draw[d].size() && faces[size_t(of_draw[d][next])].first == i ? of_draw[d][next++] : -1;
            if (f < 0 || !curved[size_t(f)] || pieces[size_t(faces[size_t(f)].style)] < 2) { out.insert(out.end(), D.tris.begin() + long(i), D.tris.begin() + long(i) + 3); continue; }
            const Face& F = faces[size_t(f)]; const GeGpuVertex* g = &D.tris[i]; const int N = pieces[size_t(F.style)];
            // a flat piece that stays in its plane (the top of a disc whose rim becomes round): the picture stays where it was in the world
            const V3 A = at[size_t(F.v[0])], e1 = at[size_t(F.v[1])] - A, e2 = at[size_t(F.v[2])] - A, n = unit(cross(e1, e2));
            const float d11 = dot(e1, e1), d12 = dot(e1, e2), d22 = dot(e2, e2), den = d11 * d22 - d12 * d12;
            bool flat_uv = den > 1e-12f;
            for (int k = 0; k < 3; k++) { const Edge& e = edges[size_t(fe[size_t(f) * 3 + size_t(k)])]; flat_uv = flat_uv && !eride[size_t(&e - edges.data())] && std::fabs(dot(n, e.ca - A)) < 0.001f && std::fabs(dot(n, e.cb - A)) < 0.001f; }
            const auto point = [&](Step s) {
                const int corner = s.first == N ? 1 : s.second == N ? 2 : s.first == 0 && s.second == 0 ? 0 : -1;
                if (corner >= 0 && !gone[size_t(F.v[corner])]) return g[corner];
                float v = float(s.first) / float(N), w = float(s.second) / float(N), u = 1 - v - w; V3 q = world(f, s);
                GeGpuVertex r = g[0];
                for (int k = 0; k < 4; k++) r.color[k] = uint8_t(std::lround(float(g[0].color[k]) * u + float(g[1].color[k]) * v + float(g[2].color[k]) * w));
                if (flat_uv && corner < 0) { const V3 x = q - A; const float x1 = dot(x, e1), x2 = dot(x, e2); v = std::max((d22 * x1 - d12 * x2) / den, 0.0f); w = std::max((d11 * x2 - d12 * x1) / den, 0.0f); u = std::max(1 - v - w, 0.0f); const float sum = u + v + w; u /= sum; v /= sum; w /= sum; }   // (past the old border there is no picture: its last line goes on)
                q = q - V3{m[9], m[10], m[11]};
                r.pos[0] = inv[0] * q.x + inv[3] * q.y + inv[6] * q.z; r.pos[1] = inv[1] * q.x + inv[4] * q.y + inv[7] * q.z; r.pos[2] = inv[2] * q.x + inv[5] * q.y + inv[8] * q.z;
                for (int k = 0; k < 3; k++) r.normal[k] = g[0].normal[k] * u + g[1].normal[k] * v + g[2].normal[k] * w;
                for (int k = 0; k < 2; k++) r.uv[k] = g[0].uv[k] * u + g[1].uv[k] * v + g[2].uv[k] * w;
                return r;
            };
            const auto tri = [&](Step a, Step b, Step c) {
                a = snap(f, a); b = snap(f, b); c = snap(f, c);
                if (a == b || b == c || a == c) return;
                out.push_back(point(a)); out.push_back(point(b)); out.push_back(point(c)); made++;
            };
            for (int a = 0; a < N; a++) for (int b = 0; a + b < N; b++) {
                tri({a, b}, {a + 1, b}, {a, b + 1});
                if (a + b < N - 1) tri({a + 1, b}, {a + 1, b + 1}, {a, b + 1});
            }
        }
        D.out = std::move(out);
    }
    return made;
}

namespace {
// A model: its materials, the part of the world it stands in (the GE's world, the triangle's middle), and how it is made finer.
struct Model { uint64_t tex[4]; float lo[3], hi[3]; StageModelStyle style; };
constexpr float k_all = 1e9f;
constexpr int k_coarse_n = 4;   // the most pieces per edge on the coarse level
const Model k_models[] = {
    // Order's Sanctuary: the two shells, the basin and the stepped disc in the middle
    {{0xa07e3224c4e130e7ull, 0xe9415e578c454048ull, 0xf18715b69a3a088full}, {-7, -1, -7}, {7, 6, 7}, {75, 75, 4, 1, 0.06f, false, 20000}},
    // Order's Sanctuary: the poles with the moons, wherever they stand: round shafts, moons with a round body, caps with a round rim
    {{0xe9415e578c454048ull, 0xf18715b69a3a088full}, {-k_all, -k_all, -k_all}, {k_all, k_all, k_all}, {100, 100, 4, 1, 0.06f, false, 20000, true}},
    // Ultimecia's Castle: the rails of the spiral stairs become sweeps through their own points; the planks follow them, at the heights they had
    {{0xe2f58004ca93d280ull, 0x04337b366238f077ull}, {-k_all, -k_all, -k_all}, {k_all, k_all, k_all}, {50, 50, 4, 1, 0.16f, true, 20000}},
    // Old Chaos Shrine: the two statues above their bases (people stand on those), carved round (even their square fists and knees are one surface), with the shape their picture
    // paints (some of them is in the thrones' picture)
    {{0xb4356540bd29669dull, 0xd7459a739928ca4bull}, {-20, 24.02f, -12}, {-16, 27.5f, 12}, {100, 50, 8, 1, 0.08f, false, 30000, false, 0.8f, 0.05f}},
};
struct Picture { int w = 0, h = 0; std::vector<uint8_t> luma; };
std::mutex g_pictures_lock;
std::unordered_map<uint64_t, std::shared_ptr<const Picture>> g_pictures;
}   // namespace

bool stage_models_wants(uint64_t tex) {
    for (const Model& m : k_models) if (m.style.relief > 0 && std::find(std::begin(m.tex), std::end(m.tex), tex) != std::end(m.tex)) return tex != 0;
    return false;
}

void stage_models_picture(uint64_t tex, const uint8_t* rgba, int w, int h) {
    if (!stage_models_wants(tex) || !rgba || w < 4 || h < 4) return;
    auto p = std::make_shared<Picture>(); p->w = w; p->h = h; p->luma.resize(size_t(w) * size_t(h));
    for (size_t i = 0; i < p->luma.size(); i++) p->luma[i] = uint8_t((rgba[i * 4] * 77 + rgba[i * 4 + 1] * 150 + rgba[i * 4 + 2] * 29) >> 8);
    const std::lock_guard<std::mutex> lock(g_pictures_lock); g_pictures[tex] = std::move(p);
}

void stage_models(std::vector<StageModelDraw>& draws, bool coarse) {
    for (auto& d : draws) d.out.clear();
    constexpr int n = int(std::size(k_models)); StageModelStyle styles[n]; bool any = false;
    for (int k = 0; k < n; k++) { styles[k] = k_models[k].style; if (coarse) styles[k].n = std::min(styles[k].n, k_coarse_n); }
    const auto mine = [](const Model& m, uint64_t tex) { return tex && std::find(std::begin(m.tex), std::end(m.tex), tex) != std::end(m.tex); };
    for (const auto& d : draws) for (const Model& m : k_models) any = any || mine(m, d.tex);
    if (!any) return;
    std::unordered_map<uint64_t, std::shared_ptr<const Picture>> pictures;   // held while the work goes on
    { const std::lock_guard<std::mutex> lock(g_pictures_lock); pictures = g_pictures; }
    for (auto& d : draws) if (const auto it = pictures.find(d.tex); it != pictures.end()) { d.luma = it->second->luma.data(); d.luma_w = it->second->w; d.luma_h = it->second->h; }
    stage_model_refine(draws, styles, n, [&](const StageModelDraw& d, size_t, const float* c) {   // the first model that has the triangle
        for (int k = 0; k < n; k++) { const Model& m = k_models[k]; if (mine(m, d.tex) && c[0] >= m.lo[0] && c[1] >= m.lo[1] && c[2] >= m.lo[2] && c[0] <= m.hi[0] && c[1] <= m.hi[1] && c[2] <= m.hi[2]) return k; }
        return -1;
    });
    for (auto& d : draws) { d.luma = nullptr; d.luma_w = d.luma_h = 0; }
}
