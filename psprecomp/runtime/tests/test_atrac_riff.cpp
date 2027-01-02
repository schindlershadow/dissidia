// The sceAtrac RIFF reader with damaged headers: a chunk size near 4 GB used to send it back to the same chunk for ever,
// with the audio lock held. No codec needed.
#include "../src/hle/psp_hle_atrac.cpp"
#include <csignal>
#include <unistd.h>

void psp_hle_register(const char*, HleFunc) {}
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i))); }
static void tag(std::vector<uint8_t>& v, const char* t) { v.insert(v.end(), t, t + 4); }

// RIFF/WAVE, an unknown chunk that claims `csz` bytes (4 are there), fmt (AT3), data
static std::vector<uint8_t> file(uint32_t csz) {
    std::vector<uint8_t> v;
    tag(v, "RIFF"); put32(v, 0); tag(v, "WAVE");
    tag(v, "junk"); put32(v, csz); put32(v, 0);
    tag(v, "fmt "); put32(v, 16);
    put32(v, 0x00020270); put32(v, 44100); put32(v, 0); put32(v, 0x180);   // AT3, stereo; block align 0x180
    tag(v, "data"); put32(v, 0x180);
    v.resize(v.size() + 0x180, 0);
    const uint32_t n = uint32_t(v.size()) - 8;
    for (int i = 0; i < 4; ++i) v[4 + i] = uint8_t(n >> (8 * i));
    return v;
}

int main() {
    std::signal(SIGALRM, [](int) { static const char m[] = "FAIL: the reader never ended\n"; if (write(1, m, sizeof m - 1)) {} _exit(1); });
    alarm(10);
    Track ok;
    std::vector<uint8_t> f = file(4);
    CHECK(analyze(f.data(), uint32_t(f.size()), ok) == 0);
    CHECK(ok.codec == CODEC_AT3 && ok.channels == 2 && ok.dataSize == 0x180);
    for (uint32_t csz : {0xFFFFFFF8u, 0xFFFFFFF7u, 0xFFFFFFFFu, 0xFFFFFFF0u, 0x80000000u}) {
        Track t;
        f = file(csz);
        CHECK(analyze(f.data(), uint32_t(f.size()), t) != 0);   // nothing readable follows such a chunk
    }
    std::printf(g_fail ? "test_atrac_riff: %d FAILURES\n" : "test_atrac_riff: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
