// psp_fg.cpp: see psp_fg.h. Per real frame on the render thread: the scene goes to the host, FgPace says which frames to
// show and when, each is the scene (generated or current) with the newest HUD over it, presented through the timed queue.
// The host is started and its context opened on worker threads; until it is ready, and after any failure, real frames are
// presented as without frame generation.
#include "psp_fg.h"

#ifdef PSPRECOMP_HAVE_FG
#include "../fg_helper/lossless_find.h"
#include "psp_event_loop.h"
#include "psp_fg_host.h"
#include "psp_fg_install.h"
#include "psp_fg_logic.h"
#include "psp_fg_pace.h"
#include "psp_ge_draw.h"
#include "psp_present_sync.h"
#include "psp_settings.h"
#include "vk/vkgl.h"
#include "vk/vkgl_present_queue.h"   // vkgl::present_now_ms
#include <SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>
#endif
#include <algorithm>
#include <atomic>

namespace {
std::atomic<FgMode> g_mode{FgMode::Off};
std::atomic<FgEngine> g_engine{FgEngine::Mako};
std::atomic<int> g_target{0};
std::atomic<bool> g_unlocked{false};   // Battle Frame Cap "Unlocked": g_target is the refresh rate
std::atomic<bool> g_allow{false}, g_cut_in{false};
std::atomic<unsigned> g_rollbacks{0}, g_dll_found{0}, g_fights{0};
std::string g_refusal;   // render thread
std::atomic<int> g_real{0}, g_shown{0}, g_generated{0};
std::atomic<bool> g_active{false};
std::atomic<bool> g_real_only{true};   // no generation for now (FgBackoff: measuring Off, or stepped back): no cap either
std::atomic<bool> g_capping{false};   // there is an open host context (destroy_images clears it): a fixed multiple may cap the game
#ifdef PSPRECOMP_HAVE_FG
// vkgl is for the render thread, which is the main one (psp_event_loop.cpp): the one running static initialisers here.
const std::thread::id g_render_thread = std::this_thread::get_id();
std::mutex g_mutex;
bool g_available = false;
std::string g_why = "Frame generation is not ready yet.";

constexpr int kOut = 3;   // generated frames between two real ones, at most (4x)
using vkgl::present_now_ms;

// The host process and the worker thread's answer. A thread still busy with an abandoned one keeps it alive and ends it.
struct Session {
    FgHost host;
    std::atomic<int> done{0};   // 0: a worker is busy with it, 1: it succeeded, -1: it failed (err)
    std::string err;
    std::atomic<bool> no_dll{false};   // LSFG without a usable Lossless.dll: not the host's fault, and no use trying again
};

struct Images {
    int w = 0, h = 0;
    vkgl::SharedImage src[2], out[kOut];
    GLuint src_fbo[2] = {}, read_fbo = 0;       // the shared images are only ever blitted into: they are no colour attachments
    GLuint comp_tex = 0, comp_fbo = 0;          // the scene with the HUD over it, the picture presented
};

enum class Step { None, Starting, Idle, Opening, Ready };

struct State {
    bool on = false, timed = false, off = false;   // off: for the session
    FgEngine engine = FgEngine::Mako;              // the one the host and `off` belong to
    FgNoDll no_dll;
    Step step = Step::None;
    std::shared_ptr<Session> s;
    Images im;
    FgTimeline tl;
    FgPace pace;
    FgHostTime host_time;
    FgNeed need;
    FgLosses losses;
    FgFixed fixed_n;
    FgBackoff backoff;
    FgMode backoff_mode = FgMode::Off;   // the mode `backoff` has judged
    std::array<double, 5> judged{};      // and the target, refresh rate, picture size and render scale
    unsigned fights = 0;
    bool history = false;    // the last batch sent to the host was history only
    bool late = false;       // a late reply was logged
    bool draining = false;   // one more real frame goes through the queue before presentation is direct again
    double due = 0;          // the last real frame's due time
    bool warm = false;       // the first generation after an Open: 2 s for it, and it is not shown
    bool fed = false;        // the host's last source is the previous real frame
    double sent_at = 0, restart_at = 0;
    int refused_w = 0, refused_h = 0;
    GeSceneFrame prev;       // the real frame before, if it was usable
    GLuint prev_fbo = 0;
    double last = 0, real_ms = 0, period = 0;
    unsigned rollbacks = 0;
    const char* why = nullptr;   // why real frames are being presented (logged on a change)
    // the 5 s window of the summary line
    double t0 = 0, delay = 0, waited = 0;
    double wanted = 0;   // generated frames the mode wanted (FgBackoff)
    int real = 0, shown = 0, generated = 0, dropped = 0, curs = 0, allowed = 0, late_shows = 0, replaced = 0, real_lost = 0;
    uint64_t seen_shown = 0, seen_late = 0, seen_replaced = 0, seen_lost = 0;   // the presenter's counts already taken
} S;

template <class F> void work(std::shared_ptr<Session> s, F f) {
    s->done = 0;
    std::thread([s, f] { s->done = f(*s) ? 1 : -1; }).detach();
}

void destroy_images() {
    g_capping = false;   // every way of ending up without a context comes through here
    Images& im = S.im;
    for (int i = 0; i < 2; i++) { if (im.src_fbo[i]) glDeleteFramebuffers(1, &im.src_fbo[i]); vkgl::destroy_shared_image(&im.src[i]); }
    for (auto& o : im.out) vkgl::destroy_shared_image(&o);
    if (im.read_fbo) glDeleteFramebuffers(1, &im.read_fbo);
    if (im.comp_fbo) { glDeleteFramebuffers(1, &im.comp_fbo); glDeleteTextures(1, &im.comp_tex); }
    im = Images{};
    vkgl::destroy_timeline();
    S.tl = FgTimeline{};
    S.fed = S.warm = S.history = false;
}

bool make_fbo(GLuint tex, GLuint* fbo) {
    GLint prev = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prev);
    glGenFramebuffers(1, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev);
    return ok;
}

// Images of w x h and the timeline, then the context on a worker thread.
bool open_context(int w, int h) {
    Images& im = S.im;
    im.w = w; im.h = h;
    FgHandle timeline = -1;
    bool ok = vkgl::create_timeline(&timeline);
    for (int i = 0; i < 2; i++) ok = ok && vkgl::create_shared_image(w, h, &im.src[i]) && make_fbo(im.src[i].tex, &im.src_fbo[i]);
    for (auto& o : im.out) ok = ok && vkgl::create_shared_image(w, h, &o);
    if (ok) {
        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
        glGenTextures(1, &im.comp_tex);
        glBindTexture(GL_TEXTURE_2D, im.comp_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, (GLuint)bound);
        ok = make_fbo(im.comp_tex, &im.comp_fbo);
        glGenFramebuffers(1, &im.read_fbo);
    }
    if (!ok) { vkgl::close_handle(timeline); return false; }
    struct { FgHandle src[2], out[kOut], timeline; } h_{};
    for (int i = 0; i < 2; i++) { h_.src[i] = im.src[i].handle; im.src[i].handle = -1; }
    for (int i = 0; i < kOut; i++) { h_.out[i] = im.out[i].handle; im.out[i].handle = -1; }
    h_.timeline = timeline;
    work(S.s, [w, h, h_](Session& s) { return s.host.open(w, h, h_.src, h_.out, kOut, h_.timeline, &s.err); });
    return true;
}

// "shown" is what reached the screen: the presenter's counts while frames are queued (it starts from 0 again after
// timed presentation was off). add = false: only remember where they stand.
void count_presented(bool add) {
    uint64_t shown = 0, late = 0, replaced = 0, lost = 0;
    vkgl::present_counts(&shown, &late, &replaced, &lost);
    if (add) {
        S.shown += int(shown - S.seen_shown); S.late_shows += int(late - S.seen_late);
        S.replaced += int(replaced - S.seen_replaced); S.real_lost += int(lost - S.seen_lost);
    }
    S.seen_shown = shown; S.seen_late = late; S.seen_replaced = replaced; S.seen_lost = lost;
}

// Queued frames are forgotten and frames are presented directly again.
void stop_output(const char* why) {
    if (S.timed) { vkgl::present_drop(); count_presented(true); vkgl::present_timed(false); S.timed = false; }
    S.pace.reset();
    S.fed = false;
    S.draining = false;
    g_active = false;
    if (why && why != S.why) std::fprintf(stderr, "[FG] real frames: %s\n", why);
    S.why = why;
}

// Another mode, engine or size is another question: what did not help before is tried afresh.
void reset_backoff() {
    ge_draw_want_scene(!S.off);
    S.backoff = FgBackoff{};
    g_real_only = true;
}

void drop_host() {
    stop_output(nullptr);
    // Stops the host (or the busy worker does, when it is done) off the render thread: stopping may wait for a hung host.
    // Its timeline is destroyed below and a new host gets a new one, so nothing is signalled past what it owes.
    std::thread([s = std::move(S.s)] {}).detach();
    destroy_images();
    S.step = Step::None;
    ge_draw_want_scene(!S.off);   // a new context needs the scene's size, also when the old one stepped back
}

void host_lost(double now, const std::string& why) {
    std::fprintf(stderr, "[FG] host lost: %s\n", why.c_str());
    drop_host();
    S.restart_at = now + 2000;
    if (S.losses.add(now)) {
        S.off = true;
        std::fprintf(stderr, "[FG] off for this session: three host losses within 60 s\n");
        ge_draw_toast(S.engine == FgEngine::Lsfg ? "LSFG stopped. Frames are no longer generated." : "MAKO FG stopped. Frames are no longer generated.", 5000);
    }
}

// No context of this size: no retry until it changes; said on screen once, and on the settings' Result row.
void refuse(int w, int h, const std::string& why) {
    S.refused_w = w; S.refused_h = h;
    const bool told = !g_refusal.empty();
    g_refusal = "Could not start at " + std::to_string(w) + "x" + std::to_string(h) + ": " + why;
    std::fprintf(stderr, "[FG] %s\n", g_refusal.c_str());
    if (!told) ge_draw_toast(("Frame Generation: " + g_refusal).c_str(), 5000);
}

// One step towards a host with a context of w x h (0: size unknown), and the checks on the one there is.
void host_step(double now, int w, int h) {
    if (S.step == Step::Idle || S.step == Step::Ready) {
        if (S.s->host.pending() && S.s->host.collect()) std::fprintf(stderr, "[FG] the late reply came\n");
        if (!S.s->host.pending()) S.late = false;
        if (S.s->host.lost()) return host_lost(now, "it stopped or does not answer");
    }
    if (S.step == Step::Ready && S.tl.owed) {
        if (vkgl::timeline_reached(S.tl.owed, 0)) S.warm = false;
        else if (fg_owed_lost(false, now - S.sent_at)) return host_lost(now, "no generated frame for 2 s");
    }
    switch (S.step) {
    case Step::None: {
        FgGpu gpu{};
        if (S.no_dll.holds(g_mode, g_dll_found) || now < S.restart_at || !vkgl::fg_supported(nullptr) || !vkgl::fg_gpu(&gpu)) return;
        S.s = std::make_shared<Session>();
        S.step = Step::Starting;
        work(S.s, [gpu, engine = S.engine](Session& s) {
            std::string program, model;
            if (engine == FgEngine::Lsfg) {   // our helper beside the game, on the player's dll; looked for on every start
                const Lossless l = psp_find_lossless();
                if (!l.ok) { s.err = l.why; s.no_dll = true; return false; }
                program = psp_fg_lsfg_program();
                if (program.empty()) { s.err = "the game's folder is unknown"; return false; }
                return s.host.start(program, l.dll, gpu, &s.err);
            }
            psp_fg_engine(&program, &model);
            if (!psp_fg_installed()) { s.err = "MAKO FG's files are not installed"; return false; }
            if (s.host.start(program, model, gpu, &s.err)) return true;
            if (!psp_fg_installed(psp_fg_manifest())) s.err += " (the installed files are no longer right)";
            return false;
        });
        break;
    }
    case Step::Starting:
        if (S.s->done == 1) { S.step = Step::Idle; std::fprintf(stderr, "[FG] host started\n"); }
        else if (S.s->done == -1) {
            if (!S.s->no_dll) return host_lost(now, "start failed: " + S.s->err);
            std::fprintf(stderr, "[FG] %s\n", S.s->err.c_str());
            ge_draw_toast(("Frame Generation: " + S.s->err).c_str(), 5000);
            drop_host();
            S.no_dll.set(g_mode, g_dll_found);
        }
        break;
    case Step::Idle:
        if (!w || (w == S.refused_w && h == S.refused_h)) return;
        if (open_context(w, h)) S.step = Step::Opening;
        else { destroy_images(); refuse(w, h, "the shared images cannot be created"); }
        break;
    case Step::Opening:
        if (S.s->done == 1) { S.step = Step::Ready; S.warm = true; g_capping = true; g_refusal.clear(); S.refused_w = S.refused_h = 0; }
        else if (S.s->done == -1) {
            if (S.s->host.lost()) return host_lost(now, "open failed: " + S.s->err);
            refuse(S.im.w, S.im.h, S.s->err);
            destroy_images();
            S.step = Step::Idle;
        }
        break;
    case Step::Ready:
        if (w && (w != S.im.w || h != S.im.h)) {
            stop_output("the size changed");
            S.s->host.close_context();
            destroy_images();
            S.step = Step::Idle;
        }
        break;
    }
}

double refresh_hz() {   // with vsync on; 0 = no limit
    static double at = 0, hz = 0;
    if (!psp_vsync_wanted()) return 0;
    const double now = present_now_ms();
    if (now - at > 1000) {
        at = now;
        SDL_DisplayMode dm{};
        SDL_Window* w = psp_get_sdl_window();
        hz = w && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(w), &dm) == 0 ? dm.refresh_rate : 0;
    }
    return hz;
}

void summary(double now) {
    if (now - S.t0 < 5000) return;
    if (S.timed) count_presented(true);
    const double secs = (now - S.t0) / 1000.0;
    g_real = int(S.real / secs + 0.5); g_shown = int(S.shown / secs + 0.5); g_generated = int(S.generated / secs + 0.5);
    if (S.allowed && S.step == Step::Ready && S.t0 > 0)
        std::fprintf(stderr, "[FG] real %d shown %d generated %d (wanted %d, dropped %d, late %d, replaced %d, real frames lost %d, waited %.1f ms per real frame, added delay %.1f ms), host %.1f ms (%.1f at most)\n",
                     g_real.load(), g_shown.load(), g_generated.load(), int(std::max(0.0, S.wanted) / secs + 0.5), S.dropped, S.late_shows, S.replaced, S.real_lost, S.real ? S.waited / S.real : 0.0, S.curs ? S.delay / S.curs : 0.0, S.host_time.lead(), S.host_time.floor());
    S.t0 = now; S.delay = S.waited = S.wanted = 0;
    S.real = S.shown = S.generated = S.dropped = S.curs = S.allowed = S.late_shows = S.replaced = S.real_lost = 0;
}

// Test aid PSPRECOMP_FG_DUMP_GEN=<dir>: once <dir>/go exists, every 16th generated frame (24 in all, spread over a few
// seconds) is written with what it was made of: <dir>/gNN_{raw (the host's output), hud (the newest HUD layer), prev,
// white (the HUD over white), next (the real scenes, without HUD), gen (the picture presented, written by show())}.tga. The path prefix for show(), "" when not wanted.
void write_picture(const std::string& path) { ge_draw_write_tga(S.im.comp_fbo, S.im.w, S.im.h, path.c_str()); }
std::string dump_sources(unsigned out_tex, const GeSceneFrame& prev, const GeSceneFrame& cur) {
    static const char* dir = std::getenv("PSPRECOMP_FG_DUMP_GEN");
    static int k = 0, seen = 0;
    if (!dir || k >= 24 || !prev.scene_tex || !std::ifstream(std::string(dir) + "/go").good() || seen++ % 16) return "";
    char prefix[600];
    std::snprintf(prefix, sizeof prefix, "%s/g%02d_", dir, k++);
    const struct { const char* name; unsigned scene, hud, white; } pics[] = {
        {"raw", out_tex, 0, 0}, {"hud", cur.hud_tex, 0, 0}, {"white", cur.white_tex, 0, 0}, {"prev", prev.scene_tex, 0, 0}, {"next", cur.scene_tex, 0, 0}};
    for (const auto& p : pics) {
        ge_draw_composite(S.im.comp_fbo, S.im.w, S.im.h, p.scene, p.hud, p.white);
        write_picture(std::string(prefix) + p.name + ".tga");
    }
    return prefix;
}

// Test aid PSPRECOMP_FG_TEST_HUDHASH=1: a hash of the HUD layers' bytes as each picture is composed (fg_check hudsame:
// a generated frame must carry, byte for byte, what its real frame carries).
void log_hud_hash(const GeSceneFrame& f, bool real) {
    static std::vector<uint8_t> px;
    px.resize(size_t(f.w) * f.h * 4);
    GLint bound = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &bound);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, S.im.read_fbo);
    uint64_t h = 1469598103934665603ull;
    for (unsigned tex : {f.hud_tex, f.white_tex}) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glReadPixels(0, 0, f.w, f.h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (uint8_t b : px) h = (h ^ b) * 1099511628211ull;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(bound));
    std::fprintf(stderr, "[FGHUD] real=%d %016llx\n", int(real), (unsigned long long)h);
}

// Queues one picture for `due`; a full queue is waited for only until `deadline` (vkgl gives it at least 10 ms).
void show(GLuint fbo, unsigned scene, const GeSceneFrame& hud, double due, double deadline, GLuint glow_fbo, bool real, const std::string& dump = "") {
    const Images& im = S.im;
    ge_draw_composite(im.comp_fbo, im.w, im.h, scene, hud.hud_tex, hud.white_tex);
    if (!dump.empty()) write_picture(dump + "gen.tga");
    static const bool hash = std::getenv("PSPRECOMP_FG_TEST_HUDHASH") != nullptr;
    if (hash) log_hud_hash(hud, real);
    vkgl::present_due(due, deadline, real);
    if (real) S.due = due;
    ge_draw_present_image(fbo, im.comp_fbo, im.comp_tex, im.w, im.h, glow_fbo, real);
}

// The scene into a source image, then handed to the host.
void feed(const FgTimeline::Batch& b, const GeSceneFrame& f) {
    vkgl::discard_contents(S.im.src[b.src].tex);
    // Test aid PSPRECOMP_FG_TEST_HUDFEED=1: the HUD goes through the engine too (fg_check must fail on it)
    static const bool hudfeed = std::getenv("PSPRECOMP_FG_TEST_HUDFEED") != nullptr;
    if (hudfeed) ge_draw_composite(S.im.comp_fbo, S.im.w, S.im.h, f.scene_tex, f.hud_tex, f.white_tex);
    ge_draw_copy_texture(hudfeed ? S.im.comp_tex : f.scene_tex, hudfeed ? S.im.w : f.w, hudfeed ? S.im.h : f.h, S.im.read_fbo, S.im.src_fbo[b.src], S.im.w, S.im.h);
    vkgl::release_to_host(S.im.src[b.src].tex, b.release);
}

bool present(GLuint fbo) {
    const double now = present_now_ms();
    const double queue_until = now + 100;   // one limit for this frame's waits for a free slot of the present queue
    FgHostBudget host;
    GeSceneFrame cur;
    const bool usable = ge_draw_scene_frame(&cur);
    const double dt = now - S.last;
    S.last = now;
    // an EX Burst or a summon cut-in: its frames are left out, without a restart
    const bool cut_in = !g_allow && g_cut_in;
    if (!cut_in && fg_frame_time(dt, &S.real_ms)) { S.need.reset(); S.backoff.restart_window(); }
    const GeSceneFrame prev = S.prev;
    S.prev = usable ? cur : GeSceneFrame{};
    const GLuint prev_fbo = S.prev_fbo;
    S.prev_fbo = fbo;
    summary(now);
    S.real++;
    auto direct = [&](const char* why) { stop_output(why); S.shown++; return false; };

    if (S.off) {
        ge_draw_want_scene(false);   // nothing will use the scene split any more
        return direct("off for this session");
    }
    const bool allow = g_allow, menu = psp_settings_menu_open();
    int w = 0, h = 0, pw = 0, ph = 0;
    ge_draw_picture_size(fbo, &pw, &ph);
    if (usable) {
        fg_scene_size(cur.w, cur.h, pw, ph, &w, &h);
    }
    host_step(now, w, h);
    if ((!allow && !cut_in) || menu) { S.need.reset(); S.backoff.restart_window(); }   // a pause, a menu or a fight's end
    if (!allow) return direct("not in a running fight");
    S.allowed++;
    if (menu) return direct("settings menu");
    if (S.step != Step::Ready || (w && (w != S.im.w || h != S.im.h))) return direct("the host is not ready");
    const FgMode mode = g_mode;
    const double hz = refresh_hz();
    double target = g_target > 0 ? double(g_target) : 60.0;
    if (hz > 0) target = std::min(target, hz);
    const bool nx = mode != FgMode::Fill;
    const double limit = fg_limit(target, nx, g_unlocked, hz);
    // another target, refresh rate (or vsync) or size is another question; a new fight also has to settle first
    if (const std::array<double, 5> judged{limit, hz, double(pw), double(ph), ge_draw_render_scale()}; judged != S.judged) {
        S.judged = judged;
        reset_backoff();
    }
    if (const unsigned f = g_fights; f != S.fights) { S.fights = f; S.backoff.new_fight(); std::fprintf(stderr, "[FG] new fight\n"); }
    if (usable && cur.cut) S.backoff.cut();
    bool retry = false;
    const bool stepped_back = S.backoff.off(now, &retry);
    if (retry) std::fprintf(stderr, "[FG] trying again\n");
    const bool wants = !stepped_back && (nx || (S.real_ms > 0 && S.need.update(1000.0 / S.real_ms, target, now)));
    if (!wants && !stepped_back) S.backoff.fill_idle(S.real_ms, limit);
    const bool real_only = stepped_back || (wants && S.backoff.again);
    if ((real_only || !wants) && !S.timed && dt > 0 && dt < FgBackoff::kLong) {   // presented as with Off
        if (S.backoff.off_frame(dt, limit, !nx)) std::fprintf(stderr, "[FG] %.0f real fps without generation\n", S.backoff.base);
        if (stepped_back && S.backoff.until <= 0) std::fprintf(stderr, "[FG] trying again: the scene got heavier\n");
    }
    g_real_only = S.backoff.until > 0 || S.backoff.again;
    ge_draw_want_scene(!(real_only && !S.timed));   // once the queue is empty: no split either, as with Off
    if (!usable && !(real_only && !S.timed)) {   // a HUD the layer cannot hold: the real picture as it is, now
        if (S.timed) { vkgl::present_drop(); vkgl::present_due(present_now_ms(), queue_until); }
        S.pace.reset();
        S.fed = false;
        if (!S.timed) S.shown++;   // queued: the presenter counts it
        return false;
    }
    // No generated frame wanted: frames are presented as with Off (no delay, nothing sent to the host). The real frame
    // still queued must reach the screen, so this one goes through the queue, due at once, and the next is direct.
    auto none = [&](const char* why) {
        if (!S.timed || (S.draining && S.due <= present_now_ms())) return direct(why);   // direct() drops what is queued
        show(fbo, cur.scene_tex, cur, std::max(present_now_ms(), S.due + 1), queue_until, fbo, true);
        S.draining = true;
        S.pace.reset();
        S.fed = false;
        g_active = false;
        return true;
    };

    if (real_only) {
        return none(stepped_back ? "generation does not help here" : "measuring the rate without generation");
    }
    if (!wants) return none("the game is on its frame rate");

    const double period = 1000.0 / target;
    const int fixed = mode == FgMode::Fill ? 0 : S.fixed_n.update(int(mode), fg_capped_ms(int(mode), S.real_ms, target), target);
    if (fixed == 1) return none("no room for a generated frame under the frame rate and refresh rate");
    if (!S.timed) {
        vkgl::present_timed(true);
        S.timed = true;
        count_presented(false);
        std::fprintf(stderr, "[FG] generating at %dx%d\n", S.im.w, S.im.h);
    }
    S.backoff.generating(dt, !nx);
    S.why = nullptr;
    S.draining = false;
    g_active = true;
    const bool rolled = g_rollbacks != S.rollbacks;
    S.rollbacks = g_rollbacks;
    if (cur.cut) std::fprintf(stderr, "[FG] cut\n");
    // never a blend across two shots, a re-simulation or a rate step, and no stale queue
    if (cur.cut || rolled || period != S.period) { vkgl::present_drop(); S.pace.reset(); }
    const bool rate_step = period != S.period;
    S.period = period;

    FgShow shows[kOut + 1];
    const int count = S.pace.push(now, period, fixed, shows, kOut + 1, S.host_time.lead(), S.host_time.floor()), gens = count - 1;

    FgTimeline::Batch b{};
    bool sent = false;
    const bool have_prev = prev.scene_tex && prev.scene_tex != cur.scene_tex && prev.w == cur.w && prev.h == cur.h;
    const FgSend plan = gens <= 0 ? FgSend::Nothing
        : fg_send(S.s->host.pending(), !S.tl.owed || vkgl::timeline_reached(S.tl.owed, 0), S.fed, S.history, have_prev);
    if (plan != FgSend::Nothing) {
        float t[kOut];
        for (int k = 0; k < gens; k++) t[k] = shows[k].t;
        const float interval = float(S.real_ms / 1000.0);
        auto schedule = [&](const float* times, int n) {
            const double t0 = present_now_ms();
            const bool ok = S.s->host.schedule(times, n, interval, host.left());
            host.charge(present_now_ms() - t0);
            S.history = n == 0;
            return ok;
        };
        bool ok = true;
        if (plan == FgSend::Both) { feed(S.tl.next(0), prev); ok = schedule(nullptr, 0); }
        if (ok) {
            b = S.tl.next(gens);
            feed(b, cur);
            ok = schedule(t, gens);
            S.sent_at = present_now_ms();
        }
        if (!ok) {
            if (S.s->host.lost()) { host_lost(now, "schedule failed " + std::to_string(int(host.used)) + " ms into the wait"); S.shown++; return false; }
            if (!S.late) std::fprintf(stderr, "[FG] the host's reply is late: real frames until it comes\n");
            S.late = true;
        }
        S.fed = ok;
        if (plan == FgSend::Both) S.host_time.restart();   // the host's first batch after a break
        sent = ok && plan != FgSend::Unshown && !S.warm;
    } else S.fed = false;
    // Did the mode want generated frames of this one? Not across a cut, a rollback or a rate step, without a frame before
    // to blend from, or while a new context warms up.
    const bool counts = !S.warm && have_prev && !cur.cut && !rolled && !rate_step;
    const int before = S.generated;

    for (int k = 0; k < gens && sent; k++) {
        const double t0 = present_now_ms();
        const bool there = vkgl::timeline_reached(b.first_out + k, 0);
        const bool past = fg_past_due(shows[k].due_ms, t0);
        // whole ms, rounded up: rounded down, a frame finished within the last ms before its due time would be dropped
        const bool done = !past && (there || vkgl::timeline_reached(b.first_out + k, uint32_t(std::ceil(std::clamp(shows[k].due_ms - t0, 0.0, std::min(30.0, double(host.left())))))));
        host.charge(present_now_ms() - t0);
        // the schedule keeps the first one's due time this far behind the real frame (FgPace::push)
        if (k == 0) S.host_time.first(there, done, past, t0 - now, present_now_ms() - now, shows[k].due_ms - now);
        if (past) { S.dropped++; continue; }
        S.waited += present_now_ms() - t0;
        if (!done || !vkgl::acquire_from_host(S.im.out[k].tex, b.first_out + k)) { S.dropped++; continue; }
        // Test aid PSPRECOMP_FG_TEST_COPY=1: a copy of the real frame instead of the host's picture (fg_check must fail on it)
        static const bool copy = std::getenv("PSPRECOMP_FG_TEST_COPY") != nullptr;
        const unsigned out = copy ? cur.scene_tex : S.im.out[k].tex;
        const std::string dump = dump_sources(out, prev, cur);
        show(fbo, out, cur, shows[k].due_ms, queue_until, shows[k].t < 0.5f && prev_fbo ? prev_fbo : fbo, false, dump);
        vkgl::return_to_host(S.im.out[k].tex);   // sampled above: the host writes it in GENERAL
        S.generated++;
    }
    if (counts) {
        // the presenter's skips since the last look, without the real frames among them
        const int late = S.late_shows, replaced = S.replaced, lost = S.real_lost;
        count_presented(true);
        const int skipped = std::max(S.late_shows - late + S.replaced - replaced, S.real_lost - lost);   // a lost real frame was not shown either
        S.wanted += fixed > 0 ? fixed - 1.0 : std::min(double(kOut), dt / period - 1);
        double pause = 0;
        if (S.backoff.add(now, dt, S.generated - before - skipped, limit, &pause))
            std::fprintf(stderr, "[FG] stepping back: %.0f fps shown (%.0f real) against %.0f without generation; trying again in %.0f s\n",
                         S.backoff.saw_shown, S.backoff.saw_real, S.backoff.saw_base, pause / 1000);
        g_real_only = S.backoff.until > 0 || S.backoff.again;
    }
    const double due = shows[gens].due_ms, t1 = present_now_ms();
    S.delay += std::max(0.0, due - now);
    S.curs++;
    // shortcut: highlights (HDR layer) step at the real rate, share a fp16 combined scene (encoding 4) if it shows
    show(fbo, cur.scene_tex, cur, std::max(due, t1), queue_until, fbo, true);
    return true;
}

void teardown() {
    drop_host();
    reset_backoff();
    S.no_dll.on = false;
    g_refusal.clear();
    S.refused_w = S.refused_h = 0;
    S.fixed_n = FgFixed{};
    S.pace = FgPace{};   // another engine or GPU: its host's time is measured anew
    S.host_time = FgHostTime{};
    ge_draw_want_scene(false);
    S.on = false;
    S.prev = GeSceneFrame{};
}
#endif
}  // namespace

void psp_fg_set_mode(FgMode m) { g_mode = m; }
FgMode psp_fg_mode() { return g_mode; }
void psp_fg_set_engine(FgEngine e) { g_engine = e; }
FgEngine psp_fg_engine() { return g_engine; }
void psp_fg_set_target(int fps, bool unlocked) { g_target = fps; g_unlocked = unlocked; }
void psp_fg_allow(bool fight, bool cut_in) { g_cut_in = cut_in; g_allow = fight; }
void psp_fg_new_fight() { g_fights++; }
int psp_fg_real_cap(int target) {
    const FgMode m = g_mode;
    if (!g_capping || g_real_only || m < FgMode::X2) return target;
#ifdef PSPRECOMP_HAVE_FG
    const int chosen = g_target;
    return fg_real_cap(int(m), chosen > 0 ? std::min(target, chosen) : target);   // Unlocked: the display's refresh rate
#else
    return target;
#endif
}
void psp_fg_note_rollback() { g_rollbacks++; }

bool psp_fg_available(std::string* why) {
#ifdef PSPRECOMP_HAVE_FG
    std::lock_guard<std::mutex> lock(g_mutex);
    if (std::this_thread::get_id() == g_render_thread) {
        g_why.clear();
        // On OpenGL it can be picked wherever Vulkan can (picking it switches); the GPU is asked once Vulkan runs.
        g_available = vkgl::active() ? vkgl::fg_supported(&g_why) : vkgl::available(&g_why);
    }
    if (why) *why = g_why;
    return g_available;
#else
    if (why) *why = "Frame generation is not available on this platform.";
    return false;
#endif
}

std::string psp_fg_refusal() { return g_refusal; }
void psp_fg_dll_found() { g_dll_found++; }

bool psp_fg_present(GLuint fbo) {
#ifdef PSPRECOMP_HAVE_FG
    if (g_mode == FgMode::Off) {
        if (S.on) teardown();
        return false;
    }
    if (!vkgl::active()) return false;
    // Test aid PSPRECOMP_FG_ENGINE_FILE=<file>: "mako" or "lsfg" written there changes the engine in a running game, as the
    // settings row does (fg_check.py, case switch). Looked at twice a second.
    if (static const char* file = std::getenv("PSPRECOMP_FG_ENGINE_FILE"); file) {
        static double at = 0;
        if (present_now_ms() - at > 500) {
            at = present_now_ms();
            std::string want;
            if (std::ifstream(file) >> want) g_engine = want == "lsfg" ? FgEngine::Lsfg : FgEngine::Mako;
        }
    }
    if (const FgEngine e = g_engine; e != S.engine) {   // another engine: its own host, and a fresh start for it
        S.off = S.no_dll.on = false;   // first: what drop_host and reset_backoff ask of the scene split depends on it
        if (S.on) drop_host();
        reset_backoff();
        S.engine = e;
        S.pace = FgPace{};   // its host's time is measured anew
        S.host_time = FgHostTime{};
        std::fprintf(stderr, "[FG] engine %s\n", e == FgEngine::Lsfg ? "LSFG" : "MAKO FG");
        g_refusal.clear();
        S.losses = {};
        S.restart_at = 0;
        S.refused_w = S.refused_h = 0;
    }
    if (const FgMode m = g_mode; m != S.backoff_mode) { reset_backoff(); S.backoff_mode = m; }
    if (!S.on) { S.on = true; ge_draw_want_scene(!S.off); }
    return present(fbo);
#else
    (void)fbo;
    return false;
#endif
}

void psp_fg_interrupt() {
#ifdef PSPRECOMP_HAVE_FG
    if (S.on && S.timed) stop_output("something else is shown");
#endif
}

void psp_fg_shutdown() {
#ifdef PSPRECOMP_HAVE_FG
    if (S.on) teardown();
#endif
}

FgStats psp_fg_stats() { return {g_real, g_shown, g_generated, g_active}; }
