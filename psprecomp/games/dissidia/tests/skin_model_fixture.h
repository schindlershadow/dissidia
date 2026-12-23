// A small costume model built in memory, for the host tests of skin_model.cpp and skins.cpp.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

using B = std::vector<uint8_t>;
template <class T> void put(B& b, T v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); b.insert(b.end(), p, p + sizeof v); }
B words(std::initializer_list<uint32_t> w) { B b; for (uint32_t v : w) put(b, v); return b; }
B floats(std::initializer_list<float> w) { B b; for (float v : w) put(b, v); return b; }
B cat(std::initializer_list<B> l) { B b; for (auto& x : l) b.insert(b.end(), x.begin(), x.end()); return b; }
B cmd(uint16_t t, const B& p) { B b; put(b, t); put<uint16_t>(b, 0); put<uint32_t>(b, 8 + uint32_t(p.size())); b.insert(b.end(), p.begin(), p.end()); return b; }
B block(uint16_t t, std::string name, const B& body) {
    name.push_back('\0'); while (name.size() % 4) name.push_back('\0');
    const uint32_t hs = 16 + uint32_t(name.size());
    B b; put(b, t); put<uint16_t>(b, uint16_t(hs)); put<uint32_t>(b, hs + uint32_t(body.size())); const bool raw = t == 7 || t == 12; put<uint32_t>(b, raw ? hs + uint32_t(body.size()) : hs); put<uint32_t>(b, raw ? hs + 16 : hs);
    b.insert(b.end(), name.begin(), name.end()); b.insert(b.end(), body.begin(), body.end()); return b;
}
constexpr uint32_t ref(uint32_t type, uint32_t i) { return type << 16 | 1u << 12 | i; }

B gim(int w, int h) {   // one 8888 picture, not swizzled
    B img; for (uint16_t v : {0x30, 0, 3, 0}) put(img, v);
    put<uint16_t>(img, uint16_t(w)); put<uint16_t>(img, uint16_t(h)); while (img.size() < 0x1C) img.push_back(0);
    put<uint32_t>(img, 0x40); while (img.size() < 0x40) img.push_back(0); img.resize(0x40 + size_t(w) * h * 4, 0x55);
    auto blk = [](uint16_t id, const B& body) { B b; put(b, id); put<uint16_t>(b, 0); put<uint32_t>(b, 16 + uint32_t(body.size())); put<uint32_t>(b, 16 + uint32_t(body.size())); put<uint32_t>(b, 16); b.insert(b.end(), body.begin(), body.end()); return b; };
    B f; const char m[16] = {'M', 'I', 'G', '.', '0', '0', '.', '1', 'P', 'S', 'P'}; f.assign(m, m + 16);
    const B pic = blk(3, blk(4, img)); B r; put<uint16_t>(r, 2); put<uint16_t>(r, 0); put<uint32_t>(r, 16 + uint32_t(pic.size())); put<uint32_t>(r, 16); put<uint32_t>(r, 16);
    return cat({f, r, pic});
}
struct Opt { int bones = 3; float travel = 1.f; float frames = 20.f; uint32_t curve = 0xFFFF; uint16_t index = 2; uint32_t tex = 0; size_t pad = 0; int motions = 2; float other = 5.f; bool trans = true; int size = 16; uint32_t order = 0; uint16_t first = 0; };
B curve(int dims, std::initializer_list<float> k) { return block(0x000C, "c", cat({words({1, uint32_t(dims), uint32_t(k.size() / (dims + 1)), 0}), floats(k)})); }
B model(const Opt& o = {}) {
    B bones; for (int i = 0; i < o.bones; i++) {
        const bool t = i == o.bones - 1 && o.trans;
        B k = i && !t ? cmd(0x8041, words({ref(4, 0)})) : B{};
        if (i == 0) k = cat({k, cmd(0x8044, words({1, ref(4, 1)})), cmd(0x8045, cat({words({1}), floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1})})), cmd(0x804E, words({ref(5, 0)}))});
        bones = cat({bones, block(4, t ? "trans_include" : "b" + std::to_string(i), k)});
    }
    B mot; for (int m = 0; m < o.motions; m++) {
        const uint32_t tb = ref(4, uint32_t(o.bones - 1));
        mot = cat({mot, block(0x000B, "_" + std::to_string(m), cat({cmd(0x80B1, floats({0, o.frames})), cmd(0x80B2, floats({30})),
            cmd(0x80B3, words({ref(4, 0), 0x48, 0, 0x000C0000u | 0})), cmd(0x80B3, words({tb, 0x48, 0, 0x000C0000u | (o.curve == 0xFFFF ? 1u : o.curve)})),
            curve(3, {0, 0, o.other, 0, 10, 1, o.other, 1}), curve(3, {0, 0, 0, 0, o.frames, 0, 0, o.travel})}))});
    }
    // u8 weights x1, float positions: format word weight 1, position 3
    const uint32_t fmt = 3u << 7 | 1u << 9 | 16u << 24; B va = words({fmt, 3, 1, 0}); va.resize(va.size() + 48, 0);
    B draw = words({ref(7, 0), 3 | o.order, 3, 1}); for (uint16_t i : {o.first, uint16_t(1), o.index, uint16_t(0)}) put(draw, i);
    const B part = block(5, "p", cat({block(6, "m", cat({cmd(0x8061, words({ref(8, 0)})), cmd(0x8062, words({1, 0})), cmd(0x8066, draw)})), block(7, "a", va)}));
    B img = gim(o.size, 16); img.resize(img.size() + o.pad, 0); img = cat({words({uint32_t(img.size())}), img});
    const B body = cat({bones, part, block(8, "mat", block(9, "l", cmd(0x8091, words({ref(10, o.tex)})))), block(10, "t", cmd(0x8013, img)), mot});
    const char mg[16] = {'O', 'M', 'G', '.', '0', '0', '.', '1', 'P', 'S', 'P'};
    return cat({B(mg, mg + 16), block(2, "file", block(3, "model", body))});
}
