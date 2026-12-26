#include "ui_gfx.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_STROKER_H

#include <algorithm>

// embedded at build time (setup/CMakeLists.txt)
extern const unsigned char psp_ui_font_cinzel[], psp_sans_regular[], psp_sans_bold[], setup_font_mono[];
extern const unsigned long psp_ui_font_cinzel_len, psp_sans_regular_len, psp_sans_bold_len, setup_font_mono_len;

namespace ui {

std::string prefix(const std::string& s, size_t n) {
    std::string o;
    for (int cp : code_points(s)) { if (!n--) break; o += utf8(cp); }
    return o;
}

std::vector<int> code_points(const std::string& s) {
    std::vector<int> o;
    for (size_t i = 0; i < s.size();) {
        const unsigned c = (unsigned char)s[i];
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        int cp = n == 1 ? (int)c : n ? (int)(c & (0xFFu >> (n + 1))) : 0xFFFD;
        size_t k = 1;
        for (; k < n; k++) {
            if (i + k >= s.size() || ((unsigned char)s[i + k] & 0xC0) != 0x80) { cp = 0xFFFD; break; }
            cp = cp << 6 | (s[i + k] & 63);
        }
        o.push_back(cp);
        i += k;
    }
    return o;
}

std::string utf8(int cp) {
    std::string s;
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 63)); s += (char)(0x80 | (cp & 63)); }
    else { s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 63)); s += (char)(0x80 | ((cp >> 6) & 63)); s += (char)(0x80 | (cp & 63)); }
    return s;
}

Icon icon_named(const std::string& n) {
    if (n == "texture") return Icon::Texture;
    if (n == "voice") return Icon::Voice;
    if (n == "sword") return Icon::Sword;
    if (n == "sliders") return Icon::Sliders;
    if (n == "disc") return Icon::Disc;
    if (n == "download") return Icon::Download;
    return Icon::Crystal;
}

Gfx::~Gfx() {   // the textures go with the renderer
    if (stroker) FT_Stroker_Done(stroker);
    if (ft) FT_Done_FreeType(ft);
}

bool Gfx::init(SDL_Renderer* renderer, std::string* error) {
    r = renderer;
    SDL_RendererInfo info{};
    SDL_GetRendererInfo(r, &info);
    software = (info.flags & SDL_RENDERER_SOFTWARE) != 0;
    if (!ft) {
        const std::pair<const unsigned char*, unsigned long> data[4] = {{psp_ui_font_cinzel, psp_ui_font_cinzel_len}, {psp_sans_regular, psp_sans_regular_len},
                                                                       {psp_sans_bold, psp_sans_bold_len}, {setup_font_mono, setup_font_mono_len}};
        bool ok = FT_Init_FreeType(&ft) == 0;
        for (int i = 0; ok && i < 4; i++) ok = FT_New_Memory_Face(ft, data[i].first, (FT_Long)data[i].second, 0, &face[i]) == 0;
        if (!ok || FT_Stroker_New(ft, &stroker)) { if (error) *error = "the built-in fonts could not be read"; return false; }
    }
    atlas_size = info.max_texture_width >= 4096 || info.max_texture_width == 0 ? 4096 : 2048;
    if (software) atlas_size = 2048;
    reset_atlas();
    if (!atlas) { if (error) *error = SDL_GetError(); return false; }
    return true;
}

void Gfx::close() {
    if (atlas) SDL_DestroyTexture(atlas);
    if (noise) SDL_DestroyTexture(noise);
    atlas = noise = cur = nullptr;
    v.clear();
    ix.clear();
}

void Gfx::clear_atlas() {   // what is already in the draw list still needs the old glyphs
    flush();
    glyphs.clear();
    ax = ay = 1;
    arow = 0;
}

void Gfx::reset_atlas() {
    v.clear();
    ix.clear();
    cur = nullptr;
    glyphs.clear();
    ax = ay = 1;
    arow = 0;
    if (atlas) SDL_DestroyTexture(atlas);
    if (noise) SDL_DestroyTexture(noise);
    atlas = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, atlas_size, atlas_size);
    noise = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 128, 128);
    for (SDL_Texture* t : {atlas, noise}) if (t) { SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest); }
    if (noise) {
        std::vector<uint32_t> n(128 * 128);
        uint32_t s = 7;
        for (uint32_t& p : n) { s = s * 1664525u + 1013904223u; p = (s >> 29 & 1 ? 0x00FFFFFFu : 0u) | ((s >> 26) & 3) << 24; }   // black or white at 0-3 of 255
        SDL_UpdateTexture(noise, nullptr, n.data(), 128 * 4);
    }
}

void Gfx::begin(int w, int h, float dpi) {
    W = std::max(1, w);
    H = std::max(1, h);
    const float fit = std::min((float)W / 1280.f, (float)H / 720.f);
    u = std::max(0.4f, std::min(fit, std::max(dpi, fit * 0.85f)));   // always at least 1280 x 720 units; a big window gets more units and larger text
    if (std::fabs(u - atlas_u) > 1e-4f) { clear_atlas(); atlas_u = u; }
    ga = 1;
    ox = oy = 0;
    clips.clear();
    SDL_RenderSetClipRect(r, nullptr);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

void Gfx::flush() {
    if (!ix.empty()) SDL_RenderGeometry(r, cur, v.data(), (int)v.size(), ix.data(), (int)ix.size());
    v.clear();
    ix.clear();
}

int Gfx::vtx(float x, float y, Col c, float s, float t) {
    SDL_Vertex q;
    q.position = {x + ox, y + oy};
    q.color = {(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, (Uint8)std::lround((float)(c >> 24) * ga)};
    q.tex_coord = {s, t};
    v.push_back(q);
    return (int)v.size() - 1;
}

// ---- shapes
static std::vector<P> dedupe(const std::vector<P>& p, bool closed) {
    std::vector<P> o;
    for (const P& q : p) if (o.empty() || std::hypot(q.x - o.back().x, q.y - o.back().y) > .05f) o.push_back(q);
    while (closed && o.size() > 2 && std::hypot(o[0].x - o.back().x, o[0].y - o.back().y) <= .05f) o.pop_back();
    return o;
}

static std::vector<P> normals(const std::vector<P>& p, bool closed) {   // mitred, limited at sharp corners
    const size_t n = p.size();
    std::vector<P> o(n);
    auto seg = [&](size_t a, size_t b) { const float dx = p[b].x - p[a].x, dy = p[b].y - p[a].y, l = std::max(1e-4f, std::hypot(dx, dy)); return P{dy / l, -dx / l}; };
    for (size_t i = 0; i < n; i++) {
        const P a = !closed && i == 0 ? seg(0, 1) : seg((i + n - 1) % n, i), b = !closed && i == n - 1 ? a : seg(i, (i + 1) % n);
        const float mx = a.x + b.x, my = a.y + b.y, d = std::max(.35f, mx * a.x + my * a.y);
        o[i] = {mx / d, my / d};
    }
    return o;
}

void Gfx::fill(const std::vector<P>& p0, const Shade& s) {
    const std::vector<P> p = dedupe(p0, true);
    if (p.size() < 3) return;
    use(nullptr);
    const std::vector<P> n = normals(p, true);
    const int k = (int)p.size(), b = (int)v.size();
    for (int i = 0; i < k; i++) {   // a one pixel wide edge that fades out
        const P &q = p[(size_t)i], &m = n[(size_t)i];
        const Col c = s(q.x, q.y);
        vtx(q.x - m.x * .5f, q.y - m.y * .5f, c);
        vtx(q.x + m.x * .5f, q.y + m.y * .5f, c & 0xFFFFFF);
    }
    for (int i = 1; i + 1 < k; i++) tri(b, b + i * 2, b + i * 2 + 2);
    for (int i = 0; i < k; i++) { const int a = b + i * 2, c = b + (i + 1) % k * 2; quad(a, a + 1, c + 1, c); }
}

void Gfx::stroke(const std::vector<P>& p0, float w, const Shade& s, bool closed) {
    const std::vector<P> p = dedupe(p0, closed);
    if (p.size() < 2) return;
    float a = 1;
    if (w < 1) { a = w; w = 1; }   // thinner than a pixel: fainter instead
    use(nullptr);
    const std::vector<P> n = normals(p, closed);
    const int k = (int)p.size(), b = (int)v.size();
    const float h = w / 2, off[4] = {h + .5f, h - .5f, .5f - h, -h - .5f};
    for (int i = 0; i < k; i++) {
        const P &q = p[(size_t)i], &m = n[(size_t)i];
        const Col c = alpha(s(q.x, q.y), a);
        for (int j = 0; j < 4; j++) vtx(q.x + m.x * off[j], q.y + m.y * off[j], j == 0 || j == 3 ? c & 0xFFFFFF : c);
    }
    for (int i = 0; i < (closed ? k : k - 1); i++) { const int a0 = b + i * 4, c0 = b + (i + 1) % k * 4; for (int j = 0; j < 3; j++) quad(a0 + j, a0 + j + 1, c0 + j + 1, c0 + j); }
}

void Gfx::glow(float x, float y, float radius, const std::vector<std::pair<float, Col>>& stops) {
    use(nullptr);
    const int n = 72, centre = vtx(x, y, stops[0].second);
    int prev = -1;
    for (size_t k = 1; k < stops.size(); k++) {
        const int ring = (int)v.size();
        for (int i = 0; i < n; i++) { const float a = 6.2831853f * (float)i / n; vtx(x + std::cos(a) * radius * stops[k].first, y + std::sin(a) * radius * stops[k].first, stops[k].second); }
        for (int i = 0; i < n; i++) { const int j = (i + 1) % n; if (prev < 0) tri(centre, ring + i, ring + j); else quad(prev + i, ring + i, ring + j, prev + j); }
        prev = ring;
    }
}

void Gfx::triangles(const std::vector<P>& p, const std::vector<Col>& c, const std::vector<int>& index) {
    use(nullptr);
    const int b = (int)v.size();
    for (size_t i = 0; i < p.size(); i++) vtx(p[i].x, p[i].y, c[i]);
    for (int i : index) ix.push_back(b + i);
}

void Gfx::dither() {
    if (!noise) return;
    flush();
    for (int y = 0; y < H; y += 128) for (int x = 0; x < W; x += 128) { const SDL_Rect d{x, y, 128, 128}; SDL_RenderCopy(r, noise, nullptr, &d); }
}

std::vector<P> Gfx::ellipse(float cx, float cy, float rx, float ry, float a0, float a1, float rot, bool open) {
    const int n = std::max(10, (int)(std::sqrt(std::max(rx, ry)) * 6 * std::fabs(a1 - a0) / 6.283f));
    const float c = std::cos(rot), s = std::sin(rot);
    std::vector<P> o;
    for (int i = 0; i < n + (open ? 1 : 0); i++) { const float a = a0 + (a1 - a0) * (float)i / (float)n, x = std::cos(a) * rx, y = std::sin(a) * ry; o.push_back({cx + x * c - y * s, cy + x * s + y * c}); }
    return o;
}

std::vector<P> Gfx::chamfer(float x, float y, float w, float h, float c) { return {{x + c, y}, {x + w, y}, {x + w, y + h - c}, {x + w - c, y + h}, {x, y + h}, {x, y + c}}; }

std::vector<P> Gfx::rounded(float x, float y, float w, float h, float q) {
    const float cx[4] = {x + w - q, x + w - q, x + q, x + q}, cy[4] = {y + q, y + h - q, y + h - q, y + q}, quarter = 1.5707963f;
    std::vector<P> o;
    for (int k = 0; k < 4; k++) for (int i = 0; i <= 8; i++) { const float a = quarter * (float)(k - 1) + quarter * (float)i / 8; o.push_back({cx[k] + std::cos(a) * q, cy[k] + std::sin(a) * q}); }
    return o;
}

void Gfx::apply_clip() { SDL_RenderSetClipRect(r, clips.empty() ? nullptr : &clips.back()); }
void Gfx::push_clip(Rect q) {
    flush();
    SDL_Rect c{(int)std::floor(q.x + ox), (int)std::floor(q.y + oy), (int)std::ceil(q.w), (int)std::ceil(q.h)};
    if (!clips.empty() && !SDL_IntersectRect(&clips.back(), &c, &c)) c = {0, 0, 1, 1};
    clips.push_back(c);
    apply_clip();
}
void Gfx::pop_clip() {
    flush();
    if (!clips.empty()) clips.pop_back();
    apply_clip();
}

// ---- the atlas
SDL_Rect Gfx::place(int w, int h, const std::vector<uint8_t>& a) {
    if (w <= 0 || h <= 0 || w + 2 > atlas_size || h + 2 > atlas_size) return {0, 0, 0, 0};
    if (ax + w + 1 > atlas_size) { ax = 1; ay += arow + 1; arow = 0; }
    if (ay + h + 1 > atlas_size) {   // full: what is queued goes out first, then everything is made again as it is needed
        flush();
        glyphs.clear();
        ax = ay = 1;
        arow = 0;
    }
    const SDL_Rect q{ax, ay, w, h};
    std::vector<uint32_t> p(a.size());
    for (size_t i = 0; i < a.size(); i++) p[i] = (uint32_t)a[i] << 24 | 0xFFFFFF;
    SDL_UpdateTexture(atlas, &q, p.data(), w * 4);
    ax += w + 1;
    arow = std::max(arow, h);
    return q;
}

void Gfx::blit(const Glyph& g, float x, float y, Col c) {
    if (!g.r.w) return;
    use(atlas);
    const float k = 1.f / (float)atlas_size, x0 = x + (float)g.bx, y0 = y - (float)g.by, x1 = x0 + (float)g.r.w, y1 = y0 + (float)g.r.h;
    const float s0 = (float)g.r.x * k, t0 = (float)g.r.y * k, s1 = (float)(g.r.x + g.r.w) * k, t1 = (float)(g.r.y + g.r.h) * k;
    const int a = vtx(x0, y0, c, s0, t0);
    vtx(x1, y0, c, s1, t0);
    vtx(x1, y1, c, s1, t1);
    vtx(x0, y1, c, s0, t1);
    quad(a, a + 1, a + 2, a + 3);
}

static void blur(std::vector<uint8_t>& a, int w, int h, int rad) {   // three box passes look like a gaussian
    std::vector<uint8_t> b(a.size());
    auto pass = [&](const std::vector<uint8_t>& in, std::vector<uint8_t>& out, int n, int lines, int step, int line_step) {
        for (int l = 0; l < lines; l++) {
            int sum = 0;
            const int o = l * line_step;
            for (int k = 0; k < std::min(rad, n); k++) sum += in[(size_t)(o + k * step)];
            for (int i = 0; i < n; i++) {
                if (i + rad < n) sum += in[(size_t)(o + (i + rad) * step)];
                if (i - rad - 1 >= 0) sum -= in[(size_t)(o + (i - rad - 1) * step)];
                out[(size_t)(o + i * step)] = (uint8_t)(sum / (2 * rad + 1));
            }
        }
    };
    for (int k = 0; k < 3; k++) { pass(a, b, w, h, 1, w); pass(b, a, h, w, w, 1); }
}

Gfx::Glyph Gfx::glyph(int f, int size, int cp, int bl) {
    const Key key{f, size, cp, bl};
    const auto it = glyphs.find(key);
    if (it != glyphs.end()) return it->second;
    Glyph g;
    FT_Set_Pixel_Sizes(face[f], 0, (FT_UInt)size);
    FT_UInt idx = FT_Get_Char_Index(face[f], (FT_ULong)cp);
    if (!idx) idx = FT_Get_Char_Index(face[f], 0xFFFD);
    if (!idx) idx = FT_Get_Char_Index(face[f], '?');
    if (FT_Load_Glyph(face[f], idx, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT) == 0) {
        const FT_GlyphSlot s = face[f]->glyph;
        const int pad = bl * 3, w = (int)s->bitmap.width, h = (int)s->bitmap.rows, fw = w + 2 * pad, fh = h + 2 * pad;
        g.adv = (float)s->linearHoriAdvance / 65536.f;
        if (w && h) {
            std::vector<uint8_t> a((size_t)(fw * fh));
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) a[(size_t)((y + pad) * fw + x + pad)] = s->bitmap.buffer[y * s->bitmap.pitch + x];
            if (bl) blur(a, fw, fh, bl);
            g.bx = s->bitmap_left - pad;
            g.by = s->bitmap_top + pad;
            g.r = place(fw, fh, a);
        }
    }
    return glyphs[key] = g;
}

// ---- text
float Gfx::width(int f, float size, const std::string& s, float sp) {
    const int p = size_px(size);
    float x = 0;
    for (int c : code_points(s)) x += glyph(f, p, c, 0).adv + sp * (float)p;
    return s.empty() ? 0 : x - sp * (float)p;
}

float Gfx::text(int f, float size, float x, float y, const std::string& s, Col c, float sp, float glow_a) {
    const int p = size_px(size);
    const float extra = sp * (float)p;
    const std::vector<int> cps = code_points(s);
    y = std::round(y);
    if (glow_a > 0) {
        const int bl = std::max(1, (int)std::lround(3.f * u));
        float q = x;
        for (int cp : cps) { const Glyph g = glyph(f, p, cp, bl); blit(g, std::round(q), y, alpha(c, glow_a)); q += glyph(f, p, cp, 0).adv + extra; }
    }
    for (int cp : cps) { const Glyph g = glyph(f, p, cp, 0); blit(g, std::round(x), y, c); x += g.adv + extra; }
    return x;
}

std::string Gfx::elide(int f, float size, const std::string& s, float w, bool may_cut) {
    if (width(f, size, s) <= w) return s;
    if (!may_cut) cut.push_back(s);
    const std::vector<int> c = code_points(s);
    const bool path = s.find('/') != std::string::npos || s.find('\\') != std::string::npos;
    auto join = [&](size_t head, size_t tail) { std::string o; for (size_t i = 0; i < head; i++) o += utf8(c[i]); o += "..."; for (size_t i = c.size() - tail; i < c.size(); i++) o += utf8(c[i]); return o; };
    size_t lo = 0, hi = c.size();   // the most characters that fit; a path keeps more of its end (the folder's name)
    auto cut_to = [&](size_t n) { const size_t head = path ? n * 2 / 5 : n; return join(head, n - head); };
    while (lo + 1 < hi) { const size_t m = (lo + hi) / 2; if (width(f, size, cut_to(m)) <= w) lo = m; else hi = m; }
    return cut_to(lo);
}

std::vector<std::string> Gfx::wrap(int f, float size, const std::string& s, float w, int max_lines, bool may_cut) {
    std::vector<std::string> out;
    std::string ln, word;
    const float space = width(f, size, " ");
    float ln_w = 0;
    auto put_word = [&] {
        float ww = width(f, size, word);
        if (ww > w) {   // wider than a whole line (a path): fill the line, then break inside it
            float x = ln.empty() ? 0 : ln_w + space;
            if (!ln.empty()) ln += ' ';
            size_t from = ln.size(), cut_at = std::string::npos;   // after the last / or \ of the word in this line
            for (int cp : code_points(word)) {
                const float a = glyph(f, size_px(size), cp, 0).adv;
                if (x + a > w && !ln.empty()) {
                    std::string rest;
                    if (cut_at != std::string::npos && cut_at < ln.size()) { rest = ln.substr(cut_at); ln.resize(cut_at); }
                    else if (cut_at == std::string::npos && from > 0) { rest = ln.substr(from); ln.resize(from - 1); }   // no folder fits behind the text: it starts on the next line
                    out.push_back(ln);
                    ln = rest;
                    x = width(f, size, ln);
                    from = 0;
                    cut_at = std::string::npos;
                }
                ln += utf8(cp);
                x += a;
                if ((cp == '/' || cp == '\\') && ln.size() - from > 1) cut_at = ln.size();
            }
            ln_w = x;
        } else if (!ln.empty() && ln_w + space + ww > w) { out.push_back(ln); ln = word; ln_w = ww; }
        else { ln_w = ln.empty() ? ww : ln_w + space + ww; ln = ln.empty() ? word : ln + " " + word; }
        word.clear();
    };
    for (char c : s) {
        if (c == '\n') { if (!word.empty()) put_word(); out.push_back(ln); ln.clear(); ln_w = 0; }
        else if (c == ' ') { if (!word.empty()) put_word(); }
        else word += c;
    }
    if (!word.empty()) put_word();
    if (!ln.empty() || out.empty()) out.push_back(ln);
    if ((int)out.size() > max_lines) {
        if (!may_cut) cut.push_back(s);
        out.resize((size_t)std::max(1, max_lines));
        std::vector<int> c = code_points(out.back());
        std::string l = out.back();
        while (!c.empty() && width(f, size, l + "...") > w) { c.pop_back(); l.clear(); for (int cp : c) l += utf8(cp); }
        out.back() = l + "...";
    }
    return out;
}

float Gfx::para(int f, float size, float x, float top, const std::string& s, Col c, float w, float leading, int max_lines, bool may_cut) {
    const float lh = std::round(size * u * leading);
    for (const std::string& l : wrap(f, size, s, w, max_lines, may_cut)) { text(f, size, x, top + lh * .5f + size * u * .36f, l, c); top += lh; }
    return top;
}

// ---- icons: line art on a 24 x 24 grid (Icons.java), stroked and rasterised by FreeType once per size
Gfx::Glyph Gfx::icon_glyph(Icon k, int size, float sw) {
    const Key key{-1 - (int)k, size, (int)(sw * 10), 0};
    const auto it = glyphs.find(key);
    if (it != glyphs.end()) return it->second;
    const float s = (float)size / 24.f;
    const int m = 3, d = size + 2 * m;
    std::vector<uint8_t> a((size_t)(d * d));
    FT_Stroker_Set(stroker, (FT_Fixed)(sw * u * 32), FT_STROKER_LINECAP_ROUND, FT_STROKER_LINEJOIN_ROUND, 0);
    auto at = [&](P p) { return FT_Vector{(FT_Pos)std::lround((p.x * s + (float)m) * 64), (FT_Pos)std::lround(((float)d - (p.y * s + (float)m)) * 64)}; };
    auto draw = [&](FT_Outline* o) {
        std::vector<uint8_t> b((size_t)(d * d));
        FT_Bitmap bm{};
        bm.rows = bm.width = (unsigned)d;
        bm.pitch = d;
        bm.buffer = b.data();
        bm.num_grays = 256;
        bm.pixel_mode = FT_PIXEL_MODE_GRAY;
        FT_Outline_Get_Bitmap(ft, o, &bm);
        for (size_t i = 0; i < b.size(); i++) a[i] = std::max(a[i], b[i]);
    };
    auto pl = [&](const std::vector<P>& q, bool closed = false) {
        FT_Vector t = at(q[0]);
        FT_Stroker_Rewind(stroker);
        FT_Stroker_BeginSubPath(stroker, &t, !closed);
        for (size_t i = 1; i < q.size(); i++) { t = at(q[i]); FT_Stroker_LineTo(stroker, &t); }
        if (closed) { t = at(q[0]); FT_Stroker_LineTo(stroker, &t); }
        FT_Stroker_EndSubPath(stroker);
        FT_UInt np = 0, nc = 0;
        FT_Stroker_GetCounts(stroker, &np, &nc);
        FT_Outline o;
        if (FT_Outline_New(ft, np, (FT_Int)nc, &o)) return;
        o.n_points = o.n_contours = 0;
        FT_Stroker_Export(stroker, &o);
        draw(&o);
        FT_Outline_Done(ft, &o);
    };
    auto cubic = [&](P p0, P p1, P p2, P p3) {
        std::vector<P> q;
        for (int i = 0; i <= 16; i++) { const float t = (float)i / 16, n = 1 - t, b0 = n * n * n, b1 = 3 * n * n * t, b2 = 3 * n * t * t, b3 = t * t * t; q.push_back({b0 * p0.x + b1 * p1.x + b2 * p2.x + b3 * p3.x, b0 * p0.y + b1 * p1.y + b2 * p2.y + b3 * p3.y}); }
        pl(q);
    };
    auto oval = [&](float x, float y, float rx, float ry, float from, float sweep) {   // degrees
        std::vector<P> q;
        const bool full = sweep >= 360;
        for (int i = 0; i < (full ? 40 : 41); i++) { const float t = (from + sweep * (float)i / 40) * .01745329f; q.push_back({x + rx * std::cos(t), y + ry * std::sin(t)}); }
        pl(q, full);
    };
    auto circle_ = [&](float x, float y, float q) { oval(x, y, q, q, 0, 360); };
    auto dot = [&](float x, float y, float q) {
        FT_Outline o;
        if (FT_Outline_New(ft, 24, 1, &o)) return;
        for (int i = 0; i < 24; i++) { o.points[i] = at({x + q * std::cos((float)i * .2617994f), y + q * std::sin((float)i * .2617994f)}); o.tags[i] = 1; }
        o.contours[0] = 23;
        draw(&o);
        FT_Outline_Done(ft, &o);
    };
    auto box = [&](float x0, float y0, float x1, float y1, float q) { pl(rounded(x0, y0, x1 - x0, y1 - y0, q), true); };
    switch (k) {
    case Icon::None: break;
    case Icon::Play: pl({{8, 5}, {19, 12}, {8, 19}}, true); break;
    case Icon::Disc: circle_(12, 12, 9); circle_(12, 12, 2.5f); cubic({12, 5.5f}, {15, 5.5f}, {17.5f, 7.5f}, {18.3f, 10}); break;
    case Icon::Sliders: pl({{4, 7}, {20, 7}}); pl({{4, 12}, {20, 12}}); pl({{4, 17}, {20, 17}}); dot(9, 7, 2.2f); dot(15, 12, 2.2f); dot(7, 17, 2.2f); break;
    case Icon::Refresh: oval(12, 12, 7.5f, 7.5f, -60, 290); pl({{15.8f, 2.8f}, {16.2f, 6.6f}, {12.4f, 7.2f}}); break;
    case Icon::Download: pl({{12, 4}, {12, 15}}); pl({{7.5f, 10.5f}, {12, 15}, {16.5f, 10.5f}}); pl({{5, 19.5f}, {19, 19.5f}}); break;
    case Icon::Install: pl({{12, 3.5f}, {12, 13}}); pl({{8.5f, 9.5f}, {12, 13}, {15.5f, 9.5f}}); pl({{4, 13}, {4, 19}, {20, 19}, {20, 13}}); break;
    case Icon::File:
    case Icon::Log:
        pl({{6, 3.5f}, {14.5f, 3.5f}, {18.5f, 7.5f}, {18.5f, 20.5f}, {6, 20.5f}}, true);
        pl({{14.5f, 3.5f}, {14.5f, 7.5f}, {18.5f, 7.5f}});
        if (k == Icon::Log) { pl({{9, 11.5f}, {15.5f, 11.5f}}); pl({{9, 14.5f}, {15.5f, 14.5f}}); pl({{9, 17.5f}, {13, 17.5f}}); }
        break;
    case Icon::Save: pl({{5, 4}, {16.5f, 4}, {20, 7.5f}, {20, 20}, {5, 20}}, true); pl({{8, 4}, {8, 9}, {15, 9}, {15, 4}}); pl({{8, 20}, {8, 14}, {17, 14}, {17, 20}}); break;
    case Icon::Back: pl({{15, 5}, {8, 12}, {15, 19}}); break;
    case Icon::Chevron: pl({{9, 5}, {16, 12}, {9, 19}}); break;
    case Icon::Up: pl({{5, 15}, {12, 8}, {19, 15}}); break;
    case Icon::Check: pl({{5, 12.5f}, {10, 17.5f}, {19.5f, 7}}); break;
    case Icon::Warn: pl({{12, 3.5f}, {21.5f, 20}, {2.5f, 20}}, true); pl({{12, 9.5f}, {12, 14}}); dot(12, 17, 1.1f); break;
    case Icon::Crystal: pl({{12, 2}, {18.5f, 11}, {12, 22}, {5.5f, 11}}, true); pl({{5.5f, 11}, {18.5f, 11}}); pl({{12, 2}, {12, 22}}); break;
    case Icon::Folder: pl({{3.5f, 6}, {9.5f, 6}, {11.5f, 8}, {20.5f, 8}, {20.5f, 19}, {3.5f, 19}}, true); break;
    case Icon::Storage: box(4, 5, 20, 19, 2); pl({{4, 12}, {20, 12}}); dot(16.5f, 8.5f, 1); dot(16.5f, 15.5f, 1); break;
    case Icon::Quit: oval(12, 12.5f, 7.5f, 7.5f, -55, 290); pl({{12, 3}, {12, 11}}); break;
    case Icon::Build: pl({{6, 19}, {14, 11}}); pl({{11.5f, 8.5f}, {16.5f, 3.5f}, {20.5f, 7.5f}, {15.5f, 12.5f}}, true); pl({{4, 21}, {9, 21}}); break;
    case Icon::Info: circle_(12, 12, 9); pl({{12, 11}, {12, 16.5f}}); dot(12, 7.8f, 1.1f); break;
    case Icon::Close: pl({{6, 6}, {18, 18}}); pl({{18, 6}, {6, 18}}); break;
    case Icon::Voice: box(9, 3, 15, 14, 3); cubic({5.5f, 11}, {5.5f, 19}, {18.5f, 19}, {18.5f, 11}); pl({{12, 17.5f}, {12, 21}}); break;
    case Icon::Sword: pl({{19.5f, 4.5f}, {9, 15}}); pl({{19.5f, 8}, {19.5f, 4.5f}, {16, 4.5f}}); pl({{6.5f, 12.5f}, {11.5f, 17.5f}}); pl({{8, 16}, {4.5f, 19.5f}}); break;
    case Icon::Texture: box(3.5f, 4.5f, 20.5f, 19.5f, 2); pl({{3.5f, 16}, {9, 11}, {13.5f, 15.5f}, {16, 13}, {20.5f, 17}}); circle_(15.5f, 8.5f, 1.6f); break;
    case Icon::Bug:
        oval(12, 13.5f, 5, 6.5f, 0, 360);
        for (float x : {-1.f, 1.f}) { pl({{12 + 5 * x, 12}, {12 + 8.5f * x, 10.5f}}); pl({{12 + 5 * x, 16}, {12 + 8.5f * x, 17.5f}}); pl({{12 + 2.5f * x, 7.5f}, {12 + 4 * x, 4}}); }
        pl({{12, 9}, {12, 20}});
        break;
    // not in the Android app
    case Icon::Pad: box(2.5f, 6.5f, 21.5f, 17.5f, 5.4f); pl({{7.5f, 10}, {7.5f, 14}}); pl({{5.5f, 12}, {9.5f, 12}}); dot(14.8f, 13.4f, 1.1f); dot(17.6f, 10.7f, 1.1f); break;
    case Icon::Pen: pl({{5, 19}, {6, 15}, {16, 5}, {19, 8}, {9, 18}}, true); pl({{13.5f, 7.5f}, {16.5f, 10.5f}}); break;
    case Icon::UpDown: pl({{7, 9}, {12, 4}, {17, 9}}); pl({{7, 15}, {12, 20}, {17, 15}}); break;
    case Icon::LeftRight: pl({{9, 7}, {4, 12}, {9, 17}}); pl({{15, 7}, {20, 12}, {15, 17}}); break;
    case Icon::Backspace: pl({{8, 6}, {20.5f, 6}, {20.5f, 18}, {8, 18}, {3, 12}}, true); pl({{11, 9.5f}, {16, 14.5f}}); pl({{16, 9.5f}, {11, 14.5f}}); break;
    case Icon::Shift: pl({{12, 4}, {20, 12}, {15.5f, 12}, {15.5f, 19}, {8.5f, 19}, {8.5f, 12}, {4, 12}}, true); break;
    case Icon::PsCross: pl({{5, 5}, {19, 19}}); pl({{19, 5}, {5, 19}}); break;
    case Icon::PsCircle: circle_(12, 12, 8); break;
    case Icon::PsSquare: box(5, 5, 19, 19, .5f); break;
    case Icon::PsTriangle: pl({{12, 4}, {20.5f, 18.5f}, {3.5f, 18.5f}}, true); break;
    }
    Glyph g;
    g.r = place(d, d, a);
    return glyphs[key] = g;
}

void Gfx::icon(Icon k, float cx, float cy, float size, Col c, float sw) {
    if (k == Icon::None) return;
    const Glyph g = icon_glyph(k, std::max(8, (int)std::lround(size * u)), sw);
    blit(g, std::round(cx - (float)g.r.w / 2.f), std::round(cy - (float)g.r.h / 2.f), c);
}

}  // namespace ui
