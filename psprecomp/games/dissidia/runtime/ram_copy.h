#pragma once
// A copy of a stretch of the game's memory, to find out afterwards what a call changed in it. The tag team takes one of all 24 MB for every fighter it makes,
// in the middle of a fight: the buffer is kept for the next one (a fresh one costs a page fault per 4 KB), and the searches go block by block, so that the
// compiler can compare many words at once.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

class RamCopy {   // game thread only
public:
    RamCopy(const uint8_t* at, size_t words) {
        for (auto& b : pool()) if (b.second >= words) { std::swap(b, pool().back()); buf_ = std::move(pool().back()); pool().pop_back(); break; }
        if (!buf_.first) buf_ = {std::unique_ptr<uint32_t[]>(new uint32_t[words]), words};
        std::memcpy(buf_.first.get(), at, words * 4);
    }
    ~RamCopy() { pool().push_back(std::move(buf_)); }
    RamCopy(const RamCopy&) = delete; RamCopy& operator=(const RamCopy&) = delete;
    uint32_t operator[](size_t i) const { return buf_.first[i]; }
    const uint32_t* data() const { return buf_.first.get(); }
private:
    using Buf = std::pair<std::unique_ptr<uint32_t[]>, size_t>;
    static std::vector<Buf>& pool() { static std::vector<Buf> p; return p; }
    Buf buf_;
};

/// f(i) for each of the words at `at` that is `value`, in order.
template <class F> void words_equal(const uint8_t* at, size_t words, uint32_t value, F f) {
    uint32_t w[256];
    for (size_t i = 0; i < words; i += 256) {
        const size_t n = words - i < 256 ? words - i : 256; std::memcpy(w, at + i * 4, n * 4);
        uint32_t any = 0; for (size_t k = 0; k < n; k++) any |= w[k] == value;
        if (any) for (size_t k = 0; k < n; k++) if (w[k] == value) f(i + k);
    }
}
/// f(i, now) for each of the words at `at` that is no longer as in `was`, in order.
template <class F> void words_changed(const uint8_t* at, const uint32_t* was, size_t words, F f) {
    for (size_t i = 0; i < words; i += 256) {
        const size_t n = words - i < 256 ? words - i : 256;
        if (std::memcmp(at + i * 4, was + i, n * 4) == 0) continue;
        for (size_t k = 0; k < n; k++) { uint32_t v; std::memcpy(&v, at + (i + k) * 4, 4); if (v != was[i + k]) f(i + k, v); }
    }
}
