#include "stage_meshes.h"
#include "gear_teeth.h"
#include "psp_relief.h"
#include "stage_models.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

static uint64_t mix(uint64_t h, const float* p, int n) { for (int i = 0; i < n; i++) { uint32_t w; std::memcpy(&w, p + i, 4); h = (h ^ w) * 1099511628211ull; } return h ^ h >> 31; }

const GeStageMesh* StageMeshes::find(uint64_t shape, const float* world, bool* known) {
    const auto s = shapes_.find(shape);
    const uint64_t pose = s != shapes_.end() && s->second.places > MOVING ? s->second.home : mix(shape, world, 12);
    *known = parts_.count(pose) != 0;
    const auto it = meshes_.find(pose);
    return it == meshes_.end() ? nullptr : it->second.get();
}

void StageMeshes::add(uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf) {
    const uint64_t pose = mix(shape, world, 12);
    Shape& s = shapes_[shape];
    if (!s.places++) s.home = pose;
    dirty_ = true; added_++;
    if (s.places > MOVING) {   // only the first place counts from now on
        for (auto it = parts_.begin(); it != parts_.end();) it = it->second->shape == shape && it->first != s.home ? parts_.erase(it) : std::next(it);
        return;
    }
    auto p = std::make_shared<Part>();
    p->shape = shape; p->tex = tex; std::memcpy(p->uvxf, uvxf, 16); std::memcpy(p->draw.world, world, 48); p->draw.solid = solid && stone_solid(tex)
        && std::any_of(v, v + n, [](const GeGpuVertex& q) { return q.color[3] > 153; });   // glass can have a stone's picture: see-through all over, like the relief's limit
    const float vol = world[0] * (world[4] * world[8] - world[5] * world[7]) - world[1] * (world[3] * world[8] - world[5] * world[6]) + world[2] * (world[3] * world[7] - world[4] * world[6]);
    if (vol != 0) for (int i = 0; i + 2 < n; i += strip ? 1 : 3) {
        const int odd = strip && (i & 1);
        const GeGpuVertex *a = &v[i + odd], *b = &v[i + !odd], *c = &v[i + 2];
        if (!std::memcmp(a->pos, b->pos, 12) || !std::memcmp(b->pos, c->pos, 12) || !std::memcmp(a->pos, c->pos, 12)) continue;
        for (const auto* q : {a, b, c}) p->draw.v.push_back(*q);
    }
    parts_[pose] = std::move(p);
}

StageMeshes::Meshes StageMeshes::work(Parts parts, std::unordered_map<uint64_t, Shape> shapes, Meshes before, bool coarse) {
    static std::atomic<uint32_t> serial{0};
    std::map<uint64_t, std::vector<uint64_t>> groups;   // the fixed stage, and the parts that move together: by the place they were first seen in
    for (const auto& [pose, p] : parts) groups[shapes[p->shape].places > MOVING ? mix(1, p->draw.world, 12) | 1 : 0].push_back(pose);
    Meshes out; const auto t0 = std::chrono::steady_clock::now();
    for (auto& [g, poses] : groups) {
        std::sort(poses.begin(), poses.end());
        std::vector<StageDraw> draws; std::vector<char> teeth, plain(poses.size(), 0);
        for (uint64_t pose : poses) {
            const Part& p = *parts[pose]; draws.push_back(p.draw);
            const auto q = gear_teeth(p.tex, p.draw.v.data(), int(p.draw.v.size()), false, p.uvxf); teeth.push_back(!q.empty());
            for (size_t i = 0; i + 3 < q.size(); i += 4) for (size_t k : {0, 1, 2, 2, 1, 3}) draws.back().v.push_back(q[i + k]);
        }
        if (g == 0) {   // the finer models of the fixed stage (stage_models.h): what they give is not rounded again
            std::vector<StageModelDraw> md(draws.size());
            for (size_t i = 0; i < md.size(); i++) { const Part& p = *parts[poses[i]]; md[i].tex = p.tex; md[i].tris = draws[i].v; std::memcpy(md[i].world, p.draw.world, 48); std::memcpy(md[i].uvxf, p.uvxf, 16); }
            stage_models(md, coarse);
            for (size_t i = 0; i < md.size(); i++) if (!md[i].out.empty()) { draws[i].v = std::move(md[i].out); draws[i].solid = false; teeth[i] = 1; plain[i] = md[i].plain; }
        }
        std::vector<std::vector<uint8_t>> moved(draws.size()); std::vector<std::vector<GeGpuVertex>> made(draws.size());
        if (!coarse) made = round_corners(draws, &moved);   // not on Low: on a phone they take a fight from 60 to 30 frames per second
        for (size_t i = 0; i < poses.size(); i++) {
            if (made[i].empty()) { if (!teeth[i]) continue; made[i] = std::move(draws[i].v); moved[i].assign(made[i].size(), 0); std::fill(moved[i].begin() + long(std::min(parts[poses[i]]->draw.v.size(), made[i].size())), moved[i].end(), 1); }
            const auto old = before.find(poses[i]);
            if (old != before.end() && old->second->plain == bool(plain[i]) && old->second->v.size() == made[i].size() && !std::memcmp(old->second->v.data(), made[i].data(), made[i].size() * sizeof(GeGpuVertex))) { out[poses[i]] = old->second; continue; }   // as it was: its buffers stay
            auto m = std::make_shared<GeStageMesh>(); m->v = std::move(made[i]); m->moved = std::move(moved[i]); m->id = ++serial; m->plain = plain[i]; out[poses[i]] = std::move(m);
        }
    }
    static const bool log = std::getenv("PSPRECOMP_STAGE_MESH_LOG") != nullptr;
    if (log) {
        size_t was = 0, is = 0; for (const auto& [pose, m] : out) { was += parts[pose]->draw.v.size() / 3; is += m->v.size() / 3; }
        std::fprintf(stderr, "[STAGEMESH] %zu draws in %zu groups, %zu with another mesh: %zu -> %zu triangles, %.0f ms\n", parts.size(), groups.size(), out.size(), was, is, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    return out;
}

void StageMeshes::next(bool wait) {
    if (job_.valid()) {
        if (!wait && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        Meshes m = job_.get();
        if (!drop_) meshes_ = std::move(m);
        drop_ = false;
        const auto now = std::chrono::steady_clock::now(); rest_ = now + 4 * (now - began_);   // the camera shows new parts all the time: at most a fifth of one core
    }
    if (const bool c = psp_relief_level() == 1; c != coarse_) { coarse_ = c; dirty_ = !parts_.empty(); }
    const bool quiet = added_ == 0 || ++waited_ > 20; added_ = 0;   // the stage comes in over a few pictures: not one job for each
    if (!dirty_ || !(wait || (quiet && std::chrono::steady_clock::now() >= rest_))) return;
    dirty_ = false; waited_ = 0; began_ = std::chrono::steady_clock::now();
    job_ = std::async(std::launch::async, work, parts_, shapes_, meshes_, coarse_);
    if (wait) next(true);
}
void StageMeshes::clear() { shapes_.clear(); parts_.clear(); meshes_.clear(); drop_ = job_.valid(); dirty_ = false; added_ = waited_ = 0; }

bool StageMeshes::picture(uint64_t tex, const uint8_t* rgba, int w, int h) {
    if (!stage_models_wants(tex)) return false;
    if (rgba) { stage_models_picture(tex, rgba, w, h); dirty_ = !parts_.empty(); }   // the models that were made without it are made again
    return true;
}

static StageMeshes g_meshes;
static const GeStageMeshes k_hook = {
    [](uint64_t shape, const float* world, bool* known) { return g_meshes.find(shape, world, known); },
    [](uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf) { g_meshes.add(shape, world, tex, solid, v, n, strip, uvxf); },
    [] { g_meshes.next(); }, [] { g_meshes.clear(); },
    [](uint64_t tex, const uint8_t* rgba, int w, int h) { return g_meshes.picture(tex, rgba, w, h); }};
void dissidia_register_stage_meshes() { ge_draw_set_stage_meshes(&k_hook); }
