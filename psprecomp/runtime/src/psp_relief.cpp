// Surface relief (psp_relief.h). The height map of a stage texture (psp_relief_height.h) is followed down along the view ray (parallax occlusion
// mapping). Drawn only, the depth buffer keeps the flat triangle: stages have layers just behind a wall (Pandaemonium's window), which show through a wall
// whose sunk parts write their depth. Its own program per level, used by the surfaces that have a height map only: the normal shader stays as it is.
//   Low     5 steps, light from the slope towards the sun, near surfaces only (30 units)
//   Medium  8..16 steps, full slope light, grooves in the shadow of raised parts (3 steps)
//   High    10..24 steps, 5 shadow steps
// Crystals (psp_crystals_level, a level of their own) are one more part of the same program: behind the painted surface one sees cracks and faces on planes
// inside the stone and the picture of its far side, bent as by glass.
// A grate (`bars`) is drawn as two layers instead, on every level: the metal with straight sides, the ground behind it in the metal's shadow.
#include "psp_relief.h"
#include "psp_env_hot.h"
#include "psp_ge_texture.h"
#include "psp_relief_height.h"
#include "psp_vr.h"
#include "vk/vkgl.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>

namespace {
std::atomic<int> g_level{-1}, g_crystals{-1};

const char* const k_decl = R"GLSL(
in vec3 v_fx_wpos;
uniform mat4 u_view;
uniform sampler2D u_height;   // r: 1 = the painted surface, 0 = deepest; a: 0 where the picture stops on the wall
uniform vec2 u_inside;        // 1: the picture does not repeat that way, the ray stays inside it
uniform float u_deep;         // the rule's own depth, 1 = DEPTH
uniform float u_layers;       // > 0: a grate in two layers (psp_relief_layers), the texture's part that 127 steps of the distance stand for
uniform bool u_blends;        // this draw is blended by its alpha
vec2 r_lo, r_hi;
float relief_z(vec2 uv, float lod) { return 1.0 - textureLod(u_height, clamp(uv, r_lo, r_hi), lod).r; }
float relief_ray(vec2 uv, float lod) { vec4 t = textureLod(u_height, clamp(uv, r_lo, r_hi), lod); return min(1.0 - t.r, t.a); }   // what the ray meets: nothing is shifted at a seam
float metal(vec2 uv, float lod) { return (textureLod(u_height, clamp(uv, r_lo, r_hi), lod).a * 255.0 - 128.0) / 127.0; }   // > 0: inside a bar, 1 = u_layers from its edge
)GLSL";
const char* const k_tc = R"GLSL(
        float r_shade = 1.0, r_top = 1.0, r_dark = 1.0, r_own = 1.0; vec2 r_low = tc; vec3 r_fill = vec3(0.0); bool r_two = false;
        {
            vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = cross(px, py);
            vec2 tx = r_dx, ty = r_dy, size = vec2(textureSize(u_texture, 0));
            vec3 eye = -(transpose(mat3(u_view)) * u_view[3].xyz), v = v_fx_wpos - eye;
            float dist = length(v), fade = clamp(1.5 - dist / FADE, 0.0, 1.0);
            if (u_blends) fade *= clamp(2.6 * color.a - 1.56, 0.0, 1.0);                 // a see-through wall (glass, a light) stays as it is painted; one that fades away flattens
            if (dot(n, n) > 0.0 && fade > 0.0) {
                v /= dist; n = normalize(n); if (dot(n, v) > 0.0) n = -n;
                vec3 ga = cross(py, n), gb = cross(n, px); float det = dot(px, ga);   // world offset along the surface -> texture offset
                ga /= det; gb /= det;
                float lod = max(0.0, 0.5 * log2(max(dot(tx * size, tx * size), dot(ty * size, ty * size))));
                vec2 hs = vec2(textureSize(u_height, 0));
                float l = max(0.0, lod - log2(size.x / hs.x));
                vec2 edge = min(vec2(exp2(l) * 0.5) / hs, vec2(0.25));
                r_lo = mix(vec2(-1e4), floor(tc) + edge, u_inside); r_hi = mix(vec2(1e4), floor(tc) + 1.0 - edge, u_inside);
                float depth = DEPTH * u_deep * fade, down = max(-dot(v, n), 0.2);
                vec3 along = (v + n * -dot(v, n)) * (depth / down);                  // surface offset of the ray over the whole depth
                vec2 duv = tx * dot(along, ga) + ty * dot(along, gb);
                const vec3 sun = vec3(0.3995, 0.799, 0.4494);
                vec3 L = normalize(sun + n * max(0.0, 0.55 - dot(sun, n)));          // every surface gets light at a slant
                vec3 lalong = L - n * dot(L, n);
                vec2 luv = tx * dot(lalong, ga) + ty * dot(lalong, gb);
              if (u_layers > 0.0) {
                // two layers with straight sides: the metal on top, BAR of the depth thick, and the ground far below it, in the metal's shadow
                float aa = 0.5 * clamp(max(length(tx), length(ty)) / u_layers, 0.02, 1.0), m = metal(tc, l), on = min(fade * 1.2, 1.0);
                r_two = true; r_top = smoothstep(-aa, aa, m);
                float tilt = m - metal(tc + luv * (0.12 * u_layers / max(length(luv), 1e-6)), l);
                r_shade = mix(1.0, clamp(1.0 + 4.0 * tilt * (1.0 - smoothstep(0.0, 0.25, m)), 0.55, 1.5), on);   // a rounded edge: bright towards the light
                if (r_top < 1.0) {
                    r_low = tc + duv; r_dark = 0.0;
                    for (int i = 1; i <= SIDES; i++) {
                        vec2 q = tc + duv * (BAR * float(i) / float(SIDES));
                        if (metal(q, l) > 0.0) { r_low = q; r_dark = 0.45; break; }                              // the side of a bar
                    }
                    if (r_dark == 0.0) {                                                                       // the ground: what the metal hides of it is filled in
                        r_dark = 0.8 - 0.5 * smoothstep(-0.25, 0.1, metal(r_low + luv * (depth / max(dot(L, n), 0.2)), l));
                        r_own = 1.0 - smoothstep(-0.25, -0.12, metal(r_low, l));
                    }
                    r_low = mix(r_low, clamp(r_low, min(tc, r_lo), max(tc, r_hi)), u_inside);
                    r_fill = textureLod(u_height, r_low, l).rgb; r_dark = mix(1.0, r_dark, on); r_own = mix(1.0, r_own, on);
                }
              } else {
                float z = 0.0, dz = 1.0 / mix(float(STEPS), float(STEPS_MIN), down), h = relief_ray(tc, l), ph = h, pz = 0.0;
                for (int i = 0; i < STEPS && z < h; i++) { pz = z; ph = h; z += dz; h = relief_ray(tc + duv * z, l); }
                float a = ph - pz, b = z - h, t = a + b > 1e-5 ? clamp(a / (a + b), 0.0, 1.0) : 0.0;
                z = min(mix(pz, z, t), 1.0);
                tc = mix(tc + duv * z, clamp(tc + duv * z, min(tc, r_lo), max(tc, r_hi)), u_inside);
                float e = exp2(l) / max(hs.x, hs.y), room = smoothstep(0.0, 0.3, textureLod(u_height, clamp(tc, r_lo, r_hi), l).a);
                z = relief_z(tc, l);                                                 // lit by the shape alone, up to a seam: that is most of what one sees of the depth
#if SHADOW > 0
                vec2 g0 = max(tc - e, min(tc, r_lo)), g1 = min(tc + e, max(tc, r_hi));   // at the edge of the picture: the slope on its own side
                vec2 g = vec2(relief_z(vec2(g0.x, tc.y), l) - relief_z(vec2(g1.x, tc.y), l), relief_z(vec2(tc.x, g0.y), l) - relief_z(vec2(tc.x, g1.y), l)) / max(g1 - g0, vec2(1e-6));
                vec3 grad = ga * dot(g, tx) + gb * dot(g, ty);
                vec3 m = normalize(n - grad * depth);
                luv *= depth / max(dot(L, n), 0.2);
                float sh = 0.0;
                if (z > 0.1) for (int i = 1; i <= SHADOW; i++) { float q = z * float(i) / float(SHADOW + 1); sh = max(sh, (z - q) - relief_z(tc + luv * q, l)); }
                float lit = clamp(dot(m, L) / max(dot(n, L), 0.3), 0.0, 1.8) * (1.0 - 0.75 * room * smoothstep(0.0, 0.25, sh));   // (a neighbour's shadow is not known here)
#else
                // the slope towards the light alone: one read a soft texel away on that side
                float ll = max(length(luv), 1e-6), lit = clamp(1.0 + (relief_z(tc + luv * (e * 1.5 / ll), l) - z) * depth * ll / (e * 1.5) / max(dot(n, L), 0.3), 0.0, 1.8);
#endif
                r_shade = mix(1.0, (0.35 + 0.65 * lit) * mix(1.0, 0.85, z), min(fade * 1.2, 1.0));
              }
            }
        }
)GLSL";
// No noise and no picture: sets of parallel planes in the stone's own space, so they shift against the surface as the camera moves and go with a stone that
// moves; of each set the first few that the bent ray meets.
const char* const k_crystal_decl = R"GLSL(
in vec3 v_fx_opos;
uniform mat4 u_world;
uniform float u_crystal;      // how far one sees into it; below 0: no far side
float c_hash(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y) * p.z); }
vec3 crystal_inside(vec3 p, vec3 r, float px) {   // shining faces, cracks, faces in the dark
    const vec3 N[5] = vec3[5](vec3(0.80, 0.10, 0.59), vec3(-0.53, 0.17, 0.83), vec3(0.96, -0.24, -0.14), vec3(0.26, 0.86, -0.44), vec3(-0.44, 0.62, 0.65));
    float light = 0.0, line = 0.0, dark = 0.0;
    for (int i = 0; i < C_SETS; i++) {
        vec3 n = N[i], a = normalize(cross(n, vec3(0.13, 0.98, 0.11))), b = cross(n, a);
        float f = 0.45 + 0.08 * float(i), at = dot(p, n) * f, go = dot(r, n) * f; if (abs(go) < 0.04) continue;
        float k = go > 0.0 ? ceil(at) : floor(at);
        for (int j = 0; j < C_PLANES; j++, k += sign(go)) {
            float t = (k - at) / go; if (t > 4.5) break;
            vec3 q = p + r * t; vec2 c = vec2(dot(q, a) * 0.62, dot(q, b) * 0.34) + vec2(k * 0.37, k * 0.71), id = floor(c); float h = c_hash(vec3(id + 50.0, k * 5.0 + float(i) + 100.0));
            if (h < 0.5) continue;
            vec2 l = c - id - 0.5; float w = h * 40.0, s = 0.22 + 0.26 * fract(h * 7.0); l = mat2(cos(w), -sin(w), sin(w), cos(w)) * l;
            float d = max(max(abs(l.x) * 0.95 + l.y * 0.5, -l.y * 1.1 + l.x * 0.25), l.y * 0.8 - l.x * 0.35), aa = clamp(px * (1.0 + 0.3 * t) * 0.8, 0.003, 0.2), inside = 1.0 - smoothstep(s - aa, s + aa, d); if (inside <= 0.0) continue;
            float deep = exp(-0.55 * t), turn = abs(sin(h * 60.0 + dot(r, a) * 5.0 + r.y * 3.0));   // each face flashes from its own side
            light += inside * deep * turn * turn * turn; dark += inside * deep * (1.0 - turn) * 0.24; line += inside * deep * smoothstep(s - 0.018 - 2.0 * aa, s - aa, d) / (1.0 + 30.0 * aa);
        }
    }
    return vec3(light, line, min(dark, 0.6));
}
)GLSL";
const char* const k_crystal = R"GLSL(
        {
            vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = cross(px, py), v = v_fx_wpos + transpose(mat3(u_view)) * u_view[3].xyz; float dist = length(v), far = 1.0 - smoothstep(C_NEAR, C_FAR, dist);
            if (u_blends) far *= clamp(2.6 * color.a - 1.56, 0.0, 1.0);                  // one that fades in front of the camera stays as it is painted
            if (dot(n, n) > 0.0 && far > 0.0) {
                v /= dist; n = normalize(n); if (dot(n, v) > 0.0) n = -n;
                vec3 r = refract(v, n, 1.0 / 1.5), size = vec3(length(u_world[0].xyz), length(u_world[1].xyz), length(u_world[2].xyz)); float rim = pow(1.0 - max(-dot(v, n), 0.0), 4.0);
                vec3 deep = crystal_inside(v_fx_opos * size, vec3(dot(r, u_world[0].xyz), dot(r, u_world[1].xyz), dot(r, u_world[2].xyz)) / size, max(length(px), length(py)));
                vec3 lit = v_color.rgb, own = lit * textureLod(u_texture, r_uv, max(log2(float(textureSize(u_texture, 0).x)) - 4.0, 0.0)).rgb, back = u_crystal > 0.0 ? own : mix(color.rgb, own, -u_crystal);   // own: its colour around here. Several parts: a faint one keeps their painted shade
#if C_BACK
                if (u_crystal > 0.0) {   // its far side: the same picture, further away and bent
                    vec3 ga = cross(py, n), gb = cross(n, px); float det = dot(px, ga); vec3 o = (r - n * dot(r, n)) * (1.6 / max(-dot(r, n), 0.3));
                    back = lit * textureGrad(u_texture, r_uv + r_dx * (dot(o, ga) / det) + r_dy * (dot(o, gb) / det) + vec2(0.37, 0.21), r_dx * 1.5, r_dy * 1.5).rgb;
                }
#endif
                const vec3 grey = vec3(0.3, 0.5, 0.2); float bright = dot(color.rgb, grey), scale = u_tex_double ? 0.5 : 1.0, top = max(own.r, max(own.g, own.b));
                float keep = max(smoothstep(0.6, 0.95, bright / scale), smoothstep(1.15, 2.0, bright / max(dot(own, grey), 0.02)));   // its bright edges stay on the surface
                vec3 hue = own / max(top, 0.05);
                vec3 seen = mix(own, back, 0.6) * 0.95 * (1.0 - deep.z) + (hue * deep.x * 0.45 + mix(hue, vec3(1.0), 0.4) * deep.y * 0.35) * (0.45 + 0.55 * top) * scale;
                float much = abs(u_crystal);
                color.rgb = mix(color.rgb, seen, much * far * (1.0 - 0.75 * keep) * (1.0 - rim)) + mix(hue, vec3(1.0), 0.6) * rim * 0.28 * much * far * scale;
            }
        }
)GLSL";
const char* const k_crystal_level[4] = {"",
    "#define C_SETS 3\n#define C_PLANES 1\n#define C_BACK 0\n#define C_NEAR 20.0\n#define C_FAR 35.0\n",
    "#define C_SETS 4\n#define C_PLANES 2\n#define C_BACK 1\n#define C_NEAR 30.0\n#define C_FAR 55.0\n",
    "#define C_SETS 5\n#define C_PLANES 3\n#define C_BACK 1\n#define C_NEAR 45.0\n#define C_FAR 80.0\n"};
const char* const k_level[4] = {"",
    "#define DEPTH 0.1\n#define FADE 20.0\n#define STEPS 5\n#define STEPS_MIN 5\n#define SHADOW 0\n#define SIDES 3\n#define BAR 0.2\n",
    "#define DEPTH 0.1\n#define FADE 40.0\n#define STEPS 16\n#define STEPS_MIN 8\n#define SHADOW 3\n#define SIDES 6\n#define BAR 0.2\n",
    "#define DEPTH 0.1\n#define FADE 40.0\n#define STEPS 24\n#define STEPS_MIN 10\n#define SHADOW 5\n#define SIDES 10\n#define BAR 0.2\n"};

std::string fragment_src(int level, int crystal) {   // either may be 0
    std::string s = ge_shader_fragment_body(); bool ok = true;
    auto put = [&](const std::string& at, const std::string& text, bool after, size_t drop = 0) {
        const size_t p = s.find(at); if (p == std::string::npos) { ok = false; return; }
        s.replace(after ? p + at.size() : p, drop, text);
    };
    const std::string smp = "        vec4 tex = texture(u_texture, tc);\n";
    put("        if (u_tex_double)", std::string(level ? "        color.rgb *= r_shade;\n" : "") + (crystal ? k_crystal : ""), false);
    // the hit point can jump between neighbouring pixels: sample with the undisturbed footprint
    const std::string at = "        vec2 r_dx = dFdx(tc), r_dy = dFdy(tc), r_uv = tc;\n";
    if (!level) put(smp, at, false); else put(smp, at + k_tc + "        vec4 tex = textureGrad(u_texture, tc, r_dx, r_dy);\n"
        "        if (r_two) { tex.rgb = mix(mix(r_fill, textureGrad(u_texture, r_low, r_dx, r_dy).rgb, r_own) * r_dark, tex.rgb * r_shade, r_top); r_shade = 1.0; }\n", false, smp.size());
    put("uniform sampler2D u_texture;\n", std::string(level ? std::string(k_level[level]) + k_decl : std::string("in vec3 v_fx_wpos;\nuniform mat4 u_view;\nuniform bool u_blends;\n")) + k_crystal_level[crystal] + (crystal ? k_crystal_decl : ""), true);
    if (psp_vr::mode() != psp_vr::Mode::Off) {   // each eye looks along its own ray
        const std::string minus = "-(transpose(mat3(u_view)) * u_view[3].xyz)", plus = "+ transpose(mat3(u_view)) * u_view[3].xyz";
        if (const size_t p = s.find(minus); p != std::string::npos) s.replace(p, minus.size(), "v_eyepos");
        if (const size_t p = s.find(plus); p != std::string::npos) s.replace(p, plus.size(), "- v_eyepos");
        put("uniform sampler2D u_texture;\n", "flat in vec3 v_eyepos;\n", true);
    }
    return ok ? s : std::string();
}
struct Prog { GLuint id = 0; bool tried = false; ShaderUniforms u{}; GLint height = -1, inside = -1, deep = -1, layers = -1, blends = -1, crystal = -1; };
Prog g_prog[4][4];
Prog& program(int level, int crystal) {
    Prog& p = g_prog[level][crystal]; if (p.tried) return p;
    p.tried = true;
    const std::string fs = fragment_src(level, crystal); if (fs.empty()) { std::fprintf(stderr, "[RELIEF] the uber-shader changed: no relief\n"); return p; }
    const char* const vsrc[3] = {ge_shader_vertex_version(), "#define PSP_FX 1\n", ge_shader_vertex_body()};
    const char* const fsrc[2] = {ge_shader_vertex_version(), fs.c_str()};
    const GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), id = glCreateProgram();
    glShaderSource(v, 3, vsrc, nullptr); glCompileShader(v); glShaderSource(f, 2, fsrc, nullptr); glCompileShader(f);
    glAttachShader(id, v); glAttachShader(id, f); glLinkProgram(id);
    GLint good = 0; glGetProgramiv(id, GL_LINK_STATUS, &good);
    if (!good) { char log[512] = ""; glGetProgramInfoLog(id, sizeof log, nullptr, log); if (!log[0]) glGetShaderInfoLog(f, sizeof log, nullptr, log); std::fprintf(stderr, "[RELIEF] level %d, crystals %d does not build:\n%s\n", level, crystal, log); glDeleteProgram(id); }
    else {
        p.id = id; ge_shader_query_locations(id, &p.u);
        p.height = glGetUniformLocation(id, "u_height"); p.inside = glGetUniformLocation(id, "u_inside"); p.deep = glGetUniformLocation(id, "u_deep"); p.layers = glGetUniformLocation(id, "u_layers"); p.blends = glGetUniformLocation(id, "u_blends"); p.crystal = glGetUniformLocation(id, "u_crystal");
    }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}
}  // namespace

static int level_of(std::atomic<int>& level, const char* env, const char* name) {
    int v = level.load(std::memory_order_relaxed);
    if (v >= 0) return v;
    if (env && env[0]) v = std::clamp(std::atoi(env), 0, 3);
    else {
#ifdef __ANDROID__
        v = psp_relief_default(true, false);
#else
        vkgl::DeviceInfo d; const bool vk = vkgl::device_info(&d);
        if (!vk && vkgl::active()) return 0;   // asked before the device is up
        v = psp_relief_default(false, vk && d.discrete);
#endif
    }
    level.store(v);
    std::fprintf(stderr, "[%s] level %d\n", name, v);
    return v;
}
int psp_relief_level() { return level_of(g_level, g_level < 0 ? ENV_HOT("PSPRECOMP_RELIEF") : nullptr, "RELIEF"); }
void psp_relief_set_level(int level) { g_level.store(std::clamp(level, 0, 3)); }
int psp_crystals_level() { return level_of(g_crystals, g_crystals < 0 ? ENV_HOT("PSPRECOMP_CRYSTALS") : nullptr, "CRYSTALS"); }
void psp_crystals_set_level(int level) { g_crystals.store(std::clamp(level, 0, 3)); }

void psp_relief_batch(const GeState& state, const GeXform3D& x, bool alpha_double, float alpha_override) {
    int level = psp_relief_level(), crystal = psp_crystals_level(); if (!level && !crystal) return;
    static const int flip = [] { const char* e = ENV_HOT("PSPRECOMP_RELIEF_FLIP"); return e ? std::max(std::atoi(e), 1) : 0; }();   // <s>: off for s seconds of the clock, on for s: two pictures of one frozen scene
    if (flip) {
        const bool on = std::time(nullptr) / flip & 1; static bool was = on;
        if (on != was) { std::fprintf(stderr, "[RELIEF] %s: GPU %.3f ms/frame\n", was ? "on" : "off", vkgl::take_gpu_ms()); was = on; }
        if (!on) return;
    }
    int repeats = 3; float deep = 1.0f, layers = 0.0f; const GLuint height = level ? ge_texture_bound_height(&repeats, &deep, &layers) : 0; if (!height) level = 0;
    const float inside = crystal ? ge_texture_bound_crystal() : 0.0f; if (inside == 0.0f) crystal = 0;
    if (!level && !crystal) return;   // no rule for this texture
    Prog& p = program(level, crystal); if (!p.id) return;
    glUseProgram(p.id); ge_shader_note_external_program();
    ge_shader_upload_to(p.u, state, &x, alpha_double);
    glUniform4f(p.u.u_tex_remap, 1.0f, 1.0f, 0.0f, 0.0f);
    if (p.u.u_color_test_enable >= 0) glUniform1i(p.u.u_color_test_enable, 0);   // stage surfaces have none (the caller checks)
    if (p.u.u_alpha_override >= 0) glUniform1f(p.u.u_alpha_override, alpha_override >= 0.0f ? alpha_override + 1.0f : 0.0f);
    if (p.blends >= 0) glUniform1i(p.blends, state.alpha_blend_enable ? 1 : 0);
    if (crystal) glUniform1f(p.crystal, inside);
    if (!level) return;
    glUniform1i(p.height, 1); glUniform1f(p.deep, deep); glUniform1f(p.layers, layers); glUniform2f(p.inside, repeats & 1 ? 0.0f : 1.0f, repeats & 2 ? 0.0f : 1.0f);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, height); glActiveTexture(GL_TEXTURE0);
}
