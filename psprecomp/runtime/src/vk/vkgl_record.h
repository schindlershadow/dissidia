#pragma once
// Commands written down now and run a little later on a helper thread, in order: vkgl_core records a pass's draws with it, so the driver's
// share of a draw is not the render thread's. One writer. drain() = everything written has run; what the helper has not begun, the writer
// runs itself, so a short pass never waits for a thread to wake up.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

namespace vkgl {

class Recorder {
public:
    static constexpr uint64_t kWords = 1u << 17;      // 1 MB
    static constexpr uint32_t kBatch = 48;            // records before the helper hears of them / it runs before looking whether the writer waits
    explicit Recorder(bool threaded) : buf_(kWords) { if (threaded) th_ = std::thread([this] { loop(); }); }
    ~Recorder() { if (th_.joinable()) { { std::lock_guard<std::mutex> lk(cv_mu_); quit_ = true; } cv_.notify_one(); th_.join(); } }

    // f(extra): a trivially copyable call; `extra` = a copy of the n bytes given (or null)
    template <class F> void put(F f, const void* extra = nullptr, size_t n = 0) {
        static_assert(std::is_trivially_copyable<F>::value && alignof(F) <= 8, "copied as bytes");
        const uint64_t fw = (sizeof(F) + 7) / 8, need = 2 + fw + (n + 7) / 8;
        const uint64_t left = kWords - head_ % kWords;
        const uint64_t all = left < need ? left + need : need;
        if (head_ + all - tail_.load(std::memory_order_acquire) > kWords) drain();
        if (left < need) { uint64_t* p = &buf_[head_ % kWords]; p[0] = 0; head_ += left; }   // a record is never split: the rest of the ring is skipped
        uint64_t* p = &buf_[head_ % kWords];
        const Run run = [](uint64_t* at, uint64_t fwords) { F g = *reinterpret_cast<F*>(at); g(static_cast<const void*>(at + fwords)); };
        std::memcpy(&p[0], &run, 8); p[1] = need << 32 | fw;
        std::memcpy(&p[2], &f, sizeof f); if (n) std::memcpy(&p[2 + fw], extra, n);
        head_ += need;
        if (++fresh_ >= kBatch && th_.joinable()) {
            fresh_ = 0; pub_.store(head_, std::memory_order_seq_cst);
            if (asleep_.load(std::memory_order_seq_cst)) { { std::lock_guard<std::mutex> lk(cv_mu_); } cv_.notify_one(); }
        }
    }
    void drain() {
        if (tail_.load(std::memory_order_acquire) == head_) return;
        want_.store(true, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lk(run_mu_);
        want_.store(false, std::memory_order_relaxed);
        uint64_t t = tail_.load(std::memory_order_relaxed);
        while (t != head_) t = step(t);
        fresh_ = 0; pub_.store(head_, std::memory_order_release); tail_.store(t, std::memory_order_release);
    }

private:
    using Run = void (*)(uint64_t*, uint64_t);
    static_assert(sizeof(Run) == 8, "64-bit only");
    uint64_t step(uint64_t t) {
        uint64_t* p = &buf_[t % kWords];
        if (!p[0]) return t + (kWords - t % kWords);
        Run run; std::memcpy(&run, &p[0], 8); run(&p[2], p[1] & 0xFFFFFFFFu);
        return t + (p[1] >> 32);
    }
    void loop() {
        for (int idle = 0;;) {
            if (tail_.load(std::memory_order_relaxed) != pub_.load(std::memory_order_acquire) && !want_.load(std::memory_order_relaxed)) {
                std::lock_guard<std::mutex> lk(run_mu_);
                uint64_t t = tail_.load(std::memory_order_relaxed);   // (again: the writer may have run them)
                for (uint32_t i = 0; i < kBatch && t != pub_.load(std::memory_order_acquire); i++) t = step(t);
                tail_.store(t, std::memory_order_release);
                idle = 0; continue;
            }
            if (++idle < 64) { std::this_thread::yield(); continue; }
            idle = 0;
            std::unique_lock<std::mutex> lk(cv_mu_);
            asleep_.store(true, std::memory_order_seq_cst);
            cv_.wait(lk, [this] { return quit_ || (tail_.load(std::memory_order_relaxed) != pub_.load(std::memory_order_seq_cst)); });
            asleep_.store(false, std::memory_order_relaxed);
            if (quit_) return;
        }
    }
    std::vector<uint64_t> buf_;
    uint64_t head_ = 0; uint32_t fresh_ = 0;                  // writer only
    std::atomic<uint64_t> pub_{0}, tail_{0};                  // published to the helper / run (written under run_mu_)
    std::atomic<bool> want_{false}, asleep_{false};
    std::mutex run_mu_, cv_mu_; std::condition_variable cv_; bool quit_ = false;
    std::thread th_;                                          // last: starts when the rest is there
};

}  // namespace vkgl
