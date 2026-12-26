// The place around the player behind a menu (psp_vr::Room): the game module's fragment shader for sky and ground, then its coloured triangles. Both eyes
// side by side in a picture of their own, drawn when a picture is shown, so it moves on while the game draws nothing.
#include "psp_vr.h"
#include "psp_vr_room.h"
#include <cmath>
#include <cstdio>

namespace {
const char* const kSkyVs = R"GLSL(
uniform vec4 u_fov;    // tangents: left right up down
uniform vec4 u_turn;   // the eye's orientation
out vec3 v_dir;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vec3 d = vec3(mix(u_fov.x, u_fov.y, p.x), mix(u_fov.w, u_fov.z, p.y), -1.0);
    v_dir = d + 2.0 * cross(u_turn.xyz, cross(u_turn.xyz, d) + u_turn.w * d);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";
const char* const kMeshVs = "in vec3 a_pos;\nin vec4 a_col;\nuniform mat4 u_m;\nout vec4 v_col;\nvoid main() { v_col = a_col; vec4 p = u_m * vec4(a_pos, 1.0); gl_Position = vec4(p.xy, 0.0, p.w); }\n";
const char* const kMeshFs = "in vec4 v_col;\nuniform float u_light;\nout vec4 o_color;\nvoid main() { o_color = vec4(v_col.rgb * u_light, v_col.a); }\n";

GLuint compile(GLenum type, const char* body) {
    const char* src[2] = {PSP_GLSL_VERSION, body};
    const GLuint s = glCreateShader(type); glShaderSource(s, 2, src, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok) return s;
    char log[1024] = {}; glGetShaderInfoLog(s, sizeof log, nullptr, log); std::fprintf(stderr, "[VRROOM] shader failed: %s\n", log);
    glDeleteShader(s); return 0;
}
}  // namespace

GLuint vr_program(const char* vs, const char* fs) {
    const GLuint v = compile(GL_VERTEX_SHADER, vs), f = v ? compile(GL_FRAGMENT_SHADER, fs) : 0;
    if (!f) { if (v) glDeleteShader(v); return 0; }
    const GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_pos"); glBindAttribLocation(p, 1, "a_col");
    glLinkProgram(p); glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[1024] = {}; glGetProgramInfoLog(p, sizeof log, nullptr, log); std::fprintf(stderr, "[VRROOM] link failed: %s\n", log); glDeleteProgram(p); return 0; }
    return p;
}

GLuint vr_room_draw(const psp_vr::Room& r, int w, int h) {
    static GLuint sky = 0, mesh = 0, vao[2] = {}, vbo = 0, fbo = 0, tex = 0; static int tw = 0, th = 0; static bool failed = false;
    static GLint u_fov, u_turn, u_eye, u_p, u_m, u_light;
    if (failed || !r.sky) return 0;
    GLint tex0 = 0, vao0 = 0, abo0 = 0, fb0 = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao0); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &abo0); glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb0);
    if (!sky) {
        sky = vr_program(kSkyVs, r.sky); mesh = sky ? vr_program(kMeshVs, kMeshFs) : 0;
        if (!mesh) { failed = true; return 0; }
        u_fov = glGetUniformLocation(sky, "u_fov"); u_turn = glGetUniformLocation(sky, "u_turn"); u_eye = glGetUniformLocation(sky, "u_eye"); u_p = glGetUniformLocation(sky, "u_p");
        u_m = glGetUniformLocation(mesh, "u_m"); u_light = glGetUniformLocation(mesh, "u_light");
        glGenVertexArrays(2, vao); glGenBuffers(1, &vbo);
        glBindVertexArray(vao[1]); glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(psp_vr::MarkVertex), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(psp_vr::MarkVertex), (void*)12);
    }
    if (tw != w || th != h) {
        if (!fbo) { glGenFramebuffers(1, &fbo); glGenTextures(1, &tex); }
        glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glBindTexture(GL_TEXTURE_2D, GLuint(tex0)); tw = w; th = h;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    const psp_vr::Eyes& e = psp_vr::eyes_shown();
    glUseProgram(sky); glBindVertexArray(vao[0]);
    glUniform4fv(u_p, 4, &r.param[0][0]);
    for (int i = 0; i < 2; i++) {
        const psp_vr::Eye& y = e.eye[i];
        glViewport(i * (w / 2), 0, w / 2, h);
        glUniform4f(u_fov, std::tan(y.fov[0]), std::tan(y.fov[1]), std::tan(y.fov[2]), std::tan(y.fov[3]));
        glUniform4f(u_turn, y.quat[0], y.quat[1], y.quat[2], y.quat[3]);
        glUniform4f(u_eye, y.pos[0], y.pos[1], y.pos[2], r.light);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    if (!r.mesh.empty()) {
        glUseProgram(mesh); glBindVertexArray(vao[1]); glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(r.mesh.size() * sizeof(psp_vr::MarkVertex)), r.mesh.data(), GL_STREAM_DRAW);
        glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glUniform1f(u_light, r.light);
        for (int i = 0; i < 2; i++) {
            float m[16]; psp_vr::room_matrix(i, m);
            glViewport(i * (w / 2), 0, w / 2, h);
            glUniformMatrix4fv(u_m, 1, GL_FALSE, m);
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(r.mesh.size()));
        }
        glDisable(GL_BLEND);
    }
    glDepthMask(GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(fb0)); glBindVertexArray(GLuint(vao0)); glBindBuffer(GL_ARRAY_BUFFER, GLuint(abo0));
    return tex;
}
