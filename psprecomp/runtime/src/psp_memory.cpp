#include "psp_memory.h"
#include "psp_platform.h"
#include <cstdio>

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
alignas(64) uint8_t psp_wmap_other[PSP_MEM_SIZE >> 6];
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
    // Lines of [off_lo, off_hi) marked in map, appended as line numbers (offset >> 6), and cleared. atomic: the map is written by
    // other threads meanwhile (a mark set between the read and the clear must not be lost).
    const size_t before = lines->size();
    uint64_t* w = reinterpret_cast<uint64_t*>(map);
    const uint32_t lo = (off_lo >> 6) / 8, hi = ((off_hi >> 6) + 7) / 8;
    for (uint32_t i = lo; i < hi; i++) {
        if (!w[i]) continue;
        uint64_t v = atomic ? __atomic_exchange_n(&w[i], 0ull, __ATOMIC_ACQ_REL) : w[i];
        if (!atomic) w[i] = 0;
        for (uint32_t b = 0; v && b < 8; b++, v >>= 8)
            if (v & 0xFF) lines->push_back(i * 8 + b);
    }
    return lines->size() - before;
}

// File data: every line a file read filled (sceIoRead / sceIoReadAsync), whichever thread read it. Also marked in the reading thread's map.
alignas(64) uint8_t psp_wmap_io[PSP_MEM_SIZE >> 6];
void psp_wmark_io(uint32_t off, uint32_t n) {
    if (n == 0 || off >= PSP_MEM_SIZE) return;
    uint32_t end = off + n - 1;
    if (end >= PSP_MEM_SIZE || end < off) end = static_cast<uint32_t>(PSP_MEM_SIZE - 1);
    uint8_t* m = psp_wmap;
    for (uint32_t l = off >> 6; l <= (end >> 6); l++) { m[l] = 1; psp_wmap_io[l] = 1; }
}
