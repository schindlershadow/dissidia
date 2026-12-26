// A PC with a headset: the game's window shows what the left eye sees, put together from the same pictures and places the headset gets (psp_xr.cpp, end_frame).
#include "psp_vr_mirror.h"
#include "psp_vr.h"
#include "psp_vr_room.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
const char* const kVs = R"GLSL(
uniform mat4 u_m;       // the player's room -> the eye's picture
uniform vec4 u_at;      // the rectangle: its middle, and from there to its right and upper edge
uniform vec4 u_x;
uniform vec4 u_y;
uniform vec4 u_uv;      // left, bottom, width, height
out vec2 v_uv;
void main() {
    vec2 c = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    v_uv = u_uv.xy + c * u_uv.zw;
    vec4 p = u_m * vec4(u_at.xyz + (c.x * 2.0 - 1.0) * u_x.xyz + (c.y * 2.0 - 1.0) * u_y.xyz, 1.0);
    gl_Position = vec4(p.xy, 0.0, p.w);
}
)GLSL";
const char* const kFs = "in vec2 v_uv;\nuniform sampler2D u_tex;\nuniform vec4 u_light;\nout vec4 o_color;\nvoid main() { o_color = texture(u_tex, v_uv) * u_light; }\n";
}  // namespace

GLuint vr_mirror_draw(const VrMirror& s, int w, int h) {
    static GLuint prog = 0, vao = 0, fbo = 0, tex = 0; static int tw = 0, th = 0; static bool failed = false;
    static GLint u_m, u_at, u_x, u_y, u_uv, u_light;
    if (failed || w <= 0 || h <= 0) return 0;
    GLint tex0 = 0, vao0 = 0, fb0 = 0, unit0 = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit0); glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao0); glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb0);
    if (!prog) {
        prog = vr_program(kVs, kFs);
        if (!prog) { failed = true; return 0; }
        const auto at = [&](const char* n) { return glGetUniformLocation(prog, n); };
        u_m = at("u_m"); u_at = at("u_at"); u_x = at("u_x"); u_y = at("u_y"); u_uv = at("u_uv"); u_light = at("u_light");
        glUseProgram(prog); glUniform1i(at("u_tex"), 0);
        glGenVertexArrays(1, &vao); glGenFramebuffers(1, &fbo); glGenTextures(1, &tex);
    }
    if (tw != w || th != h) {
        glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        tw = w; th = h;
    }
    const GLboolean sc = glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glDepthMask(GL_FALSE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(prog); glBindVertexArray(vao);

    const psp_vr::Eyes& e = psp_vr::eyes_shown();
    const psp_vr::Room* room = psp_vr::room_shown();
    // The eye's picture fills the window: what is too high for it goes mostly at the top, where the HUD is not.
    const float* f = e.eye[0].fov;
    const float fw = std::tan(f[1]) - std::tan(f[0]), fh = std::tan(f[2]) - std::tan(f[3]), px = std::max(float(w) / fw, float(h) / fh);
    const int vw = int(std::lround(fw * px)), vh = int(std::lround(fh * px));
    glViewport((w - vw) / 2, (h - vh) / (e.window ? 2 : 4), vw, vh);
    static const float one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float eye[16]; psp_vr::room_matrix(0, eye);
    const auto quad = [&](GLuint t, const float* m, const float pos[3], const float q[4], float sx, float sy, float u, float v, float uw, float vh_, float light) {
        const float x = q[0], y = q[1], z = q[2], o = q[3];
        glBindTexture(GL_TEXTURE_2D, t); glUniformMatrix4fv(u_m, 1, GL_FALSE, m);
        glUniform4f(u_at, pos[0], pos[1], pos[2], 0);
        glUniform4f(u_x, sx / 2 * (1 - 2 * (y * y + z * z)), sx / 2 * 2 * (x * y + o * z), sx / 2 * 2 * (x * z - o * y), 0);
        glUniform4f(u_y, sy / 2 * 2 * (x * y - o * z), sy / 2 * (1 - 2 * (x * x + z * z)), sy / 2 * 2 * (y * z + o * x), 0);
        glUniform4f(u_uv, u, v, uw, vh_); glUniform4f(u_light, light, light, light, 1);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    };
    const float mid[3] = {0, 0, 0}, ahead[3] = {0, 0, -psp_vr::config().panel_dist}, level[4] = {0, 0, 0, 1};
    if (s.scene && e.valid) {
        const float light = room ? 1.f : psp_vr::fade();
        float sw = 2, sh = 2; const bool window = e.window && !room;
        if (window) psp_vr::window_metres(&sw, &sh);
        quad(s.scene, window ? eye : one, window ? ahead : mid, level, sw, sh, 0, 0, 0.5f, 1, light);
    }
    glEnable(GL_BLEND); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    float pw, ph; psp_vr::panel_metres(&pw, &ph);
    if (s.hud) {
        const float rows = float(s.hud_h) * 480.f / float(std::max(1, s.hud_w));
        const bool apart = e.split || e.layers;
        for (int i = 0; i < (apart ? std::min(32, psp_vr::hud_parts()) : 1); i++) if (s.parts >> i & 1) {
            const psp_vr::HudPart& c = psp_vr::hud_part(i); int x, y; psp_vr::hud_cell(i, &x, &y);
            float pos[3] = {ahead[0], ahead[1], ahead[2]}, q[4] = {0, 0, 0, 1}, size[2] = {pw, ph};
            if (apart) psp_vr::hud_part_place(c, pos, q, size);
            quad(s.hud, eye, pos, q, size[0], size[1], float(x) / 480.f, 1.f - float(y + c.h) / rows, float(c.w) / 480.f, float(c.h) / rows, 1);
        }
    }
    if (s.panel) {
        if (!s.hud && !(s.scene && !room)) glDisable(GL_BLEND);   // (nothing the panel has to let through)
        float pos[3] = {ahead[0], ahead[1], ahead[2]}, q[4] = {0, 0, 0, 1}, size[2] = {pw, ph};
        if (e.layers) { float p2[3], q2[4], s2[2]; if (psp_vr::room_panel(p2, q2, s2)) { std::copy(p2, p2 + 3, pos); std::copy(q2, q2 + 4, q); std::copy(s2, s2 + 2, size); } }
        quad(s.panel, eye, pos, q, size[0], size[1], 0, 0, 1, 1, 1);
    }
    glDisable(GL_BLEND); glDepthMask(GL_TRUE);
    if (sc) glEnable(GL_SCISSOR_TEST);
    glBindTexture(GL_TEXTURE_2D, GLuint(tex0)); glActiveTexture(GLenum(unit0));
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(fb0)); glBindVertexArray(GLuint(vao0));
    return tex;
}
