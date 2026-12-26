// Living stages (psp_livefx.h). What is remembered is in psp_livefx_sim.h; here it is drawn.
#include "psp_livefx.h"
#include "psp_env_hot.h"
#include "psp_ge_vertex.h"
#include "psp_livefx_sim.h"
#include "psp_relief_height.h"
#include "psp_vr.h"
#include "psp_wind.h"
#include "vk/vkgl.h"
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <memory>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

void ge_texture_want_ids(bool on);   // psp_ge_texture.cpp
int ge_draw_recording();             // psp_ge_draw.cpp
void psp_livefx_forget();

namespace {
struct Level {
    const char *env, *name; std::atomic<int> v{-1};
    int get() {
        int l = v.load(std::memory_order_relaxed); if (l >= 0) return l;
        if (const char* e = std::getenv(env); e && e[0]) l = std::clamp(std::atoi(e), 0, 3);
        else {
#ifdef __ANDROID__
            l = psp_relief_default(true, false);
#else
            vkgl::DeviceInfo d; const bool vk = vkgl::device_info(&d);
            if (!vk && vkgl::active()) return 0;   // asked before the device is up
            l = psp_relief_default(false, vk && d.discrete);
#endif
        }
        v.store(l); std::fprintf(stderr, "[LIVE] %s level %d\n", name, l); return l;
    }
    void set(int l) { v.store(std::clamp(l, 0, 3)); }
};
Level g_marks{"PSPRECOMP_MARKS", "marks"}, g_water{"PSPRECOMP_WATER", "water"}, g_air{"PSPRECOMP_AIR", "air"};

// ---- shaders ----
const char* const k_lib = R"GLSL(
uniform mat4 u_proj;
uniform mat4 u_view;
uniform vec4 u_c;      // middle, strength
uniform vec4 u_n;      // the surface's normal, seed
uniform vec4 u_tint;
uniform float u_age;   // seconds
float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }
vec2 corner(int k) { return vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0); }
)GLSL";
// how far behind this fragment the scene lies (world units); without the depth copy: far
const char* const k_gap = R"GLSL(
uniform sampler2D u_depth;
uniform vec4 u_dz;     // depth range, 1 = there is a depth copy
uniform vec4 u_pz;     // the projection's z and w rows
float eye_z(float d) { float n = (d - u_dz.x) / (u_dz.y - u_dz.x) * 2.0 - 1.0; return (u_pz.y - n * u_pz.w) / (n * u_pz.z - u_pz.x); }
float gap() { return u_dz.z < 0.5 ? 100.0 : abs(eye_z(texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r)) - abs(eye_z(gl_FragCoord.z)); }
)GLSL";
const char* const k_noise = R"GLSL(
float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y); }
)GLSL";
// dust: rolls outwards along the surface and thins out; every third puff hangs on as a haze
const char* const k_dust_vs = R"GLSL(
out vec3 v_q;          // corner, number
out vec4 v_col;
void main() {
    float i = float(gl_VertexID / 6); vec2 q = corner(gl_VertexID % 6);
    vec3 n = normalize(u_n.xyz), t, b; frame(n, t, b);
    float a = 6.2831853 * h1(i, 1.0), haze = step(0.67, h1(i, 7.0)), life = mix(1.0 + 0.8 * h1(i, 2.0), 2.4 + 1.2 * h1(i, 2.0), haze);
    float g = 1.0 - exp(-3.0 * u_age), x = clamp(u_age / life, 0.0, 1.0); vec3 d = t * cos(a) + b * sin(a);
    vec3 p = u_c.xyz + d * (0.4 + (0.7 + 2.3 * h1(i, 3.0)) * g) + n * (0.15 + 0.8 * h1(i, 4.0) * g) + vec3(0.0, 0.22 * u_age, 0.0);
    float size = (0.35 + 0.95 * g + 0.25 * haze * u_age) * (0.7 + 0.6 * h1(i, 5.0));
    v_col = vec4(u_tint.rgb * (0.8 + 0.3 * h1(i, 6.0)), u_c.w * mix(0.20, 0.10, haze) * pow(1.0 - x, 1.4) * smoothstep(0.02, 0.10, u_age));
    vec4 v = u_view * vec4(p, 1.0); v_col.a *= clamp((abs(v.z) - 1.0) / 2.0, 0.0, 1.0);   // none in front of the lens
    if (v_col.a < 0.002) size = 0.0;
    v.xy += q * size; v_q = vec3(q, i); gl_Position = u_proj * v;
}
)GLSL";
const char* const k_dust_fs = R"GLSL(
in vec3 v_q;
in vec4 v_col;
layout(location = 0) out vec4 o_c;
void main() {
    vec2 s = v_q.xy * 1.6 + v_q.z * 7.3; float f = noise(s) * 0.62 + noise(s * 2.3) * 0.38;
    float a = v_col.a * (1.0 - smoothstep(0.2, 1.0, length(v_q.xy) + 0.55 * (f - 0.5))) * clamp(gap() * 2.0, 0.0, 1.0);
    o_c = vec4(v_col.rgb * (0.75 + 0.5 * f), 1.0) * a;
}
)GLSL";
// a ring on the water: a flat square; u_n.x: its half width
const char* const k_ring_vs = R"GLSL(
out vec3 v_p;
void main() {
    vec2 q = corner(gl_VertexID % 6) * u_n.x; v_p = u_c.xyz + vec3(q.x, 0.0, q.y);
    vec4 v = u_view * vec4(v_p, 1.0); v.xyz *= 0.997; gl_Position = u_proj * v;   // a little nearer than the water it lies on
}
)GLSL";
// waves running outwards, the long ones ahead: their slope, lit from one side and darker towards the eye; foam behind the front of a hit
const char* const k_ring_fs = R"GLSL(
in vec3 v_p;
uniform vec4 u_c;      // middle, strength
uniform vec4 u_n;      // half width, foam, uneven, seed
uniform vec4 u_tint;   // the eye
uniform float u_age;
layout(location = 0) out vec4 o_c;
void main() {
    vec2 q = v_p.xz - u_c.xz; float r = length(q), size = u_n.x; vec2 d = q / max(r, 0.01);
    if (r > size) discard;
    float wob = u_n.z > 0.0 ? (noise(d * 2.7 + u_n.w) - 0.5) * u_n.z : 0.0;
    float R = size * 0.88 * (1.0 - exp(-1.5 * u_age)) * (1.0 + 0.12 * wob), w = 0.14 + 0.15 * u_age, x = (r - R) / w;
    float env = exp(-x * x * (x > 0.0 ? 1.6 : 0.16)), px = fwidth(r) / w;
    float s = cos(x * (2.4 - 0.12 * min(x, 0.0))) * env * smoothstep(0.02, 0.25, r) * (1.0 - smoothstep(size * 0.8, size, r)) * (1.0 - smoothstep(0.6, 2.0, px));
    vec2 e = normalize(u_tint.xyz - v_p).xz;
    float lit = s * (0.45 + 0.35 * dot(d, vec2(0.6, 0.8)) - 0.45 * dot(d, e)), up = clamp(lit, 0.0, 1.0), dn = clamp(-lit, 0.0, 1.0) * 0.8;
    vec3 c = vec3(0.80, 0.92, 1.0) * up + vec3(0.02, 0.05, 0.09) * dn; float a = max(up, dn);
    if (u_n.y > 0.0) {
        float f = noise(v_p.xz * 5.0 + u_n.w) * 0.6 + noise(v_p.xz * 13.0 - u_n.w) * 0.4, band = smoothstep(-5.0, -0.5, x) * (1.0 - smoothstep(0.0, 1.2, x));
        f = smoothstep(0.42 + 0.35 * u_age, 0.75 + 0.35 * u_age, f) * band * u_n.y; c = mix(c, vec3(0.90, 0.96, 1.0), f); a = max(a, f);
    }
    o_c = vec4(c, a) * u_c.w;
}
)GLSL";
// drops: a crown thrown up around the hit, round, a little drawn out along their way
const char* const k_drop_vs = R"GLSL(
out vec3 v_q;
out vec4 v_col;
void main() {
    float i = float(gl_VertexID / 6); vec2 q = corner(gl_VertexID % 6);
    float a = 6.2831853 * h1(i, 1.0), k = 0.45 + 0.55 * u_c.w, big = h1(i, 5.0); vec3 d = vec3(cos(a), 0.0, sin(a));
    vec3 v0 = (vec3(0.0, 1.4 + 3.4 * h1(i, 3.0), 0.0) + d * (0.6 + 1.5 * h1(i, 4.0))) * k, p = u_c.xyz + d * 0.25 * u_c.w + v0 * u_age + vec3(0.0, -5.5 * u_age * u_age, 0.0);
    vec3 v = (u_view * vec4(p, 1.0)).xyz, go = mat3(u_view) * (v0 + vec3(0.0, -11.0 * u_age, 0.0));
    float size = 0.016 + 0.030 * big * big, dist = abs(v.z), least = 0.0016 * dist, see = min(size / least, 1.0); size = max(size, least);   // never thinner than a pixel
    v_col = vec4(vec3(0.80, 0.90, 0.98) * (0.75 + 0.35 * h1(i, 6.0)), 0.75 * see * smoothstep(0.6, 1.6, dist) * smoothstep(0.0, 0.04, u_age));
    if (p.y < u_c.y) size = 0.0;
    float len = length(go.xy); vec2 t = len > 0.01 ? go.xy / len : vec2(1.0, 0.0); q.x *= 1.0 + min(0.12 * len, 0.6); q *= size;
    v.xy += vec2(q.x * t.x - q.y * t.y, q.x * t.y + q.y * t.x); v_q = vec3(corner(gl_VertexID % 6), i); gl_Position = u_proj * vec4(v, 1.0);
}
)GLSL";
const char* const k_drop_fs = R"GLSL(
in vec3 v_q;
in vec4 v_col;
layout(location = 0) out vec4 o_c;
void main() { float r = length(v_q.xy); o_c = vec4(v_col.rgb * (1.15 - 0.35 * r), 1.0) * v_col.a * (1.0 - smoothstep(0.25, 1.0, r)); }
)GLSL";
// the fine spray between them; drawn with the dust's shader
const char* const k_mist_vs = R"GLSL(
out vec3 v_q;
out vec4 v_col;
void main() {
    float i = float(gl_VertexID / 6), a = 6.2831853 * h1(i, 1.0), x = clamp(u_age / (0.4 + 0.45 * h1(i, 2.0)), 0.0, 1.0), k = u_c.w; vec2 q = corner(gl_VertexID % 6);
    float size = (0.2 + 0.45 * x) * (0.5 + 0.5 * k); if (x >= 1.0) size = 0.0;
    vec3 p = u_c.xyz + vec3(cos(a), 0.0, sin(a)) * (0.2 + 1.3 * h1(i, 3.0) * x) * k + vec3(0.0, size * 0.7 + 0.8 * h1(i, 4.0) * x * (1.6 - x) * k, 0.0);
    vec4 v = u_view * vec4(p, 1.0); v_col = vec4(0.82, 0.90, 0.96, 0.22 * (1.0 - x) * smoothstep(0.0, 0.05, u_age) * clamp((abs(v.z) - 1.0) / 2.0, 0.0, 1.0));
    v.xy += q * size; v_q = vec3(q, i); gl_Position = u_proj * v;
}
)GLSL";
// ---- in the air (LiveAir) ----
// the stage's own wind (psp_wind.h): how far the gust at a place has pushed something light, metres per m/s of wind
const char* const k_wind = PSP_WIND_GLSL "float gust(vec3 p, float t) { return 0.8 * (wind_gust(p.x, p.z, t) - 0.35); }\n";
const char* const k_air_vs = R"GLSL(
uniform vec4 u_b;      // the other colour, glow
uniform vec4 u_move;   // way, sway
uniform vec4 u_size;   // from, to, flicker, its rate
uniform vec4 u_band;   // from, to, wind, alpha
uniform vec4 u_who[4];
uniform vec4 u_from;
uniform int u_shape;
out vec3 v_q;
out vec4 v_col;
void main() {
    int bead = u_shape == 9 ? gl_VertexID / 6 % 8 : 0; float i = float(u_shape == 9 ? gl_VertexID / 48 : gl_VertexID / 6), k = float(bead); vec2 q = corner(gl_VertexID % 6);
    float s = 0.6 + 0.8 * h1(i, 4.0), w0 = 40.0 * h1(i, 5.0), t = u_age - k * 0.09, w = t * s + w0; vec3 L = u_n.xyz;
    vec3 way = u_move.xyz * s, at = vec3(h1(i, 1.0), h1(i, 2.0), h1(i, 3.0)) * L + way * t + u_move.w * vec3(sin(w * 1.1), 0.6 * sin(w * 0.73 + 1.0), cos(w * 0.8));
    way += u_move.w * s * vec3(1.1 * cos(w * 1.1), 0.44 * cos(w * 0.73 + 1.0), -0.8 * sin(w * 0.8));
    vec3 carried = vec3(WIND.x, 0.0, WIND.y) * u_band.z * s; at += carried * t; way += carried;
    vec3 r = mod(at - u_c.xyz, L) - 0.5 * L, p = u_c.xyz + r; p += carried * gust(p, t);
    vec3 v = (u_view * vec4(p, 1.0)).xyz; float dist = length(v);
    float a = u_band.w * (1.0 - smoothstep(0.36, 0.5, max(max(abs(r.x) / L.x, abs(r.y) / L.y), abs(r.z) / L.z))) * smoothstep(1.8, 4.5, dist);   // none in front of the lens
    if (u_band.y > u_band.x) a *= smoothstep(u_band.x, u_band.x + 0.3, p.y) * (1.0 - smoothstep(mix(u_band.x, u_band.y, 0.4), u_band.y, p.y));
    for (int j = 0; j < 4; j++) if (u_who[j].w > 0.0) {   // and little in front of a fighter
        vec3 d = u_who[j].xyz - u_from.xyz; float along = clamp(dot(p - u_from.xyz, d) / dot(d, d), 0.0, 1.0); a *= mix(1.0, 0.25 + 0.75 * smoothstep(0.5, 1.5, length(p - u_from.xyz - along * d)), along < 1.0 ? 1.0 : 0.0);
    }
    a *= mix(1.0, pow(0.5 + 0.5 * sin(w * u_size.w), 1.0 + 14.0 * u_size.z) * (1.0 + u_size.z), min(1.0, u_size.z * 2.0));
    float size = mix(u_size.x, u_size.y, h1(i, 7.0) * h1(i, 7.0)), least = 0.0016 * dist; if (size < least) { a *= size / least; size = least; }
    vec3 col = mix(u_tint.rgb, u_b.rgb, h1(i, 8.0)); vec2 turn = vec2(1.0, 0.0);
    if (u_shape == 3 || u_shape == 4 || u_shape == 10) {   // drawn out along its way
        vec3 go = mat3(u_view) * way; float len = length(go.xy), far = clamp(len / max(length(go), 0.001), 0.4, 1.0); if (len > 0.001) turn = go.xy / len;
        q.x *= (u_shape == 3 ? 4.0 : u_shape == 4 ? 2.4 : 7.0) * far;
    } else if (u_shape >= 5 && u_shape <= 8) {             // turns and tumbles
        float r2 = w * (u_shape == 8 ? 0.6 : 1.9), flip = cos(w * 2.7); turn = vec2(cos(r2), sin(r2)); if (u_shape != 8) { q.y *= 0.2 + 0.8 * abs(flip); col *= 0.80 + 0.20 * flip; }
    } else if (u_shape == 9) { size *= 1.0 - 0.09 * k; a *= bead == 0 ? 1.0 : 0.34 * (1.0 - k / 8.0); }
    if (a < 0.003) size = 0.0;
    q *= size; v.xy += vec2(q.x * turn.x - q.y * turn.y, q.x * turn.y + q.y * turn.x);
    v_q = vec3(corner(gl_VertexID % 6), i + 0.5); v_col = vec4(col, a); gl_Position = u_proj * vec4(v, 1.0);
}
)GLSL";
const char* const k_air_fs = R"GLSL(
in vec3 v_q;
in vec4 v_col;
uniform vec4 u_b;
uniform int u_shape;
layout(location = 0) out vec4 o_c;
void main() {
    vec2 q = v_q.xy; float r = length(q), i = floor(v_q.z), m; vec3 c = v_col.rgb;
    if (u_shape == 0) m = 1.0 - smoothstep(0.1, 1.0, r);
    else if (u_shape == 1 || u_shape == 9) { m = exp(-r * r * 9.0) + 0.22 * max(1.0 - r, 0.0); c = mix(c, vec3(1.0), 0.6 * exp(-r * r * 40.0)); }
    else if (u_shape == 2) m = (exp(-r * r * 40.0) + 0.7 * exp(-abs(q.y) * 22.0) * max(1.0 - abs(q.x), 0.0) + 0.7 * exp(-abs(q.x) * 22.0) * max(1.0 - abs(q.y), 0.0)) * max(1.0 - r, 0.0);
    else if (u_shape == 3) { float y = q.y - 0.5 * sin(q.x * 2.4 + i * 2.3) * (0.4 + 0.6 * q.x * 0.5 + 0.3), e = 1.0 - q.x * q.x; m = (0.75 * exp(-y * y * 40.0) + 0.35 * exp(-y * y * 9.0)) * e * (1.0 - smoothstep(0.8, 1.0, abs(q.y))); }
    else if (u_shape == 4) { vec2 s = q * vec2(1.9, 1.1) + i * 7.3; float f = noise(s) * 0.6 + noise(s * 2.4) * 0.4; m = (1.0 - smoothstep(0.1, 1.0, r + 0.7 * (f - 0.5))) * (0.5 + f); }
    else if (u_shape == 5) {   // pointed at both ends, a darker rib
        float wide = 0.44 * pow(max(1.0 - q.x * q.x, 0.0), 0.75) * (1.0 - 0.25 * q.x), aa = fwidth(q.y) + 0.02; m = 1.0 - smoothstep(wide - aa, wide + aa, abs(q.y)); c *= 0.78 + 0.22 * smoothstep(0.02, 0.10, abs(q.y)) - 0.15 * q.y;
    } else if (u_shape == 6) { // round, narrow at the stalk, a notch at the tip
        float x = q.x * 0.5 + 0.5, wide = 0.62 * sqrt(max(x, 0.0)) * sqrt(max(1.0 - pow(x, 5.0), 0.0)), aa = fwidth(q.y) + 0.02; m = (1.0 - smoothstep(wide - aa, wide + aa, abs(q.y))) * smoothstep(0.0, 0.12, (0.86 - q.x) + abs(q.y) * 0.6); c *= 0.82 + 0.18 * x;
    } else if (u_shape == 7) { vec2 e = fwidth(q) + 0.02, b = 1.0 - smoothstep(vec2(0.9, 0.55) - e, vec2(0.9, 0.55) + e, abs(q)); m = b.x * b.y; }
    else if (u_shape == 8) {   // a seed on its stalk under a tuft
        float tuft = max(1.0 - length(q - vec2(0.35, 0.0)) / 0.62, 0.0), an = atan(q.y, q.x + 0.25); m = 0.55 * tuft * (0.55 + 0.45 * cos(an * 16.0)) + 0.8 * exp(-abs(q.y) * 26.0) * step(-0.8, q.x) * step(q.x, 0.2) + exp(-dot(q - vec2(-0.75, 0.0), q - vec2(-0.75, 0.0)) * 160.0);
    } else m = exp(-q.y * q.y * 14.0) * max(1.0 - abs(q.x), 0.0);
    float a = clamp(m, 0.0, 1.0) * v_col.a; o_c = vec4(c * a, a * (1.0 - u_b.w));
}
)GLSL";
const char* const k_copy_vs = R"GLSL(
out vec2 v_uv;
void main() { v_uv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); gl_Position = vec4(v_uv * 2.0 - 1.0, 0.0, 1.0); }
)GLSL";
const char* const k_copy_fs = R"GLSL(
in vec2 v_uv;
uniform sampler2D u_src;
layout(location = 0) out vec4 o_c;
void main() { o_c = texture(u_src, v_uv); }
)GLSL";

GLuint link(const char* what, const std::vector<const char*>& vs, const std::vector<const char*>& fs) {
    char log[1024] = ""; const GLuint id = glCreateProgram(); GLuint made[2];
    for (int i = 0; i < 2; i++) {
        auto src = i ? fs : vs; std::string eyes;   // in VR the last part, with main, is for both eyes
        if (!i && std::strstr(src.back(), "u_eye_clip") == nullptr && what != std::string_view("copy")) { eyes = ge_shader_eyes_src(src.back()); src.back() = eyes.c_str(); }
        const GLuint sh = made[i] = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(sh, GLsizei(src.size()), src.data(), nullptr); glCompileShader(sh); glAttachShader(id, sh);
        GLint good = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &good);
        if (!good) { glGetShaderInfoLog(sh, sizeof log, nullptr, log); std::fprintf(stderr, "[LIVE] %s does not build:\n%s\n", what, log); }
    }
    glLinkProgram(id); GLint good = 0; glGetProgramiv(id, GL_LINK_STATUS, &good); for (GLuint sh : made) glDeleteShader(sh);
    if (good) return id;
    glGetProgramInfoLog(id, sizeof log, nullptr, log); std::fprintf(stderr, "[LIVE] %s does not link:\n%s\n", what, log); glDeleteProgram(id); return 0;
}
bool g_copy = false;   // there is a copy of this picture's depth, as it was before the fighters
// a program of ours, built when it is first needed
struct Prog {
    const char* what; std::vector<const char*> vs, fs; GLuint id = 0; bool tried = false; GLint proj, view, c, n, tint, age, depth, dz, pz;
    Prog(const char* w, std::vector<const char*> v, std::vector<const char*> f) : what(w), vs(std::move(v)), fs(std::move(f)) {}
    bool use(const ScreenFxScene& sc) {
        if (!tried) {
            tried = true; vs.insert(vs.begin(), PSP_GLSL_VERSION); fs.insert(fs.begin(), PSP_GLSL_VERSION); id = link(what, vs, fs);
            const auto u = [&](const char* s) { return id ? glGetUniformLocation(id, s) : -1; };
            proj = u("u_proj"); view = u("u_view"); c = u("u_c"); n = u("u_n"); tint = u("u_tint"); age = u("u_age"); depth = u("u_depth"); dz = u("u_dz"); pz = u("u_pz");
        }
        if (!id) return false;
        const float* w = sc.view; const float v[16] = {w[0], w[1], w[2], 0, w[3], w[4], w[5], 0, w[6], w[7], w[8], 0, w[9], w[10], w[11], 1};
        glUseProgram(id); glUniformMatrix4fv(proj, 1, GL_FALSE, sc.proj); glUniformMatrix4fv(view, 1, GL_FALSE, v); ge_shader_eyes_to(id); gap(depth, dz, pz, sc);
        GeXform3D was{}; const float none[12] = {}; was.world = none; was.view = sc.was_view; was.proj = sc.was_proj;
        ge_shader_set_xform_prev(sc.was_view ? &was : nullptr); ge_shader_set_late(sc.late >= 0, std::max(sc.late, 0)); return true;
    }
    static void gap(GLint depth, GLint dz, GLint pz, const ScreenFxScene& sc) {
        if (depth >= 0) glUniform1i(depth, 1);
        if (dz >= 0) glUniform4f(dz, sc.near_z, sc.far_z, g_copy ? 1.0f : 0.0f, 0.0f);
        if (pz >= 0) glUniform4f(pz, sc.proj[10], sc.proj[14], sc.proj[11], sc.proj[15]);
        const float* w = sc.was_proj; const float was[4] = {w ? w[10] : 0, w ? w[14] : 0, w ? w[11] : 0, w ? w[15] : 0}; vkgl::take_prev_uniform(pz, w ? was : nullptr, 4);
    }
    void draw(const float* at, float strength, const float* up, float seed, const float* rgb, float t, int quads, float t_was, const float* at_was = nullptr) const {   // _was: on the picture before
        glUniform4f(c, at[0], at[1], at[2], strength); glUniform4f(n, up[0], up[1], up[2], seed); glUniform1f(age, t);
        vkgl::take_prev_uniform(age, &t_was, 1); vkgl::take_prev_uniform(c, at_was, 3);
        if (tint >= 0) glUniform4f(tint, rgb[0], rgb[1], rgb[2], 1.0f);
        glDrawArrays(GL_TRIANGLES, 0, quads * 6);
    }
};
Prog g_dust("dust", {k_lib, k_dust_vs}, {k_gap, k_noise, k_dust_fs}), g_ring("rings", {k_lib, k_ring_vs}, {k_noise, k_ring_fs}), g_drop("drops", {k_lib, k_drop_vs}, {k_drop_fs}), g_mist("mist", {k_lib, k_mist_vs}, {k_gap, k_noise, k_dust_fs});

// ---- the picture's own clock and depth ----
double g_now = 0, g_before = 0; bool g_open = false, g_drawn = false;   // of this picture: its marks can come; ours are drawn
void tick() {   // stands still with a long stall
    g_before = g_now; g_now = psp_wind_now(); if (g_now - g_before > 0.2) g_before = g_now;   // even steps: moved by the time as measured, what floats trembles
}
GLuint g_vao = 0, g_dtex = 0, g_dfbo = 0; int g_dw = 0, g_dh = 0;
void depth_copy(GLuint fbo, int w, int h) {
    if (g_dw != w || g_dh != h) {
        if (!g_dfbo) glGenFramebuffers(1, &g_dfbo);
        if (g_dtex) glDeleteTextures(1, &g_dtex);
        glGenTextures(1, &g_dtex); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_dtex); glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
        for (GLenum e : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, e, GL_NEAREST);
        for (GLenum e : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, e, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, g_dfbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, g_dtex, 0); g_dw = w; g_dh = h;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_dfbo); glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_dtex); glActiveTexture(GL_TEXTURE0);
}
float age_was(double born) { return float(std::max(g_before - born, 0.0)); }
void begin(GLuint fbo, int w, int h, const ScreenFxScene& sc) {   // behind what stands in front of it, blended, no depth written; the alpha is the game's stencil
    if (!g_vao) glGenVertexArrays(1, &g_vao);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); glDepthRange(sc.near_z, sc.far_z); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST); glDepthFunc(sc.near_z > sc.far_z ? GL_GEQUAL : GL_LEQUAL); glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glActiveTexture(GL_TEXTURE0); glBindSampler(0, 0); glBindVertexArray(g_vao);
}
void end() { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthMask(GL_TRUE); glDisable(GL_BLEND); }

// ---- marks: the game's own broken floors and walls, kept ----
struct MarksLevel { int puffs = 0; bool depth = false; };
constexpr MarksLevel k_marks[4] = {{}, {14, false}, {28, false}, {48, true}};
struct Kept {   // a piece as it stood when it became ours
    GeState state; GeXform3D x; float world[12], from[12]; std::vector<GeGpuVertex> v; int n; GLenum mode, cull; bool dbl; uint64_t tex; unsigned since; GLuint vbo = 0, vao = 0;   // from: its own camera's view, the picture's camera taken out; n: of the game's draw; since: the picture in which the game still drew it
    ~Kept() { if (vao) glDeleteVertexArrays(1, &vao); if (vbo) glDeleteBuffers(1, &vbo); }
};
struct Copy { GLuint tex = 0, src = 0; bool clamp_u = false, clamp_v = false; unsigned seen = 0; };
livefx::Cracks g_cracks; std::unordered_map<uint32_t, std::unique_ptr<Kept>> g_kept; std::unordered_map<uint64_t, Copy> g_copies; unsigned g_pic = 0;
std::unordered_set<uint64_t> g_mark_tex;
float g_cam[12], g_cam_inv[12];   // the picture's camera

void mul43(const float* a, const float* b, float* o) { for (int c = 0; c < 4; c++) for (int r = 0; r < 3; r++) o[c * 3 + r] = a[r] * b[c * 3] + a[3 + r] * b[c * 3 + 1] + a[6 + r] * b[c * 3 + 2] + (c == 3 ? a[9 + r] : 0.0f); }
bool inv43(const float* m, float* o) {   // for real: a camera between two of the game's is no pure rotation
    const float c0 = m[4] * m[8] - m[7] * m[5], c1 = m[7] * m[2] - m[1] * m[8], c2 = m[1] * m[5] - m[4] * m[2], det = m[0] * c0 + m[3] * c1 + m[6] * c2; if (std::fabs(det) < 1e-9f) return false;
    const float k = 1.0f / det;
    o[0] = c0 * k; o[1] = c1 * k; o[2] = c2 * k; o[3] = (m[6] * m[5] - m[3] * m[8]) * k; o[4] = (m[0] * m[8] - m[6] * m[2]) * k; o[5] = (m[3] * m[2] - m[0] * m[5]) * k;
    o[6] = (m[3] * m[7] - m[6] * m[4]) * k; o[7] = (m[6] * m[1] - m[0] * m[7]) * k; o[8] = (m[0] * m[4] - m[3] * m[1]) * k;
    for (int r = 0; r < 3; r++) o[9 + r] = -(o[r] * m[9] + o[3 + r] * m[10] + o[6 + r] * m[11]);
    return true;
}
livefx::Place place_of(const LiveDraw& d, float* from) { mul43(g_cam_inv, d.x.view, from); livefx::Place p; mul43(from, d.x.world, p.data()); return p; }

struct MarkProg { GLuint id = 0; bool tried = false; ShaderUniforms u{}; GLint fade = -1, depth = -1, dz = -1, pz = -1; } g_mark_prog;
const MarkProg& mark_program() {   // the game's shader, times a fade; nothing where the floor it lay on is gone
    MarkProg& p = g_mark_prog; if (p.tried) return p;
    p.tried = true; std::string fs = ge_shader_fragment_body(); const std::string at = "frag_color = clamp(color, 0.0, 1.0);", decl = "uniform bool u_alpha_double;";
    const size_t a = fs.find(at), b = fs.find(decl); if (a == std::string::npos || b == std::string::npos) { std::fprintf(stderr, "[LIVE] the uber-shader changed: no marks\n"); return p; }
    fs.replace(a, at.size(), "frag_color = clamp(color, 0.0, 1.0); if (u_dz.z > 0.5 && gap() > 0.8) discard; frag_color.a *= u_fade;"); fs.insert(b, std::string("uniform float u_fade;\n") + k_gap);
    p.id = link("marks", {ge_shader_vertex_version(), ge_shader_vertex_body()}, {ge_shader_vertex_version(), fs.c_str()}); if (!p.id) return p;
    ge_shader_query_locations(p.id, &p.u); const auto u = [&](const char* s) { return glGetUniformLocation(p.id, s); }; p.fade = u("u_fade"); p.depth = u("u_depth"); p.dz = u("u_dz"); p.pz = u("u_pz");
    return p;
}
// Our own copy of a mark's texture: the game's may be gone or something else once its effect is over.
void copy_textures(int size) {
    static GLuint prog = 0, fbo = 0; static bool tried = false;
    for (auto it = g_copies.begin(); it != g_copies.end();) {
        Copy& c = it->second;
        if (!c.tex && g_pic - c.seen <= 1 && c.src) {
            if (!tried) { tried = true; prog = link("copy", {PSP_GLSL_VERSION, k_copy_vs}, {PSP_GLSL_VERSION, k_copy_fs}); glGenFramebuffers(1, &fbo); }
            if (!prog) return;
            glGenTextures(1, &c.tex); glActiveTexture(GL_TEXTURE0); glBindSampler(0, 0); glBindTexture(GL_TEXTURE_2D, c.tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, c.clamp_u ? GL_CLAMP_TO_EDGE : GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, c.clamp_v ? GL_CLAMP_TO_EDGE : GL_REPEAT);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c.tex, 0);
            glViewport(0, 0, size, size); glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glBindVertexArray(g_vao); glUseProgram(prog); glUniform1i(glGetUniformLocation(prog, "u_src"), 0); glBindTexture(GL_TEXTURE_2D, c.src); glDrawArrays(GL_TRIANGLES, 0, 3);
            glBindTexture(GL_TEXTURE_2D, c.tex); glGenerateMipmap(GL_TEXTURE_2D);
        }
        const uint64_t id = it->first; const bool used = g_pic - c.seen <= 1 || std::any_of(g_kept.begin(), g_kept.end(), [&](const auto& k) { return k.second->tex == id; });
        if (!used) { if (c.tex) glDeleteTextures(1, &c.tex); it = g_copies.erase(it); } else ++it;
    }
}
void marks_draw(const ScreenFxScene& sc) {
    const MarkProg& p = mark_program(); if (!p.id || g_kept.empty()) return;
    glUseProgram(p.id); ge_shader_eyes_to(p.id); glUniform4f(p.u.u_tex_remap, 1.0f, 1.0f, 0.0f, 0.0f); Prog::gap(p.depth, p.dz, p.pz, sc);
    if (p.u.u_color_test_enable >= 0) glUniform1i(p.u.u_color_test_enable, 0);
    if (p.u.u_alpha_override >= 0) glUniform1f(p.u.u_alpha_override, 0.0f);
    uint64_t tex = 0;
    for (const auto& q : g_cracks.pieces) {
        const float a = q.ours ? g_cracks.alpha(q) : 0.0f; const auto it = g_kept.find(q.id); if (a <= 0 || it == g_kept.end() || it->second->since == g_pic) continue;
        Kept& k = *it->second; if (k.tex != tex) { tex = k.tex; glBindTexture(GL_TEXTURE_2D, g_copies[tex].tex); }
        if (!k.vao) {
            glGenVertexArrays(1, &k.vao); glBindVertexArray(k.vao); glGenBuffers(1, &k.vbo); glBindBuffer(GL_ARRAY_BUFFER, k.vbo); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(k.v.size() * sizeof(GeGpuVertex)), k.v.data(), GL_STATIC_DRAW);
            const auto at = [](GLuint loc, GLint n, GLenum type, GLboolean unit, size_t o) { glVertexAttribPointer(loc, n, type, unit, sizeof(GeGpuVertex), reinterpret_cast<const void*>(o)); glEnableVertexAttribArray(loc); };
            at(0, 3, GL_FLOAT, GL_FALSE, offsetof(GeGpuVertex, pos)); at(3, 3, GL_FLOAT, GL_FALSE, offsetof(GeGpuVertex, normal)); at(1, 2, GL_FLOAT, GL_FALSE, offsetof(GeGpuVertex, uv)); at(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(GeGpuVertex, color));
        } else glBindVertexArray(k.vao);
        float view[12]; mul43(sc.view, k.from, view); k.x.world = k.world; k.x.view = view; k.x.proj = sc.proj;   // the light stays where it was for the piece
        ge_shader_upload_to(p.u, k.state, &k.x, k.dbl); glUniform1f(p.fade, a);
        GeXform3D was = k.x; float view_was[12]; if (sc.was_view) { mul43(sc.was_view, k.from, view_was); was.view = view_was; was.proj = sc.was_proj; }
        ge_shader_set_xform_prev(sc.was_view ? &was : nullptr); ge_shader_set_late(sc.late >= 0, std::max(sc.late, 0));
        glBlendFunc(GL_SRC_ALPHA, k.state.blend_mode >> 4 == 0xA ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA); glDepthMask(!k.state.depth_write_disable && a >= 1 ? GL_TRUE : GL_FALSE);
        if (k.cull) { glEnable(GL_CULL_FACE); glCullFace(k.cull); } else glDisable(GL_CULL_FACE);
        glDrawArrays(k.mode, 0, GLsizei(k.v.size()));
    }
    glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBindVertexArray(g_vao);
}
// Where the game draws its own: after the stage, before the fighters.
void marks_scene(GLuint fbo, int w, int h, const ScreenFxScene& sc, bool draw) {
    const int level = psp_marks_level(); const MarksLevel& l = k_marks[level]; g_copy = false;
    for (auto it = g_kept.begin(); it != g_kept.end();) { const uint32_t id = it->first; if (std::none_of(g_cracks.pieces.begin(), g_cracks.pieces.end(), [&](const auto& p) { return p.id == id && p.ours; })) it = g_kept.erase(it); else ++it; }
    copy_textures(level >= 3 ? 1024 : 512);
    if (!draw || (g_kept.empty() && g_cracks.bursts.empty())) return;
    if (l.depth && psp_vr::mode() == psp_vr::Mode::Off) { depth_copy(fbo, w, h); g_copy = true; }
    if (g_kept.empty()) return;
    begin(fbo, w, h, sc); marks_draw(sc); end();
}
void dust(GLuint fbo, int w, int h, const ScreenFxScene& sc) {   // over the finished scene
    if (g_cracks.bursts.empty()) return;
    begin(fbo, w, h, sc); if (g_copy) { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_dtex); glActiveTexture(GL_TEXTURE0); }
    if (g_dust.use(sc)) for (const auto& b : g_cracks.bursts) {
        const float up[3] = {0, 1, 0}, *n = std::hypot(b.n[0], b.n[1], b.n[2]) > 1e-4f ? b.n : up;
        float rgb[3]; for (int k = 0; k < 3; k++) rgb[k] = 0.12f + 0.55f * float(b.rgb >> (8 * k) & 255) / 255.0f;   // the ground's colour, paler
        g_dust.draw(b.mid, 1.0f, n, float(b.id % 50), rgb, float(g_now - b.t), k_marks[psp_marks_level()].puffs, age_was(b.t));
    }
    end();
}

// ---- water ----
struct WaterLevel { int rings; bool idle; float uneven; int drops, mist; };   // drops, mist: of the hardest hit
constexpr WaterLevel k_water[4] = {{}, {12, false, 0, 14, 0}, {24, true, 1, 40, 6}, {40, true, 1, 90, 16}};
livefx::Rings g_rings; LiveStage g_stage; LiveFighter g_who[8]; int g_n_who = 0;
int (*g_fighters)(LiveFighter*, int) = nullptr; LiveStage (*g_stage_of)() = nullptr;
void eye_of(const float* v, float* e) { for (int k = 0; k < 3; k++) e[k] = -(v[3 * k] * v[9] + v[3 * k + 1] * v[10] + v[3 * k + 2] * v[11]); }
void rings(GLuint fbo, int w, int h, const ScreenFxScene& sc) {
    const WaterLevel& l = k_water[psp_water_level()]; if (g_rings.rings.empty()) return;
    begin(fbo, w, h, sc); float eye[3]; eye_of(sc.view, eye);
    if (g_ring.use(sc)) for (const auto& r : g_rings.rings) {
        const float t = float(g_now - r.t), at[3] = {r.x, g_stage.water_y, r.z}, n[3] = {r.size, r.hit && l.uneven > 0 ? 0.8f * r.strength : 0.0f, l.uneven};
        g_ring.draw(at, std::min(1.0f, 0.35f + r.strength) * std::pow(std::max(0.0f, 1.0f - t / float(livefx::Rings::k_life)), 1.3f), n, float(r.id % 50), eye, t, 1, age_was(r.t));
    }
    end();
}
void splashes(GLuint fbo, int w, int h, const ScreenFxScene& sc) {   // over the finished scene
    const WaterLevel& l = k_water[psp_water_level()]; const auto wet = [](const livefx::Rings::Ring& r) { return r.strength > 0.3f && g_now - r.t < 1.0; };
    if (std::none_of(g_rings.rings.begin(), g_rings.rings.end(), wet)) return;
    begin(fbo, w, h, sc); const float up[3] = {0, 1, 0};
    for (Prog* p : {&g_mist, &g_drop}) if (const int most = p == &g_drop ? l.drops : l.mist; most && p->use(sc)) for (const auto& r : g_rings.rings) if (wet(r)) {
        const float at[3] = {r.x, g_stage.water_y, r.z}, k = r.strength / 1.5f; p->draw(at, r.strength, up, float(r.id % 50), up, float(g_now - r.t), std::max(3, int(float(most) * k * (p == &g_drop ? k : 1.0f))), age_was(r.t));
    }
    end();
}

// ---- in the air ----
constexpr float k_air[4] = {0, 0.35f, 0.65f, 1};   // of a layer's count
struct AirProg { Prog p{"air", {k_lib, k_wind, k_air_vs}, {k_noise, k_air_fs}}; GLint b = -1, move = -1, size = -1, band = -1, who = -1, eye = -1, shape = -1; } g_air_prog;
double air_clock(double now, double stop) {   // with stops: every 4 + stop seconds it starts and comes to rest softly
    if (stop <= 0) return std::fmod(now, 28 * PSP_WIND_WRAP);   // whole turns of the wind
    const double all = 4 + stop, n = std::floor(now / all), x = std::min((now - n * all) / 4, 1.0); return std::fmod(n * 2.5 + 2.5 * x * x * (3 - 2 * x), 3600.0);
}
void air(GLuint fbo, int w, int h, const ScreenFxScene& sc) {   // over the finished scene
    if (!g_stage.n_air || !g_n_who) return;   // only in a fight
    AirProg& p = g_air_prog; const bool fresh = !p.p.tried; begin(fbo, w, h, sc); if (!p.p.use(sc)) { end(); return; }
    if (fresh) { const auto u = [&](const char* s) { return glGetUniformLocation(p.p.id, s); }; p.b = u("u_b"); p.move = u("u_move"); p.size = u("u_size"); p.band = u("u_band"); p.who = u("u_who"); p.eye = u("u_from"); p.shape = u("u_shape"); }
    float eye[3], at[3], at_was[3], who[16] = {}; const float* const V = sc.was_view;
    eye_of(sc.view, eye); for (int k = 0; k < 3; k++) at[k] = eye[k] - 10.0f * sc.view[3 * k + 2];   // the box lies in front of the camera
    if (V) { eye_of(V, at_was); for (int k = 0; k < 3; k++) at_was[k] -= 10.0f * V[3 * k + 2]; }
    for (int i = 0; i < std::min(g_n_who, 4); i++) { std::memcpy(who + 4 * i, g_who[i].hip, 12); who[4 * i + 3] = 1; }
    glUniform4fv(p.who, 4, who); glUniform4f(p.eye, eye[0], eye[1], eye[2], 0); const float box[3] = {26, 12, 26};
    for (int i = 0; i < g_stage.n_air; i++) {
        const LiveAir& l = g_stage.air[i]; const int n = std::max(1, int(float(l.count) * k_air[psp_air_level()]));
        glUniform4f(p.b, l.b[0], l.b[1], l.b[2], l.glow); glUniform4f(p.move, l.move[0], l.move[1], l.move[2], l.sway); glUniform4f(p.size, l.size[0], l.size[1], l.flicker, l.rate);
        glUniform4f(p.band, l.band[0], l.band[1], l.wind, l.alpha); glUniform1i(p.shape, int(l.shape));
        const float t = float(air_clock(g_now, l.stop)), t0 = float(air_clock(g_before, l.stop));
        p.p.draw(at, 1, box, float(i * 7 + 3), l.a, t, l.shape == LiveAir::Light ? n * 8 : n, t0 <= t ? t0 : t, V ? at_was : nullptr);
    }
    end();
}
// PSPRECOMP_LIVE_FLIP=<s>: all of it off for s seconds, on for s, with the GPU time of each: what it costs. Only the clock and the drawing care.
bool flipped_off() {
    static const int flip = [] { const char* e = ENV_HOT("PSPRECOMP_LIVE_FLIP"); return e ? std::max(std::atoi(e), 1) : 0; }(); if (!flip) return false;
    const bool on = std::time(nullptr) / flip & 1; static bool was = on;
    if (on != was) { std::fprintf(stderr, "[LIVE] %s (marks %d water %d air %d): GPU %.3f ms/frame, %zu pieces, %zu dust, %zu rings\n", was ? "on" : "off", psp_marks_level(), psp_water_level(), psp_air_level(), vkgl::take_gpu_ms(), g_kept.size(), g_cracks.bursts.size(), g_rings.rings.size()); was = on; }
    return !on;
}
}  // namespace

int psp_marks_level() { return g_marks.get(); }
void psp_marks_set_level(int level) { g_marks.set(level); }
void psp_marks_set_textures(const uint64_t* ids, int n) { g_mark_tex.insert(ids, ids + n); }

int psp_water_level() { return g_water.get(); }
void psp_water_set_level(int level) { g_water.set(level); }
int psp_air_level() { return g_air.get(); }
void psp_air_set_level(int level) { g_air.set(level); }
void psp_livefx_set_fighters(int (*fn)(LiveFighter*, int)) { g_fighters = fn; }
void psp_livefx_set_stage(LiveStage (*fn)()) { g_stage_of = fn; }

bool psp_livefx_on() { return psp_marks_level() > 0 || psp_water_level() > 0 || psp_air_level() > 0; }
void psp_livefx_forget() { g_cracks.clear(); g_kept.clear(); g_rings.clear(); }
void psp_livefx_again() { g_open = g_drawn = g_copy = false; }
void psp_livefx_next() {
    g_open = g_drawn = g_copy = false;
    if (!psp_marks_level() && !g_cracks.pieces.empty()) { g_cracks.clear(); g_kept.clear(); }
    if (!psp_water_level() && !g_rings.rings.empty()) g_rings.clear();
    if (!psp_livefx_on()) return;
    tick(); g_pic++; g_stage = g_stage_of ? g_stage_of() : LiveStage{};
    static int stage = -1; static float age = 0; if (const int s = psp_stage_id(); s != stage || livefx::new_fight(age, g_stage.age)) { stage = s; psp_livefx_forget(); } age = g_stage.age;   // (a pause or the settings menu is no reason)
    g_n_who = g_fighters ? g_fighters(g_who, 8) : 0;
    if (const int l = psp_water_level(); l && g_stage.water) {
        livefx::Walker f[8]; for (int i = 0; i < g_n_who; i++) { std::memcpy(f[i].feet, g_who[i].feet, 12); f[i].slam = g_who[i].slam; }
        g_rings.step(g_now, f, g_n_who, g_stage.water_y, k_water[l].rings, k_water[l].idle);
    }
}
void psp_marks_begin(const float* view) {
    const int l = psp_marks_level(); if (g_open || !l) return;
    std::memcpy(g_cam, view, sizeof g_cam); g_open = inv43(g_cam, g_cam_inv); if (!g_open) return;
    ge_texture_want_ids(true); g_cracks.begin(g_now, livefx::k_marks_room[l], livefx::k_stay);
    static const bool log = ENV_HOT("PSPRECOMP_LIVE_LOG") != nullptr; static double told = 0; static unsigned pics = 0; pics++;
    if (log && !g_cracks.pieces.empty() && std::fabs(g_now - told) >= 1) {
        int ours = 0, game = 0; for (const auto& p : g_cracks.pieces) { ours += p.ours; game += p.ours && p.gone < 0; }
        std::fprintf(stderr, "[LIVE] t %.1f: %zu pieces, %d ours (%d the game still draws), %u pictures\n", g_now, g_cracks.pieces.size(), ours, game, pics); told = g_now; pics = 0;
    }
}
bool psp_marks_due() { return g_open && !g_drawn; }
void psp_marks_scene(GLuint fbo, int w, int h, const ScreenFxScene& sc) {
    if (!g_vao) glGenVertexArrays(1, &g_vao);
    g_drawn = true; marks_scene(fbo, w, h, sc, !flipped_off());
}
void psp_livefx_under(GLuint fbo, int w, int h, const ScreenFxScene& sc) {
    if (psp_water_level() && !flipped_off()) rings(fbo, w, h, sc);
}
void psp_livefx_over(GLuint fbo, int w, int h, const ScreenFxScene& sc) {
    if (flipped_off()) return;
    if (g_open && psp_marks_level()) dust(fbo, w, h, sc);
    if (psp_water_level()) splashes(fbo, w, h, sc);
    if (psp_air_level()) air(fbo, w, h, sc);
}

bool psp_marks_texture(uint64_t id) { return g_mark_tex.count(id) != 0; }
bool psp_marks_wants(const GeState& s, int n) {
    const uint32_t blend = s.blend_mode & 0x7FF;   // alpha or adding, each also with alpha doubled. Depth is written while the piece is fully there
    return g_open && n >= 3 && n <= 600 && (s.vertex_type & 0xFFF) == 0x99 && s.depth_test_enable && s.alpha_blend_enable && s.texture_enable
        && (blend == 0x76 || blend == 0x32 || ((blend == 0xA6 || blend == 0xA2) && (s.blend_fix_b & 0xFFFFFF) == 0xFFFFFF));
}
bool psp_marks_any(int n) { for (const auto& k : g_kept) if (k.second->n == n) return true; return false; }
bool psp_marks_take(const LiveDraw& d) { float from[12]; return g_cracks.takes(d.look, place_of(d, from)); }
void psp_marks_note(const LiveDraw& d, int own, uint64_t tex, GLuint name, uint32_t avg) {
    if (!name) return;
    Copy& c = g_copies[tex]; c.seen = g_pic; c.src = name; c.clamp_u = d.state.tex_wrap & 1; c.clamp_v = d.state.tex_wrap >> 8 & 1;
    float from[12]; const livefx::Place p = place_of(d, from); float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, n[3] = {}, q[3][3];
    for (int i = 0; i < d.n; i++) {   // its middle and which way it faces: towards the camera
        float* w = q[i % 3]; for (int r = 0; r < 3; r++) { w[r] = p[r] * d.v[i].pos[0] + p[3 + r] * d.v[i].pos[1] + p[6 + r] * d.v[i].pos[2] + p[9 + r]; lo[r] = std::min(lo[r], w[r]); hi[r] = std::max(hi[r], w[r]); }
        if (i % 3 != 2) continue;
        float e[3], f[3]; for (int r = 0; r < 3; r++) { e[r] = q[1][r] - q[0][r]; f[r] = q[2][r] - q[0][r]; }
        float c[3] = {e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]};
        const float side = c[0] * (g_cam_inv[9] - q[0][0]) + c[1] * (g_cam_inv[10] - q[0][1]) + c[2] * (g_cam_inv[11] - q[0][2]);
        for (int r = 0; r < 3; r++) n[r] += side < 0 ? -c[r] : c[r];
    }
    const float mid[3] = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}; if (!std::isfinite(mid[0] + mid[1] + mid[2] + n[0] + n[1] + n[2])) return;
    const livefx::Cracks::Piece* got = g_cracks.note(d.look, p, mid, n, avg & 0xFFFFFF, d.strength); if (!got) return;
    auto k = std::make_unique<Kept>(); k->state = d.state; k->x = d.x; std::memcpy(k->world, d.x.world, 48); std::memcpy(k->from, from, 48); k->v.assign(d.v, d.v + d.n); k->n = own; k->mode = d.mode; k->cull = d.cull; k->dbl = d.alpha_double; k->tex = tex; k->since = g_pic;
    if (const float up = d.strength > 0 ? got->best / d.strength : 1.0f; up > 1.001f) {   // the game had begun to fade it
        const auto full = [&](float a) { return std::min(a * up, 255.0f); }; k->state.material_alpha = uint32_t(full(float(d.state.material_alpha & 255)));
        for (auto& q : k->v) q.color[3] = uint8_t(full(q.color[3]));
        if (k->v[0].color[3] > 250) k->state.depth_write_disable = false;
    }
    static const bool log = ENV_HOT("PSPRECOMP_LIVE_LOG") != nullptr; if (log) std::fprintf(stderr, "[LIVE] kept %016llx %d corners at %.2f %.2f %.2f facing %.2f %.2f %.2f, %zu pieces\n", (unsigned long long)tex, d.n, mid[0], mid[1], mid[2], n[0], n[1], n[2], g_kept.size() + 1);
    g_kept[got->id] = std::move(k);
}
