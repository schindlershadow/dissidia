// games/dissidia/runtime/model_anims.cpp — see model_anims.h. Format: tools/charmod_gmo.py, blender/io_scene_dissidia.
#include "model_anims.h"

#include <algorithm>
#include <cstring>

namespace dissidia {
namespace {

constexpr size_t kMagic = 16;                       // before the root chunk
constexpr uint16_t kRoot = 2, kModel = 3, kBone = 4, kPart = 5, kMotion = 0xB;

struct Chunk { size_t at, head, size; uint16_t type; };

// The chunks of [from, to); false when one does not fit.
bool chunks(const std::vector<uint8_t>& d, size_t from, size_t to, std::vector<Chunk>* out) {
    while (from < to) {
        if (to - from < 8) return false;
        uint16_t t, h; uint32_t s;
        std::memcpy(&t, &d[from], 2); std::memcpy(&h, &d[from + 2], 2); std::memcpy(&s, &d[from + 4], 4);
        const size_t head = t & 0x8000 ? 8 : h;     // a command has no header of its own
        if (s < 8 || s > to - from || head < 8 || head > s) return false;
        out->push_back({from, head, s, t});
        from += s;
    }
    return true;
}

// Both blocks list the bones: the animations' own list is what their numbers refer to.
struct Parts { Chunk anims{}; std::vector<std::string> mesh_bones, anim_bones; };

bool parts(const std::vector<uint8_t>& d, Parts* p) {
    std::vector<Chunk> root, blocks;
    if (d.size() < kMagic + 8 || !chunks(d, kMagic, d.size(), &root) || root.size() != 1 || root[0].type != kRoot) return false;
    if (!chunks(d, root[0].at + root[0].head, root[0].at + root[0].size, &blocks)) return false;
    int meshes = 0, anims = 0;
    for (const Chunk& b : blocks) {
        if (b.type != kModel) continue;
        std::vector<Chunk> in;
        if (!chunks(d, b.at + b.head, b.at + b.size, &in)) return false;
        std::vector<std::string> bones;
        bool part = false, motion = false;
        for (const Chunk& c : in) {
            part |= c.type == kPart;
            motion |= c.type == kMotion;
            if (c.type == kBone && c.head > 16) {
                const char* n = reinterpret_cast<const char*>(&d[c.at + 16]);
                bones.emplace_back(n, strnlen(n, c.head - 16));
            }
        }
        if (part && !motion) { meshes++; p->mesh_bones = std::move(bones); }
        else if (motion && !part) { anims++; p->anims = b; p->anim_bones = std::move(bones); }
        else return false;
    }
    return meshes == 1 && anims == 1;
}

}  // namespace

std::vector<uint8_t> model_with_anims(const std::vector<uint8_t>& model, const std::vector<uint8_t>& donor, std::string* why) {
    Parts m, o;
    why->clear();
    if (!parts(model, &m) || !parts(donor, &o)) { *why = "not a fighter model with one skeleton and one set of animations"; return {}; }
    if (m.mesh_bones.empty() || m.mesh_bones != o.anim_bones) { *why = "another skeleton"; return {}; }
    const auto a = model.begin() + static_cast<std::ptrdiff_t>(m.anims.at), a_end = a + static_cast<std::ptrdiff_t>(m.anims.size);
    const auto b = donor.begin() + static_cast<std::ptrdiff_t>(o.anims.at), b_end = b + static_cast<std::ptrdiff_t>(o.anims.size);
    if (std::equal(a, a_end, b, b_end)) return {};
    std::vector<uint8_t> out(model.begin(), a);
    out.insert(out.end(), b, b_end);
    out.insert(out.end(), a_end, model.end());
    const uint32_t root = static_cast<uint32_t>(out.size() - kMagic);
    std::memcpy(&out[kMagic + 4], &root, 4);
    return out;
}

}  // namespace dissidia
