// games/dissidia/runtime/stage_models.cpp - see stage_models.h. Each triangle of a model becomes a cubic patch (as in "curved PN
// triangles") whose edge curves are worked out once per edge from both of its sides, so neighbours always agree and nothing opens up.
#include "stage_models.h"
#include <algorithm>
#include <cmath>
#include <iterator>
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
    for (size_t i = 0; i < edges.size(); i++) if (edges[i].kind != SMOOTH) { sharp[size_t(edges[i].a)].push_back(int(i)); sharp[size_t(edges[i].b)].push_back(int(i)); }

    // the direction in which edge e leaves its end v (zero: no wish)
    const auto leave = [&](const Edge& e, int v) -> V3 {
        const int w = e.a == v ? e.b : e.a; const V3 chord = P[size_t(w)] - P[size_t(v)];
        if (e.kind == SMOOTH) { const V3 n = unit(nrm[size_t(find(corner(e.f[0], v)))]); return unit(chord - n * dot(n, chord)); }
        const auto& s = sharp[size_t(v)]; if (s.size() != 2) return {0, 0, 0};
        const Edge& o = edges[size_t(&edges[size_t(s[0])] == &e ? s[1] : s[0])];
        const V3 back = P[size_t(v)] - P[size_t(o.a == v ? o.b : o.a)];   // from the point before to v
        if (dot(unit(back), unit(chord)) < std::cos(style_of(e).corner_deg * 0.0174533f)) return {0, 0, 0};
        return unit(back * (len(chord) / len(back)) + chord * (len(back) / len(chord)));   // along the circle through the three points
    };
    for (auto& e : edges) {
        const V3 a = P[size_t(e.a)], b = P[size_t(e.b)], chord = b - a; const float c = len(chord); const V3 dir = chord * (1 / c);
        e.ca = a + chord * (1 / 3.0f); e.cb = b - chord * (1 / 3.0f);
        if (e.kind == FIXED) continue;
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
    }

    std::vector<char> curved(faces.size()); std::vector<size_t> ncurved(size_t(nstyles), 0), nflat(size_t(nstyles), 0); std::vector<int> pieces(size_t(nstyles), 1);
    for (size_t f = 0; f < faces.size(); f++) { curved[f] = !(edges[size_t(fe[f * 3])].straight && edges[size_t(fe[f * 3 + 1])].straight && edges[size_t(fe[f * 3 + 2])].straight); (curved[f] ? ncurved : nflat)[size_t(faces[f].style)]++; }
    for (int k = 0; k < nstyles; k++) {
        int& n = pieces[size_t(k)]; n = std::max(styles[k].n, 1);
        while (n > 1 && ncurved[size_t(k)] * size_t(n) * size_t(n) + nflat[size_t(k)] > size_t(std::max(styles[k].budget, 0))) n--;
    }

    // every draw that holds a chosen triangle is written out whole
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
            const Face& F = faces[size_t(f)]; const GeGpuVertex* g = &D.tris[i]; const StageModelStyle& st = styles[F.style]; const int N = pieces[size_t(F.style)];
            const V3 A = P[size_t(F.v[0])], B = P[size_t(F.v[1])], C = P[size_t(F.v[2])];
            V3 cp[3][2]; bool line[3];   // edge k (corner k to k + 1): the control point near k, then the one near k + 1
            for (int k = 0; k < 3; k++) { const Edge& e = edges[size_t(fe[size_t(f) * 3 + size_t(k)])]; const bool fwd = e.a == F.v[k]; cp[k][0] = fwd ? e.ca : e.cb; cp[k][1] = fwd ? e.cb : e.ca; line[k] = e.straight; }
            const V3 E = (cp[0][0] + cp[0][1] + cp[1][0] + cp[1][1] + cp[2][0] + cp[2][1]) * (1 / 6.0f), M = (A + B + C) * (1 / 3.0f), mid = E + (E - M) * 0.5f;
            const auto fix = [&](int a, int b) -> std::pair<int, int> {   // (a, b): steps toward B and toward C. A straight edge gets no points of its own: the triangle beside it may be a single one
                const int u = N - a - b;
                if (b == 0 && a && u && line[0]) return {a * 2 >= N ? N : 0, 0};             // on A-B
                if (u == 0 && a && b && line[1]) return a * 2 >= N ? std::pair<int, int>{N, 0} : std::pair<int, int>{0, N};   // on B-C
                if (a == 0 && b && u && line[2]) return {0, b * 2 >= N ? N : 0};             // on C-A
                return {a, b};
            };
            const auto point = [&](std::pair<int, int> ab) {
                const float v = float(ab.first) / float(N), w = float(ab.second) / float(N), u = 1 - v - w;
                if (ab.first == N) return g[1];
                if (ab.second == N) return g[2];
                if (ab.first == 0 && ab.second == 0) return g[0];
                const V3 flat = A * u + B * v + C * w;
                V3 q = A * (u * u * u) + B * (v * v * v) + C * (w * w * w) + cp[0][0] * (3 * u * u * v) + cp[0][1] * (3 * u * v * v) + cp[1][0] * (3 * v * v * w) + cp[1][1] * (3 * v * w * w) +
                       cp[2][0] * (3 * w * w * u) + cp[2][1] * (3 * w * u * u) + mid * (6 * u * v * w);
                V3 off = (q - flat) * st.strength; const float l = len(off); if (l > st.max_out) off = off * (st.max_out / l);
                q = flat + off - V3{m[9], m[10], m[11]};
                GeGpuVertex r = g[0];
                r.pos[0] = inv[0] * q.x + inv[3] * q.y + inv[6] * q.z; r.pos[1] = inv[1] * q.x + inv[4] * q.y + inv[7] * q.z; r.pos[2] = inv[2] * q.x + inv[5] * q.y + inv[8] * q.z;
                for (int k = 0; k < 3; k++) r.normal[k] = g[0].normal[k] * u + g[1].normal[k] * v + g[2].normal[k] * w;
                for (int k = 0; k < 2; k++) r.uv[k] = g[0].uv[k] * u + g[1].uv[k] * v + g[2].uv[k] * w;
                for (int k = 0; k < 4; k++) r.color[k] = uint8_t(std::lround(float(g[0].color[k]) * u + float(g[1].color[k]) * v + float(g[2].color[k]) * w));
                return r;
            };
            const auto tri = [&](std::pair<int, int> a, std::pair<int, int> b, std::pair<int, int> c) {
                a = fix(a.first, a.second); b = fix(b.first, b.second); c = fix(c.first, c.second);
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
const Model k_models[] = {
    // Order's Sanctuary: the two shells, the basin and the stepped disc in the middle
    {{0xa07e3224c4e130e7ull, 0xe9415e578c454048ull, 0xf18715b69a3a088full}, {-7, -1, -7}, {7, 6, 7}, {50, 50, 4, 1, 0.06f, false, 20000}},
    // Order's Sanctuary: the poles with the moons, wherever they stand
    {{0xe9415e578c454048ull, 0xf18715b69a3a088full}, {-k_all, -k_all, -k_all}, {k_all, k_all, k_all}, {50, 50, 4, 1, 0.06f, false, 20000}},
    // Ultimecia's Castle: the rails of the spiral stairs become sweeps through their own points; the planks follow them, at the heights they had
    {{0xe2f58004ca93d280ull, 0x04337b366238f077ull}, {-k_all, -k_all, -k_all}, {k_all, k_all, k_all}, {50, 50, 4, 1, 0.16f, true, 20000}},
    // Old Chaos Shrine: the two statues (carved round: even their square fists and knees are one surface) and what of them is in the thrones' picture
    {{0xb4356540bd29669dull}, {-20, 22.5f, -12}, {-16, 27.5f, 12}, {100, 50, 5, 0.6f, 0.06f, false, 20000}},
    {{0xd7459a739928ca4bull}, {-20, 22.5f, -12}, {-16, 27.5f, 12}, {60, 50, 4, 1, 0.06f, false, 20000}},
};
}   // namespace

void stage_models(std::vector<StageModelDraw>& draws) {
    for (auto& d : draws) d.out.clear();
    constexpr int n = int(std::size(k_models)); StageModelStyle styles[n]; bool any = false;
    for (int k = 0; k < n; k++) styles[k] = k_models[k].style;
    const auto mine = [](const Model& m, uint64_t tex) { return tex && std::find(std::begin(m.tex), std::end(m.tex), tex) != std::end(m.tex); };
    for (const auto& d : draws) for (const Model& m : k_models) any = any || mine(m, d.tex);
    if (!any) return;
    stage_model_refine(draws, styles, n, [&](const StageModelDraw& d, size_t, const float* c) {   // the first model that has the triangle
        for (int k = 0; k < n; k++) { const Model& m = k_models[k]; if (mine(m, d.tex) && c[0] >= m.lo[0] && c[1] >= m.lo[1] && c[2] >= m.lo[2] && c[0] <= m.hi[0] && c[1] <= m.hi[1] && c[2] <= m.hi[2]) return k; }
        return -1;
    });
}
