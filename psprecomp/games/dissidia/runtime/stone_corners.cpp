#include "stone_corners.h"
#include "psp_relief_height.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace {
constexpr float ROUND = 0.22f, LEAST = 0.045f;  // radius of a rounded edge: smaller ones do not show
constexpr float BLADE = -0.75f, BENT = 0.8f;    // the cosine between the two walls' normals: below it is a blade and stays sharp, above only a bend
constexpr float NEAR = 0.015f;                  // the file rounds the same point a little differently in every mesh
constexpr float CELL = 0.5f, SLOPE = 0.35f;     // SLOPE: how fast the radius may change along an edge
constexpr float REACH = (ROUND - LEAST) / SLOPE;

// Solid materials without a relief rule whose edges are rounded too. Left out on purpose: crystal, water, lava, sky, light, leaves.
constexpr uint64_t k_solid[] = {
    /* fiv00 */ 0xeeff11e537eb4687ull,
    /* nin00 */ 0x7f50e139b1b59952ull, 0xe094a5d34ca38f3full,
    /* org00 */ 0xc91aaa1105377589ull, 0x3e66fe86c09168e7ull,
    /* org50 */ 0xa86f83e7d6190d72ull,
    /* sev00 */ 0x87217f0cfc828aa6ull,
    /* one00 */ 0x2de26e62083a11b6ull,   // clouds painted on flat breaks (the fallen pillars): with a relief rule they swam when the camera moved
    /* ten00 */ 0x0ccb68e1810e9493ull, 0x953fcce62635ceaaull, 0xbeae3b3cdc33c754ull, 0xdff743919d026b6full, 0x74afdd2ab8d2a713ull,
    /* thn00 */ 0x909afd982a3176f8ull, 0x44548d3da6c87a2cull, 0xc501c4506f713d48ull, 0x1a40f7c3d1db3062ull, 0x5e3d837a9cda26fbull, 0x1f1409c5a01e7011ull, 0xa7b9494721f4ab4eull, 0x151b684600b04351ull, 0xd23b6ed37300e7faull, 0x6abe6c46ece1c303ull, 0x4d3a9cd7b21284caull, 0xbcd2789458ed0783ull,
    /* thr00 */ 0x31bea33f782a8f19ull, 0x1478272058b7beffull, 0x7154b99d598003b0ull, 0x25333767961fb9baull,
    /* twe00 */ 0xb3b0cb4878cd5ed4ull, 0x6d9eb3eac9a5a738ull,
    /* vsi00 */ 0x5e4792db728955adull,
};
// Materials with a relief rule that stay sharp: crystal, and the castle's gears
constexpr uint64_t k_sharp[] = {/* vtw00 */ 0x42f11048c387c48eull, /* nin00 */ 0x0ce5c861f1199404ull, 0x4a60a4266ad85fd4ull,
    /* nin00, crystal */ 0x4574e1d51bf48a33ull, 0x747433f4cfbe9101ull, 0x2110fd3b196474f6ull};

struct V3 { float x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float len(V3 a) { return std::sqrt(dot(a, a)); }
V3 place(const float* m, const float* p) { return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]}; }

int cell(float f, float size = CELL) { return int(std::floor(f / size)); }
uint64_t cell_key(int x, int y, int z) { return uint64_t(x & 0x1FFFFF) << 42 | uint64_t(y & 0x1FFFFF) << 21 | uint64_t(z & 0x1FFFFF); }
template <class F> void cells(V3 lo, V3 hi, F f, float c = CELL) { for (int x = cell(lo.x, c); x <= cell(hi.x, c); x++) for (int y = cell(lo.y, c); y <= cell(hi.y, c); y++) for (int z = cell(lo.z, c); z <= cell(hi.z, c); z++) f(cell_key(x, y, z)); }
V3 low(V3 a, V3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
V3 high(V3 a, V3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
// The cells within e of the line from a to b (not a point), and some around them: through its longest direction, one layer at a time, so no cell comes twice
template <class F> void cells_along(V3 a, V3 b, float e, float size, F f) {
    const V3 d = b - a; const float D[3] = {d.x, d.y, d.z}, A[3] = {a.x, a.y, a.z}; const int u = std::fabs(D[0]) >= std::fabs(D[1]) && std::fabs(D[0]) >= std::fabs(D[2]) ? 0 : std::fabs(D[1]) >= std::fabs(D[2]) ? 1 : 2;
    const float from = std::min(A[u], A[u] + D[u]) - e, till = std::max(A[u], A[u] + D[u]) + e;
    for (int c = cell(from, size); c <= cell(till, size); c++) {
        const float t0 = std::clamp((float(c) * size - e - A[u]) / D[u], 0.f, 1.f), t1 = std::clamp((float(c + 1) * size + e - A[u]) / D[u], 0.f, 1.f); int lo[3], hi[3];
        for (int k = 0; k < 3; k++) { const float x = A[k] + D[k] * t0, y = A[k] + D[k] * t1; lo[k] = k == u ? c : cell(std::min(x, y) - e, size); hi[k] = k == u ? c : cell(std::max(x, y) + e, size); }
        for (int x = lo[0]; x <= hi[0]; x++) for (int y = lo[1]; y <= hi[1]; y++) for (int z = lo[2]; z <= hi[2]; z++) f(x, y, z);
    }
}

// Lists by cell. (Most cells on a line's way are empty, and a stage asks for ten million: a table without chains answers those at once)
struct Grid {
    static constexpr uint64_t NONE = ~0ull;
    std::vector<uint64_t> key = std::vector<uint64_t>(1024, NONE); std::vector<uint32_t> at = std::vector<uint32_t>(1024); std::vector<std::vector<uint32_t>> lists;
    size_t slot(uint64_t k) const { size_t i = (k * 0x9E3779B97F4A7C15ull) >> 32 & (key.size() - 1); while (key[i] != NONE && key[i] != k) i = (i + 1) & (key.size() - 1); return i; }
    const std::vector<uint32_t>* find(uint64_t k) const { const size_t i = slot(k); return key[i] == NONE ? nullptr : &lists[at[i]]; }
    void add(uint64_t k, uint32_t v) {
        size_t i = slot(k);
        if (key[i] == NONE) {
            if (lists.size() * 4 >= key.size()) { Grid g; g.key.assign(key.size() * 2, NONE); g.at.resize(key.size() * 2); for (size_t j = 0; j < key.size(); j++) if (key[j] != NONE) { const size_t n = g.slot(key[j]); g.key[n] = key[j]; g.at[n] = at[j]; } key.swap(g.key); at.swap(g.at); i = slot(k); }
            key[i] = k; at[i] = uint32_t(lists.size()); lists.emplace_back();
        }
        lists[at[i]].push_back(v);
    }
    void clear() { key.assign(key.size(), NONE); lists.clear(); }
};

struct Points {
    float near = NEAR, size = CELL;
    std::vector<V3> p; Grid at;
    uint32_t weld(V3 q) {
        uint32_t id = ~0u; const V3 e{near, near, near};
        cells(q - e, q + e, [&](uint64_t k) { if (id == ~0u) if (const auto* l = at.find(k)) for (uint32_t i : *l) if (const V3 d = p[i] - q; dot(d, d) < near * near) { id = i; return; } }, size);
        if (id != ~0u) return id;
        at.add(cell_key(cell(q.x, size), cell(q.y, size), cell(q.z, size)), uint32_t(p.size())); p.push_back(q);
        return uint32_t(p.size() - 1);
    }
    // the points on the way from a to b, without the ends: how far along (0..1), id
    void between(V3 a, V3 b, std::vector<std::pair<float, uint32_t>>& out) const {
        out.clear();
        const V3 d = b - a; const float l = len(d); if (l < 4 * near) return;
        cells_along(a, b, near, size, [&](int x, int y, int z) {
            if (const auto* in = at.find(cell_key(x, y, z))) for (uint32_t i : *in) {
                const float t = dot(p[i] - a, d) / (l * l); if (t * l < 2 * near || (1 - t) * l < 2 * near) continue;
                if (const V3 off = p[i] - (a + d * t); dot(off, off) < near * near) out.push_back({t, i});
            }
        });
        std::sort(out.begin(), out.end()); out.erase(std::unique(out.begin(), out.end()), out.end());
    }
};

// One wall at an edge. in: away from the edge on the wall; full: the length of the triangle's own edge; color: at the end with the lower id and the other
struct Side { V3 n, in; float width, full; float color[2][3]; bool solid; };
struct Cut { V3 a, b, up; float length; V3 n[2], in[2]; float color[2][2][3]; uint32_t id[2]; float turn, r, tan, reach; int thing; bool stops[2] = {true, true}; };   // an edge to round; reach: how far from it points move; thing: which connected thing it belongs to; stops: no other one carries it on at that end

struct Field {
    static constexpr size_t KNOWN = 1 << 16;
    struct Known { V3 p, to; int thing = 0; uint32_t time = 0; };
    mutable std::vector<Known> known = std::vector<Known>(KNOWN); uint32_t time = 0;
    std::vector<Cut> cuts; Grid at;
    const std::vector<uint32_t>& near(V3 p) const { static const std::vector<uint32_t> none; const auto* l = at.find(cell_key(cell(p.x), cell(p.y), cell(p.z))); return l ? *l : none; }
    static float away(const Cut& c, V3 p, float* h = nullptr) { const float t = dot(p - c.a, c.up); if (h) *h = t; return len(p - (c.a + c.up * std::clamp(t, 0.f, c.length))); }
    // The radius there: that of the nearest edges, going over smoothly into a smaller one's
    // (thing: only that one's edges count; -1 = all)
    float radius(V3 p, int thing) const { float r = ROUND; for (uint32_t i : near(p)) { const Cut& c = cuts[i]; if (c.r < r && (thing < 0 || c.thing == thing)) r = std::min(r, c.r + SLOPE * away(c, p)); } return r; }
    static bool joined(const Cut& a, const Cut& b) {   // two edges of the same convex tip (or one edge in two pieces)
        for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) if (a.id[i] == b.id[j]) {
            const V3 da = i ? a.up * -1.f : a.up, db = j ? b.up * -1.f : b.up; bool ok = true;
            for (int k = 0; k < 2; k++) ok = ok && dot(db, a.n[k]) < 0.05f && dot(da, b.n[k]) < 0.05f;
            if (ok) return true;
        }
        return false;
    }
    // Where a point goes. The same points come many times (every triangle around them, every split, every pass): kept until the cuts change
    V3 move(V3 p, int thing) const {
        uint32_t b[3]; std::memcpy(b, &p, sizeof b);
        Known& k = known[((b[0] * 0x9E3779B1u) ^ (b[1] * 0x85EBCA77u) ^ (b[2] * 0xC2B2AE3Du) ^ uint32_t(thing)) >> 7 & (KNOWN - 1)];
        if (k.time != time || k.thing != thing || std::memcmp(&k.p, &p, sizeof p) != 0) k = {p, find(p, thing), thing, time};
        return k.to;
    }
    void changed() { time++; }
    V3 find(V3 p, int thing) const {
        struct Hit { const Cut* c; float h, reach; int group; };
        Hit hit[24]; int n = 0; const std::vector<uint32_t>& list = near(p);
        if (list.empty()) return {};
        const float r = radius(p, thing);
        for (uint32_t i : list) { const Cut& c = cuts[i]; if (thing >= 0 && c.thing != thing) continue; float h; const float reach = std::max(1.f, c.tan) * r * 1.15f + 0.02f; if (n < 24 && away(c, p, &h) < reach) { hit[n] = {&c, h, reach, n}; n++; } }
        for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (hit[i].group != hit[j].group && joined(*hit[i].c, *hit[j].c)) { const int g = hit[i].group; for (int k = 0; k < n; k++) if (hit[k].group == g) hit[k].group = hit[j].group; }
        V3 to[24]; float much[24]; int groups = 0;
        for (int g = 0; g < n; g++) {
            V3 N[12]; float D[12]; int m = 0; float fade = 0;   // the walls of this tip: N . x <= D
            for (int i = 0; i < n; i++) if (hit[i].group == g) {
                const Hit& q = hit[i]; fade = std::max(fade, 1.f - 2.f * std::max({0.f, -q.h, q.h - q.c->length}) / q.reach);
                for (int k = 0; k < 2 && m < 12; k++) { bool have = false; for (int j = 0; j < m; j++) have = have || dot(N[j], q.c->n[k]) > 0.9995f; if (!have) { N[m] = q.c->n[k]; D[m++] = dot(q.c->n[k], q.c->a); } }
            }
            if (!m || fade <= 0.f) continue;
            float over = -1e9f; for (int j = 0; j < m; j++) over = std::max(over, dot(N[j], p) - D[j]);
            fade *= std::clamp((0.15f - over) / 0.1f, 0.f, 1.f);   // things that stand off the wall are not its corner
            if (fade <= 0.f) continue;
            // the ball of radius r that touches the walls from inside, as near to p as it gets: p goes to the ball
            V3 c = p; float best = 1e9f; const auto offer = [&](V3 q) { const float d = len(q - p); if (d >= best) return; for (int j = 0; j < m; j++) if (dot(N[j], q) - D[j] + r > 1e-4f) return; best = d; c = q; };
            offer(p);
            const auto depth = [&](int j) { return dot(N[j], p) - D[j] + r; };
            for (int i = 0; i < m; i++) {
                offer(p - N[i] * depth(i));
                for (int j = 0; j < i; j++) {
                    const float k = dot(N[i], N[j]), det = 1 - k * k; if (det < 1e-5f) continue;
                    offer(p - N[i] * ((depth(i) - k * depth(j)) / det) - N[j] * ((depth(j) - k * depth(i)) / det));
                    for (int l = 0; l < j; l++) { const V3 x = cross(N[j], N[l]); const float vol = dot(N[i], x); if (std::fabs(vol) < 1e-3f) continue; offer(p - (x * depth(i) + cross(N[l], N[i]) * depth(j) + cross(N[i], N[j]) * depth(l)) * (1.f / vol)); }
                }
            }
            const V3 d = p - c; const float l = len(d); if (best > 1e8f || l < 1e-6f) continue;
            float gauge = 0; for (int j = 0; j < m; j++) gauge = std::max(gauge, dot(N[j], d) / r);
            const V3 g_ = d * ((gauge * r / l - 1.f) * fade); if (const float a = len(g_); a > 1e-6f) { to[groups] = g_ * (1.f / a); much[groups++] = a; }
        }
        // corners that do not make one convex tip: far enough for each of them. (Two that pull the same way are not added up, two across each other are.)
        V3 sum; for (int pass = 0; pass < (groups > 1 ? 16 : 1); pass++) for (int g = 0; g < groups; g++) if (const float lack = much[g] - dot(sum, to[g]); lack > 0) sum = sum + to[g] * lack;
        float most = 0; for (int g = 0; g < groups; g++) most = std::max(most, much[g]);
        if (const float l = len(sum); l > 1.5f * most) sum = sum * (1.5f * most / l);   // (a thin part between two corners that pull against each other)
        return sum;
    }
};
}  // namespace

bool stone_solid(uint64_t tex) {
    static const std::unordered_set<uint64_t> solid = [] {   // every solid material that surface relief knows, and k_solid
        std::unordered_set<uint64_t> s(std::begin(k_solid), std::end(k_solid)); std::istringstream in(psp_relief_builtin()); std::string l; uint64_t id; ReliefRule r;
        while (std::getline(in, l)) if (psp_relief_parse(l, &id, &r) && r.kind != ReliefRule::Crystal) s.insert(id);
        for (uint64_t t : k_sharp) s.erase(t);
        return s;
    }();
    return solid.count(tex) != 0;
}

std::vector<std::vector<GeGpuVertex>> round_corners(std::vector<StageDraw> draws, std::vector<std::vector<uint8_t>>* moved) {
    std::vector<std::vector<GeGpuVertex>> out(draws.size());
    if (moved) moved->assign(draws.size(), {});
    struct Tri { V3 p[3], n; uint32_t id[3]; };
    std::vector<std::vector<Tri>> tris(draws.size()); std::vector<float> side(draws.size());
    Points pts;
    for (size_t d = 0; d < draws.size(); d++) {
        StageDraw& D = draws[d]; const float* m = D.world;
        side[d] = dot(V3{m[0], m[1], m[2]}, cross(V3{m[3], m[4], m[5]}, V3{m[6], m[7], m[8]})) < 0 ? -1.f : 1.f;   // a mirrored part
        for (size_t i = 0; i + 2 < D.v.size(); i += 3) {
            Tri t; for (size_t k = 0; k < 3; k++) { t.p[k] = place(m, D.v[i + k].pos); t.id[k] = pts.weld(t.p[k]); }
            // the same triangle in two layers of water, listed from different corners on, must give the same pieces, or one layer hides the other: from its first point on
            const long first = std::min_element(t.id, t.id + 3) - t.id; const auto at = D.v.begin() + long(i); std::rotate(at, at + first, at + 3); std::rotate(t.p, t.p + first, t.p + 3); std::rotate(t.id, t.id + first, t.id + 3);
            t.n = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]); const float size = len(t.n);
            t.n = size > 1e-6f ? t.n * (side[d] / size) : V3{};
            tris[d].push_back(t);
        }
    }
    // The walls at each edge. A long edge is taken in pieces where other meshes have points on it.
    std::vector<uint32_t> thing(pts.p.size()); for (uint32_t i = 0; i < thing.size(); i++) thing[i] = i;   // what is connected; two things that only stick into each other have nothing to do with each other
    const auto root = [&](uint32_t i) { while (thing[i] != i) i = thing[i] = thing[thing[i]]; return i; };
    std::map<std::pair<uint32_t, uint32_t>, std::vector<Side>> sides; std::vector<std::pair<float, uint32_t>> on;
    for (size_t d = 0; d < draws.size(); d++) for (size_t i = 0; i < tris[d].size(); i++) {
        const Tri& t = tris[d][i]; if (dot(t.n, t.n) == 0) continue;
        thing[root(t.id[1])] = root(t.id[0]); thing[root(t.id[2])] = root(t.id[0]);
        for (int e = 0; e < 3; e++) {
            const int f = (e + 1) % 3, o = (e + 2) % 3; const V3 along = t.p[f] - t.p[e]; const float l = len(along); if (l < 0.04f) continue;
            const V3 up = along * (1.f / l); V3 in = t.p[o] - t.p[e]; in = in - up * dot(in, up); const float width = len(in); if (width < 0.04f) continue;
            pts.between(t.p[e], t.p[f], on); on.insert(on.begin(), {0.f, t.id[e]}); on.push_back({1.f, t.id[f]});
            for (const auto& q : on) thing[root(q.second)] = root(t.id[0]);
            for (size_t k = 0; k + 1 < on.size(); k++) {
                uint32_t a = on[k].second, b = on[k + 1].second; if (a == b) continue;
                Side s{t.n, in * (1.f / width), width, l, {}, draws[d].solid};
                for (int q = 0; q < 2; q++) for (int c = 0; c < 3; c++) { const float A = draws[d].v[i * 3 + size_t(e)].color[c], B = draws[d].v[i * 3 + size_t(f)].color[c]; s.color[(a > b) != (q == 1)][c] = A + (B - A) * on[k + size_t(q)].first; }
                auto& list = sides[{std::min(a, b), std::max(a, b)}]; if (list.size() < 8) list.push_back(s);
            }
        }
    }
    Field field; std::unordered_map<uint32_t, std::vector<uint32_t>> ends;
    for (const auto& [key, list] : sides) {
        bool found = false;
        for (size_t i = 0; i < list.size() && !found; i++) for (size_t j = 0; j < i && !found; j++) {
            const Side &s = list[i], &o = list[j]; const float c = dot(s.n, o.n);
            if (!s.solid || !o.solid || c < BLADE || c > BENT || dot(o.in, s.n) > -0.3f || dot(s.in, o.n) > -0.3f) continue;   // each wall runs away behind the other
            bool taken = false; for (const Side& q : list) taken = taken || dot(q.in, s.n) > 0.1f || dot(q.in, o.n) > 0.1f;   // something goes on from this edge outside the corner: a longer wall, a stair, a plate
            if (taken) break;
            Cut k; k.id[0] = key.first; k.id[1] = key.second; k.a = pts.p[key.first]; k.b = pts.p[key.second]; k.length = len(k.b - k.a); k.up = (k.b - k.a) * (1.f / k.length);
            k.n[0] = s.n; k.n[1] = o.n; k.in[0] = s.in; k.in[1] = o.in; std::memcpy(k.color[0], s.color, sizeof s.color); std::memcpy(k.color[1], o.color, sizeof o.color);
            k.turn = std::acos(c); k.tan = std::tan(k.turn / 2); k.r = std::min(ROUND, std::min(0.4f, 0.35f * std::min(s.width, o.width)) / k.tan); k.reach = std::min(s.full, o.full);
            field.cuts.push_back(k); found = true;
        }
    }
    if (field.cuts.empty()) return out;
    std::unordered_set<uint32_t> own; for (Cut& c : field.cuts) { c.thing = int(root(c.id[0])); own.insert(uint32_t(c.thing)); }
    const auto of = [&](const auto& t) { const uint32_t r = root(t.id[0]); return own.count(r) ? int(r) : -1; };   // a thing without corners of its own (a painting on a wall) goes along with any
    for (size_t i = 0; i < field.cuts.size(); i++) for (uint32_t id : field.cuts[i].id) ends[id].push_back(uint32_t(i));
    for (size_t i = 0; i < field.cuts.size(); i++) {   // a short edge gets a small radius, unless others carry it on
        Cut& c = field.cuts[i]; int more = 0;
        for (int e = 0; e < 2; e++) for (uint32_t j : ends[c.id[e]]) if (j != i) { const Cut& o = field.cuts[j]; const V3 dir = o.id[0] == c.id[e] ? o.up : o.up * -1.f; if (dot(dir, e ? c.up : c.up * -1.f) > 0.7f) { more++; c.stops[e] = false; break; } }
        if (more < 2) c.r = std::min(c.r, (more ? 0.7f : 0.35f) * c.reach / std::max(1.f, c.tan));
    }
    const auto apart = [](const Cut& c, const V3* p, size_t n, size_t step) {   // is the piece out of the edge's reach?
        bool below = true, above = true, in0 = true, in1 = true, deep0 = true, deep1 = true, out0 = true, out1 = true;
        for (size_t k = 0; k < n; k++) {
            const V3 q = *reinterpret_cast<const V3*>(reinterpret_cast<const char*>(p) + k * step) - c.a; const float h = dot(q, c.up), x0 = dot(q, c.n[0]), x1 = dot(q, c.n[1]);
            below = below && h <= -c.reach; above = above && h >= c.length + c.reach; in0 = in0 && dot(q, c.in[0]) >= c.reach - 1e-4f; in1 = in1 && dot(q, c.in[1]) >= c.reach - 1e-4f;
            deep0 = deep0 && x0 <= -c.reach; deep1 = deep1 && x1 <= -c.reach; out0 = out0 && x0 >= 0.15f; out1 = out1 && x1 >= 0.15f;
        }
        return below || above || in0 || in1 || deep0 || deep1 || out0 || out1;
    };
    const auto near_cuts = [&](const V3* p, int thing, std::vector<uint32_t>& close) {   // the edges a triangle is in reach of
        close.clear();
        const V3 lo = low(low(p[0], p[1]), p[2]), hi = high(high(p[0], p[1]), p[2]);
        // (a big triangle covers many cells: go through the edges instead)
        const double box = double(cell(hi.x) - cell(lo.x) + 1) * (cell(hi.y) - cell(lo.y) + 1) * (cell(hi.z) - cell(lo.z) + 1);
        const auto take = [&](uint32_t e) { const Cut& c = field.cuts[e]; if (thing >= 0 && c.thing != thing) return; const V3 a = low(c.a, c.b), b = high(c.a, c.b); const float g = c.reach; if (a.x - g > hi.x || a.y - g > hi.y || a.z - g > hi.z || b.x + g < lo.x || b.y + g < lo.y || b.z + g < lo.z || apart(c, p, 3, sizeof(V3))) return; close.push_back(e); };
        if (box > double(field.cuts.size())) for (uint32_t e = 0; e < field.cuts.size(); e++) take(e);
        else { cells(lo, hi, [&](uint64_t k) { if (const auto* l = field.at.find(k)) for (uint32_t e : *l) take(e); }); std::sort(close.begin(), close.end()); close.erase(std::unique(close.begin(), close.end()), close.end()); }
    };
    struct Corner { float w[3]; V3 p; };   // of a triangle's piece: how much of each vertex
    using Poly = std::vector<Corner>;
    std::vector<uint32_t> close; std::vector<Poly> now, next;
    std::vector<std::vector<std::vector<Poly>>> cut(draws.size());   // by draw and triangle: its pieces, none = whole
    Points all; all.near = 0.002f; all.size = 0.3f;                                  // every corner of every piece
    for (int pass = 0; pass < 4; pass++) {
        bool tangled = false; field.at.clear();
        std::vector<std::pair<V3, V3>> again;   // later passes: only around the edges that were given up
        if (pass) for (const Cut& c : field.cuts) if (c.r == 0) { const V3 g{0.8f, 0.8f, 0.8f}; again.push_back({low(c.a, c.b) - g, high(c.a, c.b) + g}); }
        field.cuts.erase(std::remove_if(field.cuts.begin(), field.cuts.end(), [&](const Cut& c) { return c.r < LEAST; }), field.cuts.end());
        for (size_t i = 0; i < field.cuts.size(); i++) {
            Cut& c = field.cuts[i]; c.reach = std::max(1.f, c.tan) * c.r * 1.15f + 0.02f;
            const float e = std::max(c.reach, REACH) + 0.02f; cells_along(c.a, c.b, e, CELL, [&](int x, int y, int z) { if (Field::away(c, V3{x + 0.5f, y + 0.5f, z + 0.5f} * CELL) < e + 0.87f * CELL) field.at.add(cell_key(x, y, z), uint32_t(i)); });   // (0.87: from a cell's middle to its corner)
        }
        field.changed();
        for (size_t d = 0; d < draws.size(); d++) {
            if (!pass) cut[d].resize(tris[d].size());
            for (size_t i = 0; i < tris[d].size(); i++) {
                const Tri& t = tris[d][i];
                if (dot(t.n, t.n) == 0) continue;
                if (pass) {
                    const V3 lo = low(low(t.p[0], t.p[1]), t.p[2]), hi = high(high(t.p[0], t.p[1]), t.p[2]);
                    if (std::none_of(again.begin(), again.end(), [&](const auto& b) { return b.first.x < hi.x && b.first.y < hi.y && b.first.z < hi.z && b.second.x > lo.x && b.second.y > lo.y && b.second.z > lo.z; })) continue;
                    cut[d][i].clear();
                }
                const int mine = of(t); near_cuts(t.p, mine, close);
                if (close.empty()) continue;
                now.assign(1, Poly{{{1, 0, 0}, t.p[0]}, {{0, 1, 0}, t.p[1]}, {{0, 0, 1}, t.p[2]}});
                const auto split = [&](const Cut& c, V3 n, float at) {   // every piece in the edge's reach in two, along the plane n . (x - c.a) = at
                    next.clear();
                    for (Poly& q : now) {
                        int front = 0, back = 0; float s[32]; const size_t z = q.size();
                        if (z < 30 && !apart(c, &q[0].p, z, sizeof(Corner))) for (size_t k = 0; k < z; k++) { s[k] = dot(q[k].p - c.a, n) - at; front += s[k] > 0.005f; back += s[k] < -0.005f; }
                        bool curved = false;   // only where a straight line between the piece's corners would miss the round by more than 8 mm (at 1 mm: 1.6 times the triangles, and no visible difference)
                        if (front && back) for (size_t k = 0; k < z && !curved; k++) {
                            const Corner &u = q[k], &w = q[(k + 1) % z]; const float x = s[k], y = s[(k + 1) % z]; if (std::max(x, y) <= 0.005f || std::min(x, y) >= -0.005f) continue;
                            const float f = x / (x - y); const V3 e = field.move(u.p + (w.p - u.p) * f, mine) - (field.move(u.p, mine) * (1 - f) + field.move(w.p, mine) * f); curved = dot(e, e) > 0.008f * 0.008f;
                        }
                        if (!curved) { next.push_back(std::move(q)); continue; }
                        Poly a, b;
                        for (size_t k = 0; k < z; k++) {
                            const size_t j = (k + 1) % z; const float x = s[k], y = s[j];
                            if (x >= -0.005f) a.push_back(q[k]);
                            if (x <= 0.005f) b.push_back(q[k]);
                            if ((x > 0.005f && y < -0.005f) || (x < -0.005f && y > 0.005f)) { const float f = x / (x - y); Corner w; for (int u = 0; u < 3; u++) w.w[u] = q[k].w[u] + (q[j].w[u] - q[k].w[u]) * f; w.p = q[k].p + (q[j].p - q[k].p) * f; a.push_back(w); b.push_back(w); }
                        }
                        if (a.size() > 2) next.push_back(std::move(a));
                        if (b.size() > 2) next.push_back(std::move(b));
                    }
                    now.swap(next);
                };
                for (uint32_t e : close) {
                    const Cut& c = field.cuts[e]; const float far = c.r * c.tan, mid = far - c.r * std::tan(c.turn / 4);
                    const bool flat[2] = {dot(t.n, c.n[0]) > 0.999f, dot(t.n, c.n[1]) > 0.999f};
                    for (int w = 0; w < 2; w++) if (!flat[!w]) { split(c, c.in[w], far); if (c.r > 0.09f && c.turn > 1.1f) split(c, c.in[w], mid); }   // (a wall is only cut along its own lines)
                    for (int k = 0; k < 2; k++) if (c.stops[k]) for (float f : {0.5f, 0.f}) split(c, c.up, k ? c.length + f * c.reach : -f * c.reach);   // where the round runs out (only matters if the edge goes on)
                    for (int k = 0; k < 2; k++) {   // where the radius grows from a smaller one at the end
                        const float r = field.radius(k ? c.b : c.a, c.thing), h = std::min((c.r - r) / SLOPE, 0.5f * c.length);
                        if (r < 0.9f * c.r) for (float f : {1.f, 0.5f}) split(c, c.up, k ? c.length - h * f : h * f);
                    }
                }
                for (const Poly& q : now) {   // a piece that would turn over: the edges here are too tangled for a round
                    const V3 a = q[0].p + field.move(q[0].p, mine); V3 b = q[1].p + field.move(q[1].p, mine);
                    for (size_t k = 2; k < q.size(); k++) { const V3 c = q[k].p + field.move(q[k].p, mine), n = cross(b - a, c - a); if (dot(n, t.n) * side[d] < -2e-5f) for (uint32_t e : close) if (V3 m = (q[0].p + q[k - 1].p + q[k].p) * (1.f / 3); Field::away(field.cuts[e], m) < field.cuts[e].reach) { field.cuts[e].r = 0; tangled = true; } b = c; }
                }
                cut[d][i] = now;
            }
        }
        if (!tangled) break;
    }
    for (const auto& d : cut) for (const auto& t : d) for (const Poly& q : t) for (const Corner& c : q) if (c.w[0] < 0.9999f && c.w[1] < 0.9999f && c.w[2] < 0.9999f) all.weld(c.p);

    for (size_t d = 0; d < draws.size(); d++) {
        const StageDraw& D = draws[d]; const float* m = D.world; bool changed = false; std::vector<GeGpuVertex> made; std::vector<uint8_t> flags;
        const V3 c0{m[0], m[1], m[2]}, c1{m[3], m[4], m[5]}, c2{m[6], m[7], m[8]}; const float vol = dot(c0, cross(c1, c2)); if (!(std::fabs(vol) > 1e-12f)) continue;
        const V3 r0 = cross(c1, c2) * (1.f / vol), r1 = cross(c2, c0) * (1.f / vol), r2 = cross(c0, c1) * (1.f / vol);
        for (size_t i = 0; i < tris[d].size(); i++) {
            const Tri& t = tris[d][i]; const GeGpuVertex* v = &D.v[i * 3];
            const auto keep = [&] { made.insert(made.end(), v, v + 3); flags.insert(flags.end(), 3, 0); };
            if (dot(t.n, t.n) == 0) { keep(); continue; }
            const bool whole = cut[d][i].empty(); now = std::move(cut[d][i]);
            if (whole) now.assign(1, Poly{{{1, 0, 0}, t.p[0]}, {{0, 1, 0}, t.p[1]}, {{0, 0, 1}, t.p[2]}}); else near_cuts(t.p, of(t), close);
            const int mine = of(t);
            bool any = false; std::vector<std::pair<Poly, bool>> pieces;   // (true: a triangle fan around its middle)
            for (Poly& q : now) {   // a point that others have on this piece's border: it gets it too, or dots of what lies behind would show along it
                Poly w; bool extra = false; std::vector<size_t> at; std::vector<char> bare;   // each corner's place in w; has its border no new point?
                for (size_t k = 0; k < q.size(); k++) {
                    const Corner &a = q[k], &b = q[(k + 1) % q.size()]; at.push_back(w.size()); w.push_back(a); const auto done = [&] { bare.push_back(w.size() == at.back() + 1); };
                    const auto put = [&](float f, V3 where) { Corner x; for (int u = 0; u < 3; u++) x.w[u] = a.w[u] + (b.w[u] - a.w[u]) * f; x.p = where; w.push_back(x); extra = true; };
                    all.between(a.p, b.p, on); for (const auto& [f, id] : on) put(f, a.p + (b.p - a.p) * f);
                    if (!on.empty() || (a.w[0] + b.w[0] > 1e-5f && a.w[1] + b.w[1] > 1e-5f && a.w[2] + b.w[2] > 1e-5f)) { done(); continue; }
                    pts.between(a.p, b.p, on);   // (the file's own points are less exact, and only matter where they move)
                    for (const auto& [f, id] : on) { const V3 q0 = a.p + (b.p - a.p) * f; if (const V3 g = field.move(q0, mine); dot(g, g) > 1e-8f) put(f, q0); }
                    done();
                }
                any = any || extra;
                if (extra) for (size_t k = 0; k < bare.size(); k++) if (bare[k] && bare[(k + bare.size() - 1) % bare.size()]) { std::rotate(w.begin(), w.begin() + long(at[k]), w.end()); extra = false; break; }   // from there a plain fan has no flat triangle
                pieces.push_back({std::move(w), extra});
            }
            struct Out { GeGpuVertex g; uint8_t moved; };
            const auto vertex = [&](const Corner& c) {
                Out o{v[0], 0}; const V3 g = field.move(c.p, mine); o.moved = dot(g, g) > 1e-8f; const V3 own{dot(r0, g), dot(r1, g), dot(r2, g)};
                const auto mix = [&](float a, float b, float d_) { return a * c.w[0] + b * c.w[1] + d_ * c.w[2]; };
                for (int k = 0; k < 3; k++) o.g.pos[k] = mix(v[0].pos[k], v[1].pos[k], v[2].pos[k]) + (k == 0 ? own.x : k == 1 ? own.y : own.z);
                for (int k = 0; k < 2; k++) o.g.uv[k] = mix(v[0].uv[k], v[1].uv[k], v[2].uv[k]);
                float col[4]; for (int k = 0; k < 4; k++) col[k] = mix(v[0].color[k], v[1].color[k], v[2].color[k]);
                if (D.solid && o.moved) {   // the two walls' light meets in the middle of the round
                    float best = 0, add[3] = {};
                    if (!whole) for (uint32_t e : close) { const Cut& q = field.cuts[e]; float h; if (Field::away(q, c.p, &h) > q.reach) continue; for (int w = 0; w < 2; w++) if (dot(t.n, q.n[w]) > 0.98f && std::fabs(dot(c.p - q.a, q.n[w])) < 0.03f) {
                        const float k = 0.5f * (1.f - dot(c.p - q.a, q.in[w]) / (q.r * q.tan)), f = std::clamp(h / q.length, 0.f, 1.f); if (k <= best) continue;
                        best = k; for (int u = 0; u < 3; u++) add[u] = k * ((q.color[!w][0][u] - q.color[w][0][u]) * (1 - f) + (q.color[!w][1][u] - q.color[w][1][u]) * f);
                    } }
                    for (int u = 0; u < 3; u++) col[u] += add[u];
                }
                for (int k = 0; k < 4; k++) o.g.color[k] = uint8_t(std::lround(std::clamp(col[k], 0.f, 255.f)));
                return o;
            };
            std::vector<std::vector<Out>> done; for (auto& [q, extra] : pieces) { auto& w = done.emplace_back(); for (const Corner& c : q) { w.push_back(vertex(c)); any = any || w.back().moved; } if (extra) { Corner mid{{0, 0, 0}, {}}; for (const Corner& c : q) { for (int u = 0; u < 3; u++) mid.w[u] += c.w[u] / float(q.size()); mid.p = mid.p + c.p * (1.f / float(q.size())); } w.push_back(vertex(mid)); } }
            if (!any) { keep(); continue; }
            changed = true;
            for (size_t k = 0; k < done.size(); k++) {
                const auto& w = done[k]; const auto tri = [&](const Out& a, const Out& b, const Out& c) { for (const Out* o : {&a, &b, &c}) { made.push_back(o->g); flags.push_back(o->moved); } };
                if (pieces[k].second) { const size_t z = w.size() - 1; for (size_t j = 0; j < z; j++) tri(w[z], w[j], w[(j + 1) % z]); }
                else for (size_t j = 1; j + 1 < w.size(); j++) tri(w[0], w[j], w[j + 1]);
            }
        }
        if (changed) { out[d] = std::move(made); if (moved) (*moved)[d] = std::move(flags); }
    }
    return out;
}
