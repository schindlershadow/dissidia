#include "psp_relief_height.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <sstream>
#include <utility>

bool psp_relief_parse(const std::string& line, uint64_t* id, ReliefRule* rule) {
    std::istringstream in(line.substr(0, line.find('#')));
    std::string hex, kind; ReliefRule r; float x;
    if (!(in >> hex >> kind >> r.depth) || hex.size() > 16 || !(r.depth >= 0.0f && r.depth <= 3.0f) || (r.depth == 0.0f && kind != "ends")) return false;
    char* end = nullptr; const uint64_t v = std::strtoull(hex.c_str(), &end, 16);
    if (*end || !v) return false;
    while (in >> x) r.v.push_back(x);
    if (kind == "ends") {
        if (r.v.size() % 4 != 2 || !(r.v[0] > 0 && r.v[1] > 0)) return false;
        r.kind = ReliefRule::Ends; r.ends.repeats = int(r.depth); r.ends.x = r.v[0]; r.ends.y = r.v[1]; r.ends.lines.assign(r.v.begin() + 2, r.v.end()); r.v.clear();
    } else
    if (kind == "grid") { r.kind = ReliefRule::Grid; if ((r.v.size() != 6 && r.v.size() != 9) || !(r.v[0] >= 8 && r.v[1] >= 8 && r.v[2] > 0)) return false; }
    else if (kind == "rects") { r.kind = ReliefRule::Rects; if (r.v.empty() || r.v.size() % 4) return false; }
    else if (kind == "bowls") { r.kind = ReliefRule::Bowls; if (r.v.empty() || r.v.size() % 3) return false; for (size_t i = 2; i < r.v.size(); i += 3) if (!(r.v[i] > 0)) return false; }
    else if (kind == "bars") { r.kind = ReliefRule::Bars; if (r.v.empty() || r.v.size() % 5) return false; for (size_t i = 4; i < r.v.size(); i += 5) if (!(r.v[i] > 0)) return false; }
    else if (kind == "joints" || kind == "framed") { r.kind = kind == "joints" ? ReliefRule::Joints : ReliefRule::Framed; if (r.v.size() > 1 || (r.v.size() == 1 && r.v[0] == 0)) return false; }
    else if (kind == "plates") { r.kind = ReliefRule::Plates; if (r.v.size() % 4 > 1 || (r.v.size() % 4 == 1 && !(r.v[0] > 0))) return false; }
    else if (kind == "raised") { r.kind = ReliefRule::Raised; if (r.v.size() > 2 || r.v.size() == 1 || (r.v.size() == 2 && !(r.v[0] < r.v[1]))) return false; }
    else if (kind == "crystal") { r.kind = ReliefRule::Crystal; if (r.depth > 1 || r.v.size() > 1 || (r.v.size() == 1 && r.v[0] != 1)) return false; }
    else return false;
    *id = v; *rule = r;
    return true;
}

namespace {
using Img = std::vector<float>;
float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
struct Size { int w, h; bool wx, wy; };   // wx, wy: the picture goes on over its edge that way; elsewhere the edge itself is repeated
int at(int x, int n, bool wraps) { return wraps ? (x % n + n) % n : std::clamp(x, 0, n - 1); }
// every pixel from its 2n+1 neighbours along one axis then the other
template <class F> Img lines(const Img& in, const Size& z, int n, F f) {
    Img a = in, b(in.size());
    for (int axis = 0; axis < 2; axis++) {
        const int len = axis ? z.h : z.w, rows = axis ? z.w : z.h; const size_t step = axis ? size_t(z.w) : 1, next = axis ? 1 : size_t(z.w);
        std::vector<float> row(size_t(len + 2 * n)); std::vector<size_t> from(row.size());
        for (int x = -n; x < len + n; x++) from[size_t(x + n)] = size_t(at(x, len, axis ? z.wy : z.wx)) * step;
        for (int y = 0; y < rows; y++) {
            const size_t o = size_t(y) * next; for (size_t i = 0; i < row.size(); i++) row[i] = a[o + from[i]];
            for (int x = 0; x < len; x++) b[o + size_t(x) * step] = f(&row[size_t(x)], 2 * n + 1);
        }
        a.swap(b);
    }
    return a;
}
Img blur(const Img& in, const Size& z, float s) {
    const int n = std::max(1, int(std::ceil(s * 2.5f))); std::vector<float> k(size_t(2 * n + 1)); float sum = 0;
    for (int i = -n; i <= n; i++) sum += k[size_t(i + n)] = std::exp(-float(i * i) / (2 * s * s));
    return lines(in, z, n, [&](const float* v, int c) { float t = 0; for (int i = 0; i < c; i++) t += v[i] * k[size_t(i)]; return t / sum; });
}
float between(const Img& g, const Size& z, float fx, float fy) {   // bilinear, in pixels
    const int x = int(fx + 64) - 64, y = int(fy + 64) - 64; const float tx = fx - x, ty = fy - y;   // never more than 64 pixels outside
    if (x >= 0 && y >= 0 && x + 1 < z.w && y + 1 < z.h) { const float* q = &g[size_t(y) * z.w + x]; return (q[0] * (1 - tx) + q[1] * tx) * (1 - ty) + (q[z.w] * (1 - tx) + q[z.w + 1] * tx) * ty; }
    auto p = [&](int a, int b) { return g[size_t(at(b, z.h, z.wy)) * z.w + at(a, z.w, z.wx)]; };
    return (p(x, y) * (1 - tx) + p(x + 1, y) * tx) * (1 - ty) + (p(x, y + 1) * (1 - tx) + p(x + 1, y + 1) * tx) * ty;
}
Img around(const Img& in, const Size& z) {   // the mean of the quarter of the texture around each pixel, from a small copy
    const int s = 8; const Size q{std::max(1, z.w / s), std::max(1, z.h / s), z.wx, z.wy}; Img g(size_t(q.w) * q.h), n(g.size());
    for (int y = 0; y < z.h; y++) for (int x = 0; x < z.w; x++) { const size_t i = size_t(std::min(y / s, q.h - 1)) * q.w + std::min(x / s, q.w - 1); g[i] += in[size_t(y) * z.w + x]; n[i] += 1; }
    for (size_t i = 0; i < g.size(); i++) g[i] /= n[i];
    g = blur(g, q, std::max(1.0f, q.w / 10.0f));
    Img o(in.size());
    for (int y = 0; y < z.h; y++) for (int x = 0; x < z.w; x++) o[size_t(y) * z.w + x] = between(g, q, (x + 0.5f) * q.w / z.w - 0.5f, (y + 0.5f) * q.h / z.h - 0.5f);
    return o;
}
// Edges and grooves drawn clean: each pixel is the mean along the line it lies on (the structure tensor's direction), so that paint grain and
// broken strokes go and the line stays sharp. Where there is no direction (a corner, a flat face) little changes.
struct Flow { Img dx, dy; };   // the direction, as long as it is certain (0..1)
Flow flow_of(const Img& l, const Size& z) {
    const Img s = blur(l, z, 0.8f); Img a(l.size()), b(l.size()), c(l.size());
    for (int y = 0; y < z.h; y++) for (int x = 0; x < z.w; x++) {
        auto p = [&](int i, int j) { return s[size_t(at(y + j, z.h, z.wy)) * z.w + at(x + i, z.w, z.wx)]; };
        const float gx = p(1, 0) - p(-1, 0), gy = p(0, 1) - p(0, -1); const size_t i = size_t(y) * z.w + x; a[i] = gx * gx; b[i] = gy * gy; c[i] = gx * gy;
    }
    const float r = std::max(1.0f, z.w / 100.0f); a = blur(a, z, r); b = blur(b, z, r); c = blur(c, z, r);
    Flow f{Img(l.size()), Img(l.size())};
    for (size_t i = 0; i < l.size(); i++) {
        const float d = a[i] - b[i], e = std::sqrt(d * d + 4 * c[i] * c[i]), sure = e / (a[i] + b[i] + 1e-4f), t = 0.5f * std::atan2(2 * c[i], d);
        f.dx[i] = -std::sin(t) * sure; f.dy[i] = std::cos(t) * sure;
    }
    return f;
}
Img along(const Img& in, const Size& z, const Flow& f, float len) {
    Img o(in.size()); const int n = std::max(1, int(len));
    for (int y = 0; y < z.h; y++) for (int x = 0; x < z.w; x++) {
        const size_t i = size_t(y) * z.w + x; float t = in[i];
        for (int k = 1; k <= n; k++) t += between(in, z, x + f.dx[i] * k, y + f.dy[i] * k) + between(in, z, x - f.dx[i] * k, y - f.dy[i] * k);
        o[i] = t / (2 * n + 1);
    }
    return o;
}
// Patches of one colour (Felzenszwalb and Huttenlocher, "Efficient graph-based image segmentation"): the number of each pixel's patch
std::vector<int> patches(const Img (&c)[3], const Size& z, float coarse, int least) {
    const int n = z.w * z.h; std::vector<int> up(static_cast<size_t>(n)), size(up.size(), 1); std::vector<float> room(up.size(), coarse);
    for (int i = 0; i < n; i++) up[size_t(i)] = i;
    auto root = [&](int i) { while (up[size_t(i)] != i) i = up[size_t(i)] = up[size_t(up[size_t(i)])]; return i; };
    struct Edge { int a, b; float d; }; std::vector<Edge> e; e.reserve(size_t(n) * 2);
    auto join = [&](int a, int x, int y) { const int b = y * z.w + x; float d = 0; for (const Img& i : c) d = std::max(d, std::fabs(i[size_t(a)] - i[size_t(b)])); e.push_back({a, b, d * 255}); };
    for (int y = 0; y < z.h; y++) for (int x = 0; x < z.w; x++) {
        if (x + 1 < z.w || z.wx) join(y * z.w + x, (x + 1) % z.w, y);
        if (y + 1 < z.h || z.wy) join(y * z.w + x, x, (y + 1) % z.h);
    }
    {   // by weight, in steps of an eighth of a colour level
        std::vector<size_t> to(2042); std::vector<Edge> q(e.size()); auto key = [](const Edge& i) { return size_t(std::min(i.d * 8, 2040.0f)); };
        for (const Edge& i : e) to[key(i) + 1]++;
        for (size_t i = 1; i < to.size(); i++) to[i] += to[i - 1];
        for (const Edge& i : e) q[to[key(i)]++] = i;
        e.swap(q);
    }
    for (int pass = 0; pass < 2; pass++) for (const Edge& k : e) {   // second pass: crumbs go to the neighbour most like them
        const int a = root(k.a), b = root(k.b); if (a == b) continue;
        if (pass ? std::min(size[size_t(a)], size[size_t(b)]) >= least : k.d > std::min(room[size_t(a)], room[size_t(b)])) continue;
        up[size_t(b)] = a; size[size_t(a)] += size[size_t(b)]; room[size_t(a)] = k.d + coarse / size[size_t(a)];
    }
    for (int i = 0; i < n; i++) up[size_t(i)] = root(i);
    return up;
}
// a dark place that is no longer than an eighth of the picture is a stain or a chip, not a joint: flat again. So is one that is faint all along.
void drop_specks(Img* o, int w, int h) {
    std::vector<char> seen(o->size()); std::vector<std::pair<int, int>> spot;   // not wrapped, so that its length comes out right
    auto at = [&](int x, int y) { return size_t((y % h + h) % h) * w + size_t((x % w + w) % w); };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        if (seen[at(x, y)] || (*o)[at(x, y)] > 0.9f) continue;
        spot.assign(1, {x, y}); seen[at(x, y)] = 1; int x0 = x, x1 = x, y0 = y, y1 = y; float low = 1;
        for (size_t i = 0; i < spot.size(); i++) {
            const auto [px, py] = spot[i]; low = std::min(low, (*o)[at(px, py)]); x0 = std::min(x0, px); x1 = std::max(x1, px); y0 = std::min(y0, py); y1 = std::max(y1, py);
            for (int d = 0; d < 9; d++) { const int nx = px + d % 3 - 1, ny = py + d / 3 - 1; if (const size_t k = at(nx, ny); !seen[k] && (*o)[k] <= 0.9f) { seen[k] = 1; spot.push_back({nx, ny}); } }
        }
        if (low > 0.45f || std::max((x1 - x0) * 8 / w, (y1 - y0) * 8 / h) < 1) for (const auto& [px, py] : spot) (*o)[at(px, py)] = 1;
    }
}
// how far (1/512) a point lies outside (> 0) or inside (< 0) a slab
float outside(float x, float y, float x0, float y0, float x1, float y1) { return std::max({x0 - x, x - x1, y0 - y, y - y1}); }
int goes_on(const uint8_t* rgba, int w, int h, const ReliefRule& r) { return r.ends.repeats >= 0 ? r.ends.repeats : psp_relief_repeats(rgba, w, h); }
void channel(const uint8_t* rgba, int sw, int sh, const Size& z, const float (&k)[3], Img* o) {   // the mean of k * rgb over each pixel of the small picture
    std::vector<float> n(size_t(z.w) * z.h); o->assign(n.size(), 0.0f);
    for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) { const uint8_t* p = rgba + (size_t(y) * sw + x) * 4; const size_t i = size_t(y * z.h / sh) * z.w + size_t(x) * z.w / sw; (*o)[i] += (k[0] * p[0] + k[1] * p[1] + k[2] * p[2]) / 255; n[i] += 1; }
    for (size_t i = 0; i < n.size(); i++) (*o)[i] /= n[i];
}
constexpr float k_luma[3] = {0.299f, 0.587f, 0.114f};
float to_line(float px, float py, const float* b) {   // the distance to the line from b[0], b[1] to b[2], b[3]
    const float dx = b[2] - b[0], dy = b[3] - b[1], t = std::clamp(((px - b[0]) * dx + (py - b[1]) * dy) / std::max(dx * dx + dy * dy, 1e-3f), 0.0f, 1.0f);
    return std::hypot(px - b[0] - t * dx, py - b[1] - t * dy);
}
void ends_of(Img* o, const Size& z, const ReliefRule& r) {   // down to 0 where the picture stops
    const auto& e = r.ends;
    for (size_t i = 0; i < e.lines.size(); i += 4) for (int sx = z.wx ? -512 : 0; sx <= (z.wx ? 512 : 0); sx += 512) for (int sy = z.wy ? -512 : 0; sy <= (z.wy ? 512 : 0); sy += 512) {
        const float a[4] = {e.lines[i] + sx, e.lines[i + 1] + sy, e.lines[i + 2] + sx, e.lines[i + 3] + sy}, b[4] = {a[0] / e.x, a[1] / e.y, a[2] / e.x, a[3] / e.y};
        const int x0 = std::max(0, int((std::min(a[0], a[2]) - e.x) * z.w / 512)), x1 = std::min(z.w - 1, int((std::max(a[0], a[2]) + e.x) * z.w / 512));
        const int y0 = std::max(0, int((std::min(a[1], a[3]) - e.y) * z.h / 512)), y1 = std::min(z.h - 1, int((std::max(a[1], a[3]) + e.y) * z.h / 512));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            float& v = (*o)[size_t(y) * z.w + x]; v = std::min(v, smooth(0.2f, 1.0f, to_line((x + 0.5f) * 512 / z.w / e.x, (y + 0.5f) * 512 / z.h / e.y, b)));
        }
    }
}
const auto most = [](const float* v, int c) { return *std::max_element(v, v + c); };
const auto least = [](const float* v, int c) { return *std::min_element(v, v + c); };
}  // namespace

std::vector<uint8_t> psp_relief_height(const uint8_t* rgba, int sw, int sh, const ReliefRule& r, int* pw, int* ph) {
    if (sw <= 0 || sh <= 0 || r.kind == ReliefRule::None || r.kind == ReliefRule::Ends) return {};
    const int w = std::min(sw, 256), h = std::min(sh, 256); *pw = w; *ph = h;
    const int on = goes_on(rgba, sw, sh, r); const Size z{w, h, (on & 1) != 0, (on & 2) != 0};
    Img o(size_t(w) * h, 1.0f);
    if (r.kind == ReliefRule::Grid || r.kind == ReliefRule::Rects) {
        float gap = 8;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const float fx = (x + 0.5f) * 512 / w, fy = (y + 0.5f) * 512 / h; float d = 1e9f;
            if (r.kind == ReliefRule::Grid) {
                gap = r.v[2];
                const float row = std::floor((fy - r.v[4] + gap / 2) / r.v[1]), ox = r.v[3] + (long(row) & 1 ? r.v[5] : 0.0f), col = std::floor((fx - ox + gap / 2) / r.v[0]);
                d = outside(fx, fy, ox + col * r.v[0], r.v[4] + row * r.v[1], ox + (col + 1) * r.v[0] - gap, r.v[4] + (row + 1) * r.v[1] - gap);
                if (r.v.size() == 9) {   // the middle of each side is cut in by v[8], from v[6] to v[7]
                    const float cx = fx - ox - col * r.v[0] + r.v[3], cy = fy - row * r.v[1], sx = r.v[3], sy = r.v[4], ex = sx + r.v[0] - gap, ey = sy + r.v[1] - gap, a = r.v[6], b = r.v[7], n = r.v[8];
                    for (const float o1 : {outside(cx, cy, a, sy - gap, b, sy + n), outside(cx, cy, a, ey - n, b, ey + gap), outside(cx, cy, sx - gap, a, sx + n, b), outside(cx, cy, ex - n, a, ex + gap, b)}) d = std::max(d, -o1);
                }
            } else for (size_t i = 0; i < r.v.size(); i += 4) d = std::min(d, outside(fx, fy, r.v[i], r.v[i + 1], r.v[i + 2], r.v[i + 3]));
            o[size_t(y) * w + x] = 1 - smooth(-0.1f * gap, 0.4f * gap, d);   // a slightly worn edge
        }
    } else if (r.kind == ReliefRule::Bowls) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (size_t i = 0; i < r.v.size(); i += 3) {
            const float dx = std::fabs((x + 0.5f) * 512 / w - r.v[i]), dy = std::fabs((y + 0.5f) * 512 / h - r.v[i + 1]);
            o[size_t(y) * w + x] = std::min(o[size_t(y) * w + x], smooth(0, 1, std::hypot(std::min(dx, 512 - dx), std::min(dy, 512 - dy)) / r.v[i + 2]));
        }
    } else if (r.kind == ReliefRule::Bars) {
        int lw = 0, lh = 0; const std::vector<uint8_t> two = psp_relief_layers(rgba, sw, sh, r, &lw, &lh);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) o[size_t(y) * w + x] = two[(size_t(y * lh / h) * lw + size_t(x * lw / w)) * 4 + 3] >= 128 ? 1.0f : 0.0f;
    } else if (r.kind == ReliefRule::Plates) {
        const float only[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; Img l, c[3]; channel(rgba, sw, sh, z, k_luma, &l);
        const Flow f = flow_of(l, z); const float len = w / 40.0f; l = along(l, z, f, len);
        for (int k = 0; k < 3; k++) { channel(rgba, sw, sh, z, only[k], &c[k]); c[k] = along(c[k], z, f, len); }
        const size_t first = r.v.size() % 4;
        auto tint = [&](const float* rgb) {   // the named tint this colour has: by its share of each colour, half to nearly twice as bright; r.v.size() = none
            const float all = rgb[0] + rgb[1] + rgb[2] + 1e-4f; size_t k = first;
            for (; k < r.v.size(); k += 4) {
                const float sum = r.v[k] + r.v[k + 1] + r.v[k + 2] + 1e-4f; float d = 0; for (size_t j = 0; j < 3; j++) d = std::max(d, std::fabs(rgb[j] / all - r.v[k + j] / sum));
                if (d < 0.08f && 255 * all < 1.8f * sum && 255 * all > 0.5f * sum) break;
            }
            return k;
        };
        Img plain(l.size()), sum(l.size());   // the mean brightness without the named tints: a bright inlay does not sink the frame around it
        for (size_t i = 0; i < l.size(); i++) { const float q[3] = {c[0][i], c[1][i], c[2][i]}; plain[i] = tint(q) < r.v.size() ? 0.001f : 1.0f; sum[i] = l[i] * plain[i]; }
        plain = around(plain, z); sum = around(sum, z);
        const std::vector<int> of = patches(c, z, first ? r.v[0] : 40.0f, std::max(1, w * h / 3000));
        struct Sum { float n = 0, v = 0, c[3] = {}; }; std::vector<Sum> t(o.size());
        for (size_t i = 0; i < o.size(); i++) { Sum& q = t[size_t(of[i])]; const float m = sum[i] / plain[i]; q.n++; q.v += (l[i] - m) / (m + 0.08f); for (int k = 0; k < 3; k++) q.c[k] += c[k][i]; }
        for (size_t i = 0; i < o.size(); i++) {
            const Sum& q = t[size_t(of[i])]; const float mean[3] = {q.c[0] / q.n, q.c[1] / q.n, q.c[2] / q.n}; const size_t k = tint(mean);
            o[i] = k < r.v.size() ? r.v[k + 3] : smooth(-0.42f, -0.08f, q.v / q.n);   // the main face and all that is brighter lies at the painted level
        }
        o = blur(o, z, 0.7f);
    } else {
        Img l; channel(rgba, sw, sh, z, k_luma, &l);
        l = along(l, z, flow_of(l, z), w / 40.0f);
        const Img mean = around(l, z); l = blur(l, z, 0.8f * w / 256 + 0.2f);
        const bool raised = r.kind == ReliefRule::Raised || r.kind == ReliefRule::Framed;
        if (raised && !r.v.empty() && r.kind == ReliefRule::Raised) for (size_t i = 0; i < o.size(); i++) o[i] = smooth(r.v[0], r.v[1], 255 * l[i]);   // the same scale on every tile of a wall: they agree where they meet
        else if (raised) for (size_t i = 0; i < o.size(); i++) { const float v = (l[i] - mean[i]) / (mean[i] + 0.08f); o[i] = smooth(-0.6f, 0.6f, v - std::clamp(v, -0.06f, 0.06f)); }   // faint mottling is paint, not shape
        if (r.kind == ReliefRule::Joints || r.kind == ReliefRule::Framed) {   // what filling the narrow dark places would add
            const float gain = r.v.empty() ? 1.0f : r.v[0];
            const int k = std::max(1, w / 40);
            const bool light = gain < 0; const Img full = light ? lines(lines(l, z, k, least), z, k, most) : lines(lines(l, z, k, most), z, k, least);
            for (size_t i = 0; i < o.size(); i++) { const float cut = smooth(0.06f, 0.3f, gain * (full[i] - l[i]) / (mean[i] + 0.08f)); o[i] = raised ? 0.35f * (1 - cut) + 0.65f * o[i] : 1 - cut; }
            if (!raised) drop_specks(&o, w, h);
        }
        o = blur(o, z, 0.7f);
    }
    std::vector<uint8_t> out(o.size());
    for (size_t i = 0; i < o.size(); i++) out[i] = uint8_t(std::lround(255 * (1 - std::min(r.depth, 1.0f) * (1 - std::clamp(o[i], 0.0f, 1.0f)))));
    return out;
}

std::vector<uint8_t> psp_relief_ends(int w, int h, int repeats, const ReliefRule& r) {
    Img o(size_t(w) * h, 1.0f); ends_of(&o, {w, h, (repeats & 1) != 0, (repeats & 2) != 0}, r);
    std::vector<uint8_t> out(o.size()); for (size_t i = 0; i < o.size(); i++) out[i] = uint8_t(std::lround(255 * o[i]));
    return out;
}

std::vector<uint8_t> psp_relief_layers(const uint8_t* rgba, int sw, int sh, const ReliefRule& r, int* pw, int* ph) {
    if (sw <= 0 || sh <= 0 || r.kind != ReliefRule::Bars) return {};
    const int w = std::min(sw, 512), h = std::min(sh, 512), on = goes_on(rgba, sw, sh, r); *pw = w; *ph = h; const Size z{w, h, (on & 1) != 0, (on & 2) != 0};
    const float only[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, unit = 512.0f / w, reach = k_relief_edge; Img c[3], edge(size_t(w) * h, -reach);
    for (int k = 0; k < 3; k++) channel(rgba, sw, sh, z, only[k], &c[k]);
    for (size_t b = 0; b < r.v.size(); b += 5) {
        const float* v = &r.v[b]; const float far = v[4] + reach;
        const int x0 = std::max(0, int((std::min(v[0], v[2]) - far) / unit)), x1 = std::min(w - 1, int((std::max(v[0], v[2]) + far) / unit));
        const int y0 = std::max(0, int((std::min(v[1], v[3]) - far) * h / 512)), y1 = std::min(h - 1, int((std::max(v[1], v[3]) + far) * h / 512));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { float& q = edge[size_t(y) * w + x]; q = std::max(q, v[4] - to_line((x + 0.5f) * unit, (y + 0.5f) * 512 / h, v)); }
    }
    // behind the metal: the open places nearby, spread wider and wider; far inside it their mean colour
    Img open(edge.size()), have(edge.size(), 0.0f), out3[3]; for (size_t i = 0; i < open.size(); i++) open[i] = edge[i] < -1.5f ? 1.0f : 0.0f;
    for (int k = 0; k < 3; k++) { out3[k] = c[k]; for (size_t i = 0; i < open.size(); i++) { c[k][i] *= open[i]; if (open[i] == 0) out3[k][i] = 0; } }
    have = open; float n = 1e-3f, all[3] = {}; for (size_t i = 0; i < open.size(); i++) { n += open[i]; for (int k = 0; k < 3; k++) all[k] += c[k][i]; }
    for (int round = 0; round < 4; round++) {
        open = blur(open, z, 2); for (Img& i : c) i = blur(i, z, 2);   // of the last round's result: wider every time
        for (size_t i = 0; i < have.size(); i++) if (have[i] < 1 && open[i] > 1e-3f) { const float t = 1 - have[i]; for (int k = 0; k < 3; k++) out3[k][i] += t * c[k][i] / open[i]; have[i] = 1; }
    }
    for (size_t i = 0; i < have.size(); i++) if (have[i] < 1) for (int k = 0; k < 3; k++) out3[k][i] = all[k] / n;
    std::vector<uint8_t> o(edge.size() * 4);
    for (size_t i = 0; i < edge.size(); i++) {
        for (size_t k = 0; k < 3; k++) o[i * 4 + k] = uint8_t(std::lround(255 * std::clamp(out3[k][i], 0.0f, 1.0f)));
        o[i * 4 + 3] = uint8_t(std::lround(128 + 127 * std::clamp(edge[i] / reach, -1.0f, 1.0f)));
    }
    return o;
}

// Two channels per 32-bit word, 16 bits each. shortcut: f up to 16 (pictures up to 8 K), 32-bit sums if larger ones ever load.
std::vector<uint8_t> psp_relief_shrink(const uint8_t* rgba, int w, int h, int f) {
    const int sw = w / f, sh = h / f; const uint64_t inv = (1u << 24) / uint32_t(f * f) + 1;   // (v * inv >> 24 is v / (f * f) for every sum here)
    if (f == 1) return {rgba, rgba + size_t(w) * h * 4};
    std::vector<uint8_t> out(size_t(sw) * sh * 4); std::vector<uint32_t> sum(size_t(sw) * 2);
    for (int y = 0; y < sh; y++) {
        std::fill(sum.begin(), sum.end(), 0u);
        for (int j = 0; j < f; j++) {
            const uint8_t* p = rgba + size_t(y * f + j) * w * 4;
            for (int x = 0; x < sw; x++) {
                uint32_t even = 0, odd = 0;
                for (int i = 0; i < f; i++, p += 4) { uint32_t v; std::memcpy(&v, p, 4); even += v & 0xFF00FFu; odd += (v >> 8) & 0xFF00FFu; }
                sum[size_t(x) * 2] += even; sum[size_t(x) * 2 + 1] += odd;
            }
        }
        uint8_t* o = out.data() + size_t(y) * sw * 4;
        for (int x = 0; x < sw; x++, o += 4) {
            const uint32_t e = sum[size_t(x) * 2], d = sum[size_t(x) * 2 + 1];
            o[0] = uint8_t((e & 0xFFFF) * inv >> 24); o[1] = uint8_t((d & 0xFFFF) * inv >> 24); o[2] = uint8_t((e >> 16) * inv >> 24); o[3] = uint8_t((d >> 16) * inv >> 24);
        }
    }
    return out;
}
int psp_relief_repeats(const uint8_t* rgba, int w, int h) {
    auto diff = [&](int x0, int y0, int x1, int y1) { int d = 0; for (int c = 0; c < 3; c++) d += std::abs(int(rgba[(size_t(y0) * w + x0) * 4 + c]) - int(rgba[(size_t(y1) * w + x1) * 4 + c])); return d; };
    int out = 0;
    for (int axis = 0; axis < 2; axis++) {
        const int len = axis ? h : w, side = axis ? w : h; long over = 0, next = 0;   // the step over the edge against the steps just inside it
        if (len >= 4) for (int k = 0; k < side; k++) {
            auto d = [&](int a, int b) { return axis ? diff(k, a, k, b) : diff(a, k, b, k); };
            over += d(0, len - 1); next += std::max(d(0, 1), d(len - 2, len - 1));
        }
        if (over <= 3 * next + 12l * side) out |= 1 << axis;
    }
    return out;
}
int psp_relief_default(bool phone, bool discrete_gpu) { return !phone && discrete_gpu ? 3 : 1; }
static const char* g_builtin = "";
void psp_relief_set_builtin(const char* rules) { g_builtin = rules; }
const char* psp_relief_builtin() { return g_builtin; }

std::vector<uint64_t> psp_relief_drop(std::vector<std::pair<uint64_t, uint32_t>> maps, size_t keep, uint32_t last) {
    std::vector<uint64_t> out;
    std::sort(maps.begin(), maps.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    for (const auto& m : maps) { if (maps.size() - out.size() <= keep || m.second >= last) break; out.push_back(m.first); }
    return out;
}
