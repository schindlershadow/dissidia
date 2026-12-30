// #18: a voice plays the bytes its sample had at the key-on, also when a load overwrites them while it plays (one-shot and loop).
// PSPRECOMP_SAS_LIVE_OLD=1 fails it.
// A long sound (psp_audio_set_long_sounds) is heard by the host only: the guest's buffer and end flags are those of its own sample.
// A volume outside -0x1000..0x1000 (a NaN direction gives INT_MAX) is refused and the voice keeps its own: PSPRECOMP_SAS_VOL_OLD=1 fails it.
#include "../src/hle/psp_hle_sas.cpp"

void psp_hle_register(const char*, void (*)(unsigned char*, recomp_context*)) {}
static int g_speakers = 2;
int psp_audio_channels() { return g_speakers; }

static int32_t peak_after_overwrite(uint8_t* mem, bool loop, uint32_t blocks) {
    SasVoice& v = g_voices[0]; v = SasVoice{};
    const uint32_t addr = 0x08900000u, size = blocks * 16; uint8_t* s = mem + psp_off(addr);
    std::memset(s, 0, size);                                             // silence (shift 0, every nibble 0)
    recomp_context c{}; c.r[5] = 0; c.r[6] = addr; c.r[7] = size; c.r[8] = loop; hle_sceSasSetVoice(mem, &c);
    c = {}; c.r[5] = 0; hle_sceSasSetKeyOn(mem, &c);
    for (uint32_t i = 0; i < size; i++) s[i] = i % 16 < 2 ? 0 : 0x77;     // another file's data: loud
    int32_t peak = 0, x = 0;
    for (int i = 0; i < int(blocks * 28 - 100) && pull_sample(mem, v, x); i++) peak = std::max(peak, std::abs(x));
    return peak;
}
// a voice on a bank's sample (silent or loud), `grains` grains: the guest's buffers, the end flags and the host's mix of each
struct Run { std::vector<int16_t> guest, host; std::vector<uint32_t> end; };
static Run play(uint8_t* mem, int grains, int keyoff_at, uint32_t id = 50000, uint32_t at = 0x100) {   // `at`: where in the bank the sample is
    const uint32_t bank = 0x08A00000u, out = 0x08B00000u, size = 64 * 16;
    uint8_t* b = mem + psp_off(bank);
    std::memset(b, 0, at + size);
    std::memcpy(b, "SSCF", 4);
    std::memcpy(b + (id < 0x10000 ? 0x12 : 0x14), &id, id < 0x10000 ? 2 : 4);
    for (uint32_t i = 0; i < size; i++) b[at + i] = i % 16 < 2 ? 0 : 0x11;
    recomp_context c{}; hle_sceSasInit(mem, &c);
    c.r[6] = bank + at; c.r[7] = size; hle_sceSasSetVoice(mem, &c);
    c = {}; hle_sceSasSetKeyOn(mem, &c);
    Run r;
    std::vector<int16_t> hold;
    for (int g = 0; g < grains; g++) {
        if (g == keyoff_at) { c = {}; hle_sceSasSetKeyOff(mem, &c); }
        c = {}; c.r[5] = out; hle_sceSasCore(mem, &c);
        const int16_t* p = reinterpret_cast<const int16_t*>(mem + psp_off(out));
        r.guest.insert(r.guest.end(), p, p + g_grain * 2);
        int ch = 0;
        const int16_t* h = psp_sas_take_host_mix(psp_off(out), g_grain, &ch, hold);
        if (h && ch == SPK_COUNT) r.host.insert(r.host.end(), h, h + g_grain * SPK_COUNT);
        else r.host.insert(r.host.end(), h ? h : p, (h ? h : p) + g_grain * 2);
        c = {}; hle_sceSasGetEndFlag(mem, &c); r.end.push_back(uint32_t(c.r[2]));
    }
    return r;
}
static int long_sounds(uint8_t* mem) {
    const Run plain = play(mem, 40, -1), cut_plain = play(mem, 40, 2);
    const uint8_t* sample = mem + psp_off(0x08A00100u);
    g_clips[long_key(50000, sample, 64 * 16)] = Clip{std::vector<int16_t>(8000, 1000), 44100, 13000};
    const Run with = play(mem, 40, -1), cut = play(mem, 40, 2);
    const Run other = play(mem, 4, -1, 50100);
    g_clips[long_key(210000, sample, 64 * 16)] = g_clips.begin()->second;
    const Run fighter = play(mem, 4, -1, 210000, 0x50000);
    play(mem, 1, -1);
    g_speakers = SPK_COUNT;
    const Run six = play(mem, 4, -1);
    g_speakers = 2;
    g_clips.clear();
    int bad = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; };
    check(plain.guest == with.guest && plain.end == with.end && cut_plain.guest == cut.guest && cut_plain.end == cut.end, "a long sound leaves the guest's buffer and end flags as they were");
    check(plain.host == plain.guest && with.host != with.guest, "the host hears the long sound");
    // 8000 samples at 44100 Hz replacing 13000 Hz at pitch 1.0: 8000 * 13000 / 44100 = 2358 output samples, the guest's voice 1792
    check(with.end[8] == ~0u && with.host[2200 * 2] != 0 && with.host[2500 * 2] == 0, "it plays on after the voice has ended, at the sample's pitch");
    check(cut.host[2 * g_grain * 2 + 2 * LONG_FADE] == 0 && cut.host[g_grain * 2] != 0, "a key-off cuts it too");
    check(other.host == other.guest, "the same sample in another bank keeps its own sound");
    check(fighter.guest == other.guest && fighter.host != fighter.guest, "a fighter's bank: an id over 16 bits, a sample 320 KB in");
    check(six.guest == std::vector<int16_t>(plain.guest.begin(), plain.guest.begin() + six.guest.size()) && six.host[SPK_COUNT * g_grain + SPK_FL] != 0 && six.host[SPK_COUNT * g_grain + SPK_BL] == 0,
          "5.1: in the front pair, the guest's buffer unchanged");
    return bad;
}
int main() {
    uint8_t* mem = static_cast<uint8_t*>(std::calloc(PSP_MEM_SIZE, 1)); int bad = 0;
    for (const bool loop : {false, true}) for (const uint32_t blocks : {64u, 5000u}) {   // (5000: more than 64 KB, PSPRECOMP_SAS_KEEP64_OLD=1 fails it)
        const int32_t p = peak_after_overwrite(mem, loop, blocks); bad += p != 0;
        std::printf("%s %s, %u blocks: peak %d after the overwrite\n", p == 0 ? "ok  " : "FAIL", loop ? "loop" : "one-shot", blocks, p);
    }
    g_voices[0] = SasVoice{};
    recomp_context c{}; c.r[6] = -0x1000; c.r[7] = 0x1000; hle_sceSasSetVolume(mem, &c);
    const bool full = c.r[2] == 0 && g_voices[0].vol_l == -0x1000 && g_voices[0].vol_r == 0x1000;
    c = {}; c.r[6] = c.r[7] = INT32_MAX; hle_sceSasSetVolume(mem, &c);
    const bool refused = uint32_t(c.r[2]) == 0x80420018U && g_voices[0].vol_l == -0x1000 && g_voices[0].vol_r == 0x1000;
    bad += !full || !refused;
    std::printf("%s the full range is taken\n%s an INT_MAX volume is refused (voice at %d / %d)\n", full ? "ok  " : "FAIL", refused ? "ok  " : "FAIL", g_voices[0].vol_l, g_voices[0].vol_r);
    bad += long_sounds(mem);
    return bad ? 1 : 0;
}
