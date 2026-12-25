// psp_fg_logic.h: frame generation's decisions as plain arithmetic (psp_fg.cpp uses them; tests/test_fg_logic.cpp).
#pragma once
#include "psp_fg_pace.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// The size the host works at: the render target's, at most 2560x1440 pixels in total and never above the picture's size in
// the window.
inline void fg_scene_size(int w, int h, int pic_w, int pic_h, int* out_w, int* out_h) {
    double k = std::min(1.0, std::sqrt(2560.0 * 1440.0 / (double(w) * h)));
    k = std::min({k, double(pic_w) / w, double(pic_h) / h});
    *out_w = std::max(1, int(w * k + 1e-6));
    *out_h = std::max(1, int(h * k + 1e-6));
}

// How a fixed multiple n is paced under `limit` shows a second (the player's frame rate, with vsync on also the
// display's refresh; 0 = none): n or the whole number below it = that many shows per real frame, 1 = no room for a
// generated one, 0 = fill up to the limit.
inline int fg_fixed_n(int n, double real_ms, double limit) {
    if (limit <= 0 || real_ms <= 0) return n;
    const double fit = limit * real_ms / 1000.0;
    if (fit >= n - 0.1) return n;
    const int whole = int(fit + 0.1);
    if (std::fabs(fit - whole) <= 0.1) return std::max(1, whole);
    return fit < 1 ? 1 : 0;
}

// Frames above the screen's refresh rate are never seen: with vertical sync on, and without it where the swapchain still
// drops or delays them (MAILBOX: gamescope offers no IMMEDIATE; FIFO). Only IMMEDIATE tears them onto the screen.
inline bool fg_screen_limited(bool vsync, const char* mode) {
    return vsync || !std::strcmp(mode, "MAILBOX") || !std::strcmp(mode, "FIFO");
}

// The game's frame rate for a fixed multiple n: rate / n rounded up to a multiple of 30, at least 30, never above rate.
inline int fg_real_cap(int n, int rate) {
    if (n < 2) return rate;
    return std::min(rate, std::max(30, (rate + 30 * n - 1) / (30 * n) * 30));
}

// fg_fixed_n without flapping: a changed answer counts only once it has held for 30 real frames. Another mode or limit
// counts at once.
struct FgFixed {
    int n = 0, mode = 0, want = 0, held = 0;   // mode 0: no answer yet
    double limit = 0;
    int update(int mode_n, double real_ms, double shows) {
        if (real_ms <= 0) return mode_n == mode ? n : mode_n;
        const int w = fg_fixed_n(mode_n, real_ms, shows);
        if (mode_n != mode || shows != limit) { n = w; mode = mode_n; limit = shows; held = 0; }
        else if (w == n) held = 0;
        else {
            if (w != want) held = 0;
            want = w;
            if (++held >= 30) { n = w; held = 0; }
        }
        return n;
    }
};

// What one real frame may wait for the host, in all. Only time spent waiting on it is charged, never our own work.
struct FgHostBudget {
    double used = 0;
    void charge(double ms) { used += ms; }
    int left() const { return int(std::max(0.0, 100.0 - used)); }
};

// What to send the host for a real frame that wants generated ones. Nothing while a reply is late or the host still owes a
// value: it may still read the source the next batch would overwrite. A history-only batch signals nothing, so a second one
// never follows without a generating batch between: after a late history reply that one goes alone and is not shown (the
// host's history is old by then).
//   fed: the host's last source is the previous real frame; history: the last batch sent was history only.
enum class FgSend { Nothing, Both /* history, then frames */, Frames, Unshown };
inline FgSend fg_send(bool pending, bool owed_reached, bool fed, bool history, bool have_prev) {
    if (pending || !owed_reached) return FgSend::Nothing;
    if (fed) return FgSend::Frames;
    if (history) return FgSend::Unshown;
    return have_prev ? FgSend::Both : FgSend::Nothing;
}

// An output not reached in time is late, not lost (that frame stays real and fg_send sends nothing until the value comes):
// the host is lost only when the value has not come 2 s after its batch was sent.
inline bool fg_owed_lost(bool reached, double since_sent_ms) { return !reached && since_sent_ms > 2000; }

// Host losses: the third within 60 s turns frame generation off for the session.
struct FgLosses {
    double at[2] = {-1e18, -1e18};
    bool add(double now_ms) {
        const bool off = now_ms - at[1] < 60000;
        at[1] = at[0];
        at[0] = now_ms;
        return off;
    }
};

// The host's count of the timeline (psp_fg_protocol.h): the game signals v after writing a source (A, B, A, ...), the host
// signals the values after it, one per output; the next source is the value after those.
struct FgTimeline {
    uint64_t v = 0, owed = 0;   // owed: the last value the host still has to signal (or has): nothing higher before it is reached
    unsigned batches = 0;
    struct Batch { int src; uint64_t release, first_out; };
    Batch next(int n) {
        const Batch b{int(batches++ & 1u), v + 1, v + 2};
        v += 1 + uint64_t(n);
        if (n) owed = v;
        return b;
    }
};

// Why a host did not come up, and what the player reads: one sentence for what happened, one for what to do (two lines of the
// toast). The part before ':' is the settings' Result row. No path and no code; `file` is a file name.
enum class FgFail { Damaged, Missing, TooOld, NoStart, WrongVersion, Refused, Stopped, Removed, Queue };   // Removed: a downloaded program is gone. Queue: the present queue failed
// The Linux MAKO FG host needs glibc 2.35 ("2.31" -> true). nullptr: not glibc, or the program has no such need.
inline bool fg_glibc_old(const char* v) {
    int major = 0, minor = 0;
    return v && std::sscanf(v, "%d.%d", &major, &minor) == 2 && (major < 2 || (major == 2 && minor < 35));
}
// err: FgHost::start's. downloaded: the program is one of the downloaded files (Linux MAKO FG), not one we ship.
inline FgFail fg_start_fail(bool files_ok, bool program_there, bool downloaded, const std::string& err, const char* glibc) {
    auto has = [&](const char* what) { return err.find(what) != std::string::npos; };
    if (!program_there && downloaded) return FgFail::Removed;   // (before files_ok, which a missing download fails too)
    if (!files_ok) return FgFail::Damaged;
    if (!program_there) return FgFail::Missing;
    if (has("protocol")) return FgFail::WrongVersion;
    if (has("does not answer") || has("cannot start") || has("another program") || has("creating "))
        return fg_glibc_old(glibc) ? FgFail::TooOld : FgFail::NoStart;
    return FgFail::Refused;
}
inline std::string fg_fail_text(const std::string& engine, FgFail f, const std::string& file) {
    const std::string head = engine + " could not start: ", again = ", then pick it again in Settings.";
    switch (f) {
    case FgFail::Damaged: return head + "its files are damaged, so it is off.\nPick a Frame Generation mode again in Settings to download them.";
    case FgFail::Missing: return head + file + " is missing, so it is off.\nInstall the game again" + again;
    case FgFail::TooOld: return head + "this system is too old (it needs glibc 2.35), so it is off.\nUpdate the system" + again;
    case FgFail::NoStart: return head + file + " was blocked or crashed, so it is off.\nCheck that no security program blocks it" + again;
    case FgFail::WrongVersion: return head + file + " is from another version, so it is off.\nInstall the game again" + again;
    case FgFail::Refused: return head + "it cannot use this graphics card, so it is off.\nUpdate the graphics driver" + again;
    case FgFail::Removed: return head + file + " is missing, so it is off.\nPick a Frame Generation mode in Settings to download it. Security software may have removed it.";
    case FgFail::Queue: return engine + " stopped: the game could not queue its frames, so it is off.\nPick it again in Settings to try again.";
    case FgFail::Stopped: break;
    }
    return engine + " stopped: it failed three times, so it is off.\nPick it again in Settings to try again.";
}
inline std::string fg_refused_text(int w, int h) {
    return "Size " + std::to_string(w) + "x" + std::to_string(h) + " not supported: the graphics card cannot generate frames at it.\n"
           "Use a smaller window or a lower Render Scale.";
}

// A generated frame that is already past due when its turn comes (after a hitch) is not shown.
inline bool fg_past_due(double due_ms, double now_ms) { return now_ms - due_ms > 2.0; }

// The generated frames of the last batch that are not queued yet. Nothing waits for them: fg_collect takes what the host has
// finished, at whatever points the render thread has. One batch is enough: the host shares one timeline, so the game cannot
// send the next one (fg_send) before every value of this one is there, and then this one is taken first.
struct FgPending {
    static constexpr int kMax = 3;
    FgTimeline::Batch b{};
    double due[kMax] = {}, arrived = 0;   // arrived: when the real frame came
    // How late each may still be shown: half way to the next picture. The host shares the GPU with the game's next frame
    // and is often a few ms late there; a picture shown a little late is better than none.
    double slack[kMax] = {};
    int gens = 0, next = 0;               // outputs [next, gens) are still to take
    bool unready = false;                 // the next one was looked at before the host had finished it
    bool empty() const { return next >= gens; }
};

// Takes every output that is finished or past due, in order, and stops at the first the host still works on that has time.
// reached(value): a look at the timeline that does not wait. show(k): queue output k (false: it could not be).
// Returns how many were given up.
template <class Reached, class Show> int fg_collect(FgPending& p, FgHostTime& host, double now_ms, Reached reached, Show show) {
    int dropped = 0;
    while (!p.empty()) {
        const int k = p.next;
        const bool there = reached(p.b.first_out + k), past = fg_past_due(p.due[k] + p.slack[k], now_ms);
        if (!there && !past) { p.unready = true; break; }
        if (k == 0) {   // the schedule keeps the first one's due time this far behind the real frame (FgPace::push)
            // Late only if a look before found it unfinished: a first look after its due time tells nothing about when
            // the host finished it, so that counts as "by its due time at the latest".
            const bool late = there && p.unready && fg_past_due(p.due[k], now_ms);
            const double look = std::min(now_ms, there && !p.unready ? p.due[k] : now_ms) - p.arrived;
            // Given up unfinished: the host takes at least as long as it is now, later than the due time.
            host.first(there && !p.unready, there && p.unready, late, look, now_ms - p.arrived, (there ? p.due[k] : now_ms) - p.arrived);
        }
        if (past || !show(k)) dropped++;
        p.next++;
        p.unready = false;
    }
    return dropped;
}
