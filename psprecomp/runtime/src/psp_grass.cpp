// Grass blades (psp_grass.h). A blade stands still in a buffer of its own; the vertex shader shrinks it with distance and close to the camera and bends
// it in the wind, from the clock of the drawing alone. Colour, light and state are those of the ground it grows from: one texel, at its root.
#include "psp_grass.h"
#include "psp_env_hot.h"
#include "psp_relief_height.h"
#include "vk/vkgl.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

namespace {
std::atomic<int> g_level{-1};

const char* const k_decl = R"GLSL(
uniform vec3 u_wind;   // seconds, how far the grass is seen, 0
)GLSL";
// the share is psp_grass_share()
const char* const k_grow = R"GLSL(
    {
        float d = length((u_view * vec4(wpos, 1.0)).xyz), t = a_weights0.x;
        float share = clamp((u_wind.y - d) / (0.75 * u_wind.y), 0.0, 1.0);
        float grown = clamp((share - a_weights0.y) * 8.0, 0.0, 1.0) * smoothstep(0.8, 2.2, d);
        vec3 off = a_normal * grown; off.xz *= 1.0 + 0.03 * d;   // fewer blades far away, but wider ones
        float gust = sin(u_wind.x * 1.3 + wpos.x * 0.45 + wpos.z * 0.3), rustle = sin(u_wind.x * 3.1 + a_weights0.y * 40.0 + wpos.x * 1.7);
        off.xz += t * t * a_normal.y / max(t, 0.01) * grown * (vec2(0.8, 0.45) * (0.12 + 0.16 * gust) + vec2(0.05, -0.06) * rustle);
        wpos += off; n = vec3(0.0, 1.0, 0.0);
    }
)GLSL";

struct Prog { GLuint id = 0; bool tried = false; ShaderUniforms u{}; GLint wind = -1; } g_prog;
const Prog& program() {
    Prog& p = g_prog; if (p.tried) return p;
    p.tried = true;
    std::string s = ge_shader_vertex_body(); const std::string at = "    vec3 wpos = (u_world * vec4(p, 1.0)).xyz;\n", decl = "uniform int u_xform;\n";
    const size_t a = s.find(at); if (a == std::string::npos || s.find(decl) == std::string::npos) { std::fprintf(stderr, "[GRASS] the uber-shader changed: no grass\n"); return p; }
    s.insert(a + at.size(), k_grow); s.insert(s.find(decl), k_decl);
    const char* const vsrc[2] = {ge_shader_vertex_version(), s.c_str()}; std::string fs = ge_shader_fragment_body(); const std::string smp = "texture(u_texture, tc)";   // the ground's colour around the root, not one speck of it
    if (const size_t t = fs.find(smp); t != std::string::npos) fs.replace(t, smp.size(), "textureLod(u_texture, tc, max(log2(float(textureSize(u_texture, 0).x) / 64.0), 0.0))");
    const char* const fsrc[2] = {ge_shader_vertex_version(), fs.c_str()};
    const GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), id = glCreateProgram();
    glShaderSource(v, 2, vsrc, nullptr); glCompileShader(v); glShaderSource(f, 2, fsrc, nullptr); glCompileShader(f);
    glAttachShader(id, v); glAttachShader(id, f); glLinkProgram(id);
    GLint good = 0; glGetProgramiv(id, GL_LINK_STATUS, &good);
    if (!good) { char log[512] = ""; glGetShaderInfoLog(v, sizeof log, nullptr, log); std::fprintf(stderr, "[GRASS] the shader does not build:\n%s\n", log); glDeleteProgram(id); }
    else { p.id = id; ge_shader_query_locations(id, &p.u); p.wind = glGetUniformLocation(id, "u_wind"); }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

using Clock = std::chrono::steady_clock;
struct Buf {   // sent: its bytes that are on the graphics card
    GLuint vbo = 0, vao = 0; Clock::time_point used; size_t sent = 0; uint64_t pass = ~0ull; float view[12] = {}, proj[16] = {};
};
std::unordered_map<uint32_t, Buf> g_buf;   // by GeGrass::id
struct Range { uint32_t first, last; GLsizei n; size_t at; };
struct Done { GeState state; GeXform3D x; float world[12], view[12], proj[16]; GLuint vao; float wind[2]; std::vector<Range> ranges; };
std::vector<Done> g_done;   // drawn in this picture (psp_grass_draw_again)
size_t g_drawn = 0, g_corners = 0;   // in this picture, for the log
GLuint g_ibo[2] = {}; size_t g_ibo_n[2] = {};   // one blade after the other, 3 and 5 corners; the blades there is room for
GLuint blade_index(int kind, size_t blades) {
    if (blades <= g_ibo_n[kind]) return g_ibo[kind];
    psp_grass_drop();   // their vertex arrays name the old one
    const size_t n = std::max({blades, g_ibo_n[kind] * 2, size_t(32768)}); std::vector<uint32_t> i; i.reserve(n * 9);
    for (uint32_t b = 0; b < n; b++) if (kind) { const uint32_t o = b * 5; for (uint32_t k : {0, 1, 2, 2, 1, 3, 2, 3, 4}) i.push_back(o + k); } else for (uint32_t k = 0; k < 3; k++) i.push_back(b * 3 + k);
    if (g_ibo[kind]) glDeleteBuffers(1, &g_ibo[kind]);
    glGenBuffers(1, &g_ibo[kind]); glBindBuffer(GL_COPY_WRITE_BUFFER, g_ibo[kind]); glBufferData(GL_COPY_WRITE_BUFFER, GLsizeiptr(i.size() * 4), i.data(), GL_STATIC_DRAW);
    g_ibo_n[kind] = n; return g_ibo[kind];
}
Buf& bind_buffer(const GeGrass& g) {
    const GLuint ibo = blade_index(g.corners == 5, g.v.size() / size_t(g.corners));
    if (const auto it = g_buf.find(g.id); it != g_buf.end()) { it->second.used = Clock::now(); glBindVertexArray(it->second.vao); return it->second; }
    const auto now = Clock::now();   // more of the stage came in, its blades were made again: the ones before are out of use
    for (auto it = g_buf.begin(); it != g_buf.end();) if (now - it->second.used > std::chrono::seconds(5)) { glDeleteVertexArrays(1, &it->second.vao); glDeleteBuffers(1, &it->second.vbo); it = g_buf.erase(it); } else ++it;
    Buf b; b.used = now; glGenVertexArrays(1, &b.vao); glBindVertexArray(b.vao); glGenBuffers(1, &b.vbo); glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(g.v.size() * sizeof(GeGrassVertex)), nullptr, GL_STATIC_DRAW);
    const auto at = [](GLuint loc, GLint n, GLenum type, GLboolean unit, size_t o) { glVertexAttribPointer(loc, n, type, unit, sizeof(GeGrassVertex), reinterpret_cast<const void*>(o)); glEnableVertexAttribArray(loc); };
    at(0, 3, GL_FLOAT, GL_FALSE, offsetof(GeGrassVertex, root)); at(1, 2, GL_FLOAT, GL_FALSE, offsetof(GeGrassVertex, uv)); at(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(GeGrassVertex, color));
    at(3, 3, GL_FLOAT, GL_FALSE, offsetof(GeGrassVertex, off)); at(4, 2, GL_FLOAT, GL_FALSE, offsetof(GeGrassVertex, up));   // .x up, .y rank
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    return g_buf[g.id] = b;
}
}  // namespace

int psp_grass_level() {
    int v = g_level.load(std::memory_order_relaxed);
    if (v >= 0) return v;
    if (const char* e = ENV_HOT("PSPRECOMP_GRASS"); e && e[0]) v = std::clamp(std::atoi(e), 0, 3);
    else {
#ifdef __ANDROID__
        v = psp_relief_default(true, false);
#else
        vkgl::DeviceInfo d; const bool vk = vkgl::device_info(&d);
        if (!vk && vkgl::active()) return 0;   // asked before the device is up
        v = psp_relief_default(false, vk && d.discrete);
#endif
    }
    g_level.store(v);
    std::fprintf(stderr, "[GRASS] level %d\n", v);
    return v;
}
void psp_grass_set_level(int level) { g_level.store(std::clamp(level, 0, 3)); }

void psp_grass_drop() {
    for (auto& [id, b] : g_buf) { glDeleteVertexArrays(1, &b.vao); glDeleteBuffers(1, &b.vbo); }
    g_buf.clear(); g_done.clear();
}

void psp_grass_draw(const GeGrass& g, const GeState& state, const GeXform3D& x, bool alpha_double, float alpha_override, uint64_t pass) {
    if (const auto b = g_buf.find(g.id); b != g_buf.end() && b->second.pass == pass && !std::memcmp(b->second.view, x.view, 48) && !std::memcmp(b->second.proj, x.proj, 64)) return;
    static uint64_t last = ~0ull; static size_t room = 0;
    if (pass != last) {
        static const bool log = ENV_HOT("PSPRECOMP_STAGE_MESH_LOG") != nullptr; static uint32_t passes = 0;
        if (log && ++passes % 120 == 0) std::fprintf(stderr, "[GRASS] %zu blades drawn, %zu vertices\n", g_drawn, g_corners);
        last = pass; g_drawn = g_corners = 0; room = 4u << 20; g_done.clear();
    }   // new blades come in over a few pictures: 90 MB at once took 50 ms
    size_t there = 0;   // corners
    float eye[3], full[16], plane[5][4];   // the camera, and the sides and the front of what it sees, in the world
    const float *V = x.view, *P = x.proj;
    for (int i = 0; i < 3; i++) eye[i] = -(V[i * 3] * V[9] + V[i * 3 + 1] * V[10] + V[i * 3 + 2] * V[11]);
    for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) full[c * 4 + r] = P[r] * V[c * 3] + P[4 + r] * V[c * 3 + 1] + P[8 + r] * V[c * 3 + 2] + (c == 3 ? P[12 + r] : 0.0f);
    for (int k = 0; k < 5; k++) {
        for (int c = 0; c < 4; c++) plane[k][c] = full[c * 4 + 3] + (k == 4 ? 0.0f : k & 1 ? -full[c * 4 + k / 2] : full[c * 4 + k / 2]);
        const float l = std::sqrt(plane[k][0] * plane[k][0] + plane[k][1] * plane[k][1] + plane[k][2] * plane[k][2]); for (float& c : plane[k]) c /= std::max(l, 1e-9f);
    }
    bool ready = false; const size_t tri = g.corners == 5 ? 9 : 3; size_t drawn = 0;
    for (const GeGrassCell& c : g.cells) {
        const float d = std::sqrt((c.mid[0] - eye[0]) * (c.mid[0] - eye[0]) + (c.mid[1] - eye[1]) * (c.mid[1] - eye[1]) + (c.mid[2] - eye[2]) * (c.mid[2] - eye[2])) - c.r;
        const uint32_t n = uint32_t(std::ceil(psp_grass_share(std::max(d, 0.0f), g.far) * float(c.count))); if (!n) continue;
        bool seen = true; for (const auto& p : plane) seen = seen && p[0] * c.mid[0] + p[1] * c.mid[1] + p[2] * c.mid[2] + p[3] > -c.r;
        if (!seen) continue;
        if (!ready) {
            const Prog& p = program(); if (!p.id) return;
            ready = true; Buf& b = bind_buffer(g); b.pass = pass; std::memcpy(b.view, x.view, 48); std::memcpy(b.proj, x.proj, 64);
            if (const size_t n = std::min(room, g.v.size() * sizeof(GeGrassVertex) - b.sent)) {   // behind everything that is drawn already
                glBindBuffer(GL_COPY_WRITE_BUFFER, b.vbo); const char* from = reinterpret_cast<const char*>(g.v.data()) + b.sent;
                if (void* to = glMapBufferRange(GL_COPY_WRITE_BUFFER, GLintptr(b.sent), GLsizeiptr(n), GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) { std::memcpy(to, from, n); glUnmapBuffer(GL_COPY_WRITE_BUFFER); }
                else glBufferSubData(GL_COPY_WRITE_BUFFER, GLintptr(b.sent), GLsizeiptr(n), from);
                b.sent += n; room -= n;
            }
            there = b.sent / sizeof(GeGrassVertex); glUseProgram(p.id); ge_shader_note_external_program();
            ge_shader_upload_to(p.u, state, &x, alpha_double);
            glUniform4f(p.u.u_tex_remap, 1.0f, 1.0f, 0.0f, 0.0f);
            if (p.u.u_color_test_enable >= 0) glUniform1i(p.u.u_color_test_enable, 0);
            if (p.u.u_alpha_override >= 0) glUniform1f(p.u.u_alpha_override, alpha_override >= 0.0f ? alpha_override + 1.0f : 0.0f);
            static const auto t0 = Clock::now(); const double s = std::chrono::duration<double>(Clock::now() - t0).count();
            const float at = float(std::fmod(s, 20 * 6.283185307179586)); glUniform3f(p.wind, at, g.far, 0.0f);   // 20 turns: both waves are whole there (1.3 and 3.1 a second)
            Done& o = g_done.emplace_back(); o.state = state; o.x = x; o.vao = b.vao; o.wind[0] = at; o.wind[1] = g.far;
            std::memcpy(o.world, x.world, 48); std::memcpy(o.view, x.view, 48); std::memcpy(o.proj, x.proj, 64);   // x only points at the caller's
        }
        if (size_t(c.first + n) * size_t(g.corners) > there) continue;
        const Range r{c.first * uint32_t(g.corners), (c.first + n) * uint32_t(g.corners) - 1, GLsizei(n * tri), size_t(c.first) * tri * 4};
        glDrawRangeElements(GL_TRIANGLES, r.first, r.last, r.n, GL_UNSIGNED_INT, reinterpret_cast<const void*>(r.at)); g_done.back().ranges.push_back(r);
        drawn += n;
    }
    g_drawn += drawn; g_corners += drawn * size_t(g.corners);
}

bool psp_grass_draw_again(const float view[12]) {
    const Prog& p = g_prog; bool any = false; if (!p.id) return false;
    for (Done& d : g_done) {
        if (d.ranges.empty() || std::memcmp(d.view, view, 48)) continue;
        d.x.world = d.world; d.x.view = d.view; d.x.proj = d.proj;
        d.state.texture_enable = d.state.alpha_test_enable = false;   // only where they are counts
        glUseProgram(p.id); ge_shader_upload_to(p.u, d.state, &d.x, false); glUniform3f(p.wind, d.wind[0], d.wind[1], 0.0f);
        if (p.u.u_color_test_enable >= 0) glUniform1i(p.u.u_color_test_enable, 0);
        glBindVertexArray(d.vao); any = true;
        for (const Range& r : d.ranges) glDrawRangeElements(GL_TRIANGLES, r.first, r.last, r.n, GL_UNSIGNED_INT, reinterpret_cast<const void*>(r.at));
    }
    return any;
}
