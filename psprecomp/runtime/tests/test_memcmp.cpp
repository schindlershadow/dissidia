// memcmp / bcmp as this build links them: right for every size, offset and differing byte, and faster than byte by byte.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <vector>
static int (*volatile p_memcmp)(const void*, const void*, size_t) = memcmp;   // (calls, not the compiler's inline versions)
#ifdef _WIN32
extern "C" int bcmp(const void*, const void*, size_t);   // (not in its headers)
#endif
static int (*volatile p_bcmp)(const void*, const void*, size_t) = bcmp;
static int sgn(int v) { return (v > 0) - (v < 0); }
int main() {
    int bad = 0;
    // A 128-bit division needs the toolchain's support object, and that object also holds zig's slow memcmp / bcmp: the game links it too.
    volatile unsigned __int128 big = (static_cast<unsigned __int128>(1) << 100) + 7, dv = 1000003; if (static_cast<uint64_t>(big / dv) == 0) bad++;
    std::vector<uint8_t> A(400), B(400);
    for (size_t oa = 0; oa < 3; oa++) for (size_t ob = 0; ob < 3; ob++) for (size_t n = 0; n <= 200; n++) {
        for (size_t i = 0; i < 400; i++) A[i] = B[i] = 0xEE;
        uint8_t *a = &A[oa * 5], *b = &B[ob * 7];
        for (size_t i = 0; i < n; i++) a[i] = b[i] = uint8_t(i * 37 + 200);
        a[n] = 1; b[n] = 2;   // (past the end: must not count)
        if (p_memcmp(a, b, n) || p_bcmp(a, b, n)) bad++;
        for (size_t d = 0; d < n; d++) for (int s = 0; s < 2; s++) {
            const uint8_t old = b[d]; b[d] = s ? 0xFF : 0x00; if (d + 1 < n) b[n - 1] ^= 0x80;   // (a later difference must not decide the order)
            size_t f = 0; while (f < n && a[f] == b[f]) f++;
            const int want = f == n ? 0 : (a[f] > b[f] ? 1 : -1);
            if (sgn(p_memcmp(a, b, n)) != want || (p_bcmp(a, b, n) != 0) != (want != 0)) bad++;
            if (d + 1 < n) b[n - 1] ^= 0x80; b[d] = old;
        }
    }
    std::vector<uint8_t> x(4096, 7), y(4096, 7); double best[2] = {0, 0};
    for (int f = 0; f < 2; f++) for (int r = 0; r < 20; r++) {
        const auto t0 = std::chrono::steady_clock::now(); int s = 0;
        for (int k = 0; k < 500; k++) s |= f ? p_bcmp(x.data(), y.data(), 4096) : p_memcmp(x.data(), y.data(), 4096);
        const double gb = 500 * 4096 / std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
        if (gb > best[f]) best[f] = gb; bad += s != 0;
    }
    std::printf("memcmp %.1f GB/s, bcmp %.1f GB/s, %d wrong\n", best[0], best[1], bad);
    return bad || best[0] < 6 || best[1] < 6;   // (byte by byte: 1 byte a cycle at best, under 6 GB/s on any CPU)
}
