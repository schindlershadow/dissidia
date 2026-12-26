// Grass blades (psp_grass.h). A blade stands still in a buffer of its own; the vertex shader shrinks it with distance and close to the camera, bends it in
// the wind (psp_wind.h) and presses it down where fighters are (psp_grass_push.h). Colour, light and state are those of the ground it grows from: one texel, at its root.
#include "psp_grass.h"
#include "psp_env_hot.h"
#include "psp_grass_push.h"
#include "psp_relief_height.h"
#include "psp_wind.h"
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

int ge_draw_recording();   // psp_ge_draw.cpp
namespace {
std::atomic<int> g_level{-1}, g_trees{-1};

const char* const k_decl = R"GLSL(
uniform vec4 u_wind;   // seconds, how far the grass is seen, how many pushes
uniform vec4 u_push[24];   // GrassPushes::at, force
uniform vec4 u_force[24];
)GLSL" PSP_WIND_GLSL;
// the share is psp_grass_share()
const char* const k_grow = R"GLSL(
    float shine = 1.0;
    {
        float d = length((u_view * vec4(wpos, 1.0)).xyz), t = a_weights0.x;
        float share = clamp((u_wind.y - d) / (0.75 * u_wind.y), 0.0, 1.0);
        float grown = clamp((share - a_weights0.y) * 8.0, 0.0, 1.0) * smoothstep(0.8, 2.2, d);
        vec3 off = a_normal * grown; off.xz *= 1.0 + 0.03 * d;   // fewer blades far away, but wider ones
        float h = off.y, down = 0.0; vec2 away = vec2(0.0);   // pressed down, away from what presses
        for (int i = 0; i < int(u_wind.z); ++i) {
            vec2 to = wpos.xz - u_push[i].xz; float l = length(to), r = u_push[i].w; bool ring = u_force[i].y > 0.5;
            if (l >= r) continue;
            float f = u_force[i].x * (1.0 - smoothstep(ring ? r * 0.8 : r * 0.35, r, l)) * (ring ? smoothstep(r * 0.4, r * 0.8, l) : 1.0) * (1.0 - smoothstep(0.6, 1.5, abs(wpos.y - u_push[i].y)));
            away += to / max(l, 0.05) * f; down = max(down, f);
        }
        float own = a_weights0.y * 40.0, gust = wind_gust(wpos.x, wpos.z, u_wind.x - 0.4 * fract(own));   // each blade a little later than the next
        float bend = (0.08 + 1.05 * gust + (0.06 + 0.2 * gust) * wind_rustle(wpos.x, wpos.z, u_wind.x, own)) * (1.0 - 0.75 * down);
        off.y = h * (1.0 - 0.35 * t * bend * bend) * (1.0 - 0.93 * down);
        off.xz += WIND * (h * t * bend) + away / max(length(away), 1.0) * h * 0.95;
        shine += 0.4 * t * gust * (1.0 - down);   // a bent blade shows its flat side to the sky: gusts are seen from afar
        wpos += off; n = vec3(0.0, 1.0, 0.0);
    }
)GLSL";

// Leaves (GeGrass::leaves). Branch and sprig move by the same smooth numbers of their place, so they stay together; the sprigs' own tips a little more.
const char* const k_leaf_decl = R"GLSL(
uniform vec4 u_wind;   // seconds, how far the sprigs are seen, how solid
)GLSL" PSP_WIND_GLSL;
const char* const k_leaf_grow = R"GLSL(
    {
        float d = length((u_view * vec4(wpos, 1.0)).xyz), t = a_weights0.x, flex = floor(a_weights0.y) / 255.0, own = fract(a_weights0.y);
        float share = clamp((u_wind.y - d) / (0.75 * u_wind.y), 0.0, 1.0), gust = wind_gust(wpos.x, wpos.z, u_wind.x - 0.3);   // wood answers later than grass
        vec3 off = a_normal * clamp((share - own) * 8.0, 0.0, 1.0); float len = length(off) * t;
        float sway = flex * (0.04 + 0.42 * gust + 0.03 * wind_rustle(wpos.x, wpos.z, u_wind.x, wpos.y));
        off.xz += WIND * (len * (0.05 + 0.35 * gust)); off += vec3(-0.49, 0.6, 0.87) * (len * (0.03 + 0.07 * gust) * wind_rustle(wpos.x, wpos.z, u_wind.x, own * 3.0));
        wpos.xz += WIND * sway; wpos.y -= 0.3 * sway * sway; wpos += off;
    }
)GLSL";
// a card seen from its edge is a line: it goes. Its share of the screen's directions comes from the picture on it. Close to the camera, and in front of the
// player, a part of the points stays away
const char* const k_leaf_cut = R"GLSL(
        { vec2 jx = dFdx(tc), jy = dFdy(tc); float flat_on = abs(jx.x * jy.y - jx.y * jy.x) / max(dot(jx, jx) + dot(jy, jy), 1e-12);
          float solid = u_wind.z * smoothstep(1.0, 3.0, 1.0 / gl_FragCoord.w); ivec2 at = ivec2(gl_FragCoord.xy) & 3, lo = at & 1, hi = at >> 1;
          float dots = (float(((lo.x ^ lo.y) << 1 | lo.y) << 2 | (hi.x ^ hi.y) << 1 | hi.y) + 0.5) / 16.0;
          if (tex.a < 0.45 + 0.55 * (1.0 - smoothstep(0.04, 0.14, flat_on)) || dots > solid) discard;
          tex.a = 1.0; }
)GLSL";

struct Prog { GLuint id = 0; bool tried = false; ShaderUniforms u{}; GLint wind = -1, push = -1, force = -1; } g_prog, g_leaf_prog;
const Prog& program(bool leaves) {
    Prog& p = leaves ? g_leaf_prog : g_prog; if (p.tried) return p;
    p.tried = true;
    std::string s = ge_shader_vertex_body(); const std::string at = "    vec3 wpos = (u_world * vec4(p, 1.0)).xyz;\n", decl = "uniform int u_xform;\n", colour = "    v_color = col;\n";
    const size_t a = s.find(at); if (a == std::string::npos || s.find(decl) == std::string::npos || s.find(colour) == std::string::npos) { std::fprintf(stderr, "[GRASS] the uber-shader changed: no grass\n"); return p; }
    if (!leaves) s.insert(s.find(colour) + colour.size(), "    v_color.rgb *= shine;\n");
    s.insert(a + at.size(), leaves ? k_leaf_grow : k_grow); s.insert(s.find(decl), leaves ? k_leaf_decl : k_decl);
    const char* const vsrc[2] = {ge_shader_vertex_version(), s.c_str()}; std::string fs = ge_shader_fragment_body(); const std::string smp = "texture(u_texture, tc)";   // the ground's colour around the root, not one speck of it
    if (const size_t t = fs.find(";", fs.find(smp)), q = fs.find("uniform bool u_texture_enable;"); leaves && t != std::string::npos && q != std::string::npos) { fs.insert(t + 1, k_leaf_cut); fs.insert(q, "uniform vec4 u_wind;\n"); }
    else if (const size_t t = fs.find(smp); t != std::string::npos) fs.replace(t, smp.size(), "textureLod(u_texture, tc, max(log2(float(textureSize(u_texture, 0).x) / 64.0), 0.0))");
    const char* const fsrc[2] = {ge_shader_vertex_version(), fs.c_str()};
    const GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), id = glCreateProgram();
    glShaderSource(v, 2, vsrc, nullptr); glCompileShader(v); glShaderSource(f, 2, fsrc, nullptr); glCompileShader(f);
    glAttachShader(id, v); glAttachShader(id, f); glLinkProgram(id);
    GLint good = 0; glGetProgramiv(id, GL_LINK_STATUS, &good);
    if (!good) { char log[512] = ""; glGetProgramInfoLog(id, sizeof log, nullptr, log); if (!log[0]) glGetShaderInfoLog(v, sizeof log, nullptr, log); std::fprintf(stderr, "[GRASS] the shader does not build:\n%s\n", log); glDeleteProgram(id); }
    else { p.id = id; ge_shader_query_locations(id, &p.u); p.wind = glGetUniformLocation(id, "u_wind"); p.push = glGetUniformLocation(id, "u_push"); p.force = glGetUniformLocation(id, "u_force"); }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

using Clock = std::chrono::steady_clock;
int (*g_walkers)(float*, int) = nullptr;
GrassPushes g_pushes; WindClock g_clock; float g_wind = 0, g_wind_was = 0, g_was_at[PSP_GRASS_PUSHES][4], g_was_force[PSP_GRASS_PUSHES][4];   // of this picture: every draw of it, and the second one for the ambient occlusion, has the same
void next_picture() {
    static double last = 0; const double now = g_clock.t; g_wind = float(std::fmod(now, PSP_WIND_WRAP));
    float p[24]; const int n = g_walkers ? g_walkers(p, 8) : 0;
    const GrassPushes was = g_pushes; g_pushes.step(p, n, float(now - last), psp_grass_level() * 8);
    g_wind_was = g_wind - float(std::clamp(now - last, 0.0, 0.1)); last = now;
    for (int i = 0; i < g_pushes.n; i++) {   // the same push on the picture before; a new one grows where it is
        int k = -1; float best = 4;
        for (int j = 0; j < was.n; j++) if (was.force[j][1] == g_pushes.force[i][1]) if (const float d = std::hypot(was.at[j][0] - g_pushes.at[i][0], was.at[j][2] - g_pushes.at[i][2]) + std::fabs(was.at[j][3] - g_pushes.at[i][3]); d < best) { best = d; k = j; }
        std::memcpy(g_was_at[i], k < 0 ? g_pushes.at[i] : was.at[k], 16); std::memcpy(g_was_force[i], k < 0 ? g_pushes.force[i] : was.force[k], 16); if (k < 0) g_was_force[i][0] = 0;
    }
}

void set_pushes(const Prog& p) { if (g_pushes.n) { glUniform4fv(p.push, g_pushes.n, g_pushes.at[0]); glUniform4fv(p.force, g_pushes.n, g_pushes.force[0]); vkgl::take_prev_uniform(p.push, g_was_at[0], g_pushes.n * 4); vkgl::take_prev_uniform(p.force, g_was_force[0], g_pushes.n * 4); } }
struct Buf {   // sent: its bytes that are on the graphics card
    GLuint vbo = 0, vao = 0; Clock::time_point used; size_t sent = 0; uint64_t pass = ~0ull; float view[12] = {}, proj[16] = {};
};
std::unordered_map<uint32_t, Buf> g_buf;   // by GeGrass::id
struct Range { uint32_t first, last; GLsizei n; size_t at; bool pressed; };
struct Done { GeState state; GeXform3D x; float world[12], view[12], proj[16]; GLuint vao; float far; bool leaves; std::vector<Range> ranges; bool moved = false; GeXform3D was; float was_world[12], was_view[12], was_proj[16]; int late = -1; };   // was, late: recorded for replay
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
// those nobody stands near first: they go without the loop over the pushes
void draw_ranges(const Prog& p, float far, const std::vector<Range>& ranges, float solid) {
    for (const bool pressed : {false, true}) {
        if (std::none_of(ranges.begin(), ranges.end(), [&](const Range& r) { return r.pressed == pressed; })) continue;
        const float w[3] = {g_wind_was, far, &p == &g_leaf_prog ? solid : pressed ? float(g_pushes.n) : 0.0f};
        glUniform4f(p.wind, g_wind, w[1], w[2], 0); vkgl::take_prev_uniform(p.wind, w, 3); if (pressed) set_pushes(p);
        for (const Range& r : ranges) if (r.pressed == pressed) glDrawRangeElements(GL_TRIANGLES, r.first, r.last, r.n, GL_UNSIGNED_INT, reinterpret_cast<const void*>(r.at));
    }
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
int psp_grass_level() { return level_of(g_level, g_level < 0 ? ENV_HOT("PSPRECOMP_GRASS") : nullptr, "GRASS"); }
double psp_wind_now() { return g_clock.t; }
void psp_wind_next() {
    static const char* const fixed = ENV_HOT("PSPRECOMP_WIND_STEP");   // ms a picture, for films and measurements; a recording is slower than the game
    g_clock.advance(std::chrono::duration<double>(Clock::now().time_since_epoch()).count(), fixed ? float(std::atof(fixed) / 1000) : ge_draw_recording() ? 1.0f / 60 : 0.0f);
}
int psp_trees_level() { return level_of(g_trees, g_trees < 0 ? ENV_HOT("PSPRECOMP_TREES") : nullptr, "TREES"); }
void psp_trees_set_level(int level) { g_trees.store(std::clamp(level, 0, 3)); }
void psp_grass_set_walkers(int (*fn)(float*, int)) { g_walkers = fn; }
void psp_grass_set_level(int level) { g_level.store(std::clamp(level, 0, 3)); }

void psp_grass_drop() {
    for (auto& [id, b] : g_buf) { glDeleteVertexArrays(1, &b.vao); glDeleteBuffers(1, &b.vbo); }
    g_buf.clear(); g_done.clear();
}

void psp_grass_draw(const GeGrass& g, const GeState& state, const GeXform3D& x, bool alpha_double, float alpha_override, uint64_t pass, float fade, const GeGrassTake& take) {
    if (const auto b = g_buf.find(g.id); b != g_buf.end() && b->second.pass == pass && !std::memcmp(b->second.view, x.view, 48) && !std::memcmp(b->second.proj, x.proj, 64)) return;
    static uint64_t last = ~0ull; static size_t room = 0;
    if (pass >> 32 != last >> 32) next_picture();
    if (pass != last) {
        static const bool log = ENV_HOT("PSPRECOMP_STAGE_MESH_LOG") != nullptr; static uint32_t passes = 0;
        if (log && ++passes % 120 == 0) std::fprintf(stderr, "[GRASS] %zu blades drawn, %zu vertices\n", g_drawn, g_corners);
        last = pass; g_drawn = g_corners = 0; room = 4u << 20; g_done.clear();
    }   // new blades come in over a few pictures: 90 MB at once took 50 ms
    size_t there = 0;   // corners
    struct Eye { float at[3], plane[5][4]; } eyes[2]; const int cams = take.was ? 2 : 1;   // the camera, and the sides and the front of what it sees, in the world; replayed pictures lie between two cameras
    for (int e = 0; e < cams; e++) {
        const float *V = e ? take.was->view : x.view, *P = e ? take.was->proj : x.proj; float full[16]; auto& plane = eyes[e].plane;
        for (int i = 0; i < 3; i++) eyes[e].at[i] = -(V[i * 3] * V[9] + V[i * 3 + 1] * V[10] + V[i * 3 + 2] * V[11]);
        for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) full[c * 4 + r] = (P[r] * V[c * 3] + P[4 + r] * V[c * 3 + 1] + P[8 + r] * V[c * 3 + 2] + (c == 3 ? P[12 + r] : 0.0f)) * (r < 2 ? take.seen[r] : 1.0f);
        for (int k = 0; k < 5; k++) {
            for (int c = 0; c < 4; c++) plane[k][c] = full[c * 4 + 3] + (k == 4 ? 0.0f : k & 1 ? -full[c * 4 + k / 2] : full[c * 4 + k / 2]);
            const float l = std::sqrt(plane[k][0] * plane[k][0] + plane[k][1] * plane[k][1] + plane[k][2] * plane[k][2]); for (float& c : plane[k]) c /= std::max(l, 1e-9f);
        }
    }
    const auto near = [](const GeGrassCell& c) { for (int i = 0; i < g_pushes.n; i++) if (const float* a = g_pushes.at[i]; std::hypot(a[0] - c.mid[0], a[2] - c.mid[2]) < c.r + a[3]) return true; return false; };
    bool ready = false; const size_t tri = g.corners == 5 ? 9 : 3; size_t drawn = 0;
    for (const GeGrassCell& c : g.cells) {
        float d = 1e9f; bool seen = false;
        for (int e = 0; e < cams; e++) {
            const float* eye = eyes[e].at; d = std::min(d, std::sqrt((c.mid[0] - eye[0]) * (c.mid[0] - eye[0]) + (c.mid[1] - eye[1]) * (c.mid[1] - eye[1]) + (c.mid[2] - eye[2]) * (c.mid[2] - eye[2])) - c.r);
            bool in = true; for (const auto& p : eyes[e].plane) in = in && p[0] * c.mid[0] + p[1] * c.mid[1] + p[2] * c.mid[2] + p[3] > -c.r;
            seen = seen || in;
        }
        const uint32_t n = g.leaves && !c.first ? c.count : uint32_t(std::ceil(psp_grass_share(std::max(d, 0.0f), g.far) * float(c.count))); if (!n) continue;   // a tree's branches always
        if (!seen) continue;
        if (!ready) {
            const Prog& p = program(g.leaves); if (!p.id) { if (g.leaves) psp_trees_set_level(0); return; }   // no sprigs: the game's branches again
            ready = true; Buf& b = bind_buffer(g); b.pass = pass; std::memcpy(b.view, x.view, 48); std::memcpy(b.proj, x.proj, 64);
            const size_t left = g.v.size() * sizeof(GeGrassVertex) - b.sent;
            if (const size_t n = g.leaves ? left : std::min(room, left)) {   // behind everything that is drawn already; a tree at once, its branches are in it
                glBindBuffer(GL_COPY_WRITE_BUFFER, b.vbo); const char* from = reinterpret_cast<const char*>(g.v.data()) + b.sent;
                if (void* to = glMapBufferRange(GL_COPY_WRITE_BUFFER, GLintptr(b.sent), GLsizeiptr(n), GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) { std::memcpy(to, from, n); glUnmapBuffer(GL_COPY_WRITE_BUFFER); }
                else glBufferSubData(GL_COPY_WRITE_BUFFER, GLintptr(b.sent), GLsizeiptr(n), from);
                b.sent += n; room -= std::min(room, n);
            }
            there = b.sent / sizeof(GeGrassVertex); glUseProgram(p.id); ge_shader_note_external_program();
            ge_shader_upload_to(p.u, state, &x, alpha_double); ge_shader_set_xform_prev(take.was); ge_shader_set_late(take.late >= 0, std::max(take.late, 0));
            ge_shader_eyes_to(p.id); glUniform4f(p.u.u_tex_remap, 1.0f, 1.0f, 0.0f, 0.0f);
            if (p.u.u_color_test_enable >= 0) glUniform1i(p.u.u_color_test_enable, 0);
            if (p.u.u_alpha_override >= 0) glUniform1f(p.u.u_alpha_override, alpha_override >= 0.0f ? alpha_override + 1.0f : 0.0f);
            Done& o = g_done.emplace_back(); o.state = state; o.x = x; o.vao = b.vao; o.far = g.far; o.leaves = g.leaves; if (g.leaves && p.u.u_alpha_test_enable >= 0) glUniform1i(p.u.u_alpha_test_enable, 0);   // the shader cuts
            std::memcpy(o.world, x.world, 48); std::memcpy(o.view, x.view, 48); std::memcpy(o.proj, x.proj, 64);   // x only points at the caller's
            o.late = take.late; o.moved = take.was != nullptr;
            if (o.moved) { o.was = *take.was; std::memcpy(o.was_world, o.was.world, 48); std::memcpy(o.was_view, o.was.view, 48); std::memcpy(o.was_proj, o.was.proj, 64); }
        }
        if (size_t(c.first + n) * size_t(g.corners) > there) continue;
        const Range r{c.first * uint32_t(g.corners), (c.first + n) * uint32_t(g.corners) - 1, GLsizei(n * tri), size_t(c.first) * tri * 4, !g.leaves && near(c)};
        g_done.back().ranges.push_back(r);
        drawn += n;
    }
    if (ready) draw_ranges(g.leaves ? g_leaf_prog : g_prog, g.far, g_done.back().ranges, fade);
    g_drawn += drawn; g_corners += drawn * size_t(g.corners);
}

bool psp_grass_draw_again(const float view[12]) {
    const Prog& p = g_prog; bool any = false; if (!p.id) return false;
    for (Done& d : g_done) {
        if (d.leaves || d.ranges.empty() || std::memcmp(d.view, view, 48)) continue;
        d.x.world = d.world; d.x.view = d.view; d.x.proj = d.proj;
        d.state.texture_enable = d.state.alpha_test_enable = false;   // only where they are counts
        glUseProgram(p.id); ge_shader_upload_to(p.u, d.state, &d.x, false); ge_shader_eyes_to(p.id);
        d.was.world = d.was_world; d.was.view = d.was_view; d.was.proj = d.was_proj;
        ge_shader_set_xform_prev(d.moved ? &d.was : nullptr); ge_shader_set_late(d.late >= 0, std::max(d.late, 0));
        if (p.u.u_color_test_enable >= 0) glUniform1i(p.u.u_color_test_enable, 0);
        glBindVertexArray(d.vao); any = true;
        draw_ranges(p, d.far, d.ranges, 1);
    }
    return any;
}
