// Host client (psp_fg_host.h) against fake_fg_host; with PSPRECOMP_MAKO_FG_DIR=<files of the pinned revision> also against the
// real program, with images shared from the Vulkan layer. That part needs a display for its (hidden) window: xvfb-run works.
#include "psp_fg_host.h"
#include <dirent.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#ifdef TEST_FG_REAL
#include "../src/vk/vkgl.h"
#include "psp_gl.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <vector>
#endif

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_failed++; } } while (0)

static double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static int fd_count() {
    int n = 0;
    if (DIR* d = opendir("/proc/self/fd")) { while (readdir(d)) n++; closedir(d); }
    return n;
}

static FgGpu test_gpu() { FgGpu g; std::memset(g.driver_uuid, 0x11, 16); std::memset(g.device_uuid, 0x22, 16); return g; }

static bool start_fake(FgHost& h, const char* flags, std::string* err) { return h.start(FAKE_FG_HOST, flags, test_gpu(), err); }

// stand-ins for the images and the timeline: any descriptor can be passed
static bool open_fake(FgHost& h, int w, std::string* err) {
    const FgHandle src[2] = {eventfd(0, EFD_CLOEXEC), eventfd(0, EFD_CLOEXEC)};
    const FgHandle out[2] = {eventfd(0, EFD_CLOEXEC), eventfd(0, EFD_CLOEXEC)};
    return h.open(w, 720, src, out, 2, eventfd(0, EFD_CLOEXEC), err);
}

static void rejects_wrong_protocol() {
    FgHost h; std::string err;
    CHECK(!start_fake(h, "--bad-protocol", &err));
    CHECK(err.find("protocol") != std::string::npos);
    CHECK(!h.start("/nonexistent/fg-host", "", test_gpu(), &err));
    CHECK(!err.empty());
    FgGpu other = test_gpu(); other.device_uuid[0] = 0;
    err.clear();
    CHECK(!h.start(FAKE_FG_HOST, "", other, &err));
    CHECK(err.find("GPU") != std::string::npos);
}

static void reports_loss() {
    FgHost h; std::string err;
    std::atomic<int> calls{0};
    h.set_loss_handler([&] { calls++; });
    CHECK(start_fake(h, "--die-after=3", &err));
    CHECK(open_fake(h, 1280, &err));
    const float t = 0.5f;
    CHECK(h.schedule(nullptr, 0, 1.f / 30));
    CHECK(h.schedule(&t, 1, 1.f / 30));
    CHECK(!h.lost());
    CHECK(h.schedule(&t, 1, 1.f / 30));
    const double t0 = now_ms();
    while (!h.lost() && now_ms() - t0 < 100) sleep_ms(1);
    CHECK(h.lost());
    CHECK(!h.schedule(&t, 1, 1.f / 30));
    sleep_ms(50);
    h.stop();
    CHECK(calls == 1);
}

static void hang_is_loss() {
    FgHost h; std::string err;
    std::atomic<int> calls{0};
    h.set_loss_handler([&] { calls++; });
    CHECK(start_fake(h, "--hang-after=3", &err));
    CHECK(open_fake(h, 1280, &err));
    for (int i = 0; i < 3; i++) CHECK(h.schedule(nullptr, 0, 1.f / 30));
    const double t0 = now_ms();
    CHECK(!h.schedule(nullptr, 0, 1.f / 30));
    CHECK(now_ms() - t0 < 200);
    CHECK(h.lost());
    CHECK(!h.schedule(nullptr, 0, 1.f / 30));
    sleep_ms(50);
    CHECK(calls == 1);
}

static void no_fd_leak() {
    const int before_start = fd_count();
    {
        FgHost h; std::string err;
        CHECK(start_fake(h, "", &err));
        const int before = fd_count();
        for (int i = 0; i < 50; i++) { CHECK(open_fake(h, 1280, &err)); h.close_context(); }
        for (int i = 0; i < 50; i++) { err.clear(); CHECK(!open_fake(h, 0, &err)); CHECK(err == "bad size"); }
        CHECK(fd_count() == before);
        CHECK(!h.lost());   // a refused context is not a lost host
        CHECK(open_fake(h, 1280, &err));
        h.stop();
        CHECK(!open_fake(h, 1280, &err));   // still takes the handles
    }
    CHECK(fd_count() == before_start);
}

#ifdef TEST_FG_REAL
constexpr int W = 1280, H = 720, kSquare = 64, kY = 328, kXa = 400, kXb = 440, kCheckX = 900, kCheckY = 100;

static std::vector<uint8_t> picture(int square_x) {
    std::vector<uint8_t> p(W * H * 4, 0);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint8_t v = 0;
            if (x >= square_x && x < square_x + kSquare && y >= kY && y < kY + kSquare) v = 255;
            if (x >= kCheckX && x < kCheckX + kSquare && y >= kCheckY && y < kCheckY + kSquare) v = ((x - kCheckX) / 8 + (y - kCheckY) / 8) % 2 ? 220 : 40;
            uint8_t* o = &p[(size_t)(y * W + x) * 4];
            o[0] = o[1] = o[2] = v; o[3] = 255;
        }
    return p;
}

static void upload(unsigned tex, const std::vector<uint8_t>& p) {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
}

static void real_host_midpoint() {
    const char* dir = std::getenv("PSPRECOMP_MAKO_FG_DIR");
    if (!dir) { std::printf("  SKIP real_host_midpoint: PSPRECOMP_MAKO_FG_DIR is not set\n"); return; }
    alarm(300);   // a timeline the host never signals would block the read back for ever
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_Window* win = SDL_CreateWindow("fg test", 0, 0, 64, 64, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    std::string err;
    const int before = g_failed;   // earlier tests may have failed: only ours stop this one
    if (g_failed != before || !win || !vkgl::init(win, false, &err)) { std::printf("  FAIL: Vulkan: %s %s\n", SDL_GetError(), err.c_str()); g_failed++; return; }
    FgGpu gpu{};
    CHECK(vkgl::fg_supported(&err) && vkgl::fg_gpu(&gpu));
    if (!err.empty()) std::printf("  %s\n", err.c_str());

    FgHost host;
    const std::string base = dir;
    double t0 = now_ms();
    if (g_failed != before || !host.start(base + "/runtime/x64/bin/mako-fg-host", base + "/model", gpu, &err)) { std::printf("  FAIL: start: %s\n", err.c_str()); g_failed++; return; }
    std::printf("  host started in %.0f ms\n", now_ms() - t0);
    vkgl::SharedImage a, b, o;
    FgHandle timeline = -1;
    CHECK(vkgl::create_shared_image(W, H, &a) && vkgl::create_shared_image(W, H, &b) && vkgl::create_shared_image(W, H, &o) && vkgl::create_timeline(&timeline));
    const FgHandle src[2] = {a.handle, b.handle};
    t0 = now_ms();
    const bool opened = g_failed == before && host.open(W, H, src, &o.handle, 1, timeline, &err);
    a.handle = b.handle = o.handle = timeline = -1;
    if (!opened) { std::printf("  FAIL: open: %s\n", err.c_str()); g_failed++; return; }
    std::printf("  context opened in %.0f ms\n", now_ms() - t0);

    const std::vector<uint8_t> pa = picture(kXa), pb = picture(kXb);
    const float half = 0.5f;
    upload(a.tex, pa);
    vkgl::release_to_host(a.tex, 1);
    CHECK(host.schedule(nullptr, 0, 1.f / 30));
    upload(b.tex, pb);
    vkgl::release_to_host(b.tex, 2);
    t0 = now_ms();
    CHECK(host.schedule(&half, 1, 1.f / 30));
    std::printf("  first generating schedule: %.3f ms\n", now_ms() - t0);
    if (g_failed != before) { vkgl::timeline_release(); return; }
    vkgl::acquire_from_host(o.tex, 3);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, o.tex, 0);
    std::vector<uint8_t> got(W * H * 4, 7);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, got.data());

    // the square, in the rows it can be in
    double sum = 0; int n = 0, x0 = W, x1 = 0;
    for (int y = kY; y < kY + kSquare; y++)
        for (int x = 200; x < 700; x++)
            if (got[(size_t)(y * W + x) * 4] > 128) { sum += x + 0.5; n++; x0 = std::min(x0, x); x1 = std::max(x1, x + 1); }
    const double cx = n ? sum / n : -1;
    std::printf("  square: centre x %.2f, x %d..%d, %d bright pixels (sources: centres 432 and 472)\n", cx, x0, x1, n);
    CHECK(std::fabs(cx - 452) <= 4);
    CHECK(x1 - x0 >= kSquare - 8 && x1 - x0 <= kSquare + 8);   // one square, not a blend of both
    int worst = 0;
    for (int y = kCheckY; y < kCheckY + kSquare; y++)
        for (int x = kCheckX; x < kCheckX + kSquare; x++)
            for (int c = 0; c < 3; c++) worst = std::max(worst, std::abs(got[(size_t)(y * W + x) * 4 + c] - pa[(size_t)(y * W + x) * 4 + c]));
    std::printf("  checkerboard: largest difference %d\n", worst);
    CHECK(worst <= 8);

    // round trip, with the sources handed back and forth as the renderer will: input v, output v+1, next input v+2
    double total = 0, most = 0;
    constexpr int kRounds = 60;
    uint64_t v = 4;
    for (int i = 0; i < kRounds && g_failed == before; i++, v += 2) {
        const vkgl::SharedImage& s = i % 2 ? b : a;
        vkgl::acquire_from_host(s.tex, v - 1);
        upload(s.tex, i % 2 ? pb : pa);
        vkgl::release_to_host(s.tex, v);
        t0 = now_ms();
        CHECK(host.schedule(&half, 1, 1.f / 30));
        const double dt = now_ms() - t0;
        total += dt; most = std::max(most, dt);
        vkgl::acquire_from_host(o.tex, v + 1);
        glReadPixels(0, 0, 4, 4, GL_RGBA, GL_UNSIGNED_BYTE, got.data());   // waits until the host has signalled v+1
    }
    std::printf("  schedule round trip: mean %.3f ms, worst %.3f ms (%d frames)\n", total / kRounds, most, kRounds);
    CHECK(!host.lost());

    vkgl::timeline_release();
    host.stop();
    glDeleteFramebuffers(1, &fbo);
    vkgl::destroy_shared_image(&a); vkgl::destroy_shared_image(&b); vkgl::destroy_shared_image(&o);
    vkgl::destroy_timeline();
    vkgl::shutdown();
    SDL_DestroyWindow(win);
    SDL_Quit();
    alarm(0);
}
#endif

int main() {
    setenv("LD_PRELOAD", "/nonexistent-preload.so", 1);   // must not reach the host (the fake checks)
    const struct { const char* name; void (*fn)(); } tests[] = {
        {"rejects_wrong_protocol", rejects_wrong_protocol}, {"reports_loss", reports_loss},
        {"hang_is_loss", hang_is_loss}, {"no_fd_leak", no_fd_leak},
#ifdef TEST_FG_REAL
        {"real_host_midpoint", real_host_midpoint},
#endif
    };
    for (auto& t : tests) {
        const int before = g_failed;
        std::printf("%s\n", t.name);
        std::fflush(stdout);
        t.fn();
        std::printf("%s %s\n", g_failed == before ? "PASS" : "FAIL", t.name);
    }
    return g_failed ? 1 : 0;
}
