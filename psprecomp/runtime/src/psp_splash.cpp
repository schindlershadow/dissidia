// The start-up splash's shader. Timeline: include/psp_splash.h; drawn by present_startup_splash (psp_ge_draw.cpp).
#include "psp_splash.h"

#include <cstdio>

#include <SDL.h>
#include "psp_gl.h"

// The Vulkan layer's GLSL translator reads one in / out / uniform declaration per line: keep them on separate lines.
static const char* const kVs = "in vec2 a_pos;\nin vec2 a_uv;\nout vec2 v_uv;\n"
                               "void main() { v_uv = a_uv; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
// u_tex: the still picture, with the icon's coverage in its alpha channel. Lengths are in units of the window's short side.
static const char* const kFs = R"GLSL(in vec2 v_uv;
out vec4 o_col;
uniform sampler2D u_tex;
uniform vec4 u_size;
uniform vec4 u_pose;
uniform float u_zoom;
float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float motes(vec2 p, float scale, float speed, float seed) {
    vec2 q = p * scale + vec2(sin(u_size.z * 0.21 + seed) * 0.35, u_size.z * speed);
    vec2 c = floor(q) + vec2(seed * 17.0, 0.0);
    vec2 f = fract(q) - 0.5;
    float r = hash(c);
    vec2 o = (vec2(hash(c + 3.1), hash(c + 7.7)) - 0.5) * 0.6;
    float size = mix(0.03, 0.09, hash(c + 1.7));
    float twinkle = 0.6 + 0.4 * sin(u_size.z * (0.6 + r) + r * 6.28);
    return step(0.45, r) * twinkle * (1.0 - smoothstep(0.0, size, length(f - o)));
}
void main() {
    vec2 size = u_size.xy;
    float s = u_size.w;
    vec2 mid = vec2(size.x * 0.5, size.y * 0.5 - 0.04 * s);
    vec2 px = (v_uv * size - mid) / u_zoom + mid;
    vec4 t = texture(u_tex, px / size);
    vec2 p = (px - mid) / s;
    vec3 col = t.rgb;
    col += vec3(0.05, 0.09, 0.20) * u_pose.y * exp(-dot(p, p) * 7.0) * (1.0 - t.a);
    float m = motes(p, 5.0, 0.10, 0.0) * 0.50 + motes(p, 9.0, 0.06, 1.0) * 0.28;
    col += vec3(0.55, 0.70, 1.00) * m * u_pose.x * (1.0 - t.a);
    if (u_pose.z >= 0.0) {
        float d = (p.x + p.y * 0.45 - mix(-0.35, 0.35, u_pose.z)) / 0.045;
        col += vec3(0.90, 0.95, 1.00) * exp(-d * d) * 0.38 * sin(3.14159 * u_pose.z) * t.a;
    }
    float line_y = size.y * 0.5 + 0.256 * s;
    float lx = (px.x - size.x * 0.5) / (0.11 * s);
    float thick = max(1.0, 0.0022 * s) * 0.5;
    float ln = (1.0 - smoothstep(thick, thick + 1.0, abs(px.y - line_y))) * smoothstep(0.0, 0.25, 1.0 - abs(lx));
    float hl = (lx - fract(u_size.z * 0.45) * 3.0 + 1.5) / 0.28;
    col += vec3(0.55, 0.68, 0.95) * ln * (0.16 + 0.75 * exp(-hl * hl)) * u_pose.x;
    col += (hash(v_uv * size) - 0.5) / 255.0;
    o_col = vec4(col, u_pose.w);
}
)GLSL";

unsigned psp_splash_program(int w, int h, double t_s, const SplashPose& p) {
    static GLuint prog = 0;
    static GLint u_tex, u_size, u_pose, u_zoom;
    static bool failed = false;
    if (failed) return 0;
    if (!prog) {
        const GLuint pr = glCreateProgram();
        const GLenum types[2] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
        const char* const bodies[2] = {kVs, kFs};
        GLuint sh[2] = {};
        GLint ok = 1;
        char log[512] = {};
        for (int i = 0; i < 2 && ok; i++) {
            const char* src[2] = {PSP_GLSL_VERSION, bodies[i]};
            sh[i] = glCreateShader(types[i]);
            glShaderSource(sh[i], 2, src, nullptr);
            glCompileShader(sh[i]);
            glGetShaderiv(sh[i], GL_COMPILE_STATUS, &ok);
            if (ok) glAttachShader(pr, sh[i]);
            else glGetShaderInfoLog(sh[i], sizeof log, nullptr, log);
        }
        if (ok) {
            glBindAttribLocation(pr, 0, "a_pos");
            glBindAttribLocation(pr, 1, "a_uv");
            glLinkProgram(pr);
            glGetProgramiv(pr, GL_LINK_STATUS, &ok);
            if (!ok) glGetProgramInfoLog(pr, sizeof log, nullptr, log);
        }
        for (GLuint x : sh) if (x) glDeleteShader(x);   // (after the link: the Vulkan layer needs them until then)
        if (!ok) {
            std::fprintf(stderr, "[SPLASH] the shader does not work here, still picture: %s\n", log);
            glDeleteProgram(pr);
            failed = true;
            return 0;
        }
        prog = pr;
        u_tex = glGetUniformLocation(prog, "u_tex");
        u_size = glGetUniformLocation(prog, "u_size");
        u_pose = glGetUniformLocation(prog, "u_pose");
        u_zoom = glGetUniformLocation(prog, "u_zoom");
    }
    GLint prev = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev);
    glUseProgram(prog);
    glUniform1i(u_tex, 0);
    glUniform4f(u_size, float(w), float(h), float(t_s), float(std::min(w, h)));
    glUniform4f(u_pose, p.motes, p.glow, p.sweep, p.alpha);
    glUniform1f(u_zoom, p.zoom);
    glUseProgram(GLuint(prev));
    return prog;
}
