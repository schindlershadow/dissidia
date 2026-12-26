// Client for the frame generation host program (MAKO FG's mako-fg-host, or our helpers that speak the same messages).
// Images and the timeline semaphore are shared with it (vkgl_share.cpp); this file only moves messages and handles. No GL.
// Linux: psp_fg_host.cpp; Windows: psp_fg_host_win.cpp.
// Without PSPRECOMP_HAVE_FG every call fails (psp_fg_host.cpp).
#pragma once
#include "psp_fg_logic.h"
#include <atomic>
#include <chrono>
#include <memory>
#include <cstdint>
#include <string>
#include <thread>

using FgHandle = intptr_t;   // fd on Linux, HANDLE on Windows; -1 = none
struct FgGpu { uint8_t driver_uuid[16], device_uuid[16]; };

/// The program that generates and its argument (MAKO FG's model folder) on this platform.
void psp_fg_engine(std::string* program, std::string* arg);
/// LSFG's program: our helper beside the game ("" = the game's folder is unknown).
std::string psp_fg_lsfg_program();
/// Why a start failed (psp_fg_logic.h fg_start_fail), with what this platform knows. mako: the engine is MAKO FG.
FgFail psp_fg_start_fail(bool mako, bool program_there, const std::string& err);

class FgHost {
public:
    ~FgHost() { stop(); }
    /// Starts `program` and picks its device with our UUIDs. Blocking (up to minutes): call on a worker thread.
    bool start(const std::string& program, const std::string& model_dir, const FgGpu& gpu, std::string* err);
    /// New context for w x h images. Owns every handle, also on failure (callers set theirs to -1).
    bool open(int w, int h, const FgHandle src[2], const FgHandle* out, int n_out, FgHandle timeline, std::string* err, FgTune tune = {});
    /// Frames at times t[0..n) between the last two sources; n = 0: history only. Waits timeout_ms for the reply.
    /// False = use real frames: the reply is late (pending()) or the host is lost (lost()).
    bool schedule(const float* t, int n, float interval_s, int timeout_ms = 100);
    /// A reply is still to come: nothing more may be scheduled until collect() has taken it.
    bool pending() const { return pending_; }
    /// Takes a late reply, waiting at most timeout_ms. True = nothing is pending and the host is there. A host that says
    /// no, or has not replied 2 s after the request, is lost.
    bool collect(int timeout_ms = 0);
    bool lost() const { return lost_; }
    void close_context();
    void stop();

private:
    void watch();
    void set_lost();
    bool send_schedule(const struct FgRequest& q, int timeout_ms);
    int read_reply(struct FgReply& r, int timeout_ms);   // 1 = here, 0 = not yet, -1 = never (the channel broke)
    bool pending_ = false;
    std::uint64_t owed_ = 0;   // sync-fd mode: the timeline value the pending batch ends at
    std::chrono::steady_clock::time_point asked_;
    std::shared_ptr<struct FgRead> read_;   // Windows: the overlapped read in flight and its buffer
    std::intptr_t ctrl_ = -1, ctx_ = -1, wake_ = -1;
    std::intptr_t proc_ = -1, job_ = -1;   // Windows: the helper, and the job that ends it with us; Linux: job_ = the pipe to its killer
    int device_ = -1;
    std::atomic<bool> lost_{false}, quit_{false};
    std::thread watch_;
};
