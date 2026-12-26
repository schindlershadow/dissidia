#include "psp_spike.h"
#include "psp_ge_shader.h"
#if defined(PSPRECOMP_HAVE_VKGL)
#include "vk/vkgl.h"
#endif
#include "psp_ge.h"
#include "psp_ge_constants.h"

#include "psp_gl.h"
#include "psp_ge_shader_src.h"
#include "psp_vr.h"
#include "psp_gl_window.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ---- Shader source ----

// The vertex stage is shared with the FX shader overrides (psp_fx_shader.cpp), which compile the same body with PSP_FX
// defined to get extra outputs. The #version line is a separate source string so a #define can go between it and the
// body.
static const char* const k_vertex_version = PSP_GLSL_VERSION;
float g_psp_gles_point_size = 1.0f;   // see psp_gl.h (read on Android only)
// k_vertex_shader_src / k_fragment_shader_src live in psp_ge_shader_src.h (shared with the Vulkan backend).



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

// Stereo prototype (psp_vr.h): the same shaders plus the eye's matrix and its half of a render target read as a texture.
// Built from the shared source at run time, so that source (the key of Android's compiled shaders) stays as it is.
static GLint g_u_eye1 = -1, g_u_eye_clip = -1;
static bool g_eye_instanced = false;   // both eyes in one draw: copy 0 to the left half, copy 1 to the right half of the target
bool ge_shader_eyes_instanced() { return g_eye_instanced; }
static GLint g_u_eye = -1, g_u_eye_scene = -1, g_u_eye_tex = -1, g_u_ink = -1;
// The Quest's chip skips whole blocks of a picture that its coarse depth says are hidden, and gets it wrong in EX Bursts (square holes in Kain, or no
// Kain at all). A pixel that writes its depth itself is never skipped. PSPRECOMP_VR_DEPTH=0/1: off / on.
static bool own_depth() {
#ifdef __ANDROID__
    static const bool on = [] { const char* e = std::getenv("PSPRECOMP_VR_DEPTH"); return !e || e[0] != '0'; }();
#else
    static const bool on = [] { const char* e = std::getenv("PSPRECOMP_VR_DEPTH"); return e && e[0] != '0'; }();
#endif
    return on;
}
// A vertex shader that writes gl_Position with the game's camera, for both eyes. v_eyepos (PSP_FX): where the eye is in the world, for relief.
std::string ge_shader_eyes_src(std::string s) {
    if (psp_vr::mode() == psp_vr::Mode::Off) return s;
    s.replace(s.find("void main()"), 11, "void ge_main()");
    if (g_eye_instanced)
        return s + "\n#ifdef PSP_FX\nuniform vec3 u_eyepos0;\nuniform vec3 u_eyepos1;\nflat out vec3 v_eyepos;\n#endif\nuniform mat4 u_eye;\nuniform mat4 u_eye1;\nuniform float u_eye_scene;\nuniform float u_eye_clip;\nvoid main() { ge_main(); vec4 p = gl_Position; if (u_eye_scene > 0.5) p.z = 1.0;\n#ifdef PSP_FX\nv_eyepos = gl_InstanceID == 0 ? u_eyepos0 : u_eyepos1;\n#endif\n"
                   "p = (gl_InstanceID == 0 ? u_eye : u_eye1) * p; gl_Position = p; gl_ClipDistance[0] = u_eye_clip > 0.5 ? (gl_InstanceID == 0 ? -p.x : p.x) : 1.0; }\n";
    return s + "\n#ifdef PSP_FX\nuniform vec3 u_eyepos0;\nflat out vec3 v_eyepos;\n#endif\nuniform mat4 u_eye;\nuniform float u_eye_scene;\nvoid main() { ge_main(); vec4 p = gl_Position; if (u_eye_scene > 0.5) p.z = 1.0;\n#ifdef PSP_FX\nv_eyepos = u_eyepos0;\n#endif\ngl_Position = u_eye * p; }\n";
}
static std::string vr_fragment_src() {
    std::string s = k_fragment_shader_src;
    s.insert(s.find("vec4 tex = texture(u_texture, tc);"), "tc.x = tc.x * u_eye_tex.x + u_eye_tex.y;\n        ");
    if (own_depth()) s.insert(s.find("{", s.find("void main()")) + 1, "\n    gl_FragDepth = gl_FragCoord.z;");
    // a drawing on white paper (psp_vr::HudPart::ink): the paper's white (252 of 255) becomes see-through, the ink a little stronger than on paper; y, z: fades along the picture's rows
    const std::string end = "frag_color = clamp(color, 0.0, 1.0);";
    s.insert(s.find(end) + end.size(), "\n    if (u_ink.x > 0.5) { float w = min(1.0, min(frag_color.r, min(frag_color.g, frag_color.b)) / 0.985); float a = 1.0 - w; "
                                       "frag_color = vec4(clamp((frag_color.rgb - vec3(w)) / max(a, 0.004), 0.0, 1.0), frag_color.a * min(1.0, a * 1.4) * clamp(u_ink.y + u_ink.z * gl_FragCoord.y, 0.0, 1.0)); }");
    s.insert(s.find("void main()"), "uniform vec2 u_eye_tex;\nuniform vec3 u_ink;\n");
    return s;
}
// The same for the programs made from these shaders elsewhere (relief, grass, living stages): what was set last goes to them as a whole.
static struct { float m[2][16], pos[2][3], tex[2] = {1, 0}, scene = 0, clip = 0; } g_eyes;
static int g_eye_slot = -1, g_eye_which = 0;
void ge_shader_eyes_slot(int slot, int which) { g_eye_slot = slot; g_eye_which = which; }
static void eyes_slot_now() {   // for the program in use
#if defined(PSPRECOMP_HAVE_VKGL)
    vkgl::take_eyes(g_eye_slot, g_eye_which);
#endif
}
void ge_shader_set_eye_pos(const float a[3], const float b[3]) { std::memcpy(g_eyes.pos[0], a, 12); std::memcpy(g_eyes.pos[1], b, 12); }
void ge_shader_eyes_to(GLuint prog) {
    if (psp_vr::mode() == psp_vr::Mode::Off || !prog) return;
    struct Locs { GLuint prog; GLint eye, eye1, clip, scene, tex, pos0, pos1; }; static std::vector<Locs> known;
    auto it = std::find_if(known.begin(), known.end(), [&](const Locs& l) { return l.prog == prog; });
    if (it == known.end()) { const auto u = [&](const char* s) { return glGetUniformLocation(prog, s); }; it = known.insert(it, {prog, u("u_eye"), u("u_eye1"), u("u_eye_clip"), u("u_eye_scene"), u("u_eye_tex"), u("u_eyepos0"), u("u_eyepos1")}); }
    if (it->eye >= 0) glUniformMatrix4fv(it->eye, 1, GL_FALSE, g_eyes.m[0]);
    if (it->eye1 >= 0) glUniformMatrix4fv(it->eye1, 1, GL_FALSE, g_eyes.m[1]);
    if (it->clip >= 0) glUniform1f(it->clip, g_eyes.clip);
    if (it->scene >= 0) glUniform1f(it->scene, g_eyes.scene);
    if (it->tex >= 0) glUniform2f(it->tex, g_eyes.tex[0], g_eyes.tex[1]);
    if (it->pos0 >= 0) glUniform3f(it->pos0, g_eyes.pos[0][0], g_eyes.pos[0][1], g_eyes.pos[0][2]);
    if (it->pos1 >= 0) glUniform3f(it->pos1, g_eyes.pos[1][0], g_eyes.pos[1][1], g_eyes.pos[1][2]);
    eyes_slot_now();
}
static bool eyes_elsewhere() {   // the batch about to be drawn has a program of its own
    if (g_used_program == g_program) return false;
    GLint p = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &p); if (GLuint(p) == g_program) return false;
    ge_shader_eyes_to(GLuint(p)); return true;
}
void ge_shader_note_eyes(const float m0[16], const float m1[16], bool scene) {
    std::memcpy(g_eyes.m[0], m0, 64); std::memcpy(g_eyes.m[1], m1, 64); g_eyes.scene = scene; g_eyes.clip = 1; g_eyes.tex[0] = 1; g_eyes.tex[1] = 0;
}
void ge_shader_set_eyes(const float m0[16], const float m1[16], bool scene) {
    ge_shader_note_eyes(m0, m1, scene);
    if (eyes_elsewhere()) return;
    ge_shader_set_eye(m0, scene, 1.f, 0.f);
    const float on = 1.f;
    if (u_changed(g_u_eye1, m1, 16 * sizeof(float))) glUniformMatrix4fv(g_u_eye1, 1, GL_FALSE, m1);
    if (u_changed(g_u_eye_clip, &on, sizeof on)) glUniform1f(g_u_eye_clip, on);
}
void ge_shader_set_eye(const float m[16], bool scene, float tex_scale, float tex_offset) {
    if (g_used_program != g_program) {
        std::memcpy(g_eyes.m[0], m, 64); g_eyes.scene = scene; g_eyes.clip = 0; g_eyes.tex[0] = tex_scale; g_eyes.tex[1] = tex_offset;
        if (eyes_elsewhere()) return;
    }
    const float off = 0.f;
    if (g_eye_instanced && u_changed(g_u_eye_clip, &off, sizeof off)) glUniform1f(g_u_eye_clip, off);
    const float sc = scene ? 1.f : 0.f;
    if (u_changed(g_u_eye_scene, &sc, sizeof sc)) glUniform1f(g_u_eye_scene, sc);
    if (u_changed(g_u_eye, m, 16 * sizeof(float))) glUniformMatrix4fv(g_u_eye, 1, GL_FALSE, m);
    const float t[2] = {tex_scale, tex_offset};
    if (u_changed(g_u_eye_tex, t, sizeof t)) glUniform2f(g_u_eye_tex, t[0], t[1]);
    eyes_slot_now();
}

void ge_shader_set_ink(float on, float base, float per_row) {
    const float v[3] = {on, base, per_row};
    if (u_changed(g_u_ink, v, sizeof v)) glUniform3f(g_u_ink, on, base, per_row);
}

void ge_shader_init() {
    const bool vr = psp_vr::mode() != psp_vr::Mode::Off;
#if defined(PSPRECOMP_HAVE_VKGL)
    g_eye_instanced = vr && vkgl::active() && vkgl::can_instance() && !std::getenv("PSPRECOMP_VR_TWO_PASS");
#endif
    const std::string vr_vs = vr ? ge_shader_eyes_src(k_vertex_shader_src) : std::string(), vr_fs = vr ? vr_fragment_src() : std::string();
    const char* const vsrc[2] = {k_vertex_version, vr ? vr_vs.c_str() : k_vertex_shader_src};
    GLuint vert = compile_shader_n(GL_VERTEX_SHADER, vsrc, 2);
    const char* const fsrc[2] = {k_vertex_version, vr ? vr_fs.c_str() : k_fragment_shader_src};   // same #version (+ ES precisions) as the vertex stage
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
        g_u_eye = glGetUniformLocation(g_program, "u_eye"); g_u_eye1 = glGetUniformLocation(g_program, "u_eye1"); g_u_eye_clip = glGetUniformLocation(g_program, "u_eye_clip"); g_u_eye_scene = glGetUniformLocation(g_program, "u_eye_scene"); g_u_eye_tex = glGetUniformLocation(g_program, "u_eye_tex"); g_u_ink = glGetUniformLocation(g_program, "u_ink");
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

static void u1f(GLint loc, float v) { if (u_changed(loc, &v, sizeof v)) glUniform1f(loc, v); }
void ge_shader_set_alpha_override(float a) { u1f(g_uniforms.u_alpha_override, a >= 0.0f ? a + 1.0f : 0.0f); }

void ge_shader_set_alpha_double(bool enable) {
    if (!g_program) return;
    u1i(g_uniforms.u_alpha_double, enable ? 1 : 0);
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

void ge_shader_set_xform_prev(const GeXform3D* x) {
#if defined(PSPRECOMP_HAVE_VKGL)
    if (!x) { vkgl::take_prev(nullptr); return; }
    float w[16], v[16], b[8 * 16];
    pad43(x->world, w);
    pad43(x->view, v);
    for (int k = 0; k < x->skin_n; k++) pad43(x->bones + k * 12, b + k * 16);
    const vkgl::TakePrev p{w, v, x->proj, x->uvxf, b, x->skin_n};
    vkgl::take_prev(&p);
#else
    (void)x;
#endif
}

void ge_shader_set_late(int kind, int proj) {
#if defined(PSPRECOMP_HAVE_VKGL)
    vkgl::take_late(kind, proj);
#else
    (void)kind; (void)proj;
#endif
}

GLuint ge_shader_get_program() {
    return g_program;
}

// ---- Shared with the FX shader overrides (psp_fx_shader.cpp) ----

const char* ge_shader_vertex_version() { return k_vertex_version; }
// (in VR with the eyes: made after ge_shader_init, which knows how both are drawn)
const char* ge_shader_vertex_body() { if (psp_vr::mode() == psp_vr::Mode::Off) return k_vertex_shader_src; static const std::string s = ge_shader_eyes_src(k_vertex_shader_src); return s.c_str(); }
const char* ge_shader_fragment_body() { if (psp_vr::mode() == psp_vr::Mode::Off) return k_fragment_shader_src; static const std::string s = vr_fragment_src(); return s.c_str(); }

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
