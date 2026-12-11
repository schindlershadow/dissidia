#include "psp_memory.h"
#include "psp_platform.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

uint8_t* psp_memory_init() {
    // macOS uses MAP_ANON (not MAP_ANONYMOUS).
    // MAP_PRIVATE | MAP_ANON creates a sparse allocation — only touched
    // pages consume physical memory. This avoids committing the full 128MB.
    void* mem = psp_plat::alloc_zeroed(PSP_MEM_SIZE);

    if (!mem) {
        std::fprintf(stderr, "psp_memory_init: mmap(%zu bytes) failed\n",
                     PSP_MEM_SIZE);
        return nullptr;
    }

    return static_cast<uint8_t*>(mem);
}

void psp_memory_cleanup(uint8_t* rdram) {
    if (rdram) {
        psp_plat::free_pages(rdram, PSP_MEM_SIZE);
    }
}

// ---- write journal (recomp.h psp_wmark) ----
// One byte per 64-byte line of the 128 MB mapping. Every thread starts on psp_wmap_other; a game module can point a thread
// at its own maps (psp_wmap_set) to learn exactly which lines that thread wrote, with no memory compare. Byte stores from
// several threads into the shared map race benignly (each only ever writes 1); readers collect it with psp_wmap_take.
alignas(64) uint8_t psp_wmap_other[PSP_WMAP_BYTES];
#if defined(_MSC_VER)
__declspec(thread) uint8_t* psp_wmap = psp_wmap_other;
#elif defined(__ANDROID__)
__thread uint8_t* psp_wmap = psp_wmap_other;
#else
__thread uint8_t* psp_wmap __attribute__((tls_model("initial-exec"))) = psp_wmap_other;
#endif

uint8_t* psp_wmap_set(uint8_t* map) { uint8_t* old = psp_wmap; psp_wmap = map ? map : psp_wmap_other; return old; }
uint8_t* psp_wmap_get() { return psp_wmap; }

size_t psp_wmap_take(uint8_t* map, uint32_t off_lo, uint32_t off_hi, std::vector<uint32_t>* lines, bool atomic) {
    // Lines of [off_lo, off_hi) marked in map, appended as line numbers (offset >> 6, ascending), and cleared. Only the pages whose page
    // byte is set are read (8 words of line bytes each). atomic: the map is written by other threads meanwhile (a mark set between the
    // read and the clear must not be lost). There a page byte is cleared only after 64 looks in a row found nothing in the page: the
    // writers' two plain stores (line byte, page byte) may become visible in either order, and a page byte cleared right after a look
    // that came before its line byte was visible would hide that line for good.
    const size_t before = lines->size();
    uint64_t* w = reinterpret_cast<uint64_t*>(map);
    uint8_t* pg = map + PSP_WMAP_LINES;
    const uint32_t wlo = (off_lo >> 6) / 8, whi = std::min<uint32_t>(static_cast<uint32_t>(PSP_WMAP_LINES / 8), ((off_hi >> 6) + 7) / 8);
    const uint32_t plo = wlo / 8, phi = (whi + 7) / 8;
    std::vector<uint8_t>* age = nullptr;
    if (atomic) {
        static std::mutex mu; static std::vector<std::pair<const uint8_t*, std::vector<uint8_t>>> ages;
        std::lock_guard<std::mutex> lk(mu);
        for (auto& [m, a] : ages) if (m == map) age = &a;
        if (!age) { ages.emplace_back(map, std::vector<uint8_t>(PSP_WMAP_PAGES, 0)); age = &ages.back().second; }
    }
    static const bool full = std::getenv("PSPRECOMP_WMAP_FULLSCAN") != nullptr;   // test: the old read of every line word
    for (uint32_t p = plo; p < phi; p++) {
        if (!full) {
            if ((p & 7) == 0 && p + 8 <= phi) { uint64_t s; std::memcpy(&s, pg + p, 8); if (!s) { p += 7; continue; } }
            if (!pg[p]) continue;
        }
        const uint32_t a = std::max(p * 8, wlo), b = std::min(p * 8 + 8, whi);
        const bool whole = a == p * 8 && b == p * 8 + 8;
        if (!atomic && whole) pg[p] = 0;
        bool found = false;
        for (uint32_t i = a; i < b; i++) {
            if (!w[i]) continue;
            uint64_t v = atomic ? __atomic_exchange_n(&w[i], 0ull, __ATOMIC_ACQ_REL) : w[i];
            if (!atomic) w[i] = 0;
            if (v) found = true;
            for (uint32_t k = 0; v && k < 8; k++, v >>= 8)
                if (v & 0xFF) lines->push_back(i * 8 + k);
        }
        if (atomic && whole) {
            uint8_t& g = (*age)[p];
            if (found) g = 0;
            else if (++g >= 64) { g = 0; __atomic_store_n(&pg[p], static_cast<uint8_t>(0), __ATOMIC_RELAXED); }
        }
    }
    return lines->size() - before;
}

// File data: every line a file read filled (sceIoRead / sceIoReadAsync), whichever thread read it. Also marked in the reading thread's map.
alignas(64) uint8_t psp_wmap_io[PSP_WMAP_BYTES];
void psp_wmark_io(uint32_t off, uint32_t n) {
    if (n == 0 || off >= PSP_MEM_SIZE) return;
    uint32_t end = off + n - 1;
    if (end >= PSP_MEM_SIZE || end < off) end = static_cast<uint32_t>(PSP_MEM_SIZE - 1);
    uint8_t* m = psp_wmap;
    for (uint32_t l = off >> 6; l <= (end >> 6); l++) { psp_wmap_mark_line(m, l); psp_wmap_mark_line(psp_wmap_io, l); }
}
