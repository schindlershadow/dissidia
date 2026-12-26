#include "stage_grass.h"
#include "psp_wind.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace {
struct V3 { float x, y, z; };
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// height: of a blade in world units (a fighter is about 1.7)
struct Kind { uint64_t tex; float height; };
constexpr Kind k_kinds[] = {
    {0xeeff11e537eb4687ull, 0.30f}, {0x3179fa2219c8ccf7ull, 0.22f}, {0x38307583948b3804ull, 0.22f},   // The Rift: the lawn, the grass along its paving and its kerbs
    {0x17647b2a48b18a9eull, 0.38f},                                                                   // Crystal Tower: the meadow
};
const Kind* kind(uint64_t tex) { for (const Kind& k : k_kinds) if (k.tex == tex) return &k; return nullptr; }

struct Level { float per_unit, width, far; int corners, cap; };   // blades on a square unit, how wide one is, how far they are seen; cap: above what both stages have (over it, every new piece of ground changes all blades)
constexpr Level k_level[4] = {{}, {8, 0.135f, 26, 3, 140000}, {16, 0.08f, 34, 5, 270000}, {24, 0.07f, 45, 5, 400000}};
constexpr float FULL = 55, REACH = 72;   // from the stage's middle: all blades up to here, none from there on (the walls around both fights stand nearer)
constexpr float CELL = 6, TILE = 24;   // what is drawn or not; what goes to the graphics card in one piece

constexpr int MASK = 128;
std::mutex g_mutex;
std::unordered_map<uint64_t, std::vector<uint8_t>> g_mask;   // 1 = green, MASK x MASK

uint32_t hash(int32_t a, int32_t b, uint32_t salt) {
    uint64_t h = (uint64_t(uint32_t(a)) << 32 | uint32_t(b)) ^ salt * 0x9E3779B97F4A7C15ull;
    h = (h ^ h >> 30) * 0xBF58476D1CE4E5B9ull; h = (h ^ h >> 27) * 0x94D049BB133111EBull; return uint32_t(h >> 32);
}
float unit(int32_t a, int32_t b, uint32_t salt) { return float(hash(a, b, salt) >> 8) / 16777216.0f; }
float noise(float x, float z) {   // smooth, 0..1: taller and lower patches
    const float fx = std::floor(x), fz = std::floor(z); const int i = int(fx), j = int(fz); float u = x - fx, v = z - fz; u *= u * (3 - 2 * u); v *= v * (3 - 2 * v);
    return (unit(i, j, 9) * (1 - u) + unit(i + 1, j, 9) * u) * (1 - v) + (unit(i, j + 1, 9) * (1 - u) + unit(i + 1, j + 1, 9) * u) * v;
}
V3 place(const float* m, const float* p) { return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]}; }

// Sprigs on the flat branches of a tree. One shows a square corner of the tree's own picture: the twig's cut end at `twig`, its tip at 0, 0
struct LeafKind { uint64_t tex; float size, twig; };
constexpr LeafKind k_leaves[] = {{0x31f1d162daa56583ull, 1.6f, 0.64f}};   // Crystal Tower: the big trees between the walls. size: root to tip
const LeafKind* leaf_kind(uint64_t tex) { for (const LeafKind& k : k_leaves) if (k.tex == tex) return &k; return nullptr; }
struct LeafLevel { float per_unit, far; };   // sprigs on a square unit of branch, how far they are seen (the branches always are)
constexpr LeafLevel k_leaf_level[4] = {{}, {2.0f, 70}, {3.5f, 110}, {5.5f, 160}};
constexpr int LEAF_MAP = 128;
std::unordered_map<uint64_t, std::vector<uint8_t>> g_leaf_map;   // 1 = leaves there
V3 norm(V3 v) { const float l = std::max(std::sqrt(dot(v, v)), 1e-6f); return {v.x / l, v.y / l, v.z / l}; }

// What blades must not go through, by square
struct Solids {
    struct Tri { V3 a, e1, e2; float y0, y1; uint64_t tex; };
    static constexpr float SIDE = 2;
    std::vector<Tri> tris; std::unordered_map<uint64_t, std::vector<uint32_t>> at;
    static uint64_t key(int i, int j) { return uint64_t(uint32_t(i)) << 32 | uint32_t(j); }
    void add(V3 a, V3 b, V3 c, uint64_t tex) {
        const float x0 = std::min({a.x, b.x, c.x}), x1 = std::max({a.x, b.x, c.x}), z0 = std::min({a.z, b.z, c.z}), z1 = std::max({a.z, b.z, c.z});
        if (x1 < -REACH || x0 > REACH || z1 < -REACH || z0 > REACH) return;
        const auto sq = [](float v) { return int(std::floor(std::clamp(v, -REACH, REACH) / SIDE)); }; const float near = 0.9f;   // a blade in the wind leans less than this
        for (int i = sq(x0 - near); i <= sq(x1 + near); i++) for (int j = sq(z0 - near); j <= sq(z1 + near); j++) at[key(i, j)].push_back(uint32_t(tris.size()));
        tris.push_back({a, b - a, c - a, std::min({a.y, b.y, c.y}), std::max({a.y, b.y, c.y}), tex});
    }
    // Is something between the ground `p` and `p + d`? The ground itself does not count; straight up, another picture's surface that lies right on it does.
    bool hit(V3 p, V3 d, uint64_t tex) const {
        const auto it = at.find(key(int(std::floor(p.x / SIDE)), int(std::floor(p.z / SIDE)))); if (it == at.end()) return false;
        for (uint32_t n : it->second) {
            const Tri& t = tris[n]; const float from = t.tex == tex ? 0.03f : d.x == 0 && d.z == 0 ? -0.06f : 0.005f; if (t.y1 < p.y + from || t.y0 > p.y + d.y) continue;
            const V3 o{p.x, p.y + from, p.z}, dir{d.x, d.y - from, d.z};
            const V3 q = cross(dir, t.e2); const float det = dot(t.e1, q); if (std::fabs(det) < 1e-9f) continue;
            const V3 s = o - t.a; const float u = dot(s, q) / det; if (u < 0 || u > 1) continue;
            const V3 r = cross(s, t.e1); const float v = dot(dir, r) / det; if (v < 0 || u + v > 1) continue;
            if (const float w = dot(t.e2, r) / det; w >= 0 && w <= 1) return true;
        }
        return false;
    }
};
struct Blade { int32_t i, j; float rank; float root[3], uv[2]; uint8_t color[4]; V3 at; };
}  // namespace

int stage_grass_cap(int level) { return k_level[std::clamp(level, 0, 3)].cap; }
bool stage_grass_wants(uint64_t tex) { return kind(tex) || leaf_kind(tex); }
void stage_grass_picture(uint64_t tex, const uint8_t* rgba, int w, int h) {
    if (!rgba || w < 1 || h < 1) return;
    if (const LeafKind* k = leaf_kind(tex)) {
        std::vector<uint8_t> m(size_t(LEAF_MAP) * LEAF_MAP);
        for (int y = 0; y < LEAF_MAP; y++) for (int x = 0; x < LEAF_MAP; x++) m[size_t(y * LEAF_MAP + x)] = rgba[(size_t(y * h / LEAF_MAP) * size_t(w) + size_t(x * w / LEAF_MAP)) * 4 + 3] > 128 && std::max(x, y) < int(k->twig * LEAF_MAP);
        std::lock_guard<std::mutex> l(g_mutex); g_leaf_map[tex] = std::move(m); return;
    }
    std::vector<uint8_t> m(size_t(MASK) * MASK);
    for (int y = 0; y < MASK; y++) for (int x = 0; x < MASK; x++) {
        int c[3] = {}; for (int k = 0; k < 9; k++) {   // nine points around it: a lone green pixel is no grass
            const int px = ((2 * x + 1 + 2 * (k % 3 - 1)) * w / (2 * MASK) + w) % w, py = ((2 * y + 1 + 2 * (k / 3 - 1)) * h / (2 * MASK) + h) % h; const uint8_t* q = rgba + (size_t(py) * size_t(w) + size_t(px)) * 4; for (int i = 0; i < 3; i++) c[i] += q[i]; }
        m[size_t(y) * MASK + size_t(x)] = c[1] * 20 >= c[0] * 19 && c[1] * 5 > c[2] * 6;
    }
    std::lock_guard<std::mutex> l(g_mutex); g_mask[tex] = std::move(m);
}

std::vector<std::shared_ptr<GeGrass>> stage_grass(const std::vector<StageGrassPart>& parts, int level) {
    std::vector<std::shared_ptr<GeGrass>> out(parts.size());
    if (level <= 0 || std::none_of(parts.begin(), parts.end(), [](const StageGrassPart& p) { return kind(p.tex) != nullptr; })) return out;
    const Level& L = k_level[std::min(level, 3)]; const float step = 1 / std::sqrt(L.per_unit);
    std::unordered_map<uint64_t, std::vector<uint8_t>> masks; { std::lock_guard<std::mutex> l(g_mutex); masks = g_mask; }

    std::vector<std::vector<Blade>> found(parts.size()); std::vector<float> ranks; std::unordered_set<uint64_t> taken;
    for (size_t n = 0; n < parts.size(); n++) {
        const StageGrassPart& p = parts[n]; const auto mask = masks.find(p.tex); if (!kind(p.tex) || mask == masks.end()) continue;
        for (size_t t = 0; t + 2 < p.tris->size(); t += 3) {
            const GeGpuVertex* q = p.tris->data() + t; const V3 a = place(p.world, q[0].pos), b = place(p.world, q[1].pos), c = place(p.world, q[2].pos);
            const V3 nrm = cross(b - a, c - a); const float len = std::sqrt(dot(nrm, nrm)); if (!(nrm.y > 0.75f * len) || len < 1e-9f) continue;   // level enough, and its upper side
            const auto lo = [&](float u, float v, float w) { return int(std::floor(std::max(std::min({u, v, w}), -REACH) / step)) - 1; };
            const auto hi = [&](float u, float v, float w) { return int(std::floor(std::min(std::max({u, v, w}), REACH) / step)) + 1; };
            for (int i = lo(a.x, b.x, c.x); i <= hi(a.x, b.x, c.x); i++) for (int j = lo(a.z, b.z, c.z); j <= hi(a.z, b.z, c.z); j++) {
                const float x = (float(i) + unit(i, j, 1)) * step, z = (float(j) + unit(i, j, 2)) * step;
                const float wb = ((x - a.x) * (c.z - a.z) - (z - a.z) * (c.x - a.x)) / -nrm.y, wc = ((b.x - a.x) * (z - a.z) - (b.z - a.z) * (x - a.x)) / -nrm.y, wa = 1 - wb - wc;
                if (wa < 0 || wb < 0 || wc < 0) continue;
                const float middle = std::hypot(x, z), rank = unit(i, j, 3); if (middle >= REACH || rank > (REACH - middle) / (REACH - FULL)) continue;
                Blade g; g.i = i; g.j = j; g.rank = rank; g.at = {x, wa * a.y + wb * b.y + wc * c.y, z};
                for (int k = 0; k < 3; k++) g.root[k] = wa * q[0].pos[k] + wb * q[1].pos[k] + wc * q[2].pos[k];
                for (int k = 0; k < 2; k++) g.uv[k] = wa * q[0].uv[k] + wb * q[1].uv[k] + wc * q[2].uv[k];
                for (int k = 0; k < 4; k++) g.color[k] = uint8_t(std::clamp(wa * q[0].color[k] + wb * q[1].color[k] + wc * q[2].color[k] + 0.5f, 0.0f, 255.0f));
                const float u = g.uv[0] * p.uvxf[0] + p.uvxf[2], v = g.uv[1] * p.uvxf[1] + p.uvxf[3];
                if (!mask->second[size_t(std::min(int((v - std::floor(v)) * MASK), MASK - 1)) * MASK + size_t(std::min(int((u - std::floor(u)) * MASK), MASK - 1))]) continue;
                const int y = int(std::lround(g.at.y * 8));   // the same place twice: two draws of the same ground
                if (!taken.insert((uint64_t(uint32_t(i + 1024)) << 42) ^ (uint64_t(uint32_t(j + 1024)) << 20) ^ uint64_t(uint32_t(y + (1 << 18)))).second) continue;
                ranks.push_back(rank); found[n].push_back(g);
            }
        }
    }
    float keep = 1;   // too many: the same share everywhere
    if (ranks.size() > size_t(L.cap)) { std::nth_element(ranks.begin(), ranks.begin() + L.cap, ranks.end()); keep = ranks[size_t(L.cap)]; }
    if (ranks.empty() || keep <= 0) return out;

    Solids solids;
    for (const StageGrassPart& p : parts) if (p.solid) for (size_t t = 0; t + 2 < p.tris->size(); t += 3) solids.add(place(p.world, (*p.tris)[t].pos), place(p.world, (*p.tris)[t + 1].pos), place(p.world, (*p.tris)[t + 2].pos), p.tex);
    std::map<std::array<uint32_t, 20>, std::vector<size_t>> grounds;
    for (size_t n = 0; n < parts.size(); n++) if (!found[n].empty()) {
        float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f; for (const Blade& g : found[n]) { x0 = std::min(x0, g.at.x); x1 = std::max(x1, g.at.x); z0 = std::min(z0, g.at.z); z1 = std::max(z1, g.at.z); }
        std::array<uint32_t, 20> key; key[18] = uint32_t(int(std::floor((x0 + x1) / 2 / TILE))); key[19] = uint32_t(int(std::floor((z0 + z1) / 2 / TILE)));
        std::memcpy(&key[0], &parts[n].tex, 8); std::memcpy(&key[2], parts[n].world, 48); std::memcpy(&key[14], parts[n].uvxf, 16); grounds[key].push_back(n);
    }
    for (const auto& [_, ground] : grounds) {
        const uint64_t tex = parts[ground[0]].tex; const Kind* k = kind(tex); std::map<std::array<int, 3>, std::vector<const Blade*>> cells;
        for (size_t n : ground) for (const Blade& g : found[n]) if (g.rank < keep) cells[{int(std::floor(g.at.x / CELL)), int(std::floor(g.at.y / CELL)), int(std::floor(g.at.z / CELL))}].push_back(&g);
        auto m = std::make_shared<GeGrass>(); m->corners = L.corners; m->far = L.far;
        for (auto& [at, list] : cells) {
            std::sort(list.begin(), list.end(), [](const Blade* a, const Blade* b) { return std::tie(a->rank, a->i, a->j, a->at.y) < std::tie(b->rank, b->i, b->j, b->at.y); });
            GeGrassCell cell{}; cell.first = uint32_t(m->v.size() / size_t(L.corners)); V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            for (const Blade* g : list) {
                const float turn = 6.2831853f * unit(g->i, g->j, 4), side = 6.2831853f * unit(g->i, g->j, 5), tall = k->height * (0.45f + 0.5f * noise(g->at.x * 0.6f, g->at.z * 0.6f) + 0.35f * unit(g->i, g->j, 6));
                const float lean = tall * (0.15f + 0.45f * unit(g->i, g->j, 7)), wide = L.width * (0.7f + 0.6f * unit(g->i, g->j, 8)) / 2; const V3 b{std::cos(turn) * lean, tall, std::sin(turn) * lean}, w{std::cos(side) * wide, 0, std::sin(side) * wide};
                if (solids.hit(g->at, {0, b.y + 0.1f, 0}, tex) || solids.hit(g->at, b, tex) || solids.hit(g->at, {-b.x, b.y, -b.z}, tex) || solids.hit(g->at, {b.x + PSP_WIND_X * tall, b.y * 0.7f, b.z + PSP_WIND_Z * tall}, tex)   // both ways, and in a gust
                    || solids.hit(g->at, {w.x, 0.05f, w.z}, tex) || solids.hit(g->at, {-w.x, 0.05f, -w.z}, tex)) continue;
                const float tint = 0.88f + 0.24f * unit(g->i, g->j, 10);
                const auto put = [&](V3 off, float up) {
                    GeGrassVertex q{}; std::memcpy(q.root, g->root, 12); std::memcpy(q.uv, g->uv, 8); q.off[0] = off.x; q.off[1] = off.y; q.off[2] = off.z; q.up = up; q.rank = g->rank / keep;
                    const float shade = tint * (0.78f + 0.5f * up); for (int c = 0; c < 3; c++) q.color[c] = uint8_t(std::min(float(g->color[c]) * shade + 0.5f, 255.0f)); q.color[3] = g->color[3];   // dark at the foot, light at the tip
                    m->v.push_back(q);
                };
                put({-w.x, 0, -w.z}, 0); put({w.x, 0, w.z}, 0);
                if (L.corners == 5) { const V3 h{b.x * 0.3f, b.y * 0.55f, b.z * 0.3f}; put({h.x - w.x * 0.75f, h.y, h.z - w.z * 0.75f}, 0.55f); put({h.x + w.x * 0.75f, h.y, h.z + w.z * 0.75f}, 0.55f); }
                put(b, 1); cell.count++;
                lo = {std::min(lo.x, g->at.x), std::min(lo.y, g->at.y), std::min(lo.z, g->at.z)}; hi = {std::max(hi.x, g->at.x), std::max(hi.y, g->at.y), std::max(hi.z, g->at.z)};
            }
            if (!cell.count) continue;
            cell.mid[0] = (lo.x + hi.x) / 2; cell.mid[1] = (lo.y + hi.y) / 2; cell.mid[2] = (lo.z + hi.z) / 2; const V3 d = hi - lo; cell.r = std::sqrt(dot(d, d)) / 2 + 2 * k->height; m->cells.push_back(cell);
        }
        if (!m->cells.empty()) for (size_t n : ground) out[n] = m;
    }
    return out;
}

std::vector<std::shared_ptr<GeGrass>> stage_leaves(const std::vector<StageGrassPart>& parts, int level) {
    std::vector<std::shared_ptr<GeGrass>> out(parts.size()); if (level <= 0) return out;
    std::unordered_map<uint64_t, std::vector<uint8_t>> maps; { std::lock_guard<std::mutex> l(g_mutex); maps = g_leaf_map; }
    const LeafLevel& L = k_leaf_level[std::min(level, 3)];
    for (size_t n = 0; n < parts.size(); n++) {
        const StageGrassPart& p = parts[n]; const LeafKind* k = leaf_kind(p.tex); const auto map = maps.find(p.tex); if (!k || map == maps.end() || p.tris->size() < 3) continue;
        V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; for (const GeGpuVertex& q : *p.tris) { const V3 v = place(p.world, q.pos); lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)}; hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)}; }
        const V3 mid{(lo.x + hi.x) / 2, lo.y + (hi.y - lo.y) * 0.35f, (lo.z + hi.z) / 2}, half{std::max((hi.x - lo.x) / 2, 0.1f), std::max(hi.y - mid.y, 0.1f), std::max((hi.z - lo.z) / 2, 0.1f)};
        const auto out_of = [&](V3 v) { return V3{(v.x - mid.x) / half.x, (v.y - mid.y) / half.y, (v.z - mid.z) / half.z}; };   // in the crown: 0 its middle, length 1 its edge
        const auto flex = [&](V3 v) { const V3 o = out_of(v); return std::round(std::min(dot(o, o), 1.0f) * 255); };   // the wind moves the ends of the branches, the trunk stands still
        auto m = std::make_shared<GeGrass>(); m->corners = 5; m->far = L.far; m->leaves = true;
        const auto corner = [&](const GeGpuVertex& q) { GeGrassVertex z{}; std::memcpy(z.root, q.pos, 12); std::memcpy(z.uv, q.uv, 8); std::memcpy(z.color, q.color, 4); z.rank = flex(place(p.world, q.pos)); m->v.push_back(z); };
        for (size_t t = 0; t + 2 < p.tris->size(); t += 3) for (size_t c : {0, 1, 2, 2, 2}) corner((*p.tris)[t + c]);
        std::vector<std::array<GeGrassVertex, 5>> sprigs;
        for (size_t t = 0; t + 2 < p.tris->size(); t += 3) {
            const GeGpuVertex* q = p.tris->data() + t; const V3 a = place(p.world, q[0].pos), b = place(p.world, q[1].pos), c = place(p.world, q[2].pos), x = cross(b - a, c - a);
            const int32_t id = int32_t(hash(int32_t(std::lround((a.x + b.x + c.x) * 16)), int32_t(std::lround((a.z + b.z + c.z) * 16)), uint32_t(std::lround((a.y + b.y + c.y) * 16) + 4096)) >> 1);   // by its place: no other part changes it
            const int count = int(std::sqrt(dot(x, x)) / 2 * L.per_unit + unit(id, 0, 22));
            for (int i = 0; i < count; i++) {
                const auto r = [&](uint32_t salt) { return unit(id, i, salt + 30); };
                const float s = std::sqrt(r(1)), w[3] = {1 - s, s * (1 - r(2)), s * r(2)}; GeGrassVertex z{}; float uv[2] = {}, col[3] = {};
                for (int j = 0; j < 3; j++) { for (int e = 0; e < 3; e++) { z.root[e] += w[j] * q[j].pos[e]; col[e] += w[j] * q[j].color[e]; } for (int e = 0; e < 2; e++) uv[e] += w[j] * (q[j].uv[e] * p.uvxf[e] + p.uvxf[e + 2]); }
                const auto px = [](float f) { return size_t(std::clamp(int((f - std::floor(f)) * LEAF_MAP), 0, LEAF_MAP - 1)); }; if (!map->second[px(uv[1]) * LEAF_MAP + px(uv[0])]) continue;
                const V3 at = place(p.world, z.root), o = out_of(at); const float edge = std::min(std::sqrt(dot(o, o)), 1.0f);
                const V3 dir = norm({o.x + 1.5f * (r(3) - 0.5f), 0.7f * o.y + 1.3f * (r(4) - 0.55f), o.z + 1.5f * (r(5) - 0.5f)}), side = norm(cross(dir, {r(6) - 0.5f, 0.6f, r(7) - 0.5f}));
                const float len = k->size * (0.75f + 0.5f * r(8)) * (1.0f - 0.3f * edge), wide = len * 0.5f, back = 0.35f * len;   // a part of it behind its root: the outline keeps its size
                const float light = (0.6f + 0.5f * edge + 0.3f * std::clamp(o.y, -0.5f, 1.0f)) * (0.85f + 0.3f * r(9)); z.color[3] = 255; constexpr float tint[3] = {1.4f, 1.46f, 1.5f};   // as light as the game's crown, whose outlines are white
                z.rank = flex(at) + std::min(r(10), 0.99f);
                for (int e = 0; e < 3; e++) z.color[e] = uint8_t(std::clamp(col[e] * light * tint[e], 0.0f, 255.0f));
                std::array<GeGrassVertex, 5> five; int g = 0;
                const auto put = [&](float along, float across, float u, float v) {
                    GeGrassVertex y = z; const float f = along * len - back, d = across * wide; y.off[0] = dir.x * f + side.x * d; y.off[1] = dir.y * f + side.y * d; y.off[2] = dir.z * f + side.z * d; y.up = along;
                    y.uv[0] = (u * k->twig - p.uvxf[2]) / p.uvxf[0]; y.uv[1] = (v * k->twig - p.uvxf[3]) / p.uvxf[1]; five[size_t(g++)] = y; };
                put(0, 0, 1, 1); put(0.5f, -1, 0, 1); put(0.5f, 1, 1, 0); put(1, 0, 0, 0); put(1, 0, 0, 0);   // a square on its corner; the grass' fifth corner is not needed
                sprigs.push_back(five);
            }
        }
        std::stable_sort(sprigs.begin(), sprigs.end(), [](const auto& a, const auto& b) { return a[0].rank - std::floor(a[0].rank) < b[0].rank - std::floor(b[0].rank); });
        for (const auto& s : sprigs) m->v.insert(m->v.end(), s.begin(), s.end());
        const V3 d = hi - lo; const float r = std::sqrt(dot(d, d)) / 2 + k->size + 1; const uint32_t cards = uint32_t(p.tris->size() / 3);
        m->cells.push_back({{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, r, 0, cards});
        if (!sprigs.empty()) m->cells.push_back({{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, r, cards, uint32_t(sprigs.size())});
        out[n] = std::move(m);
    }
    return out;
}
