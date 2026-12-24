#include "psp_glow_set.h"

#include <algorithm>
#include <cmath>

namespace {
const float kTouch = 0.1f;        // parts closer than this are one object (a crystal's faces are drawn apart)
const int kSteady = 8;            // drawn at one place this many scenes in a row and for this many seconds: a stage piece (as rt_persist_note). Only those have a light:
const double kSteadyS = 0.25;     // a moving one is a new key every 30 Hz step (Empyreal Paradox's drifting debris)
const double kGoneS = 0.2;        // in view and not drawn for this many seconds: broken (the scenes between two 30 Hz steps use a blended camera, not the one the game culled with)
const double kFadeS = 0.5;        // a light comes and goes over this many seconds
const float kInside = 0.25f;      // objects whose boxes share this much of the smaller one are one thing (an ice cluster's shards; crystals side by side share 0.06)
const float kSwitch = 0.8f;       // a new object takes a lit one's place when it is this much nearer
}  // namespace

bool psp_box_off_view(const float lo[3], const float hi[3], const float proj[16], const float view[12]) {
    int out[5] = {0, 0, 0, 0, 0};   // corners beyond the left, right, bottom, top edge, and behind the camera
    for (int c = 0; c < 8; ++c) {
        const float p[3] = {c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2]};
        float e[3], q[4];
        for (int k = 0; k < 3; ++k) e[k] = view[k] * p[0] + view[3 + k] * p[1] + view[6 + k] * p[2] + view[9 + k];
        for (int k = 0; k < 4; ++k) q[k] = proj[k] * e[0] + proj[4 + k] * e[1] + proj[8 + k] * e[2] + proj[12 + k];
        out[0] += q[0] < -q[3]; out[1] += q[0] > q[3]; out[2] += q[1] < -q[3]; out[3] += q[1] > q[3]; out[4] += q[3] <= 0.f;
    }
    return std::any_of(out, out + 5, [](int n) { return n == 8; });
}

const std::vector<PspGlowSet::Part>& PspGlowSet::draw(uint64_t key, uint64_t kind, const float spec[5], const float* T, size_t nf) {
    Draw& d = draws_[key];
    if (d.last != now_) { d.streak = d.last + 1 == now_ ? d.streak + 1 : 1; if (d.streak == 1) d.since = time_; d.last = now_; }
    if (d.parts.empty() && (d.streak < kSteady || time_ - d.since < kSteadyS)) return d.parts;
    if (!d.parts.empty() && d.kind == kind && std::equal(spec, spec + 5, d.spec)) return d.parts;
    d.kind = kind; std::copy(spec, spec + 5, d.spec); d.parts.clear(); dirty_ = true;
    // connected parts: triangles sharing a vertex (positions rounded to 1 cm)
    const size_t nt = nf / 9;
    std::vector<int> par(nt);
    for (size_t i = 0; i < nt; ++i) par[i] = int(i);
    auto find = [&](int x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; };
    std::unordered_map<uint64_t, int> at;
    std::vector<std::pair<int, const float*>> corners;
    for (size_t i = 0; i < nt; ++i) for (int v = 0; v < 3; ++v) {
        const float* q = T + i * 9 + v * 3;
        const uint64_t k = (uint64_t(int64_t(std::lround(q[0] * 100.f)) & 0x1FFFFF) << 42) ^ (uint64_t(int64_t(std::lround(q[1] * 100.f)) & 0x1FFFFF) << 21) ^ uint64_t(int64_t(std::lround(q[2] * 100.f)) & 0x1FFFFF);
        const auto r = at.emplace(k, int(i));
        if (!r.second) par[find(int(i))] = find(r.first->second);
        else corners.push_back({int(i), q});
    }
    std::unordered_map<int, size_t> index;
    for (int k = 0; k < 3; ++k) { d.lo[k] = 1e30f; d.hi[k] = -1e30f; }
    for (size_t i = 0; i < nt; ++i) {
        const auto r = index.emplace(find(int(i)), d.parts.size());
        if (r.second) d.parts.push_back({{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}, 0, {}});
        Part& p = d.parts[r.first->second];
        for (int v = 0; v < 9; ++v) { const float x = T[i * 9 + v]; const int a = v % 3; p.lo[a] = std::min(p.lo[a], x); p.hi[a] = std::max(p.hi[a], x); d.lo[a] = std::min(d.lo[a], x); d.hi[a] = std::max(d.hi[a], x); }
        ++p.tris;
    }
    for (const auto& c : corners) { auto& to = d.parts[index[find(c.first)]].corners; to.insert(to.end(), c.second, c.second + 3); }
    return d.parts;
}

void PspGlowSet::remark(const std::function<bool(uint64_t, float*)>& find) {
    for (auto it = draws_.begin(); it != draws_.end();) if (find(it->second.kind, it->second.spec)) ++it; else it = draws_.erase(it);
    dirty_ = true;
}

void PspGlowSet::group() {
    struct Item { const Draw* d; const Part* p; uint64_t id; };
    std::vector<Item> v;
    for (const auto& kv : draws_) for (size_t i = 0; i < kv.second.parts.size(); ++i) v.push_back({&kv.second, &kv.second.parts[i], kv.first + i * 0x9E3779B97F4A7C15ull});
    std::vector<size_t> par(v.size());
    for (size_t i = 0; i < v.size(); ++i) par[i] = i;
    auto find = [&](size_t x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; };
    auto touch = [](const Part& a, const Part& b) {
        for (int k = 0; k < 3; ++k) if (a.lo[k] > b.hi[k] + kTouch || b.lo[k] > a.hi[k] + kTouch) return false;
        return true;
    };
    // shortcut: every pair is tested (a few hundred parts, only when a piece appears or goes); sort by x first if a stage has thousands
    for (size_t i = 0; i < v.size(); ++i) for (size_t j = 0; j < i; ++j) {   // faces with a common corner: one object
        if (v[i].d->kind != v[j].d->kind || find(i) == find(j) || !touch(*v[i].p, *v[j].p)) continue;
        const auto &a = v[i].p->corners, &b = v[j].p->corners;
        bool meet = false;
        for (size_t m = 0; m < a.size() && !meet; m += 3) for (size_t n = 0; n < b.size() && !meet; n += 3)
            meet = std::fabs(a[m] - b[n]) < kTouch && std::fabs(a[m + 1] - b[n + 1]) < kTouch && std::fabs(a[m + 2] - b[n + 2]) < kTouch;
        if (meet) par[find(i)] = find(j);
    }
    struct Box { Part b; const Draw* d; uint64_t id; };
    std::unordered_map<size_t, Box> box;
    for (size_t i = 0; i < v.size(); ++i) {
        Box& b = box.emplace(find(i), Box{*v[i].p, v[i].d, v[i].id}).first->second;
        for (int a = 0; a < 3; ++a) { b.b.lo[a] = std::min(b.b.lo[a], v[i].p->lo[a]); b.b.hi[a] = std::max(b.b.hi[a], v[i].p->hi[a]); }
        b.id = std::min(b.id, v[i].id);
    }
    std::vector<Box> whole;   // objects stuck in each other: one thing
    for (auto& kv : box) whole.push_back(std::move(kv.second));
    std::sort(whole.begin(), whole.end(), [](const Box& a, const Box& b) { return a.id < b.id; });
    par.resize(whole.size());
    for (size_t i = 0; i < par.size(); ++i) par[i] = i;
    for (size_t i = 0; i < whole.size(); ++i) for (size_t j = 0; j < i; ++j) {
        const Part &a = whole[i].b, &b = whole[j].b;
        if (whole[i].d->kind != whole[j].d->kind || !touch(a, b)) continue;
        float share = 1.f;
        for (int k = 0; k < 3; ++k) {
            const float small = std::min(a.hi[k] - a.lo[k], b.hi[k] - b.lo[k]);
            if (small > 2 * kTouch) share *= std::max(0.f, std::min(a.hi[k], b.hi[k]) - std::max(a.lo[k], b.lo[k])) / small;
        }
        if (share >= kInside) par[find(i)] = find(j);
    }
    for (size_t i = 0; i < whole.size(); ++i) if (const size_t to = find(i); to != i) {
        for (int k = 0; k < 3; ++k) { whole[to].b.lo[k] = std::min(whole[to].b.lo[k], whole[i].b.lo[k]); whole[to].b.hi[k] = std::max(whole[to].b.hi[k], whole[i].b.hi[k]); }
        whole[to].id = std::min(whole[to].id, whole[i].id);
    }
    objects_.clear();
    for (size_t i = 0; i < whole.size(); ++i) {
        if (find(i) != i) continue;
        const Box& b = whole[i];
        Object o; o.id = b.id;
        float s = 0.f;
        for (int a = 0; a < 3; ++a) { o.light.p[a] = 0.5f * (b.b.lo[a] + b.b.hi[a]); const float e = b.b.hi[a] - b.b.lo[a]; s += e * e; }
        std::copy(b.d->spec, b.d->spec + 5, o.light.spec);
        o.light.clear = std::min(0.5f * std::sqrt(s), 0.5f * o.light.spec[3]);   // at most half the reach: the rest still gets shadows
        objects_.push_back(o);
    }
}

std::vector<PspGlowSet::Light> PspGlowSet::end_scene(const float proj[16], const float view[12], const float* player, size_t max, double now_s) {
    const float step = float(std::min(std::max(now_s - time_, 0.0), 0.1) / kFadeS);
    time_ = now_s;
    for (auto it = draws_.begin(); it != draws_.end();) {
        const Draw& d = it->second;
        const bool drawn = d.last == now_, off = !drawn && psp_box_off_view(d.lo, d.hi, proj, view);
        if (drawn || (!d.parts.empty() && (off || now_s - d.seen < kGoneS))) {
            if (drawn || off) it->second.seen = now_s;   // off screen is unseen, not missing: the time starts when it is in view again
            if (off) it->second.last = now_ - 1;
            ++it;
        } else { dirty_ |= !d.parts.empty(); it = draws_.erase(it); }
    }
    if (dirty_) { group(); dirty_ = false; }
    ++now_;
    std::vector<std::pair<float, const Object*>> order;
    for (const Object& o : objects_) {
        float d2 = 0.f;
        if (player) for (int a = 0; a < 3; ++a) d2 += (o.light.p[a] - player[a]) * (o.light.p[a] - player[a]);
        order.push_back({d2 * (lit_.count(o.id) ? kSwitch * kSwitch : 1.f), &o});
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->id < b.second->id; });
    if (order.size() > max) order.resize(max);
    const bool start = lit_.empty();   // a stage starts with its lights on
    std::unordered_map<uint64_t, const Light*> want;
    for (const auto& o : order) want[o.second->id] = &o.second->light;
    for (auto it = lit_.begin(); it != lit_.end();) {
        const auto w = want.find(it->first);
        if (w != want.end()) { it->second.light = *w->second; it->second.level = std::min(1.f, it->second.level + step); ++it; }
        else if ((it->second.level -= step) > 0.f) ++it;
        else it = lit_.erase(it);
    }
    for (const auto& o : order) if (lit_.size() < max) lit_.emplace(o.second->id, Lit{o.second->light, start ? 1.f : 0.f});   // the others wait until one has faded out
    std::vector<Light> out;
    for (const auto& kv : lit_) { out.push_back(kv.second.light); out.back().spec[4] *= kv.second.level; }
    return out;
}
