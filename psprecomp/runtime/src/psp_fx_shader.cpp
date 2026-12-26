// psp_fx_shader.cpp -- GL side of the FX shader overrides (psp_fx_shader.h,
// FX_SHADERS.md): compile the manifest's programs, load their PNG textures,
// bind program + uniforms + textures for a matching batch, GPU timing.
// Render thread only. Nothing here runs when there is no manifest:
// psp_fx_want_ids() is false and psp_ge_draw.cpp never calls in.
#include "psp_fx_shader.h"
#include "psp_env_hot.h"
#include "psp_platform.h"
#include "psp_ge.h"
#include "psp_ge_constants.h"
#include "psp_ge_shader.h"
#include "psp_tex_pack.h"
#include "psp_settings.h"
#include "hle/psp_hle_io.h"

#include "psp_gl.h"
#if defined(PSPRECOMP_HAVE_VKGL)
#include "vk/vkgl.h"
#endif
#include <sys/stat.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <deque>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace {

using Clock = std::chrono::steady_clock;

std::string (*g_provider)() = nullptr;
int g_want = -1;            // -1 undecided, 0 off, 1 manifest present
int g_log = 0;              // PSPRECOMP_FX_SHADER_LOG
bool g_reload = false;      // PSPRECOMP_FX_SHADER_RELOAD
std::string g_dir;
Clock::time_point g_t0;
bool g_loaded = false;
long long g_manifest_mtime = 0;   // signature: manifest + shader file mtimes

psp_fx::Registry g_reg;
psp_fx::AgeTracker g_ages;
std::unordered_set<uint64_t> g_first_logged;   // ids whose first match was logged (without PSPRECOMP_FX_SHADER_LOG)

struct ProgInfo {
    ShaderUniforms ge{};
    GLint time, ticks, age, age_ticks, life, progress, world, view, proj, camera, origin, screen_size,
        viewport, has_world, has_normal, screen, env_scale;
    std::unordered_map<std::string, GLint> named;
    GLint loc(const std::string& n, GLuint prog) {
        auto it = named.find(n);
        if (it != named.end()) return it->second;
        GLint l = glGetUniformLocation(prog, n.c_str());
        named[n] = l;
        return l;
    }
};
std::unordered_map<GLuint, ProgInfo> g_prog;

struct Tex { GLuint id = 0; bool ok = false; };
std::unordered_map<std::string, Tex> g_tex;   // by relative path
// A material map ("material": true texture), decoded on a worker the first time a draw wants it: 85 ms each on a phone, over a hundred in the NT mods.
struct MatPic {
    std::atomic<bool> done{false};   // the rest is the worker's until then
    std::string err;
    std::vector<uint8_t> rgba;       // full size, until get_tex uploads it
    int w = 0, h = 0;
    PspFxMaterialMap map;            // for the reflectivity mask
};
std::unordered_map<std::string, std::shared_ptr<MatPic>> g_mat_pics;   // by relative path
std::unordered_map<uint64_t, std::string> g_mat;   // texture-pack id -> path of its material map
uint32_t g_mat_gen = 0;
const PspModOption kMetalOpt{"HD Models: Metal Reflections",
    "On: the metal parts of an HD model with a material map (Dissidia NT fighters) reflect the stage, with ray-traced or screen-space reflections. Off: they are lit but reflect nothing.",
    "fighter_metal_refl", true};


// stats
uint64_t g_frames = 0, g_batches = 0, g_copies = 0;
std::unordered_set<uint64_t> g_seen_frame;      // hashes overridden this stats window
uint64_t g_screen_serial = 1, g_screen_done = 0;
GLuint g_screen_fbo_done = 0;
GLuint g_screen_tex_cached = 0;
int g_screen_w = 0, g_screen_h = 0;
Clock::time_point g_stats_t;
// GPU timing (log >= 2)
std::vector<GLuint> g_q_free, g_q_pending;
GLuint g_q_active = 0;
uint64_t g_gpu_ns = 0, g_gpu_n = 0;

double now_s() { return std::chrono::duration<double>(Clock::now() - g_t0).count(); }

bool env_off(const char* n) { const char* v = std::getenv(n); return v && v[0] == '0'; }

std::string resolve_dir() {
    if (const char* e = ENV_HOT("PSPRECOMP_FX_SHADERS_DIR")) if (*e) return e;
    if (g_provider) return g_provider();
    std::string ms0 = psp_io_ms0_host_path();
    while (ms0.size() > 1 && ms0.back() == '/') ms0.pop_back();
    size_t slash = ms0.find_last_of('/');
    return (slash == std::string::npos ? std::string(".") : ms0.substr(0, slash)) + "/mods/fx_shaders";
}

long long file_mtime(const std::string& p) {
    struct stat st;
    if (::stat(p.c_str(), &st) != 0) return -1;
return psp_plat::mtime_ns(st);
}

bool read_file(const std::string& path, std::string* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    *out = ss.str();
    return true;
}

void log_line(const std::string& m) { std::fprintf(stderr, "[FXSHADER] %s\n", m.c_str()); }

GLuint compile_stage(GLenum type, const char* const* src, int n, std::string* log) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, n, src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string l((size_t)std::max(len, 1), '\0');
        glGetShaderInfoLog(s, (GLsizei)l.size(), nullptr, &l[0]);
        *log += (type == GL_VERTEX_SHADER ? "vertex: " : "fragment: ") + std::string(l.c_str());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

unsigned compile_program(const psp_fx::ProgramSource& ps, std::string* log) {
    const char* vs[3] = {ge_shader_vertex_version(), "#define PSP_FX 1\n", ge_shader_vertex_body()};
    GLuint v = compile_stage(GL_VERTEX_SHADER, vs, 3, log);
    const char* fs[1] = {ps.frag.c_str()};
    GLuint f = v ? compile_stage(GL_FRAGMENT_SHADER, fs, 1, log) : 0;
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char l[2048] = {};
        glGetProgramInfoLog(p, sizeof l, nullptr, l);
        *log += std::string("link: ") + l;
        glDeleteProgram(p);
        return 0;
    }
    ProgInfo pi{};
    ge_shader_query_locations(p, &pi.ge);
    auto L = [&](const char* n) { return glGetUniformLocation(p, n); };
    pi.time = L("u_fx_time"); pi.ticks = L("u_fx_ticks"); pi.age = L("u_fx_age");
    pi.age_ticks = L("u_fx_age_ticks"); pi.life = L("u_fx_life_ticks"); pi.progress = L("u_fx_progress");
    pi.world = L("u_fx_world"); pi.view = L("u_fx_view"); pi.proj = L("u_fx_proj");
    pi.camera = L("u_fx_camera"); pi.origin = L("u_fx_origin"); pi.screen_size = L("u_fx_screen_size");
    pi.viewport = L("u_fx_viewport"); pi.has_world = L("u_fx_has_world"); pi.has_normal = L("u_fx_has_normal");
    pi.screen = L("u_fx_screen");
    pi.env_scale = L("u_fx_env_scale");
    g_prog[p] = std::move(pi);
    return p;
}

// Reads and decodes one material map. Its copy for the reflectivity mask is <= 256 texels a side (box filtered): the mask reads one
// value per triangle.
void decode_material(const std::string& file, MatPic& p) {
    std::string data;
    if (!read_file(file, &data)) p.err = "not found";
    else if (psp_png_decode_rgba((const uint8_t*)data.data(), data.size(), p.rgba, p.w, p.h, &p.err) && p.w > 0 && p.h > 0) {
        const int f = std::max(1, std::max(p.w, p.h) / 256), ow = std::max(1, p.w / f), oh = std::max(1, p.h / f);
        p.map.w = ow; p.map.h = oh; p.map.rgba.assign(size_t(ow) * oh * 4, 0);
        for (int y = 0; y < oh; y++)
            for (int x = 0; x < ow; x++)
                for (int c = 0; c < 4; c++) {
                    unsigned s = 0;
                    for (int j = 0; j < std::min(f, p.h); j++)
                        for (int i = 0; i < std::min(f, p.w); i++) s += p.rgba[(size_t(y * f + j) * p.w + size_t(x * f + i)) * 4 + c];
                    p.map.rgba[(size_t(y) * ow + x) * 4 + c] = uint8_t(s / unsigned(std::min(f, p.h) * std::min(f, p.w)));
                }
    } else if (p.err.empty()) p.err = "empty picture";
    p.done.store(true, std::memory_order_release);
}

// The material map if it is decoded; null while a worker is still at it (PSPRECOMP_TEXPACK_ASYNC=0: decoded here, never null).
MatPic* material_pic(const std::string& rel) {
    std::shared_ptr<MatPic>& p = g_mat_pics[rel];
    if (!p) {
        p = std::make_shared<MatPic>();
        static const bool async = !env_off("PSPRECOMP_TEXPACK_ASYNC");
        if (!async) decode_material(g_dir + "/" + rel, *p);
        else {
            struct Pool { std::mutex mu; std::condition_variable cv; std::deque<std::pair<std::string, std::shared_ptr<MatPic>>> q; };
            static Pool* pool = [] {   // (leaked: the workers outlive static destruction)
                Pool* o = new Pool;
                for (int i = 0; i < 2; i++) std::thread([o] {
                    for (;;) {
                        std::unique_lock<std::mutex> lk(o->mu);
                        o->cv.wait(lk, [&] { return !o->q.empty(); });
                        auto job = std::move(o->q.front());
                        o->q.pop_front();
                        lk.unlock();
                        decode_material(job.first, *job.second);
                    }
                }).detach();
                return o;
            }();
            { std::lock_guard<std::mutex> lk(pool->mu); pool->q.emplace_back(g_dir + "/" + rel, p); }
            pool->cv.notify_one();
        }
    }
    return p->done.load(std::memory_order_acquire) ? p.get() : nullptr;
}

void load_materials() {
    g_mat.clear();
    g_mat_pics.clear();
    g_mat_gen++;
    for (const auto& d : g_reg.manifest().draws)
        for (const auto& tb : d.textures)
            if (tb.material) for (uint64_t h : d.hashes) g_mat[h] = tb.path;
    if (!g_mat.empty()) {
        static bool reg = false;
        if (!reg) { reg = true; psp_settings_add_mod_option(kMetalOpt); }
        log_line(std::to_string(g_mat.size()) + " texture(s) with a material map for the reflectivity mask" + (psp_mod_option_on(kMetalOpt) ? "" : " (Metal Reflections off)"));
    }
}

void unload() {
    for (unsigned p : g_reg.programs()) glDeleteProgram(p);
    for (auto& kv : g_tex) if (kv.second.id) glDeleteTextures(1, &kv.second.id);
    g_prog.clear();
    g_tex.clear();
    g_reg.clear();
    g_mat.clear();
    g_mat_pics.clear();
    g_mat_gen++;
    ge_shader_note_external_program();
}

// Reload signature: the manifest's and every referenced shader file's mtime.
long long files_signature() {
    long long sig = file_mtime(g_dir + "/manifest.json");
    for (const auto& d : g_reg.manifest().draws) {
        sig = sig * 31 + file_mtime(g_dir + "/" + d.frag);
        for (const auto& inc : d.includes) sig = sig * 31 + file_mtime(g_dir + "/" + inc);
    }
    return sig;
}

void load() {
    g_loaded = true;
    const std::string mpath = g_dir + "/manifest.json";
    g_manifest_mtime = file_mtime(mpath);
    std::string text, err;
    if (!read_file(mpath, &text)) { log_line("cannot read " + mpath + ": FX shaders off"); return; }
    psp_fx::Manifest m;
    if (!psp_fx::parse_manifest(text, m, &err)) {
        log_line("manifest.json: " + err + ": FX shaders off");
        return;
    }
    for (const auto& w : m.warnings) log_line("manifest: " + w);
    const auto t0 = Clock::now();
    const int n = g_reg.build(
        m,
        [](const std::string& rel, std::string* data) { return read_file(g_dir + "/" + rel, data); },
        compile_program,
        log_line);
    g_manifest_mtime = files_signature();
    load_materials();
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    char b[256];
    std::snprintf(b, sizeof b, "%s: %d of %zu override(s) ready, %zu program(s), compiled in %.1f ms",
                  mpath.c_str(), n, m.draws.size(), g_reg.programs().size(), ms);
    log_line(b);
    if (g_log)
        for (const auto& d : g_reg.manifest().draws)
            for (uint64_t h : d.hashes)
                if (const auto* bd = g_reg.match(h); bd && bd->entry == &d)
                    log_line("  " + psp_fx::hash_str(h) + " -> " + d.frag + " (" + d.name + ")");
}

GLuint get_tex(const psp_fx::TexBinding& tb) {
    const std::string& rel = tb.path;
    auto it = g_tex.find(rel);
    if (it != g_tex.end()) return it->second.id;
    Tex t;
    std::string data, err;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (tb.material) {
        MatPic* p = material_pic(rel);
        if (!p) return 0;   // (psp_fx_begin_batch waits for it)
        rgba = std::move(p->rgba); w = p->w; h = p->h; err = p->err;
    } else if (!read_file(g_dir + "/" + rel, &data)) err = "not found";
    else psp_png_decode_rgba((const uint8_t*)data.data(), data.size(), rgba, w, h, &err);
    if (rgba.empty()) {
        log_line("texture " + rel + ": " + err + " (sampler reads black)");
    } else {
        glGenTextures(1, &t.id);
        glBindTexture(GL_TEXTURE_2D, t.id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        t.ok = true;
        if (g_log) log_line("texture " + rel + " " + std::to_string(w) + "x" + std::to_string(h));
    }
    g_tex[rel] = t;
    return t.id;
}

// GE 4x3 column-major -> mat4 column-major.
void pad43(const float* m, float* o) {
    for (int c = 0; c < 4; c++) {
        o[c * 4 + 0] = m[c * 3 + 0];
        o[c * 4 + 1] = m[c * 3 + 1];
        o[c * 4 + 2] = m[c * 3 + 2];
        o[c * 4 + 3] = c == 3 ? 1.0f : 0.0f;
    }
}

}  // namespace

void psp_fx_set_dir_provider(std::string (*fn)()) { g_provider = fn; }

bool psp_fx_want_ids() {
    if (g_want >= 0) return g_want == 1;
    g_want = 0;
    g_t0 = Clock::now();
    g_stats_t = g_t0;
    if (const char* e = ENV_HOT("PSPRECOMP_FX_SHADER_LOG")) g_log = std::atoi(e);
    g_reload = ENV_HOT("PSPRECOMP_FX_SHADER_RELOAD") && !env_off("PSPRECOMP_FX_SHADER_RELOAD");
    if (env_off("PSPRECOMP_FX_SHADERS")) {
        std::fprintf(stderr, "[FXSHADER] disabled (PSPRECOMP_FX_SHADERS=0)\n");
        return false;
    }
    g_dir = resolve_dir();
    while (g_dir.size() > 1 && g_dir.back() == '/') g_dir.pop_back();
    // On only when the manifest has at least one enabled entry with a texture
    // id: otherwise texture binds compute no ids and draws never call in.
    std::string text, err;
    if (!read_file(g_dir + "/manifest.json", &text)) {
        if (g_log) std::fprintf(stderr, "[FXSHADER] no %s/manifest.json: off\n", g_dir.c_str());
        return false;
    }
    psp_fx::Manifest m;
    if (!psp_fx::parse_manifest(text, m, &err)) {
        std::fprintf(stderr, "[FXSHADER] %s/manifest.json: %s: off\n", g_dir.c_str(), err.c_str());
        return false;
    }
    size_t usable = 0;
    for (const auto& d : m.draws) if (d.enabled && !d.hashes.empty()) usable++;
    if (!usable) {
        std::fprintf(stderr, "[FXSHADER] %s/manifest.json has no enabled entry with a texture id yet: off\n",
                     g_dir.c_str());
        return false;
    }
    g_want = 1;
    std::fprintf(stderr, "[FXSHADER] %s/manifest.json: %zu override(s) listed (texture ids on)\n", g_dir.c_str(), usable);
    return true;
}

const PspFxMaterialMap* psp_fx_material_map(uint64_t tex_id) {
    if (!tex_id || g_want != 1) return nullptr;
    if (!g_loaded) load();
    if (g_mat.empty()) return nullptr;
    static const bool on = psp_mod_option_on(kMetalOpt);   // read once: the option takes effect at the next start
    if (!on) return nullptr;
    auto it = g_mat.find(tex_id);
    if (it == g_mat.end()) return nullptr;
    const MatPic* p = material_pic(it->second);
    return p && p->map.w ? &p->map : nullptr;
}
uint32_t psp_fx_material_generation() { return g_mat_gen; }

bool psp_fx_begin_batch(const PspFxDrawIn& in, PspFxDrawOut* out) {
    if (g_want != 1) return false;
    if (!g_loaded) load();
    if (!in.tex_id || g_reg.empty()) return false;
    const psp_fx::Registry::Bound* b = g_reg.match(in.tex_id);
    if (!b) return false;
    const psp_fx::DrawEntry& e = *b->entry;
    auto pit = g_prog.find(b->program);
    if (pit == g_prog.end()) return false;
    // A fighter's material maps are still being decoded: drawn without the override meanwhile, as its HD texture is not there yet either.
    bool ready = true;
    for (const auto& tb : e.textures) if (tb.material && !g_tex.count(tb.path) && !material_pic(tb.path)) ready = false;
    if (!ready) return false;
    ProgInfo& pi = pit->second;
    const GeState& st = *in.state;

    const double t = now_s();
    bool fresh = false;
    const float age_ticks = g_ages.touch(in.tex_id, t, e.gap_ticks, &fresh) + e.age_offset_ticks;
    if (fresh && !g_log && g_first_logged.insert(in.tex_id).second)
        // Once per override per run even without PSPRECOMP_FX_SHADER_LOG: any log shows whether the ids matched.
        log_line("first match " + psp_fx::hash_str(in.tex_id) + " " + e.name + " (" + e.frag + ", " +
                 (in.xform ? "gpu-transform" : "passthrough") + " draw)");
    if (fresh && g_log)
        log_line("match " + psp_fx::hash_str(in.tex_id) + " " + e.name + " (" + e.frag + "): new instance at t=" +
                 std::to_string(t) + "s, " + (in.xform ? "gpu-transform" : "passthrough") + " draw");
    g_batches++;
    g_seen_frame.insert(in.tex_id);

    glUseProgram(b->program);
    ge_shader_note_external_program();
    // GE 2*As emulation only applies while the game's own blend is used.
    ge_shader_upload_to(pi.ge, st, in.xform, in.alpha_double && e.blend == psp_fx::Blend::Game);

    auto u1f = [](GLint l, float v) { if (l >= 0) glUniform1f(l, v); };
    u1f(pi.time, (float)t);
    u1f(pi.ticks, (float)(t * 60.0));
    u1f(pi.age_ticks, age_ticks);
    u1f(pi.age, age_ticks / 60.0f);
    u1f(pi.life, e.life_ticks);
    u1f(pi.env_scale, (in.alpha_double && e.blend != psp_fx::Blend::Game) ? 2.0f : 1.0f);
    float prog = e.life_ticks > 0.0f ? age_ticks / e.life_ticks : 0.0f;
    u1f(pi.progress, prog < 0.0f ? 0.0f : (prog > 1.0f ? 1.0f : prog));
    float m4[16];
    pad43(st.world_matrix, m4);
    if (pi.world >= 0) glUniformMatrix4fv(pi.world, 1, GL_FALSE, m4);
    if (pi.origin >= 0) glUniform3f(pi.origin, st.world_matrix[9], st.world_matrix[10], st.world_matrix[11]);
    pad43(st.view_matrix, m4);
    if (pi.view >= 0) glUniformMatrix4fv(pi.view, 1, GL_FALSE, m4);
    if (pi.proj >= 0) glUniformMatrix4fv(pi.proj, 1, GL_FALSE, st.proj_matrix);
    if (pi.camera >= 0) {
        // view = R p + t  ->  eye = -R^T t (R columns are view_matrix[0..8]).
        const float* v = st.view_matrix;
        float c[3];
        for (int j = 0; j < 3; j++) c[j] = -(v[j * 3 + 0] * v[9] + v[j * 3 + 1] * v[10] + v[j * 3 + 2] * v[11]);
        glUniform3f(pi.camera, c[0], c[1], c[2]);
    }
#if defined(PSPRECOMP_HAVE_VKGL)
    if (in.take) {   // the late camera turn leaves these alone: view and eye stay a pair, so the light is the game frame's
        auto was = [](GLint l, const float* v, int n) { if (l >= 0) vkgl::take_prev_uniform(l, v, n); };
        const float d = fresh ? 0.0f : 1.0f / 30.0f;   // a game frame
        const float t0 = (float)t - d, k0 = t0 * 60.0f, a0 = age_ticks - d * 60.0f, a0s = a0 / 60.0f;
        const float p0 = e.life_ticks > 0.0f ? std::clamp(a0 / e.life_ticks, 0.0f, 1.0f) : 0.0f;
        was(pi.time, &t0, 1); was(pi.ticks, &k0, 1); was(pi.age_ticks, &a0, 1); was(pi.age, &a0s, 1); was(pi.progress, &p0, 1);
        const GeXform3D* const p = in.prev;
        float w[16], vw[16], c[3];
        if (p) {
            pad43(p->world, w); pad43(p->view, vw);
            for (int j = 0; j < 3; j++) c[j] = -(p->view[j * 3 + 0] * p->view[9] + p->view[j * 3 + 1] * p->view[10] + p->view[j * 3 + 2] * p->view[11]);
        }
        was(pi.world, p ? w : nullptr, 16); was(pi.origin, p ? p->world + 9 : nullptr, 3);
        was(pi.view, p ? vw : nullptr, 16); was(pi.proj, p ? p->proj : nullptr, 16); was(pi.camera, p ? c : nullptr, 3);
    }
#endif
    if (pi.screen_size >= 0) glUniform2f(pi.screen_size, (float)in.target_w, (float)in.target_h);
    if (pi.viewport >= 0) glUniform4f(pi.viewport, (float)in.vp[0], (float)in.vp[1], (float)in.vp[2], (float)in.vp[3]);
    if (pi.has_world >= 0) glUniform1i(pi.has_world, in.xform ? 1 : 0);
    if (pi.has_normal >= 0) glUniform1i(pi.has_normal, ge_vtype_nrm(st.vertex_type) != GE_VTYPE_NRM_NONE ? 1 : 0);

    for (const auto& uv : e.uniforms) {
        const GLint l = pi.loc(uv.name, b->program);
        if (l < 0) continue;
        switch (uv.n) {
        case 1: glUniform1f(l, uv.v[0]); break;
        case 2: glUniform2f(l, uv.v[0], uv.v[1]); break;
        case 3: glUniform3f(l, uv.v[0], uv.v[1], uv.v[2]); break;
        case 4: glUniform4f(l, uv.v[0], uv.v[1], uv.v[2], uv.v[3]); break;
        case 16: glUniformMatrix4fv(l, 1, GL_FALSE, uv.v); break;
        default: break;
        }
    }

    // Extra textures on units 1..n, the screen copy after them. Unit 0 keeps
    // the draw's own texture (bound by ge_texture_bind) and is left active.
    int unit = 1;
    for (const auto& tb : e.textures) {
        const GLint l = pi.loc(tb.uniform, b->program);
        if (l < 0) continue;
        glActiveTexture(GL_TEXTURE0 + unit);
        const GLuint id = get_tex(tb);
        glBindTexture(GL_TEXTURE_2D, id);
        if (id) {
            const GLint wrap = tb.clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        }
        glUniform1i(l, unit);
        unit++;
    }
    if (e.screen && pi.screen >= 0 && in.screen_copy) {
        glActiveTexture(GL_TEXTURE0 + unit);
        GLint cur_fbo = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &cur_fbo);
        // One copy per presented frame and render target: later overrides in
        // the same frame see the frame as it was at the first one.
        if (g_screen_done != g_screen_serial || g_screen_fbo_done != (GLuint)cur_fbo || !g_screen_tex_cached) {
            g_screen_tex_cached = in.screen_copy(&g_screen_w, &g_screen_h);
            g_screen_done = g_screen_serial;
            g_screen_fbo_done = (GLuint)cur_fbo;
            g_copies++;
        }
        glBindTexture(GL_TEXTURE_2D, g_screen_tex_cached);
        glUniform1i(pi.screen, unit);
    } else if (pi.screen >= 0) {
        glUniform1i(pi.screen, 0);
    }
    glActiveTexture(GL_TEXTURE0);

    out->blend = e.blend;
    out->depth = e.depth;
    out->timed = g_log >= 2;
    return true;
}

void psp_fx_timer_begin() {
    if (g_q_active) return;
    if (g_q_free.empty()) {
        GLuint q[8];
        glGenQueries(8, q);
        g_q_free.assign(q, q + 8);
    }
    g_q_active = g_q_free.back();
    g_q_free.pop_back();
#ifndef PSP_GLES   // GPU timer queries need EXT_disjoint_timer_query on ES
    glBeginQuery(GL_TIME_ELAPSED, g_q_active);
#endif
}

void psp_fx_timer_end() {
    if (!g_q_active) return;
#ifndef PSP_GLES
    glEndQuery(GL_TIME_ELAPSED);
#endif
    g_q_pending.push_back(g_q_active);
    g_q_active = 0;
}

bool psp_fx_replays() {
    static const bool old = ENV_HOT("PSPRECOMP_TAKE_FXSHADER_OLD") != nullptr;
    return !old && g_log < 2;   // (its GPU timers begin and end around single draws)
}

void psp_fx_end_frame() {
    if (g_want != 1) return;
    g_screen_serial++;
    g_frames++;
    // Collect finished GPU timer queries.
    for (size_t i = 0; i < g_q_pending.size();) {
        GLint avail = 0;
        GLuint64 ns = 0;
#ifdef PSP_GLES   // no GPU timer queries on ES: the pending queries never begin, so nothing to collect
        avail = 1;
#else
        glGetQueryObjectiv(g_q_pending[i], GL_QUERY_RESULT_AVAILABLE, &avail);
        if (!avail) { i++; continue; }
        glGetQueryObjectui64v(g_q_pending[i], GL_QUERY_RESULT, &ns);
#endif
        g_gpu_ns += ns;
        g_gpu_n++;
        g_q_free.push_back(g_q_pending[i]);
        g_q_pending[i] = g_q_pending.back();
        g_q_pending.pop_back();
    }
    const auto now = Clock::now();
    const double dt = std::chrono::duration<double>(now - g_stats_t).count();
    if (dt >= 1.0) {
        if (g_log && g_batches) {
            char b[256];
            int n = std::snprintf(b, sizeof b, "stats: %.1f frames/s, %.1f override batches/frame (%zu textures), %.2f screen copies/frame",
                                  g_frames / dt, (double)g_batches / std::max<uint64_t>(g_frames, 1), g_seen_frame.size(),
                                  (double)g_copies / std::max<uint64_t>(g_frames, 1));
            if (g_log >= 2 && g_gpu_n)
                std::snprintf(b + n, sizeof b - (size_t)n, ", GPU %.3f ms/frame (%.1f us/batch)",
                              g_gpu_ns / 1e6 / std::max<uint64_t>(g_frames, 1), g_gpu_ns / 1e3 / g_gpu_n);
            log_line(b);
        }
        g_frames = g_batches = g_copies = g_gpu_ns = g_gpu_n = 0;
        g_seen_frame.clear();
        g_stats_t = now;
        if (g_reload && g_loaded) {
            const long long mt = files_signature();
            if (mt != g_manifest_mtime) {
                log_line("manifest.json or a shader changed: reloading");
                unload();
                load();
            }
        }
    }
}

void psp_fx_shutdown() {
    if (g_want != 1) return;
    unload();
    for (GLuint q : g_q_free) glDeleteQueries(1, &q);
    g_q_free.clear();
}
