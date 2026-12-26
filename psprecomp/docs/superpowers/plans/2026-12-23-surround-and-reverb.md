# Surround Sound and Reverb Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** The game's own hall reverb is heard again, and a 5.1 system gets real 5.1: music in front, positioned effects around the player.

**Architecture:** The voice mixer (`psp_hle_sas.cpp`) keeps writing the same stereo grain into guest memory and also keeps a host-only copy split into buses (music, effects per direction, reverb). The sink (`psp_audio_sink.cpp`) opens the device with 2 or 6 channels and mixes the buses for it. A game hook supplies each positioned sound's direction.

**Tech Stack:** C++17, SDL2 2.32 audio (channel order FL FR FC LFE BL BR).

**Spec:** the findings below.

## Findings
- All sound leaves the game as one stereo stream (`sceAudioOutput2`, source 8). Music, speech and effects are mixed before it, in `__sceSasCoreWithMix`.
- Voices 1 and 2 are a hard left / right pair whose volume is set every grain: the music (a one-minute battle trace; confirm by dumping them).
- The game asks for reverb type 4 (hall), wet and dry on, full level (`FUN_089913ec`: `RevType(4)`, `RevVON(1,1)`, `RevEVOL(0x1000,0x1000)`) and sends positioned sounds to it (721 of 9,499 volume calls in that trace). The port logs `reverb (Rev*) not implemented; ignored`.
- `FUN_08990ac0(pan, voice, volume)` turns a pan of -1..1 into left / right with a quarter circle: front and back are already lost there. Its caller `FUN_088a31d4` sits in a callback table (EBOOT.dec.elf file offset 0x1c7c7c: play `FUN_088a310c`, volume `FUN_088a3188`, pan `FUN_088a31d4`), so whoever calls the table has the world position.
- `docs/rollback-qa.md` calls 0x088A60B8..0x088A61E0 "the 3D sound"; that code sets up drawing. Correct it.

## Global Constraints
- Paths are relative to `psprecomp/`. No game-specific code in `runtime/src`.
- With 2 speakers and reverb off, the output is bit-identical to today's.
- Guest memory gets the same grain whatever the speaker setting (rollback and lock-step compare state; the reverb must not reach guest memory either).
- No extra delay: the queue depth (`g_lat_ms`) stays.

## Review Focus
- Device with fewer channels than chosen, or unplugged during play: falls back to stereo, never silence.
- Rollback replays a grain: neither the reverb tail nor the buses advance twice.
- Mute when unfocused and Master Volume act on all six channels.
- Movies and menus (no voices): sound in the front speakers, nothing missing.
- Loud battles: six channels clip separately, no wrap-around.

### Task 1: Reverb
**Files:** Create `runtime/src/hle/psp_reverb.h`; modify `runtime/src/hle/psp_hle_sas.cpp`, `psp_audio_sink.cpp`, `psp_settings.cpp`; test `runtime/tests/test_reverb.cpp`.
**Produces:** `class PspReverb { void set_type(int type); void process(const int32_t* in_l, const int32_t* in_r, int32_t* out_l, int32_t* out_r, int frames); }`, the SPU-style reverb at 22.05 kHz with the console's preset table (types 0..8, -1 = off).
- [x] Tests first: type -1 gives zeros; an impulse through type 4 gives a tail that is not silent at 0.2 s and below -60 dB at 6 s; a constant full-scale input never leaves the int16 range after clamping; the same input twice from `set_type` gives the same output.
- [x] Implement from the public SPU documentation (no code copied from GPL emulators).
- [x] Wire `RevType`, `RevParam`, `RevEVOL`, `RevVON` and each voice's `fx_l` / `fx_r`. Setting: Sound > **Reverb** On / Off (`reverb=1|0`, default on, as on the PSP).
- [x] Record a battle with `PSPRECOMP_AUDIO_DUMP`, on and off; off equals the build before.

### Task 2: Buses and 5.1 output
**Files:** `runtime/src/hle/psp_hle_sas.cpp`, `psp_audio_sink.{h,cpp}`, `psp_settings.cpp`; test `runtime/tests/test_surround_mix.cpp`.
**Produces:** `void psp_surround_mix(const PspBuses& in, int channels, int16_t* out, int frames)`; per voice `void psp_sas_set_direction(int voice, float radians)` (0 = front, pi = behind, NaN = none).
- [x] Tests first: 2 channels = today's sum, bit-exact; 6 channels: music only in FL / FR; a voice at 0 in FC, at pi in BL and BR equally, at +pi/2 only on the right; total power of a moving voice constant within 0.5 dB.
- [ ] A test that LFE holds only low content (it is a gentle one-pole filter at 80 Hz; the output stage itself was checked by recording, not by a unit test).
- [x] Setting: Sound > **Speakers** Auto / Stereo / 5.1 (`speakers=auto|2|6`). Auto asks `SDL_GetDefaultAudioInfo`. Changes at once by reopening the device.
- [x] Check on a 6-channel virtual sink that the recorded channels match the test's expectations in a real battle.

### Task 3: Direction of each sound
**Files:** Create `games/dissidia/runtime/sound3d.cpp`; correct `games/dissidia/docs/rollback-qa.md`; add to `docs/audio.md`.
- [x] Log the return address and the sound object at `FUN_088a31d4` during a battle; from it find the position and the camera it is compared with.
- [x] Hook there and call `psp_sas_set_direction` with the full angle.
- [x] Check with a scripted battle: a fighter behind the camera is louder in the rear channels than in front, and turning the camera moves it.
- [x] Stop rule: if no position can be found in half a day of work, the rear speakers carry the reverb and wide sounds only, and the user is told.

### Not planned
7.1, Dolby Atmos, virtual surround for headphones (most systems and headsets offer their own), separate music / voice / effects volumes (the game's own options have them).
