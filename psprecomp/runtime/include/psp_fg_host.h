// Client for the frame generation host program (MAKO FG's mako-fg-host, or our helpers that speak the same messages).
// Images and the timeline semaphore are shared with it (vkgl_share.cpp); this file only moves messages and handles. No GL.
// Linux: psp_fg_host.cpp; Windows: psp_fg_host_win.cpp.
// Without PSPRECOMP_HAVE_FG every call fails (psp_fg_host.cpp).
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

using FgHandle = intptr_t;   // fd on Linux, HANDLE on Windows; -1 = none
struct FgGpu { uint8_t driver_uuid[16], device_uuid[16]; };

/// The program that generates and its argument (MAKO FG's model folder) on this platform.
void psp_fg_engine(std::string* program, std::string* arg);
/// LSFG's program: our helper beside the game ("" = the game's folder is unknown).
std::string psp_fg_lsfg_program();

class FgHost {
public:
    ~FgHost() { stop(); }
    /// Starts `program` and picks its device with our UUIDs. Blocking (up to minutes): call on a worker thread.
    bool start(const std::string& program, const std::string& model_dir, const FgGpu& gpu, std::string* err);
    /// New context for w x h images. Owns every handle, also on failure (callers set theirs to -1).
    bool open(int w, int h, const FgHandle src[2], const FgHandle* out, int n_out, FgHandle timeline, std::string* err);
    /// Frames at times t[0..n) between the last two sources; n = 0: history only. False = use real frames.
    bool schedule(const float* t, int n, float interval_s, int timeout_ms = 100);
    bool lost() const { return lost_; }
    /// Called once per start, from the watch thread, when the host dies or stops answering. Must not call stop().
    void set_loss_handler(std::function<void()> f);
    void close_context();
    void stop();

private:
    void watch();
    void set_lost();
    std::intptr_t ctrl_ = -1, ctx_ = -1, wake_ = -1;
    std::intptr_t proc_ = -1, job_ = -1;   // Windows: the helper, and the job that ends it with us
    int device_ = -1;
    std::atomic<bool> lost_{false}, quit_{false};
    std::mutex mu_;
    std::function<void()> on_loss_;
    std::thread watch_;
};
