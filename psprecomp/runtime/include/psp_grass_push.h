#pragma once
// What presses the grass down: every fighter at its feet, the way it came (upright again after 2.5 s), a ring where it lands. Made from where the fighters are
// in this picture and the ones before; nothing of the game is written, and a rollback only shows as a short way.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

constexpr int PSP_GRASS_PUSHES = 24;   // u_push in psp_grass.cpp
struct GrassPushes {
    float at[PSP_GRASS_PUSHES][4], force[PSP_GRASS_PUSHES][4]; int n = 0;   // at: place, radius; force: how flat 0..1, 1 = a ring
    /// `places`: x y z of each fighter's feet. At most `cap` pushes. Always true.
    bool step(const float* places, int count, float dt, int cap) {
        dt = std::clamp(dt, 0.001f, 0.1f); n = 0; cap = std::min(cap, PSP_GRASS_PUSHES);
        for (Trail& q : trail_) q.age += dt;
        trail_.erase(std::remove_if(trail_.begin(), trail_.end(), [](const Trail& q) { return q.age > (q.ring ? RING : WAY); }), trail_.end());
        for (int i = 0; i < 8; i++) {
            Was& w = was_[i]; if (i >= count) { w = Was{}; continue; }
            const float* q = places + 3 * i;
            if (!w.there || std::hypot(q[0] - w.raw[0], q[1] - w.raw[1], q[2] - w.raw[2]) > 8) { w = Was{}; std::memcpy(w.p, q, 12); std::memcpy(w.raw, q, 12); std::memcpy(w.mark, q, 12); w.there = true; }
            else {   // the game moves them 30 times a second
                std::memcpy(w.raw, q, 12); const float k = 1 - std::exp(-dt / 0.06f), y = w.p[1]; float x0 = w.p[0], z0 = w.p[2];
                for (int c = 0; c < 3; c++) w.p[c] += (q[c] - w.p[c]) * k;
                const float vy = (w.p[1] - y) / dt, speed = std::hypot(w.p[0] - x0, w.p[2] - z0) / dt;
                if (vy < -6) w.falling = true; else if (w.falling && vy > -2) { w.falling = false; trail_.push_back({{w.raw[0], w.raw[1], w.raw[2]}, 4.5f, 0, true}); }
                if (std::hypot(w.p[0] - w.mark[0], w.p[2] - w.mark[2]) > 0.7f) { trail_.push_back({{w.p[0], w.p[1], w.p[2]}, speed > 9 ? 2.0f : 1.3f, 0, false}); std::memcpy(w.mark, w.p, 12); }
            }
            add(w.p, 1.2f, 1, false, cap);
        }
        for (auto q = trail_.rbegin(); q != trail_.rend(); ++q) {
            if (q->ring) add(q->p, 0.6f + (q->r - 0.6f) * std::min(q->age / 0.45f, 1.0f), 1 - q->age / RING, true, cap);
            else add(q->p, q->r, 1 - q->age * q->age / (WAY * WAY), false, cap);
        }
        return true;
    }
private:
    static constexpr float WAY = 2.5f, RING = 0.7f;
    struct Trail { float p[3], r, age; bool ring; };
    struct Was { float p[3] = {}, raw[3] = {}, mark[3] = {}; bool there = false, falling = false; };
    std::vector<Trail> trail_; Was was_[8];
    void add(const float* p, float r, float f, bool ring, int cap) {
        if (n >= cap || f <= 0.01f) return;
        std::memcpy(at[n], p, 12); at[n][3] = r; force[n][0] = f; force[n][1] = ring; force[n][2] = force[n][3] = 0; n++;
    }
};
