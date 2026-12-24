#include "vk/vkgl.h"
#include "psp_ge_texture.h"
#include "psp_spike.h"
#include "psp_ge_shader.h"
#include "psp_ge.h"
#include "psp_ge_constants.h"

#include "psp_gl.h"
#include "psp_ge_shader_src.h"
#include "psp_env_hot.h"
#include <ctime>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// ---- Shader source ----

// The vertex stage is shared with the FX shader overrides (psp_fx_shader.cpp), which compile the same body with PSP_FX
// defined to get extra outputs. The #version line is a separate source string so a #define can go between it and the
// body.
static const char* const k_vertex_version = PSP_GLSL_VERSION;
float g_psp_gles_point_size = 1.0f;   // see psp_gl.h (read on Android only)
// k_vertex_shader_src / k_fragment_shader_src live in psp_ge_shader_src.h (shared with the Vulkan backend).



// ---- Surface relief trial (PSPRECOMP_RELIEF) ----
// Gives painted stage surfaces real depth: the texture's brightness (against its surroundings) is a height, the view ray is followed down into the
// surface (parallax occlusion mapping), grooves lie in the shadow of raised parts, and the depth written is that of the point hit, so the passes that
// read the depth buffer (ray tracing, ambient occlusion, reflections) see the shape too. Depth only goes inwards: nothing standing on a surface sinks in.
// Added to the source only when switched on, so the normal shader text (the key of the Android shader cache) stays.
static float relief_strength() { static const float v = [] { const char* e = ENV_HOT("PSPRECOMP_RELIEF"); return e ? std::min(std::max(float(std::atof(e)) / 100.0f, 0.0f), 1.0f) : 0.0f; }(); return v; }
static const char* const k_relief_decl = R"GLSL(
in vec3 v_fx_wpos;
uniform vec4 u_relief;       // direction to the light (world), strength
uniform float u_relief_from; // left edge (pixels) of the part that gets it
uniform vec4 u_relief_dbg;   // depth in world units, 1 = show the height alone, window depth per NDC depth
uniform mat4 u_view;
uniform mat4 u_proj;
uniform sampler2D u_height;  // 1 = the painted surface, 0 = deepest (psp_relief_height.h)
float relief_z(vec2 uv, float lod) { return 1.0 - textureLod(u_height, uv, lod).r; }
)GLSL";
static const char* const k_relief_tc = R"GLSL(
        float r_shade = 1.0, r_h = 1.0;
        if (u_relief.w > 0.0 && gl_FragCoord.x >= u_relief_from) {
            vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = cross(px, py);
            vec2 tx = dFdx(tc), ty = dFdy(tc), size = vec2(textureSize(u_texture, 0));
            vec3 eye = -(transpose(mat3(u_view)) * u_view[3].xyz), v = v_fx_wpos - eye;
            float dist = length(v), fade = u_relief.w * clamp(1.5 - dist / 40.0, 0.0, 1.0);
            if (dot(n, n) > 0.0 && fade > 0.0) {
                v /= dist; n = normalize(n); if (dot(n, v) > 0.0) n = -n;
                vec3 ga = cross(py, n), gb = cross(n, px); float det = dot(px, ga);   // world offset along the surface -> texture offset
                ga /= det; gb /= det;
                float lod = max(0.0, 0.5 * log2(max(dot(tx * size, tx * size), dot(ty * size, ty * size))));
                vec2 hs = vec2(textureSize(u_height, 0));
                float l = max(0.0, lod - log2(size.x / hs.x));
                float depth = u_relief_dbg.x * fade, down = max(-dot(v, n), 0.2);
                vec3 along = (v + n * -dot(v, n)) * (depth / down);                  // surface offset of the ray over the whole depth
                vec2 duv = tx * dot(along, ga) + ty * dot(along, gb);
                float steps = mix(24.0, 10.0, down), z = 0.0, dz = 1.0 / steps, h = relief_z(tc, l), ph = h, pz = 0.0;
                for (int i = 0; i < 24 && z < h; i++) { pz = z; ph = h; z += dz; h = relief_z(tc + duv * z, l); }
                float a = ph - pz, b = z - h, t = a + b > 1e-5 ? clamp(a / (a + b), 0.0, 1.0) : 0.0;
                z = min(mix(pz, z, t), 1.0);
                tc += duv * z;
                // slope there, from the heights two soft texels apart
                float e = exp2(l) / max(hs.x, hs.y);
                vec2 du = vec2(e, 0.0), dv = vec2(0.0, e);
                vec2 g = vec2(relief_z(tc - du, l) - relief_z(tc + du, l), relief_z(tc - dv, l) - relief_z(tc + dv, l)) / (2.0 * e);
                vec3 grad = ga * dot(g, tx) + gb * dot(g, ty);
                vec3 m = normalize(n - grad * depth);
                vec3 L = normalize(u_relief.xyz + n * max(0.0, 0.55 - dot(u_relief.xyz, n)));   // every surface gets light at a slant
                vec3 lalong = (L - n * dot(L, n)) * (depth / max(dot(L, n), 0.2));
                vec2 luv = tx * dot(lalong, ga) + ty * dot(lalong, gb);
                float sh = 0.0;
                if (z > 0.1) for (int i = 1; i <= 5; i++) { float q = z * float(i) / 6.0; sh = max(sh, (z - q) - relief_z(tc + luv * q, l)); }
                float lit = clamp(dot(m, L) / max(dot(n, L), 0.3), 0.0, 1.8) * (1.0 - 0.75 * smoothstep(0.0, 0.25, sh));
                r_shade = mix(1.0, (0.35 + 0.65 * lit) * mix(1.0, 0.85, z), min(fade * 1.2, 1.0)); r_h = 1.0 - z;
                vec4 c0 = u_proj * (u_view * vec4(v_fx_wpos, 1.0)), c1 = u_proj * (u_view * vec4(v_fx_wpos + v * (z * depth / down), 1.0));
                if (c1.w > 0.0) gl_FragDepth = clamp(gl_FragCoord.z + (c1.z / c1.w - c0.z / c0.w) * u_relief_dbg.z, 0.0, 1.0);
            }
        }
)GLSL";
static const char* const k_relief_shade = "        color.rgb = u_relief_dbg.y > 0.5 ? vec3(r_h * (u_tex_double ? 0.5 : 1.0)) : color.rgb * r_shade;\n";
static std::string relief_fragment_src() {
    std::string s = k_fragment_shader_src;
    const std::string decl = "in vec4 v_color;\n", body = "    vec4 color = v_color;\n", at = "        if (u_tex_double)", smp = "        vec4 tex = texture(u_texture, tc);\n";
    const size_t b = s.find(at), t = s.find(smp), m = s.find(body);
    // the hit point can jump between neighbouring pixels: sample with the undisturbed footprint
    if (b == std::string::npos || t == std::string::npos || m == std::string::npos || s.find(decl) == std::string::npos) return s;
    s.insert(b, k_relief_shade);
    s.replace(t, smp.size(), std::string("        vec2 r_dx = dFdx(tc), r_dy = dFdy(tc);\n") + k_relief_tc + "        vec4 tex = textureGrad(u_texture, tc, r_dx, r_dy);\n");
    s.insert(m, "    gl_FragDepth = gl_FragCoord.z;\n");
    const std::string samp = "uniform sampler2D u_texture;\n";
    s.insert(s.find(samp) + samp.size(), k_relief_decl);
    return s;
}
bool ge_shader_relief_on() { return relief_strength() > 0.0f; }
float ge_shader_relief_depth() { static const float d = [] { const char* e = ENV_HOT("PSPRECOMP_RELIEF_DEPTH"); return e ? float(std::atof(e)) : 0.1f; }(); return relief_strength() * d; }

// ---- Module state ----
static GLuint g_program = 0;
static GLuint g_used_program = 0;
static ShaderUniforms g_uniforms{};

// ---- Uniform value cache ----
// Redundant glUniform* calls are a measurable per-draw cost (thousands of
// draws per frame); each uniform keeps its last uploaded bytes and skips the
// GL call when nothing changed. Indexed by uniform location.
struct UCache { unsigned char data[512]; unsigned size; bool valid; };
static UCache g_ucache[128];
static bool u_changed(GLint loc, const void* d, size_t n) {
    if (loc < 0) return false;
    if (loc >= 128 || n > sizeof(g_ucache[0].data)) return true;  // uncached
    UCache& c = g_ucache[loc];
    if (c.valid && c.size == n && std::memcmp(c.data, d, n) == 0) return false;
    std::memcpy(c.data, d, n);
    c.size = (unsigned)n;
    c.valid = true;
    return true;
}
void ge_shader_invalidate_cache() { std::memset(g_ucache, 0, sizeof g_ucache); }
static void u1i(GLint loc, int v) { if (u_changed(loc, &v, sizeof v)) glUniform1i(loc, v); }
static void u3i(GLint loc, int a, int b, int c) {
    int v[3] = {a, b, c};
    if (u_changed(loc, v, sizeof v)) glUniform3i(loc, a, b, c);
}
static void u1f(GLint loc, float v) { if (u_changed(loc, &v, sizeof v)) glUniform1f(loc, v); }
static void u3f(GLint loc, float a, float b, float c) {
    float v[3] = {a, b, c};
    if (u_changed(loc, v, sizeof v)) glUniform3f(loc, a, b, c);
}
static void u4f(GLint loc, float a, float b, float c, float d) {
    float v[4] = {a, b, c, d};
    if (u_changed(loc, v, sizeof v)) glUniform4f(loc, a, b, c, d);
}

// ---- Helpers ----

static GLuint compile_shader_n(GLenum type, const char* const* srcs, int n);
static GLuint compile_shader(
    GLenum type, const char* src
) {
    return compile_shader_n(type, &src, 1);
}
static GLuint compile_shader_n(GLenum type, const char* const* srcs, int n) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, n, srcs, nullptr);
    { psp_spike::Scope pf_spk_(psp_spike::P_PIPE); glCompileShader(shader); }

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log),
                           nullptr, log);
        std::fprintf(stderr,
            "[SHADER] Compile error (%s):\n%s\n",
            type == GL_VERTEX_SHADER ? "vert" : "frag",
            log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

// ---- Public API ----

void ge_shader_init() {
    const bool relief = ge_shader_relief_on();
    const char* const vsrc[3] = {k_vertex_version, relief ? "#define PSP_FX 1\n" : "", k_vertex_shader_src};
    GLuint vert = compile_shader_n(GL_VERTEX_SHADER, vsrc, 3);
    const std::string rsrc = relief ? relief_fragment_src() : std::string();
    const char* const fsrc[2] = {k_vertex_version, relief ? rsrc.c_str() : k_fragment_shader_src};   // same #version (+ ES precisions) as the vertex stage
    GLuint frag = compile_shader_n(GL_FRAGMENT_SHADER, fsrc, 2);

    if (!vert || !frag) {
        std::fprintf(stderr,
            "[SHADER] Failed to compile shaders\n");
        if (vert) glDeleteShader(vert);
        if (frag) glDeleteShader(frag);
        return;
    }

    g_program = glCreateProgram();
    glAttachShader(g_program, vert);
    glAttachShader(g_program, frag);
    {
        // Capture the vertex-stage outputs for PSPRECOMP_GE_VERIFY (no cost
        // unless a transform-feedback pass is actually run).
        static const char* const tf_varyings[] = {"gl_Position", "v_texcoord", "v_color"};
        glTransformFeedbackVaryings(g_program, 3, tf_varyings, GL_INTERLEAVED_ATTRIBS);
    }
    glLinkProgram(g_program);

    GLint success = 0;
    glGetProgramiv(g_program, GL_LINK_STATUS, &success);
    if (!success) {
        char log[512];
        glGetProgramInfoLog(g_program, sizeof(log),
                            nullptr, log);
        std::fprintf(stderr,
            "[SHADER] Link error:\n%s\n", log);
        glDeleteProgram(g_program);
        g_program = 0;
    }

    glDeleteShader(vert);
    glDeleteShader(frag);

    if (g_program) {
        ge_shader_query_locations(g_program, &g_uniforms);
        ge_shader_invalidate_cache();

        std::fprintf(stderr,
            "[SHADER] Uber-shader compiled and linked "
            "(program=%u)\n", g_program);
    }
}

void ge_shader_shutdown() {
    if (g_program) {
        glDeleteProgram(g_program);
        g_program = 0;
        g_used_program = 0;
    }
}

void ge_shader_use() {
    if (g_program && g_used_program != g_program) {
        glUseProgram(g_program);
        g_used_program = g_program;
    }
}

void ge_shader_set_uniforms(const GeState& state) {
    if (!g_program) return;

    u1i(g_uniforms.u_texture_enable, state.texture_enable ? 1 : 0);
    u1i(g_uniforms.u_texture, 0);  // unit 0
    u1i(g_uniforms.u_tex_func, static_cast<int>(state.tex_func));
    u1i(g_uniforms.u_tex_rgba, state.tex_func_rgba ? 1 : 0);
    u1i(g_uniforms.u_tex_double, state.tex_func_double ? 1 : 0);
    u3f(g_uniforms.u_tex_env,
        (state.tex_env_color & 0xFF) / 255.0f,
        ((state.tex_env_color >> 8) & 0xFF) / 255.0f,
        ((state.tex_env_color >> 16) & 0xFF) / 255.0f);

    // Alpha test
    u1i(g_uniforms.u_alpha_test_enable, state.alpha_test_enable ? 1 : 0);
    if (state.alpha_test_enable) {
        int func = state.alpha_test & 0x7;
        int ref_byte = (state.alpha_test >> 8) & 0xFF;
        int mask_byte = (state.alpha_test >> 16) & 0xFF;
        u1i(g_uniforms.u_alpha_test_ref, ref_byte);
        u1i(g_uniforms.u_alpha_test_mask, mask_byte);
        u1i(g_uniforms.u_alpha_test_func, func);
    }

    // Colour test (0xBBGGRR ref/mask)
    u1i(g_uniforms.u_color_test_enable, state.color_test_enable ? 1 : 0);
    if (state.color_test_enable) {
        const uint32_t r = state.color_ref, m = state.color_test_mask;
        u1i(g_uniforms.u_color_test_func, state.color_test & 0x3);
        u3i(g_uniforms.u_color_test_ref,
            r & 0xFF, (r >> 8) & 0xFF, (r >> 16) & 0xFF);
        u3i(g_uniforms.u_color_test_mask,
            m & 0xFF, (m >> 8) & 0xFF, (m >> 16) & 0xFF);
    }
}

void ge_shader_set_tex_remap(float sx, float sy, bool flip, float flip_off) {
    if (!g_program) return;
    u4f(g_uniforms.u_tex_remap, sx, sy, flip ? 1.0f : 0.0f, flip_off);
}

void ge_shader_set_alpha_override(float a) { u1f(g_uniforms.u_alpha_override, a >= 0.0f ? a + 1.0f : 0.0f); }

void ge_shader_set_alpha_double(bool enable) {
    if (!g_program) return;
    u1i(g_uniforms.u_alpha_double, enable ? 1 : 0);
}

void ge_shader_set_relief(bool stage_surface, float depth_range) {
    if (!g_program || !ge_shader_relief_on()) return;
    static const int flip = [] { const char* e = ENV_HOT("PSPRECOMP_RELIEF_FLIP"); return e ? std::max(std::atoi(e), 1) : 0; }();   // <s>: off for s seconds of the clock, on for s: two pictures of one frozen scene
    if (flip) {
        const bool on = std::time(nullptr) / flip & 1; static bool was = on;
        if (on != was) { std::fprintf(stderr, "[RELIEF] %s: GPU %.3f ms/frame\n", was ? "on" : "off", vkgl::take_gpu_ms()); was = on; }
        if (!on) stage_surface = false;
    }
    const GLuint height = stage_surface ? ge_texture_bound_height() : 0;
    if (!height) stage_surface = false;   // no rule for this texture
    else {
        static const GLint loc = glGetUniformLocation(g_program, "u_height"); static bool set = false;
        if (!set) { set = true; glUniform1i(loc, 1); }
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, height); glActiveTexture(GL_TEXTURE0);
    }
    u4f(g_uniforms.u_relief, 0.3995f, 0.799f, 0.4494f, stage_surface ? relief_strength() : 0.0f);
    static const float depth = ge_shader_relief_depth() / relief_strength();
    static const float show = ENV_HOT("PSPRECOMP_RELIEF_SHOW") ? 1.0f : 0.0f;
    if (stage_surface) u4f(g_uniforms.u_relief_dbg, depth, show, 0.5f * depth_range, 0.0f);
    static const bool split = ENV_HOT("PSPRECOMP_RELIEF_SPLIT") != nullptr;   // the left half without it
    if (split) { GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp); u1f(g_uniforms.u_relief_from, float(vp[0]) + float(vp[2]) * 0.5f); }
}

static void upload_point_size(GLint loc) {
#ifdef PSP_GLES
    if (loc >= 0) { const float v = g_psp_gles_point_size; if (u_changed(loc, &v, sizeof v)) glUniform1f(loc, v); }
#else
    (void)loc;
#endif
}

void ge_shader_set_xform_passthrough() {
    if (!g_program) return;
    u1i(g_uniforms.u_xform, 0);
    upload_point_size(g_uniforms.u_psize);
}

// 4x3 column-major (12 floats) -> padded 4x4 column-major (16 floats).
static inline void pad43(const float* m, float* o) {
    for (int c = 0; c < 4; c++) {
        o[c * 4 + 0] = m[c * 3 + 0];
        o[c * 4 + 1] = m[c * 3 + 1];
        o[c * 4 + 2] = m[c * 3 + 2];
        o[c * 4 + 3] = c == 3 ? 1.0f : 0.0f;
    }
}

void ge_shader_set_xform_3d(const GeXform3D& x) {
    if (!g_program) return;
    u1i(g_uniforms.u_xform, 1);
    upload_point_size(g_uniforms.u_psize);
    float m4[16];
    pad43(x.world, m4);
    if (u_changed(g_uniforms.u_world, m4, sizeof m4))
        glUniformMatrix4fv(g_uniforms.u_world, 1, GL_FALSE, m4);
    pad43(x.view, m4);
    if (u_changed(g_uniforms.u_view, m4, sizeof m4))
        glUniformMatrix4fv(g_uniforms.u_view, 1, GL_FALSE, m4);
    if (u_changed(g_uniforms.u_proj, x.proj, 16 * sizeof(float)))
        glUniformMatrix4fv(g_uniforms.u_proj, 1, GL_FALSE, x.proj);
    u4f(g_uniforms.u_uvxf, x.uvxf[0], x.uvxf[1], x.uvxf[2], x.uvxf[3]);
    u1i(g_uniforms.u_skin, x.skin_n);
    if (x.skin_n > 0) {
        // Only the bones in use are uploaded (up to 8 mat4 = 512 bytes, the
        // u_changed cache limit).
        float b4[8 * 16];
        for (int k = 0; k < x.skin_n; k++) pad43(x.bones + k * 12, b4 + k * 16);
        if (u_changed(g_uniforms.u_bones, b4, (size_t)x.skin_n * 16 * sizeof(float)))
            glUniformMatrix4fv(g_uniforms.u_bones, x.skin_n, GL_FALSE, b4);
    }
    u1i(g_uniforms.u_lit, x.lit);
    if (x.lit) {
        u1i(g_uniforms.u_lflags, x.lflags);
        u1i(g_uniforms.u_nl, x.nlights);
        if (u_changed(g_uniforms.u_lc, x.lc, sizeof x.lc))
            glUniform4fv(g_uniforms.u_lc, 4, &x.lc[0][0]);
        if (x.nlights > 0
            && u_changed(g_uniforms.u_lt, x.lt, (size_t)x.nlights * 5 * 4 * sizeof(float)))
            glUniform4fv(g_uniforms.u_lt, x.nlights * 5, &x.lt[0][0]);
    }
}

GLuint ge_shader_get_program() {
    return g_program;
}

// ---- Shared with the FX shader overrides (psp_fx_shader.cpp) ----

const char* ge_shader_vertex_version() { return k_vertex_version; }
const char* ge_shader_vertex_body() { return k_vertex_shader_src; }

void ge_shader_query_locations(GLuint prog, ShaderUniforms* u) {
    auto L = [&](const char* n) { return glGetUniformLocation(prog, n); };
    u->u_texture_enable = L("u_texture_enable");
    u->u_texture = L("u_texture");
    u->u_tex_func = L("u_tex_func");
    u->u_tex_rgba = L("u_tex_rgba");
    u->u_tex_double = L("u_tex_double");
    u->u_tex_env = L("u_tex_env");
    u->u_alpha_test_enable = L("u_alpha_test_enable");
    u->u_alpha_test_ref = L("u_alpha_test_ref");
    u->u_alpha_test_func = L("u_alpha_test_func");
    u->u_alpha_test_mask = L("u_alpha_test_mask");
    u->u_color_test_enable = L("u_color_test_enable");
    u->u_color_test_func = L("u_color_test_func");
    u->u_color_test_ref = L("u_color_test_ref");
    u->u_color_test_mask = L("u_color_test_mask");
    u->u_tex_remap = L("u_tex_remap");
    u->u_relief = L("u_relief");
    u->u_relief_from = L("u_relief_from");
    u->u_relief_dbg = L("u_relief_dbg");
    u->u_alpha_double = L("u_alpha_double");
    u->u_alpha_override = L("u_alpha_override");
    u->u_xform = L("u_xform");
    u->u_psize = L("u_psize");
    u->u_world = L("u_world");
    u->u_view = L("u_view");
    u->u_proj = L("u_proj");
    u->u_uvxf = L("u_uvxf");
    u->u_skin = L("u_skin");
    u->u_bones = L("u_bones[0]");
    u->u_lit = L("u_lit");
    u->u_lflags = L("u_lflags");
    u->u_nl = L("u_nl");
    u->u_lc = L("u_lc[0]");
    u->u_lt = L("u_lt[0]");
}

void ge_shader_note_external_program() { g_used_program = 0; }

void ge_shader_upload_to(const ShaderUniforms& u, const GeState& state, const GeXform3D* x,
                         bool alpha_double) {
    // Uncached: an override program is bound for a handful of batches a frame.
    if (u.u_texture_enable >= 0) glUniform1i(u.u_texture_enable, state.texture_enable ? 1 : 0);
    if (u.u_texture >= 0) glUniform1i(u.u_texture, 0);
    if (u.u_tex_func >= 0) glUniform1i(u.u_tex_func, static_cast<int>(state.tex_func));
    if (u.u_tex_rgba >= 0) glUniform1i(u.u_tex_rgba, state.tex_func_rgba ? 1 : 0);
    if (u.u_tex_double >= 0) glUniform1i(u.u_tex_double, state.tex_func_double ? 1 : 0);
    if (u.u_tex_env >= 0)
        glUniform3f(u.u_tex_env, (state.tex_env_color & 0xFF) / 255.0f,
                    ((state.tex_env_color >> 8) & 0xFF) / 255.0f,
                    ((state.tex_env_color >> 16) & 0xFF) / 255.0f);
    if (u.u_alpha_double >= 0) glUniform1i(u.u_alpha_double, alpha_double ? 1 : 0);
    if (u.u_alpha_test_enable >= 0) glUniform1i(u.u_alpha_test_enable, state.alpha_test_enable ? 1 : 0);
    if (u.u_alpha_test_func >= 0) glUniform1i(u.u_alpha_test_func, state.alpha_test & 0x7);
    if (u.u_alpha_test_ref >= 0) glUniform1i(u.u_alpha_test_ref, (state.alpha_test >> 8) & 0xFF);
    if (u.u_alpha_test_mask >= 0) glUniform1i(u.u_alpha_test_mask, (state.alpha_test >> 16) & 0xFF);
#ifdef PSP_GLES
    if (u.u_psize >= 0) glUniform1f(u.u_psize, g_psp_gles_point_size);
#endif
    if (!x) {
        if (u.u_xform >= 0) glUniform1i(u.u_xform, 0);
        return;
    }
    if (u.u_xform >= 0) glUniform1i(u.u_xform, 1);
    float m4[16];
    pad43(x->world, m4);
    if (u.u_world >= 0) glUniformMatrix4fv(u.u_world, 1, GL_FALSE, m4);
    pad43(x->view, m4);
    if (u.u_view >= 0) glUniformMatrix4fv(u.u_view, 1, GL_FALSE, m4);
    if (u.u_proj >= 0) glUniformMatrix4fv(u.u_proj, 1, GL_FALSE, x->proj);
    if (u.u_uvxf >= 0) glUniform4f(u.u_uvxf, x->uvxf[0], x->uvxf[1], x->uvxf[2], x->uvxf[3]);
    if (u.u_skin >= 0) glUniform1i(u.u_skin, x->skin_n);
    if (x->skin_n > 0 && u.u_bones >= 0) {
        float b4[8 * 16];
        for (int k = 0; k < x->skin_n; k++) pad43(x->bones + k * 12, b4 + k * 16);
        glUniformMatrix4fv(u.u_bones, x->skin_n, GL_FALSE, b4);
    }
    if (u.u_lit >= 0) glUniform1i(u.u_lit, x->lit);
    if (x->lit) {
        if (u.u_lflags >= 0) glUniform1i(u.u_lflags, x->lflags);
        if (u.u_nl >= 0) glUniform1i(u.u_nl, x->nlights);
        if (u.u_lc >= 0) glUniform4fv(u.u_lc, 4, &x->lc[0][0]);
        if (x->nlights > 0 && u.u_lt >= 0) glUniform4fv(u.u_lt, x->nlights * 5, &x->lt[0][0]);
    }
}
