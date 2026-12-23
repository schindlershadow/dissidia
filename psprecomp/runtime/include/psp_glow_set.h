// The lights of the glowing stage pieces (`glow` lines of stage_lights.txt, psp_screenfx.cpp): one per object, for the ray-traced lighting.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

/// The box around `lo` .. `hi` (world) is wholly off one side of the view: the game does not draw it, broken or not.
bool psp_box_off_view(const float lo[3], const float hi[3], const float proj[16], const float view[12]);

class PspGlowSet {
public:
    struct Light { float p[3], spec[5], clear; };   // spec: r g b radius intensity; clear: half the object's size (it must not shadow its own light), at most half the radius
    struct Part { float lo[3], hi[3]; int tris; std::vector<float> corners; };
    /// A marked piece drawn in this scene. `key` names the draw, `kind` the mark it matched; the triangles (9 floats each) are read once per key.
    /// Its parts, empty until it has stood still for a moment.
    const std::vector<Part>& draw(uint64_t key, uint64_t kind, const float spec[5], const float* tris, size_t n_floats);
    /// The scene is complete: its lights, at most `max`, the nearest to `player` (may be null). A piece keeps its light
    /// while it is outside the view (the game culls it there) and loses it once it is in view and no longer drawn (broken). `now_s`: the time in seconds;
    /// lights fade in and out.
    std::vector<Light> end_scene(const float proj[16], const float view[12], const float* player, size_t max, double now_s);
    /// The marks were edited: `find(kind, spec)` gives a kind's values now, false = no longer marked.
    void remark(const std::function<bool(uint64_t kind, float* spec)>& find);
    void clear() { draws_.clear(); objects_.clear(); lit_.clear(); dirty_ = false; }

private:
    struct Draw { uint64_t kind; float spec[5]; std::vector<Part> parts; float lo[3], hi[3]; uint32_t last = 0; int streak = 0; double since = 0, seen = 0; };
    struct Object { uint64_t id; Light light; };
    void group();
    std::unordered_map<uint64_t, Draw> draws_;
    std::vector<Object> objects_;
    struct Lit { Light light; float level; };   // level: 0 .. 1, lights fade in and out
    std::unordered_map<uint64_t, Lit> lit_;     // the objects with a light in the last scene
    double time_ = 0;
    uint32_t now_ = 1;
    bool dirty_ = false;
};
