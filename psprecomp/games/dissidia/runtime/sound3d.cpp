// Directions for 5.1 speakers: the game reduces a positioned sound to left / right before it reaches the mixer.
// This reads the sound's position and the listener's directions, and hands the angle to the voice. Read only.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "psp_memory.h"
#include "recomp.h"
#include "hle/psp_audio_sink.h"
#include "hle/psp_hle.h"
#include "psp_screenfx.h"
#include "stage_echo.h"

static FuncPtr g_update;   // FUN_088a3554(sound): volume, pan and doppler of one sound, every tick

static uint32_t word(uint8_t* rdram, uint32_t a) {
    uint32_t v = 0;
    if (psp_guest_user_ok(a, 4)) std::memcpy(&v, rdram + psp_off(a), 4);
    return v;
}

static void h_update(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t sound = uint32_t(ctx->r[4]);
    g_update(rdram, ctx);
    constexpr uint32_t kManager = 0x089D6C88u, kSasVoice = 0x089CAC90u, kPanned = 0x20u;
    const uint32_t mgr = word(rdram, kManager), src = word(rdram, sound + 0x50);
    if (!(word(rdram, sound + 0x34) & kPanned) || word(rdram, src) != kSasVoice) return;
    const int voice = int(word(rdram, src + 8));   // -1 = not playing
    float s[3], l[12];   // sound position; listener position, velocity, right, back
    if (voice < 0 || !psp_guest_user_ok(sound, sizeof s) || !psp_guest_user_ok(mgr + 0x14, sizeof l)) return;
    std::memcpy(s, rdram + psp_off(sound), sizeof s);
    std::memcpy(l, rdram + psp_off(mgr + 0x14), sizeof l);
    float right = 0, back = 0;
    for (int i = 0; i < 3; i++) { right += (s[i] - l[i]) * l[6 + i]; back += (s[i] - l[i]) * l[9 + i]; }
    const bool here = std::hypot(right, back) < 0.01f;   // at the listener: no direction
    psp_sas_set_direction(voice, here ? NAN : std::atan2(right, -back));
    static const bool log = std::getenv("PSPRECOMP_SOUND3D_LOG") != nullptr;
    if (log) std::fprintf(stderr, "[S3D] voice=%d right=%.2f ahead=%.2f angle=%.0f\n", voice, right, -back, std::atan2(right, -back) * 57.29578f);
}

std::vector<std::string> dissidia_mod_roots();   // hooks_io.cpp

void dissidia_sound3d_install() {
    psp_audio_set_long_sounds(dissidia_mod_roots);   // NT's footsteps (tools/ntmod/steps.py)
    psp_audio_set_place_reverb([] { return dissidia_stage_echo(psp_stage_id()); });
    if ((g_update = psp_dispatch_probe_lookup(0x088A3554u))) psp_dispatch_register(0x088A3554u, h_update);
}
