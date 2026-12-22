// memcmp / bcmp for the bundled zig toolchain. A program that needs any helper of its support library (compiler-rt, one
// object) also gets that object's memcmp / bcmp in front of the system's, and they compare one byte at a time: 10 % of
// the Deck's render thread in a six-fighter battle.
// SSE2 only (every x86-64). Not built with other compilers: glibc and bionic have fast ones. CMake option PSPRECOMP_FASTCMP.
#include <cstddef>
#include <cstdint>
#include <emmintrin.h>

namespace {
template <class T> inline T load(const uint8_t* p) { T v; __builtin_memcpy(&v, p, sizeof v); return v; }
inline unsigned ne16(const uint8_t* a, const uint8_t* b) {   // a bit per differing byte
    return 0xFFFFu ^ unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(a)), _mm_loadu_si128(reinterpret_cast<const __m128i*>(b)))));
}
inline int order(const uint8_t* a, const uint8_t* b, unsigned ne) { const int i = __builtin_ctz(ne); return int(a[i]) - int(b[i]); }
}  // namespace

extern "C" __attribute__((no_builtin)) int memcmp(const void* pa, const void* pb, size_t n) {
    const uint8_t *a = static_cast<const uint8_t*>(pa), *b = static_cast<const uint8_t*>(pb);
    if (n >= 16) {
        size_t i = 0;
        for (; i + 16 <= n; i += 16) if (const unsigned ne = ne16(a + i, b + i)) return order(a + i, b + i, ne);
        if (i < n) if (const unsigned ne = ne16(a + n - 16, b + n - 16)) return order(a + n - 16, b + n - 16, ne);   // (the last 16: the bytes compared twice are equal)
        return 0;
    }
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return int(a[i]) - int(b[i]);
    return 0;
}

extern "C" __attribute__((no_builtin)) int bcmp(const void* pa, const void* pb, size_t n) {   // (what the compiler calls for memcmp(...) == 0)
    const uint8_t *a = static_cast<const uint8_t*>(pa), *b = static_cast<const uint8_t*>(pb);
    if (n >= 16) {
        for (size_t i = 0; i + 16 <= n; i += 16) if (ne16(a + i, b + i)) return 1;
        return ne16(a + n - 16, b + n - 16) != 0;
    }
    if (n >= 8) return ((load<uint64_t>(a) ^ load<uint64_t>(b)) | (load<uint64_t>(a + n - 8) ^ load<uint64_t>(b + n - 8))) != 0;
    if (n >= 4) return ((load<uint32_t>(a) ^ load<uint32_t>(b)) | (load<uint32_t>(a + n - 4) ^ load<uint32_t>(b + n - 4))) != 0;
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return 1;
    return 0;
}
