// The installer's drawing layer: anti-aliased shapes as triangles (SDL_RenderGeometry), text and line icons rasterised by FreeType at the
// real pixel size into one atlas texture. The same code runs on every SDL renderer, also on its software one (no GPU driver needed).
// Palette and icons are the Android setup app's (android/setup/java/org/psprecomp/setup/Theme.java, Icons.java). See docs/installer.md
// "The wizard's look".
#pragma once
#include <SDL.h>

#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

typedef struct FT_LibraryRec_* FT_Library;
typedef struct FT_FaceRec_* FT_Face;
typedef struct FT_StrokerRec_* FT_Stroker;

namespace ui {

typedef uint32_t Col;   // ARGB
struct P { float x, y; };
struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return w > 0 && px >= x && py >= y && px < x + w && py < y + h; }
};

inline float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
inline Col alpha(Col c, float a) { return (Col)std::lround((float)(c >> 24) * clamp01(a)) << 24 | (c & 0xFFFFFF); }
inline Col mix(Col a, Col b, float t) {
    t = clamp01(t);
    Col r = 0;
    for (int s = 0; s < 32; s += 8) { const float x = (float)((a >> s) & 255), y = (float)((b >> s) & 255); r |= (Col)std::lround(x + (y - x) * t) << s; }
    return r;
}

// Theme.java's palette (TEXT_FAINT is lighter here: small text on a monitor needs the contrast).
constexpr Col BG_TOP = 0xFF16203F, BG_MID = 0xFF0B1028, BG_BOTTOM = 0xFF04060F, GOLD = 0xFFE2C47A, GOLD_LIGHT = 0xFFF6E7BC, CRYSTAL = 0xFF86EBCB,
              CRYSTAL_DEEP = 0xFF2E9C86, SKY = 0xFF8FC3FF, TEXT = 0xFFF1ECDF, TEXT_DIM = 0xFFB0B7CA, TEXT_FAINT = 0xFF8790AD, PANEL = 0xC0121A36,
              PANEL_HI = 0xE01C2750, DANGER = 0xFFE0675A, WARN = 0xFFF0B45A, WHITE = 0xFFFFFFFF;

enum Font { TITLE, BODY, BOLD, MONO };   // Cinzel, Noto Sans, Noto Sans Bold, Noto Sans Mono (a subset)
enum class Icon {
    None, Play, Disc, Sliders, Refresh, Download, Log, Save, Back, Check, Warn, Crystal, Folder, Install, Quit, Build, Chevron, Info, Close, Voice, Sword,
    Texture, Up, Storage, Bug, Pad, File, Pen, UpDown, LeftRight, Backspace, Shift, PsCross, PsCircle, PsSquare, PsTriangle
};
Icon icon_named(const std::string& name);   // Extra::icon ("texture", "voice", ...); an unknown name gives the crystal

struct Gfx {
    SDL_Renderer* r = nullptr;
    float u = 1;             // pixels per layout unit
    int W = 0, H = 0;        // pixels
    bool software = false;   // SDL's software renderer: large redraws are slow
    float ga = 1;            // multiplies the alpha of everything drawn
    float ox = 0, oy = 0;    // moves everything drawn (pixels)

    ~Gfx();
    bool init(SDL_Renderer* renderer, std::string* error);
    void begin(int w, int h, float dpi);   // a new frame of w x h pixels; dpi = display scaling (1 = 100 %)
    void reset_atlas();                    // the renderer lost its textures: every glyph is made again
    void close();                          // before the renderer goes
    void flush();
    float width_units() const { return (float)W / u; }
    float height_units() const { return (float)H / u; }
    float px(float units) const { return units * u; }

    typedef std::function<Col(float x, float y)> Shade;   // the colour at a pixel position
    static Shade solid(Col c) { return [c](float, float) { return c; }; }
    static Shade vertical(float y0, float y1, Col a, Col b) { return [=](float, float y) { return mix(a, b, (y - y0) / (y1 - y0)); }; }

    // shapes: pixel positions
    void fill(const std::vector<P>& convex_clockwise, const Shade& s);
    void stroke(const std::vector<P>& p, float width, const Shade& s, bool closed = false);
    void line(float x0, float y0, float x1, float y1, float width, Col c) { stroke({{x0, y0}, {x1, y1}}, width, solid(c)); }
    void circle(float x, float y, float radius, Col c) { fill(ellipse(x, y, radius, radius), solid(c)); }
    void glow(float x, float y, float radius, const std::vector<std::pair<float, Col>>& stops);   // stops: (part of the radius, colour), from the centre
    void triangles(const std::vector<P>& p, const std::vector<Col>& c, const std::vector<int>& index);   // no anti-aliasing: under a drawn edge only
    void dither();                                                                                      // a faint noise over everything: no colour steps in the sky
    static std::vector<P> ellipse(float cx, float cy, float rx, float ry, float a0 = 0, float a1 = 6.2831853f, float rot = 0, bool open = false);
    static std::vector<P> chamfer(float x, float y, float w, float h, float c);   // cut top-left and bottom-right corners
    static std::vector<P> diamond(float cx, float cy, float rx, float ry) { return {{cx, cy - ry}, {cx + rx, cy}, {cx, cy + ry}, {cx - rx, cy}}; }
    static std::vector<P> rounded(float x, float y, float w, float h, float radius);

    void push_clip(Rect pixels);
    void pop_clip();

    // text: sizes in layout units, positions in pixels, y = the baseline; spacing = extra space per letter in em
    float text(int font, float size, float x, float y, const std::string& s, Col c, float spacing = 0, float glow = 0);
    float width(int font, float size, const std::string& s, float spacing = 0);
    void text_right(int font, float size, float right, float y, const std::string& s, Col c) { text(font, size, right - width(font, size, s), y, s, c); }
    void text_mid(int font, float size, float mid, float y, const std::string& s, Col c, float spacing = 0, float glow = 0) { text(font, size, mid - width(font, size, s, spacing) / 2, y, s, c, spacing, glow); }
    // Lines of at most `w` pixels: breaks at spaces, inside a word only when the word alone is too wide. More than max_lines: the last ends in "...".
    std::vector<std::string> wrap(int font, float size, const std::string& s, float w, int max_lines = 999, bool may_cut = false);
    std::string elide(int font, float size, const std::string& s, float w, bool may_cut = true);   // a path loses its middle, other text its end
    float para(int font, float size, float x, float top, const std::string& s, Col c, float w, float leading = 1.42f, int max_lines = 999, bool may_cut = false);   // returns the y below

    void icon(Icon k, float cx, float cy, float size, Col c, float stroke_width = 1.7f);

    // Text that had to be cut although its place does not expect it (--screenshots reports it).
    std::vector<std::string> cut;

private:
    struct Glyph { SDL_Rect r{0, 0, 0, 0}; int bx = 0, by = 0; float adv = 0; };
    typedef std::tuple<int, int, int, int> Key;   // font (or -1 - icon), pixel size, code point (or stroke), blur
    FT_Library ft = nullptr;
    FT_Face face[4] = {};
    FT_Stroker stroker = nullptr;
    SDL_Texture *atlas = nullptr, *noise = nullptr, *cur = nullptr;
    int atlas_size = 2048, ax = 1, ay = 1, arow = 0;
    float atlas_u = 0;
    std::map<Key, Glyph> glyphs;
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    std::vector<SDL_Rect> clips;

    void clear_atlas();                    // forget the glyphs, keep the texture
    void use(SDL_Texture* t) { if (t != cur) { flush(); cur = t; } }
    int vtx(float x, float y, Col c, float s = 0, float t = 0);
    void tri(int a, int b, int c) { ix.push_back(a); ix.push_back(b); ix.push_back(c); }
    void quad(int a, int b, int c, int d) { tri(a, b, c); tri(a, c, d); }
    Glyph glyph(int font, int size, int cp, int blur);
    Glyph icon_glyph(Icon k, int size, float stroke_width);
    SDL_Rect place(int w, int h, const std::vector<uint8_t>& a);
    void blit(const Glyph& g, float x, float y, Col c);
    void apply_clip();
    int size_px(float size) const { return std::max(6, (int)std::lround(size * u)); }
};

std::vector<int> code_points(const std::string& utf8);   // broken bytes become U+FFFD
std::string utf8(int cp);
std::string prefix(const std::string& utf8, size_t characters);

}  // namespace ui
