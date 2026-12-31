#include "stage_meshes.h"
#include "gear_teeth.h"
#include "psp_relief.h"
#include "stage_grass.h"
#include "stage_models.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <unordered_set>

static uint64_t mix(uint64_t h, const float* p, int n) { for (int i = 0; i < n; i++) { uint32_t w; std::memcpy(&w, p + i, 4); h = (h ^ w) * 1099511628211ull; } return h ^ h >> 31; }

const GeStageMesh* StageMeshes::find(uint64_t shape, const float* world, bool* known) {
    uint64_t k = shape ^ change_ * 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 6; i++) { uint64_t w; std::memcpy(&w, world + i * 2, 8); k = (k ^ w) * 0xFF51AFD7ED558CCDull; k ^= k >> 32; }
    Seen* const seen = &seen_[k & (seen_.size() - 2)];   // two places for each answer: with one, two draws that share it asked the maps every picture
    for (int i = 0; i < 2; i++) if (seen[i].key == k) { *known = seen[i].known; return seen[i].mesh; }
    const auto s = shapes_.find(shape);
    const uint64_t pose = s != shapes_.end() && s->second.places > MOVING ? s->second.home : mix(shape, world, 12);
    *known = parts_.count(pose) != 0;
    const auto it = meshes_.find(pose);
    const GeStageMesh* mesh = it == meshes_.end() ? nullptr : it->second.get();
    seen[1] = seen[0]; seen[0] = {k, mesh, *known};   // an unknown one too: some draws never come to add()
    return mesh;
}

void StageMeshes::add(uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf) {
    const uint64_t pose = mix(shape, world, 12);
    Shape& s = shapes_[shape];
    if (!s.places++) s.home = pose;
    dirty_ = fresh_ = true; added_++; change_++;
    if (s.places > MOVING) {   // only the first place counts from now on
        for (auto it = parts_.begin(); it != parts_.end();) it = it->second->shape == shape && it->first != s.home ? parts_.erase(it) : std::next(it);
        return;
    }
    auto p = std::make_shared<Part>();
    p->shape = shape; p->tex = tex; std::memcpy(p->uvxf, uvxf, 16); std::memcpy(p->draw.world, world, 48); p->opaque = solid
        && std::any_of(v, v + n, [](const GeGpuVertex& q) { return q.color[3] > 153; });   // glass can have a stone's picture: see-through all over, like the relief's limit
    p->draw.solid = p->opaque && stone_solid(tex);
    const float vol = world[0] * (world[4] * world[8] - world[5] * world[7]) - world[1] * (world[3] * world[8] - world[5] * world[6]) + world[2] * (world[3] * world[7] - world[4] * world[6]);
    if (vol != 0) for (int i = 0; i + 2 < n; i += strip ? 1 : 3) {
        const int odd = strip && (i & 1);
        const GeGpuVertex *a = &v[i + odd], *b = &v[i + !odd], *c = &v[i + 2];
        if (!std::memcmp(a->pos, b->pos, 12) || !std::memcmp(b->pos, c->pos, 12) || !std::memcmp(a->pos, c->pos, 12)) continue;
        for (const auto* q : {a, b, c}) { p->draw.v.push_back(*q); std::fill(std::begin(p->draw.v.back().weights), std::end(p->draw.v.back().weights), 0.f); }   // (not a skinned draw: they hold what the buffer held)
    }
    parts_[pose] = std::move(p);
}

// Each vertex once and the triangles by number: what the graphics card keeps, and what is written for a draw every picture
static void weld(const std::vector<GeGpuVertex>& tris, const std::vector<uint8_t>& moved, GeStageMesh& m) {
    std::vector<uint32_t> at(std::max<size_t>(16, tris.size() * 2), ~0u); m.idx.reserve(tris.size());
    for (size_t i = 0; i < tris.size(); i++) {
        uint32_t w[sizeof(GeGpuVertex) / 4]; std::memcpy(w, &tris[i], sizeof w); uint64_t h = 0; for (uint32_t x : w) { h = (h ^ x) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; }
        size_t k = h % at.size(); while (at[k] != ~0u && std::memcmp(&m.v[at[k]], &tris[i], sizeof(GeGpuVertex)) != 0) k = (k + 1) % at.size();
        if (at[k] == ~0u) { at[k] = uint32_t(m.v.size()); m.v.push_back(tris[i]); m.moved.push_back(moved.empty() ? 0 : moved[i]); }
        m.idx.push_back(at[k]);
    }
}

StageMeshes::Meshes StageMeshes::work(Parts parts, std::unordered_map<uint64_t, Shape> shapes, Meshes before, int relief, int grass, int trees, bool quick) {
    static std::atomic<uint32_t> serial{0};
    // The same stage loaded again (a second fight in it) lies at other addresses, and its pieces from before are still here. Together the two would share out one model's
    // triangles, and the copy that is drawn had holes. So of equal pieces one is worked on, and all get its mesh. PSPRECOMP_STAGE_MESH_COPIES_OLD=1: as before.
    std::vector<std::pair<uint64_t, uint64_t>> copies;   // a piece, and the equal one that is worked on
    if (static const bool old = std::getenv("PSPRECOMP_STAGE_MESH_COPIES_OLD") != nullptr; !old) {
        std::vector<uint64_t> all; for (const auto& [pose, p] : parts) all.push_back(pose);
        std::sort(all.begin(), all.end());
        std::unordered_map<uint64_t, uint64_t> first;
        for (const uint64_t pose : all) {
            const Part& p = *parts[pose]; const auto& v = p.draw.v;
            uint64_t h = mix(p.tex ^ uint64_t(p.opaque) << 1 ^ uint64_t(shapes[p.shape].places > MOVING), p.draw.world, 12);   // (not uvxf: running water's is another every time)
            if (!v.empty()) h = mix(h, reinterpret_cast<const float*>(v.data()), int(v.size() * sizeof(GeGpuVertex) / 4));
            const auto [it, fresh] = first.try_emplace(h, pose); if (fresh) continue;
            copies.push_back({pose, it->second}); parts.erase(pose);
            if (const auto m = before.find(pose); m != before.end()) before.try_emplace(it->second, m->second);
        }
    }
    std::map<uint64_t, std::vector<uint64_t>> groups;   // the fixed stage, and the parts that move together: by the place they were first seen in
    for (const auto& [pose, p] : parts) groups[shapes[p->shape].places > MOVING ? mix(1, p->draw.world, 12) | 1 : 0].push_back(pose);
    Meshes out; if (quick) out = before; double grass_ms = 0; const auto t0 = std::chrono::steady_clock::now();
    for (auto& [g, poses] : groups) {
        std::sort(poses.begin(), poses.end());
        std::vector<std::shared_ptr<GeGrass>> blades; std::vector<std::shared_ptr<const GeGrass>> turf;
        if (g == 0 && (grass || trees) && !quick) {
            std::vector<StageGrassPart> gp; for (uint64_t pose : poses) { const Part& p = *parts[pose]; gp.push_back({p.tex, &p.draw.v, p.draw.world, p.uvxf, p.opaque}); }
            const auto g0 = std::chrono::steady_clock::now(); blades = stage_grass(gp, grass); { auto leaves = stage_leaves(gp, trees); for (size_t i = 0; i < leaves.size(); i++) if (leaves[i]) blades[i] = std::move(leaves[i]); }
            grass_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g0).count();
            std::unordered_set<std::shared_ptr<const GeGrass>> was; for (const auto& [pose, m] : before) if (m->grass) was.insert(m->grass);
            std::unordered_map<const GeGrass*, std::shared_ptr<const GeGrass>> same;   // blades that are as they were stay where the card has them
            for (auto& b : blades) if (b) {
                auto& s = same[b.get()];
                if (!s) { for (const auto& w : was) if (w->far == b->far && w->v.size() == b->v.size() && !std::memcmp(w->v.data(), b->v.data(), b->v.size() * sizeof(GeGrassVertex))) s = w; if (!s) { b->id = ++serial; s = b; } }
                turf.push_back(s);
            } else turf.push_back(nullptr);
        } else turf.resize(poses.size());
        const auto keep = [&](size_t i, std::shared_ptr<const GeStageMesh> m) {   // the mesh and its grass
            if (m->grass != turf[i]) { auto c = std::make_shared<GeStageMesh>(*m); c->grass = turf[i]; c->hidden = turf[i] && turf[i]->leaves; m = std::move(c); }
            out[poses[i]] = std::move(m);
        };
        if (!relief) {   // no better shapes: only the ground with grass on it gets a mesh, in the game's shape
            for (size_t i = 0; i < poses.size(); i++) if (turf[i]) { auto m = std::make_shared<GeStageMesh>(); m->own = true; weld(parts[poses[i]]->draw.v, {}, *m); m->id = ++serial; keep(i, std::move(m)); }
            continue;
        }
        std::vector<StageDraw> draws; std::vector<char> teeth, plain(poses.size(), 0);
        for (uint64_t pose : poses) {
            const Part& p = *parts[pose]; draws.push_back(p.draw);
            const auto q = gear_teeth(p.tex, p.draw.v.data(), int(p.draw.v.size()), false, p.uvxf); teeth.push_back(!q.empty());
            for (size_t i = 0; i + 3 < q.size(); i += 4) for (size_t k : {0, 1, 2, 2, 1, 3}) draws.back().v.push_back(q[i + k]);
        }
        if (g == 0) {   // the finer models of the fixed stage (stage_models.h): what they give is not rounded again
            std::vector<StageModelDraw> md(draws.size());
            for (size_t i = 0; i < md.size(); i++) { const Part& p = *parts[poses[i]]; md[i].tex = p.tex; md[i].tris = draws[i].v; std::memcpy(md[i].world, p.draw.world, 48); std::memcpy(md[i].uvxf, p.uvxf, 16); }
            stage_models(md, relief == 1);
            for (size_t i = 0; i < md.size(); i++) if (!md[i].out.empty()) { draws[i].v = std::move(md[i].out); draws[i].solid = false; teeth[i] = 1; plain[i] = md[i].plain; }
        }
        const auto whole = [&](size_t i, std::vector<GeGpuVertex>& tris, std::vector<uint8_t>& moved) {   // a finer model or teeth, without round corners
            tris = std::move(draws[i].v); moved.assign(tris.size(), 0); std::fill(moved.begin() + long(std::min(parts[poses[i]]->draw.v.size(), tris.size())), moved.end(), 1);
        };
        if (quick) {   // only what is new, and only what is there already: the corners take ten times as long
            for (size_t i = 0; i < poses.size(); i++) if (teeth[i] && !out.count(poses[i])) {
                std::vector<GeGpuVertex> tris; std::vector<uint8_t> moved; whole(i, tris, moved);
                auto m = std::make_shared<GeStageMesh>(); m->plain = plain[i]; weld(tris, moved, *m); if (!m->idx.empty()) { m->id = ++serial; out[poses[i]] = std::move(m); }
            }
            continue;
        }
        std::vector<std::vector<uint8_t>> moved;
        std::vector<std::vector<GeGpuVertex>> made = round_corners(draws, &moved);
        for (size_t i = 0; i < poses.size(); i++) {
            const auto old = before.find(poses[i]); const bool own = made[i].empty() && !teeth[i];
            if (own && old != before.end() && old->second->own) { keep(i, old->second); continue; }
            auto m = std::make_shared<GeStageMesh>(); m->plain = plain[i]; m->own = own;
            if (own) weld(parts[poses[i]]->draw.v, {}, *m);
            else {
            if (made[i].empty()) whole(i, made[i], moved[i]);
            weld(made[i], moved[i], *m);
            }
            if (m->idx.empty()) continue;
            if (old != before.end() && old->second->plain == m->plain && old->second->own == own && old->second->idx == m->idx && old->second->v.size() == m->v.size() && !std::memcmp(old->second->v.data(), m->v.data(), m->v.size() * sizeof(GeGpuVertex))) { keep(i, old->second); continue; }   // as it was: it stays where the card has it
            m->id = ++serial; keep(i, std::move(m));
        }
    }
    for (const auto& [copy, of] : copies) if (const auto m = out.find(of); m != out.end()) out[copy] = m->second; else out.erase(copy);
    static const bool log = std::getenv("PSPRECOMP_STAGE_MESH_LOG") != nullptr;
    if (log) {
        size_t was = 0, is = 0, other = 0, blades = 0, grounds = 0; std::unordered_set<const GeGrass*> turf; for (const auto& [pose, m] : out) if (m->grass) { grounds++; if (turf.insert(m->grass.get()).second) blades += m->grass->v.size() / size_t(m->grass->corners); }
        for (const auto& [pose, m] : out) if (!m->own) { other++; if (const auto p = parts.find(pose); p != parts.end()) was += p->second->draw.v.size() / 3; is += m->idx.size() / 3; }
        std::fprintf(stderr, "[STAGEMESH] %s%zu draws in %zu groups, %zu with another mesh: %zu -> %zu triangles, %zu blades of grass on %zu draws (%.0f ms), %.0f ms, %zu copies\n", quick ? "(statues and teeth) " : "", parts.size(), groups.size(), other, was, is, blades, grounds, grass_ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), copies.size());
    }
    return out;
}

void StageMeshes::next(bool wait) {
    if (job_.valid()) {
        if (!wait && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        Meshes m = job_.get();
        if (!drop_) { meshes_ = std::move(m); change_++; }
        drop_ = false;
        const auto now = std::chrono::steady_clock::now(); if (!quick_) rest_ = now + 2 * (now - began_);   // the camera shows new parts all the time: at most a third of one core
    }
    if (const int r = std::min(psp_relief_level(), 2), g = psp_grass_level(), t = psp_trees_level(); r != relief_ || g != grass_ || t != trees_) { relief_ = r; grass_ = g; trees_ = t; dirty_ = !parts_.empty(); }
    const bool quiet = added_ == 0 || ++waited_ > 20; added_ = 0;   // the stage comes in over a few pictures: not one job for each
    quick_ = fresh_ && relief_ && quiet && !wait;   // statues and teeth of new parts first: no rest before it, it is short
    if (quick_) { fresh_ = false; waited_ = 0; job_ = std::async(std::launch::async, work, parts_, shapes_, meshes_, relief_, grass_, trees_, true); return; }
    if (!dirty_ || !(wait || (quiet && std::chrono::steady_clock::now() >= rest_))) return;
    dirty_ = fresh_ = false; waited_ = 0; began_ = std::chrono::steady_clock::now();
    job_ = std::async(std::launch::async, work, parts_, shapes_, meshes_, relief_, grass_, trees_, false);
    if (wait) next(true);
}
void StageMeshes::clear() { change_++; shapes_.clear(); parts_.clear(); meshes_.clear(); drop_ = job_.valid(); dirty_ = fresh_ = false; added_ = waited_ = 0; }

bool StageMeshes::picture(uint64_t tex, const uint8_t* rgba, int w, int h) {
    const bool model = stage_models_wants(tex), grass = stage_grass_wants(tex); if (!model && !grass) return false;
    if (rgba) { if (model) stage_models_picture(tex, rgba, w, h); if (grass) stage_grass_picture(tex, rgba, w, h); dirty_ = !parts_.empty(); }   // the models that were made without it are made again
    return true;
}

static StageMeshes g_meshes;
static const GeStageMeshes k_hook = {
    [](uint64_t shape, const float* world, bool* known) { return g_meshes.find(shape, world, known); },
    [](uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf) { g_meshes.add(shape, world, tex, solid, v, n, strip, uvxf); },
    [] { g_meshes.next(); }, [] { g_meshes.clear(); },
    [](uint64_t tex, const uint8_t* rgba, int w, int h) { return g_meshes.picture(tex, rgba, w, h); }};
void dissidia_register_stage_meshes() { ge_draw_set_stage_meshes(&k_hook); }
