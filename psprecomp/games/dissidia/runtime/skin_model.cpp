// games/dissidia/runtime/skin_model.cpp - see skin_model.h. The format is described in blender/io_scene_dissidia/dfx/chunks.py and gmo.py:
// 16 bytes "OMG.00.1PSP", then one File chunk. A chunk is u16 type, u16 header size, u32 size; a type with the top bit set is a command
// (arguments only), the others are blocks (a header with the name, then child chunks; Arrays and FCurve hold raw data).
#include "skin_model.h"

#include "gim_decode.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dissidia_skins {
namespace {

using Bytes = std::vector<uint8_t>;
enum : uint16_t { FILE_ = 2, MODEL = 3, BONE = 4, PART = 5, MESH = 6, ARRAYS = 7, MATERIAL = 8, LAYER = 9, TEXTURE = 10, MOTION = 11, FCURVE = 12 };
enum : uint16_t { IMAGE = 0x8013, PARENT = 0x8041, VISIBILITY = 0x8042, BLEND_BONES = 0x8044, BLEND_OFFSETS = 0x8045, DRAW_PART = 0x804E, SET_MATERIAL = 0x8061,
                  BLEND_SUBSET = 0x8062, DRAW_ARRAYS = 0x8066, SET_TEXTURE = 0x8091, FRAME_LOOP = 0x80B1, FRAME_RATE = 0x80B2, ANIMATE = 0x80B3 };
constexpr size_t kMaxBytes = 3u * 1024 * 1024, kMaxBones = 128;
constexpr int kMaxTexture = 1024;   // retail stays at 512; pack models go to 1024

uint32_t u32(const Bytes& b, size_t o) { uint32_t v; std::memcpy(&v, &b[o], 4); return v; }
float f32(const Bytes& b, size_t o) { float v; std::memcpy(&v, &b[o], 4); return v; }
uint16_t u16(const Bytes& b, size_t o) { uint16_t v; std::memcpy(&v, &b[o], 2); return v; }

struct Chunk {
    uint16_t type = 0;
    Bytes head;                  // a block's bytes 8 .. header size
    Bytes data;                  // a command's arguments, or the raw body of Arrays / FCurve
    std::vector<Chunk> kids;
    std::string name() const {   // after two u32
        if (head.size() <= 8) return {};
        const char* s = reinterpret_cast<const char*>(head.data()) + 8;
        return std::string(s, strnlen(s, head.size() - 8));
    }
    std::vector<const Chunk*> all(uint16_t t) const { std::vector<const Chunk*> v; for (auto& k : kids) if (k.type == t) v.push_back(&k); return v; }
    const Chunk* first(uint16_t t) const { for (auto& k : kids) if (k.type == t) return &k; return nullptr; }
};

bool fail(std::string* why, const std::string& text) { if (why) *why = text; return false; }

bool parse(const Bytes& b, size_t at, size_t end, int depth, std::vector<Chunk>* out, std::string* why) {
    if (depth > 8) return fail(why, "blocks nested too deep");
    while (at < end) {
        if (end - at < 8) return fail(why, "stray bytes between chunks");
        Chunk c;
        c.type = u16(b, at);
        const size_t hs = u16(b, at + 2), size = u32(b, at + 4);
        if (size < 8 || size % 4 || size > end - at) return fail(why, "a chunk runs past its end");
        if (c.type & 0x8000) {
            c.data.assign(b.begin() + long(at + 8), b.begin() + long(at + size));
        } else {
            if (hs < 8 || hs > size) return fail(why, "a block header runs past its end");
            c.head.assign(b.begin() + long(at + 8), b.begin() + long(at + hs));
            if (c.type == ARRAYS || c.type == FCURVE) c.data.assign(b.begin() + long(at + hs), b.begin() + long(at + size));
            else if (!parse(b, at + hs, at + size, depth + 1, &c.kids, why)) return false;
            // the header's first two words are offsets from the block's start, which the game follows: its children, or the raw data after its own 16 bytes
            const bool raw = c.type == ARRAYS || c.type == FCURVE;
            if (c.head.size() < 8 || u32(c.head, 0) != (raw ? size : hs) || u32(c.head, 4) != hs + (raw ? 16 : 0)) return fail(why, "a block header points to the wrong place");
        }
        out->push_back(std::move(c));
        at += size;
    }
    return true;
}

bool parse_file(const Bytes& b, Chunk* file, std::string* why) {
    if (b.size() > kMaxBytes) return fail(why, "larger than 3 MB");
    if (b.size() < 32 || std::memcmp(b.data(), "OMG.00.1PSP", 11) != 0) return fail(why, "not a model file");
    std::vector<Chunk> top;
    if (!parse(b, 16, b.size(), 0, &top, why)) return false;
    if (top.size() != 1 || top[0].type != FILE_) return fail(why, "not one model file");
    *file = std::move(top[0]);
    return true;
}

void write(const Chunk& c, Bytes* out) {
    const size_t at = out->size();
    out->resize(at + 8);
    out->insert(out->end(), c.head.begin(), c.head.end());
    out->insert(out->end(), c.data.begin(), c.data.end());
    for (auto& k : c.kids) write(k, out);
    const uint16_t t = c.type, hs = c.type & 0x8000 ? 0 : uint16_t(8 + c.head.size());
    const uint32_t size = uint32_t(out->size() - at);
    std::memcpy(&(*out)[at], &t, 2); std::memcpy(&(*out)[at + 2], &hs, 2); std::memcpy(&(*out)[at + 4], &size, 4);
}

// a reference: block type << 16 | scope << 12 | index
bool ref_ok(uint32_t r, uint16_t type, size_t count) { return r >> 16 == type && (r & 0xFFFu) < count; }
constexpr uint32_t kNone = 0xFFFFFFFFu;   // some exporters write this for "none"; the game takes it
bool ref_or_none(uint32_t r, uint16_t type, size_t count) { return r == kNone || ref_ok(r, type, count); }
bool finite(const Bytes& b, size_t at, size_t n) { for (size_t i = 0; i < n; i++) if (!std::isfinite(f32(b, at + 4 * i))) return false; return true; }

float half(uint16_t h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(float(m), -24) : e == 31 ? (m ? NAN : INFINITY) : std::ldexp(float(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}

bool check_curve(const Chunk& c, std::string* why) {
    if (c.data.size() < 16) return fail(why, "a curve is cut");
    const uint32_t fmt = u32(c.data, 0), dims = u32(c.data, 4), keys = u32(c.data, 8), kind = fmt & 0x7F;
    if (kind > 4 || !dims || dims > 4 || !keys || keys > 65535) return fail(why, "a curve has an unknown form");
    const size_t per = 1 + dims * (kind == 2 ? 3u : 1u), unit = fmt & 0x80 ? 2 : 4;
    if (keys * per * unit > c.data.size() - 16) return fail(why, "a curve has fewer keys than it says");
    float last = -INFINITY;
    for (size_t i = 0; i < keys * per; i++) {
        const size_t o = 16 + i * unit;
        const float v = unit == 2 ? half(u16(c.data, o)) : f32(c.data, o);
        if (!std::isfinite(v)) return fail(why, "a curve holds a value that is not a number");
        if (i % per == 0) { if (v < last) return fail(why, "a curve's keys are out of order"); last = v; }
    }
    return true;
}

bool check_motion(const Chunk& m, size_t bones, std::string* why) {
    const size_t curves = m.all(FCURVE).size();
    for (auto& c : m.kids) {
        if (c.type == FCURVE) { if (!check_curve(c, why)) return false; }
        else if (c.type == FRAME_LOOP) { if (c.data.size() < 8 || !finite(c.data, 0, 2) || f32(c.data, 4) < f32(c.data, 0) || f32(c.data, 4) > 20000.f) return fail(why, "a motion has a bad length"); }
        else if (c.type == FRAME_RATE) { if (c.data.size() < 4 || !(f32(c.data, 0) > 0.f && f32(c.data, 0) <= 240.f)) return fail(why, "a motion has a bad rate"); }
        else if (c.type == ANIMATE) {
            if (c.data.size() < 16) return fail(why, "a motion is cut");
            if (u32(c.data, 0) >> 16 == BONE && !ref_ok(u32(c.data, 0), BONE, bones)) return fail(why, "a motion moves a missing bone");
            if (!ref_ok(u32(c.data, 12), FCURVE, curves)) return fail(why, "a motion uses a missing curve");
        }
    }
    return true;
}

// the size of one vertex of a GE vertex format word
size_t vertex_size(uint32_t f) {
    static const size_t sz[4] = {0, 1, 2, 4}, csz[8] = {0, 0, 0, 0, 2, 2, 2, 4};
    size_t o = 0, al = 1;
    const auto put = [&](size_t n, size_t s) { if (s) { o = (o + s - 1) / s * s + n * s; al = std::max(al, s); } };
    put((f >> 14 & 7) + 1, sz[f >> 9 & 3]); put(2, sz[f & 3]); put(1, csz[f >> 2 & 7]); put(3, sz[f >> 5 & 3]); put(3, sz[f >> 7 & 3]);
    return (o + al - 1) / al * al;
}

bool check_part(const Chunk& part, size_t materials, size_t blend, std::string* why) {
    const auto arrays = part.all(ARRAYS);
    for (auto* a : arrays) {
        if (a->data.size() < 16) return fail(why, "a vertex list is cut");
        const uint64_t fmt = u32(a->data, 0), n = u32(a->data, 4), morph = u32(a->data, 8);
        if (!(fmt >> 7 & 3) || (fmt >> 24) != vertex_size(uint32_t(fmt)) || n > 65535 || morph < 1 || morph > 8) return fail(why, "a vertex list has an unknown form");
        if (n * morph * (fmt >> 24) > a->data.size() - 16) return fail(why, "a vertex list is cut");
    }
    for (auto* m : part.all(MESH))
        for (auto& c : m->kids) {
            if (c.type == SET_MATERIAL) { if (c.data.size() < 4 || !ref_or_none(u32(c.data, 0), MATERIAL, materials)) return fail(why, "a mesh uses a missing material"); }
            else if (c.type == BLEND_SUBSET) {
                if (c.data.size() < 4 || u32(c.data, 0) > 8 || 4 + 4 * u32(c.data, 0) > c.data.size()) return fail(why, "a mesh has too many bones");
                for (uint32_t i = 0; i < u32(c.data, 0); i++) if (u32(c.data, 4 + 4 * i) >= blend) return fail(why, "a mesh uses a missing bone");
            } else if (c.type == DRAW_ARRAYS) {
                if (c.data.size() < 16 || !ref_ok(u32(c.data, 0), ARRAYS, arrays.size())) return fail(why, "a mesh uses a missing vertex list");
                const uint64_t n = uint64_t(u32(c.data, 8)) * u32(c.data, 12);
                const uint32_t have = u32(arrays[u32(c.data, 0) & 0xFFFu]->data, 4);
                if (u32(c.data, 4) & 0x100) {   // no index list: the vertices in order, from the one named
                    if (c.data.size() < 18 || u16(c.data, 16) + n > have) return fail(why, "an index points past the vertices");
                    continue;
                }
                if (n * 2 > c.data.size() - 16) return fail(why, "an index list is cut");
                for (uint64_t i = 0; i < n; i++) if (u16(c.data, 16 + 2 * i) >= have) return fail(why, "an index points past the vertices");
            }
        }
    return true;
}

bool check_model(const Chunk& m, std::string* why) {
    const auto bones = m.all(BONE), parts = m.all(PART), textures = m.all(TEXTURE), materials = m.all(MATERIAL);
    if (bones.size() > kMaxBones) return fail(why, "more than 128 bones");
    std::vector<size_t> blend(parts.size(), 0);   // how many bones the owner of each part offers
    for (size_t i = 0; i < bones.size(); i++) {
        size_t nb = 0, no = 0;
        for (auto& c : bones[i]->kids) {
            if (c.type == PARENT) { if (c.data.size() < 4 || !ref_or_none(u32(c.data, 0), BONE, i)) return fail(why, "a bone's parent does not come before it"); }
            else if (c.type >= 0x8048 && c.type <= 0x804D) { if (!finite(c.data, 0, c.data.size() / 4)) return fail(why, "a bone's place is not a number"); }
            else if (c.type == BLEND_BONES) {
                if (c.data.size() < 4 || (nb = u32(c.data, 0)) > 256 || 4 + 4 * nb > c.data.size()) return fail(why, "a bone list is cut");
                for (size_t k = 0; k < nb; k++) if (!ref_or_none(u32(c.data, 4 + 4 * k), BONE, bones.size())) return fail(why, "a bone list names a missing bone");
            } else if (c.type == BLEND_OFFSETS) {
                if (c.data.size() < 4 || (no = u32(c.data, 0)) > 256 || 4 + 64 * no > c.data.size() || !finite(c.data, 4, 16 * no)) return fail(why, "a bone list is cut");
            }
        }
        if (no && no < nb) return fail(why, "a bone list is cut");
        for (auto& c : bones[i]->kids)
            if (c.type == DRAW_PART) {
                if (c.data.size() >= 4 && (u32(c.data, 0) == kNone || parts.empty())) continue;   // draws nothing
                if (c.data.size() < 4 || !ref_ok(u32(c.data, 0), PART, parts.size())) return fail(why, "a bone draws a missing part");
                blend[u32(c.data, 0) & 0xFFFu] = nb;
            }
    }
    for (size_t i = 0; i < parts.size(); i++) if (!check_part(*parts[i], materials.size(), blend[i], why)) return false;
    for (auto* mat : materials)
        for (auto* l : mat->all(LAYER))
            if (const Chunk* t = l->first(SET_TEXTURE); t && (t->data.size() < 4 || !ref_or_none(u32(t->data, 0), TEXTURE, textures.size()))) return fail(why, "a material uses a missing texture");
    for (auto* t : textures)
        for (auto* im : t->all(IMAGE)) {
            if (im->data.size() < 20 || u32(im->data, 0) > im->data.size() - 4) return fail(why, "a texture has a wrong size");   // u32 size, then the GIM file
            const uint8_t* pic = &im->data[4];
            const size_t len = u32(im->data, 0);
            const int n = dissidia::gim_image_count(pic, len);
            if (n < 1 || n > 8) return fail(why, "a texture is not a picture");
            for (int i = 0; i < n; i++) {
                dissidia::GimImage g; std::string e;
                if (!dissidia::gim_decode(pic, len, i, &g, &e)) return fail(why, "a texture is damaged (" + e + ")");
                if (g.w > kMaxTexture || g.h > kMaxTexture) return fail(why, "a texture is larger than 1024");
            }
        }
    for (auto* mo : m.all(MOTION)) if (!check_motion(*mo, bones.size(), why)) return false;
    return true;
}

Chunk* motion_model(Chunk* file) { for (auto& m : file->kids) if (m.type == MODEL && m.first(MOTION)) return &m; return nullptr; }

int travel_bone(const Chunk& model) {
    const auto b = model.all(BONE);
    for (size_t i = 0; i < b.size(); i++) if (b[i]->name() == "trans_include") return int(i);
    return -1;
}

// One motion's travel: what drives the bone (command, index -> the curve's data), and the length and rate.
struct Travel { std::vector<std::pair<uint64_t, const Bytes*>> curves; Bytes loop, rate; };
bool travel_of(const Chunk& motion, int bone, Travel* t) {
    const auto curves = motion.all(FCURVE);
    for (auto& c : motion.kids) {
        if (c.type == FRAME_LOOP) t->loop = c.data;
        else if (c.type == FRAME_RATE) t->rate = c.data;
        else if (c.type == ANIMATE && c.data.size() >= 16 && u32(c.data, 0) >> 16 == BONE && int(u32(c.data, 0) & 0xFFFu) == bone) {
            const uint32_t i = u32(c.data, 12) & 0xFFFu;
            if (i >= curves.size()) return false;
            t->curves.push_back({uint64_t(u32(c.data, 4)) << 32 | u32(c.data, 8), &curves[i]->data});
        }
    }
    std::sort(t->curves.begin(), t->curves.end(), [](auto& a, auto& b) { return a.first < b.first; });
    return true;
}
bool same(const Travel& a, const Travel& b) {
    if (a.loop != b.loop || a.rate != b.rate || a.curves.size() != b.curves.size()) return false;
    for (size_t i = 0; i < a.curves.size(); i++) if (a.curves[i].first != b.curves[i].first || *a.curves[i].second != *b.curves[i].second) return false;
    return true;
}

}  // namespace

bool skin_model_check(const Bytes& gmo, std::string* why) {
    Chunk f;
    if (!parse_file(gmo, &f, why)) return false;
    const auto models = f.all(MODEL);
    if (models.empty() || models.size() > 8) return fail(why, "no model inside");
    for (auto* m : models) if (!check_model(*m, why)) return false;
    return true;
}

bool skin_model_same_travel(const Bytes& gmo, const Bytes& retail) {
    Chunk a, b;
    if (!parse_file(gmo, &a, nullptr) || !parse_file(retail, &b, nullptr)) return false;
    const Chunk *ma = motion_model(&a), *mb = motion_model(&b);
    if (!ma || !mb) return false;
    const int ba = travel_bone(*ma), bb = travel_bone(*mb);
    if (ba < 0 || bb < 0) return false;
    const auto own = ma->all(MOTION), want = mb->all(MOTION);
    if (own.size() < want.size()) return false;
    for (size_t i = 0; i < want.size(); i++) {   // the game picks a motion by its place, so the order counts too
        Travel ta, tb;
        if (own[i]->name() != want[i]->name() || !travel_of(*own[i], ba, &ta) || !travel_of(*want[i], bb, &tb) || !same(ta, tb)) return false;
    }
    return true;
}

bool skin_model_travel(Bytes* gmo, const Bytes& retail, std::string* why) {
    Chunk a, b;
    if (!parse_file(*gmo, &a, why) || !parse_file(retail, &b, why)) return false;
    Chunk* ma = motion_model(&a);
    const Chunk* mb = motion_model(&b);
    if (!ma || !mb) return fail(why, "no motions inside");
    const int ba = travel_bone(*ma), bb = travel_bone(*mb);
    if (ba < 0 || bb < 0) return fail(why, "the travel bone is missing");
    const auto want = mb->all(MOTION);
    std::vector<Chunk*> own;
    for (auto& k : ma->kids) if (k.type == MOTION) own.push_back(&k);
    if (own.size() < want.size()) return fail(why, "motions are missing");
    for (size_t i = 0; i < want.size(); i++) {
        Chunk& m = *own[i];
        Travel now, retail_travel;
        if (m.name() != want[i]->name()) return fail(why, "motion " + want[i]->name() + " is missing");
        if (!travel_of(m, ba, &now) || !travel_of(*want[i], bb, &retail_travel)) return fail(why, "a motion uses a missing curve");
        if (same(now, retail_travel)) continue;
        // take the bone's own lines out; a curve only they used is free again
        std::vector<int> uses;
        std::vector<uint32_t> freed;
        for (auto& c : m.kids) if (c.type == FCURVE) uses.push_back(0);
        for (auto& c : m.kids) if (c.type == ANIMATE && c.data.size() >= 16 && (u32(c.data, 12) & 0xFFFu) < uses.size()) uses[u32(c.data, 12) & 0xFFFu]++;
        size_t at = m.kids.size();
        for (size_t k = 0; k < m.kids.size();) {
            const Chunk& c = m.kids[k];
            if (c.type == ANIMATE && c.data.size() >= 16 && u32(c.data, 0) >> 16 == BONE && int(u32(c.data, 0) & 0xFFFu) == ba) {
                const uint32_t i0 = u32(c.data, 12) & 0xFFFu;
                if (--uses[i0] == 0) freed.push_back(i0);
                at = std::min(at, k);
                m.kids.erase(m.kids.begin() + long(k));
            } else k++;
        }
        if (at == m.kids.size()) for (at = 0; at < m.kids.size() && m.kids[at].type != FCURVE; at++) {}
        // put the retail lines there, each with its curve in a freed place or behind the others
        const auto rc = want[i]->all(FCURVE);
        uint32_t curves = uint32_t(uses.size());
        size_t used = 0;
        for (auto& c : want[i]->kids) {
            if (c.type == FRAME_LOOP || c.type == FRAME_RATE) {
                bool put = false;
                for (auto& k : m.kids) if (k.type == c.type) { k.data = c.data; put = true; }
                if (!put) { m.kids.insert(m.kids.begin(), c); at++; }
            }
            if (c.type != ANIMATE || c.data.size() < 16 || u32(c.data, 0) >> 16 != BONE || int(u32(c.data, 0) & 0xFFFu) != bb) continue;
            const Chunk& curve = *rc[u32(c.data, 12) & 0xFFFu];
            Chunk line = c;
            uint32_t to;
            if (used < freed.size()) {
                to = freed[used++];
                uint32_t n = 0;
                for (auto& k : m.kids) if (k.type == FCURVE && n++ == to) { k = curve; break; }
            } else {
                to = curves++;
                m.kids.push_back(curve);
            }
            if (to > 0xFFFu) return fail(why, "too many curves");
            const uint32_t bone = (u32(line.data, 0) & ~0xFFFu) | uint32_t(ba), ref = (u32(line.data, 12) & ~0xFFFu) | to;
            std::memcpy(&line.data[0], &bone, 4); std::memcpy(&line.data[12], &ref, 4);
            m.kids.insert(m.kids.begin() + long(at++), line);
        }
    }
    Bytes out(gmo->begin(), gmo->begin() + 16);
    write(a, &out);
    if (out.size() > kMaxBytes) return fail(why, "larger than 3 MB");
    *gmo = std::move(out);
    return true;
}

}  // namespace dissidia_skins
