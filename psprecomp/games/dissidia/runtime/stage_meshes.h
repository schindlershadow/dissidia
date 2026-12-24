// games/dissidia/runtime/stage_meshes.h - the better shapes of the stages while surface relief is on: gear teeth and round corners
// (docs/GRAPHICS.md, "Surface relief"). Render thread, except for the work itself, which a helper thread does.
#pragma once
#include "psp_ge_draw.h"
#include "stone_corners.h"
#include <chrono>
#include <future>
#include <memory>
#include <unordered_map>

class StageMeshes {
public:
    const GeStageMesh* find(uint64_t shape, const float* world, bool* known);
    void add(uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf);
    void next(bool wait = false);   // a new picture: finished shapes come into use here, all together, so walls that meet always match
    void clear();                   // another stage
    bool picture(uint64_t tex, const uint8_t* rgba, int w, int h);   // GeStageMeshes::picture
private:
    static constexpr int MOVING = 24;   // the same vertices in more places than this: a part that moves (or very many copies)
    struct Part { uint64_t shape, tex; float uvxf[4]; StageDraw draw; };
    struct Shape { uint64_t home = 0; int places = 0; };
    using Parts = std::unordered_map<uint64_t, std::shared_ptr<const Part>>;            // by shape and place
    using Meshes = std::unordered_map<uint64_t, std::shared_ptr<const GeStageMesh>>;
    static Meshes work(Parts parts, std::unordered_map<uint64_t, Shape> shapes, Meshes before, bool coarse);
    std::unordered_map<uint64_t, Shape> shapes_;
    Parts parts_;
    Meshes meshes_;
    std::future<Meshes> job_;
    std::chrono::steady_clock::time_point began_, rest_;   // rest_: no new job before this
    bool coarse_ = false, drop_ = false, dirty_ = false;   // drop_: the job is about the stage before
    int added_ = 0, waited_ = 0;
};
