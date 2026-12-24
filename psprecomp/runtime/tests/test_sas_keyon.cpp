// #18: a voice plays the bytes its sample had at the key-on, also when a load overwrites them while it plays (one-shot and loop).
// PSPRECOMP_SAS_LIVE_OLD=1 fails it.
#include "../src/hle/psp_hle_sas.cpp"

void psp_hle_register(const char*, void (*)(unsigned char*, recomp_context*)) {}

static int32_t peak_after_overwrite(uint8_t* mem, bool loop) {
    SasVoice& v = g_voices[0]; v = SasVoice{};
    const uint32_t addr = 0x08900000u, size = 64 * 16; uint8_t* s = mem + psp_off(addr);
    std::memset(s, 0, size);                                             // silence (shift 0, every nibble 0)
    recomp_context c{}; c.r[5] = 0; c.r[6] = addr; c.r[7] = size; c.r[8] = loop; hle_sceSasSetVoice(mem, &c);
    c = {}; c.r[5] = 0; hle_sceSasSetKeyOn(mem, &c);
    for (uint32_t i = 0; i < size; i++) s[i] = i % 16 < 2 ? 0 : 0x77;     // another file's data: loud
    int32_t peak = 0, x = 0;
    for (int i = 0; i < 1000 && pull_sample(mem, v, x); i++) peak = std::max(peak, std::abs(x));
    return peak;
}
int main() {
    uint8_t* mem = static_cast<uint8_t*>(std::calloc(PSP_MEM_SIZE, 1)); int bad = 0;
    for (const bool loop : {false, true}) {
        const int32_t p = peak_after_overwrite(mem, loop); bad += p != 0;
        std::printf("%s %s: peak %d after the overwrite\n", p == 0 ? "ok  " : "FAIL", loop ? "loop" : "one-shot", p);
    }
    return bad ? 1 : 0;
}
