// games/dissidia/runtime/stage_meshes.h - the better shapes of the stages while surface relief is on: gear teeth and round corners
// (docs/GRAPHICS.md, "Surface relief"), and the grass on them ("Grass"). Render thread, except for the work itself, which a helper thread does.
#pragma once
#include "psp_ge_draw.h"
#include "stone_corners.h"
#include <chrono>
#include <future>
#include <memory>
#include <unordered_map>
#include <vector>

class StageMeshes {
public:
    const GeStageMesh* find(uint64_t shape, const float* world, bool* known);
    void add(uint64_t shape, const float* world, uint64_t tex, bool solid, const GeGpuVertex* v, int n, bool strip, const float* uvxf);
    void next(bool wait = false);   // a new picture: finished shapes come into use here, all together, so walls that meet always match
    void clear();                   // another stage
    bool picture(uint64_t tex, const uint8_t* rgba, int w, int h);   // GeStageMeshes::picture
private:
    static constexpr int MOVING = 24;   // the same vertices in more places than this: a part that moves (or very many copies)
    struct Part { uint64_t shape, tex; float uvxf[4]; StageDraw draw; bool opaque; };
    struct Shape { uint64_t home = 0; int places = 0; };
    using Parts = std::unordered_map<uint64_t, std::shared_ptr<const Part>>;            // by shape and place
    using Meshes = std::unordered_map<uint64_t, std::shared_ptr<const GeStageMesh>>;
    static Meshes work(Parts parts, std::unordered_map<uint64_t, Shape> shapes, Meshes before, int relief, int grass, int trees, bool quick);
    std::unordered_map<uint64_t, Shape> shapes_;
    struct Seen { uint64_t key = 0; const GeStageMesh* mesh = nullptr; bool known = false; };
    std::vector<Seen> seen_ = std::vector<Seen>(32768);   // find()'s answers since the last change: up to 5,000 draws ask for the same every picture
    uint64_t change_ = 1;           // goes into the keys of seen_: a change forgets them all
    Parts parts_;
    Meshes meshes_;
    std::future<Meshes> job_;
    std::chrono::steady_clock::time_point began_, rest_;   // rest_: no new job before this
    int relief_ = 0, grass_ = 0, trees_ = 0;    // the levels the meshes are for; Low and Medium..High differ, for the shapes
    bool drop_ = false, dirty_ = false;   // drop_: the job is about the stage before
    bool fresh_ = false, quick_ = false;  // new parts nobody has looked at; the job makes only their statues and teeth
    int added_ = 0, waited_ = 0;
};
