// Test stub: the write journal of psp_memory.cpp (psp_wmap, used inline by psp_mem_write / recomp.h stores and by the debug socket).
// The host tests that do not link psp_memory.cpp get the same per-thread pointer to one shared map here, so stores mark lines as in the game.
#include "psp_memory.h"
#include <cstdint>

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
