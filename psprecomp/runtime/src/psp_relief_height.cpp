#include "psp_relief_height.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <utility>

bool psp_relief_parse(const std::string& line, uint64_t* id, ReliefRule* rule) {
    std::istringstream in(line.substr(0, line.find('#')));
    std::string hex, kind; ReliefRule r; float x;
    if (!(in >> hex >> kind >> r.depth) || hex.size() > 16 || !(r.depth > 0.0f && r.depth <= 3.0f)) return false;
    char* end = nullptr; const uint64_t v = std::strtoull(hex.c_str(), &end, 16);
    if (*end || !v) return false;
    while (in >> x) r.v.push_back(x);
    if (kind == "grid") { r.kind = ReliefRule::Grid; if ((r.v.size() != 6 && r.v.size() != 9) || !(r.v[0] >= 8 && r.v[1] >= 8 && r.v[2] > 0)) return false; }
    else if (kind == "rects") { r.kind = ReliefRule::Rects; if (r.v.empty() || r.v.size() % 4) return false; }
    else if (kind == "bowls") { r.kind = ReliefRule::Bowls; if (r.v.empty() || r.v.size() % 3) return false; for (size_t i = 2; i < r.v.size(); i += 3) if (!(r.v[i] > 0)) return false; }
    else if (kind == "bars") { r.kind = ReliefRule::Bars; if (r.v.size() % 5 != 1 || r.v[0] < 0) return false; for (size_t i = 5; i < r.v.size(); i += 5) if (!(r.v[i] > 0)) return false; }
    else if (kind == "joints" || kind == "framed") { r.kind = kind == "joints" ? ReliefRule::Joints : ReliefRule::Framed; if (r.v.size() > 1 || (r.v.size() == 1 && r.v[0] == 0)) return false; }
    else if (kind == "raised") r.kind = ReliefRule::Raised;
    else return false;
    *id = v; *rule = r;
    return true;
}

namespace {
using Img = std::vector<float>;
float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
// every pixel from its 2n+1 neighbours along one axis then the other, wrapping round (stage textures repeat)
template <class F> Img lines(const Img& in, int w, int h, int n, F f) {
    Img a = in, b(in.size()); std::vector<float> win(size_t(2 * n + 1));
    for (int axis = 0; axis < 2; axis++) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            for (int k = -n; k <= n; k++) { const int xx = axis ? x : ((x + k) % w + w) % w, yy = axis ? ((y + k) % h + h) % h : y; win[size_t(k + n)] = a[size_t(yy) * w + xx]; }
            b[size_t(y) * w + x] = f(win);
        }
        a.swap(b);
    }
    return a;
}
Img blur(const Img& in, int w, int h, float s) {
    const int n = std::max(1, int(std::ceil(s * 2.5f))); std::vector<float> k(size_t(2 * n + 1)); float sum = 0;
    for (int i = -n; i <= n; i++) sum += k[size_t(i + n)] = std::exp(-float(i * i) / (2 * s * s));
    return lines(in, w, h, n, [&](const std::vector<float>& v) { float t = 0; for (size_t i = 0; i < v.size(); i++) t += v[i] * k[i]; return t / sum; });
}
Img around(const Img& in, int w, int h) {   // the mean of the quarter of the texture around each pixel, from a small copy
    const int s = 8, gw = std::max(1, w / s), gh = std::max(1, h / s); Img g(size_t(gw) * gh), n(g.size());
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const size_t i = size_t(std::min(y / s, gh - 1)) * gw + std::min(x / s, gw - 1); g[i] += in[size_t(y) * w + x]; n[i] += 1; }
    for (size_t i = 0; i < g.size(); i++) g[i] /= n[i];
    g = blur(g, gw, gh, std::max(1.0f, gw / 10.0f));
    Img o(in.size());
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const float fx = (x + 0.5f) * gw / w - 0.5f, fy = (y + 0.5f) * gh / h - 0.5f; const int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
        auto at = [&](int a, int b) { return g[size_t((b + gh) % gh) * gw + (a + gw) % gw]; }; const float tx = fx - x0, ty = fy - y0;
        o[size_t(y) * w + x] = (at(x0, y0) * (1 - tx) + at(x0 + 1, y0) * tx) * (1 - ty) + (at(x0, y0 + 1) * (1 - tx) + at(x0 + 1, y0 + 1) * tx) * ty;
    }
    return o;
}
// a dark place that is no longer than an eighth of the picture is a stain or a chip, not a joint: flat again
void drop_specks(Img* o, int w, int h) {
    std::vector<char> seen(o->size()); std::vector<std::pair<int, int>> spot;   // not wrapped, so that its length comes out right
    auto at = [&](int x, int y) { return size_t((y % h + h) % h) * w + size_t((x % w + w) % w); };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        if (seen[at(x, y)] || (*o)[at(x, y)] > 0.9f) continue;
        spot.assign(1, {x, y}); seen[at(x, y)] = 1; int x0 = x, x1 = x, y0 = y, y1 = y;
        for (size_t i = 0; i < spot.size(); i++) {
            const auto [px, py] = spot[i]; x0 = std::min(x0, px); x1 = std::max(x1, px); y0 = std::min(y0, py); y1 = std::max(y1, py);
            for (int d = 0; d < 9; d++) { const int nx = px + d % 3 - 1, ny = py + d / 3 - 1; if (const size_t k = at(nx, ny); !seen[k] && (*o)[k] <= 0.9f) { seen[k] = 1; spot.push_back({nx, ny}); } }
        }
        if (std::max((x1 - x0) * 8 / w, (y1 - y0) * 8 / h) < 1) for (const auto& [px, py] : spot) (*o)[at(px, py)] = 1;
    }
}
// how far (1/512) a point lies outside (> 0) or inside (< 0) a slab
float outside(float x, float y, float x0, float y0, float x1, float y1) { return std::max({x0 - x, x - x1, y0 - y, y - y1}); }
}  // namespace

std::vector<uint8_t> psp_relief_height(const uint8_t* rgba, int sw, int sh, const ReliefRule& r, int* pw, int* ph) {
    if (sw <= 0 || sh <= 0 || r.kind == ReliefRule::None) return {};
    const int w = std::min(sw, 256), h = std::min(sh, 256); *pw = w; *ph = h;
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
    } else {
        Img l(o.size()); std::vector<float> n(o.size());
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) { const uint8_t* p = rgba + (size_t(y) * sw + x) * 4; const size_t i = size_t(y * h / sh) * w + size_t(x) * w / sw; l[i] += (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255; n[i] += 1; }
        for (size_t i = 0; i < l.size(); i++) l[i] /= n[i];
        const Img mean = around(l, w, h); l = blur(l, w, h, 0.8f * w / 256 + 0.2f);
        auto most = [](const std::vector<float>& v) { return *std::max_element(v.begin(), v.end()); };
        auto least = [](const std::vector<float>& v) { return *std::min_element(v.begin(), v.end()); };
        if (r.kind == ReliefRule::Bars) {   // wires: what is lost when the narrow bright places are taken away
            const int k = std::max(1, w / 50); const Img open = lines(lines(l, w, h, k, least), w, h, k, most);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                const size_t i = size_t(y) * w + x; const float px = (x + 0.5f) * 512 / w, py = (y + 0.5f) * 512 / h;
                o[i] = smooth(0.1f, 0.35f, r.v[0] * (l[i] - open[i]) / (mean[i] + 0.08f));
                for (size_t b = 1; b < r.v.size(); b += 5) {
                    const float ax = r.v[b], ay = r.v[b + 1], dx = r.v[b + 2] - ax, dy = r.v[b + 3] - ay, t = std::clamp(((px - ax) * dx + (py - ay) * dy) / std::max(dx * dx + dy * dy, 1e-3f), 0.0f, 1.0f);
                    o[i] = std::max(o[i], 1 - smooth(-1.5f, 1.5f, std::hypot(px - ax - t * dx, py - ay - t * dy) - r.v[b + 4]));
                }
            }
        }
        const bool raised = r.kind == ReliefRule::Raised || r.kind == ReliefRule::Framed;
        if (raised) for (size_t i = 0; i < o.size(); i++) o[i] = smooth(-0.6f, 0.6f, (l[i] - mean[i]) / (mean[i] + 0.08f));
        if (r.kind == ReliefRule::Joints || r.kind == ReliefRule::Framed) {   // what filling the narrow dark places would add
            const float gain = r.v.empty() ? 1.0f : r.v[0];
            const int k = std::max(1, w / 40);
            const bool light = gain < 0; const Img full = light ? lines(lines(l, w, h, k, least), w, h, k, most) : lines(lines(l, w, h, k, most), w, h, k, least);
            for (size_t i = 0; i < o.size(); i++) { const float cut = smooth(0.06f, 0.3f, gain * (full[i] - l[i]) / (mean[i] + 0.08f)); o[i] = raised ? 0.35f * (1 - cut) + 0.65f * o[i] : 1 - cut; }
            if (!raised) drop_specks(&o, w, h);
        }
        o = blur(o, w, h, 0.7f);
    }
    std::vector<uint8_t> out(o.size());
    for (size_t i = 0; i < o.size(); i++) out[i] = uint8_t(std::lround(255 * (1 - std::min(r.depth, 1.0f) * (1 - std::clamp(o[i], 0.0f, 1.0f)))));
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
