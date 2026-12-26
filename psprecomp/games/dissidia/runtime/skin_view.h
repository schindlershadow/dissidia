// games/dissidia/runtime/skin_view.h - a picture of a costume model (.gmo) for Settings > Mods > Skins: the standing motion, seen from any side,
// drawn by the CPU into an RGBA8 image. No dependency on the running game.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace dissidia_skins {

class SkinView {
public:
    bool load(const std::vector<uint8_t>& gmo);   // false: not a sound model (skin_model_check), or nothing to draw
    /// The model turned by `yaw` (radians, 0 = from the front) at `seconds` of its first motion; straight alpha, transparent around it. `smooth`: clean edges, about twice the work.
    void render(float yaw, double seconds, int w, int h, std::vector<uint8_t>* rgba, bool smooth = true);

private:
    using Mat = std::array<float, 12>;   // 3 rows of 4
    struct Place { float t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1}; };
    struct Curve { int kind = 0, dims = 0; std::vector<float> keys; };
    struct Line { int bone = 0, channel = 0, curve = 0; };
    struct Vert { float p[3], n[3], uv[2], c[4]; uint16_t skin[8]; float w[8]; uint8_t nw = 0; };   // skin: into skins_
    struct Skin { int bone = 0; Mat offset; };
    struct Tri { uint32_t v[3]; int tex; };
    struct Tex { int w = 0, h = 0; std::vector<uint32_t> px; };
    struct Out { float p[3], n[3]; };
    void pose(double seconds);

    std::vector<int> parent_;
    std::vector<Place> place_;
    std::vector<Curve> curves_;
    std::vector<Line> lines_;
    std::vector<Skin> skins_;
    std::vector<Vert> verts_;
    std::vector<Tri> tris_;
    std::vector<Tex> tex_;
    std::vector<Out> out_;
    float start_ = 0, end_ = 0, rate_ = 30, mid_[3] = {0, 0, 0}, half_h_ = 1, half_w_ = 1;
};

}  // namespace dissidia_skins
