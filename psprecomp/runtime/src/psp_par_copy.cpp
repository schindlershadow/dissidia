// Big copies shared with a few helper threads (psp_par_copy.h). With NT fighters the triangles of the shadow / reflection scene and
// the fighter mask are ~20 MB a frame, copied twice (jobs -> scene lists -> GPU buffers): a third of the render thread.
#include "psp_par_copy.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

namespace {
void copy_part(const PspCopyPart& p) {
    if (!p.n) return;
    if (!p.add) { std::memcpy(p.dst, p.src, p.n); return; }
    uint32_t* d = static_cast<uint32_t*>(p.dst); const uint32_t* s = static_cast<const uint32_t*>(p.src);
    for (size_t i = 0; i < p.n / 4; i++) d[i] = s[i] + p.add;
}
struct Pool {
    std::mutex m;
    std::condition_variable cv, cv_done;
    void (*fn)(void*, size_t) = nullptr;   // the shared job: fn(ctx, 0 .. count - 1)
    void* ctx = nullptr;
    size_t count = 0;
    std::atomic<size_t> next{0};
    unsigned gen = 0;
    int active = 0;
    bool open = false;
    int threads = 0;
    Pool() {
        const char* e = std::getenv("PSPRECOMP_COPY_THREADS");   // 0: every copy on the calling thread
        threads = e && e[0] ? std::max(0, std::min(8, std::atoi(e))) : std::max(0, std::min(3, int(std::thread::hardware_concurrency()) - 2));
        for (int i = 0; i < threads; i++) std::thread([this] { helper(); }).detach();
    }
    void work() {
        for (size_t i; (i = next.fetch_add(1, std::memory_order_relaxed)) < count;) fn(ctx, i);
    }
    void helper() {
        unsigned seen = 0;
        std::unique_lock<std::mutex> lk(m);
        for (;;) {
            cv.wait(lk, [&] { return open && gen != seen; });
            seen = gen;
            active++;
            lk.unlock();
            work();
            lk.lock();
            if (--active == 0) cv_done.notify_one();
        }
    }
};
}  // namespace

void psp_par_for(size_t count, void (*fn)(void*, size_t), void* ctx) {
    static std::mutex one;   // one shared job at a time; another caller does its own by itself
    std::unique_lock<std::mutex> lk1(one, std::defer_lock);
    static Pool* p = nullptr;   // never destroyed: its threads would have to be joined at exit
    if (count < 2 || !lk1.try_lock() || !(p ? p : p = new Pool)->threads) {
        for (size_t i = 0; i < count; i++) fn(ctx, i);
        return;
    }
    {   // (no helper is in work(): the last call waited for them)
        std::lock_guard<std::mutex> lk(p->m);
        p->fn = fn; p->ctx = ctx; p->count = count;
        p->next.store(0, std::memory_order_relaxed);
        p->gen++;
        p->open = true;
    }
    p->cv.notify_all();
    p->work();
    std::unique_lock<std::mutex> lk(p->m);
    p->open = false;
    p->cv_done.wait(lk, [&] { return p->active == 0; });
}

void psp_par_copy(const PspCopyPart* parts, size_t count) {
    constexpr size_t kChunk = size_t(256) << 10;
    size_t total = 0;
    for (size_t i = 0; i < count; i++) total += parts[i].n;
    if (total < (size_t(1) << 20)) {
        for (size_t i = 0; i < count; i++) copy_part(parts[i]);
        return;
    }
    static thread_local std::vector<PspCopyPart> chunks;
    chunks.clear();
    for (size_t i = 0; i < count; i++)
        for (size_t o = 0; o < parts[i].n; o += kChunk)
            chunks.push_back({static_cast<char*>(parts[i].dst) + o, static_cast<const char*>(parts[i].src) + o, std::min(kChunk, parts[i].n - o), parts[i].add});
    psp_par_for(chunks.size(), [](void* c, size_t i) { copy_part(static_cast<const PspCopyPart*>(c)[i]); }, chunks.data());
}
