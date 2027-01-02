# Audio: reverb, 5.1, BGM and voices

Sound output, adding music tracks and working with character voice banks.

- [Reverb and 5.1 speakers](#reverb-and-51-speakers)
- [Extra BGM tracks](#extra-bgm-tracks)
- [Dissidia 012 voice banks](#dissidia-012-voice-banks)

## Reverb and 5.1 speakers

Settings > System: **Speakers** (`speakers=auto|2|6`, default auto) and **Reverb** (`reverb=1|0`, default on). Both change only what the
host plays (`host_mix` in `runtime/src/hle/psp_hle_sas.cpp`); the buffer the game gets back is the same, so rollback and replays are not affected.

- **Reverb** (`runtime/src/hle/psp_reverb.h`): the console's reverb, written from the public [PlayStation sound documentation](https://psx-spx.consoledev.net/soundprocessingunitspu/).
  The game's own choice does not fit the place: hall at full level in the menus, then the same large-space echo (type 5, level 0.2-0.25) on every
  stage, open or closed (`map_sound_param.bin` in `map/maparc_<stage>_3.mpk`: rows of 0x28 bytes, type at +0x20, level at +0x24). So `runtime/stage_echo.h`
  picks the type by stage: closed stages keep the game's echo, the Phantom Train gets a small room, open stages, menus and scenes have none. Level and
  each sound's share stay the game's. Test: `tests/test_stage_echo.cpp`.
- **Auto** opens six channels when the system's default output has six or more (`SDL_GetDefaultAudioInfo`), else two.
- **5.1**: music and sounds without a position stay in front left / right, sounds with a position go to the speakers around their direction
  (`psp_surround.h`), the bass channel gets the mix below 80 Hz, the rear pair also carries the reverb.
- **Directions** (`runtime/sound3d.cpp`): `FUN_088A3554(sound)` updates one sound per tick and reduces its place to left / right.
  Sound: position +0, flags +0x34 (0x20 = panned), source object +0x50 (vtable `0x089CAC90` = a mixer voice, its number at +8).
  Listener, at `*(0x089D6C88)`: position +0x14, velocity +0x20, right +0x2C, back +0x38, up +0x44 (the camera's axes).
- **Voice volumes** (`__sceSasSetVolume`): outside -0x1000..0x1000 the call is refused (0x80420018, `[SASVOL]`) and the voice keeps its
  volume, as on the console. The game asks for INT_MAX when a sound's direction is NaN (the camera is NaN for a few frames of a tag-in's
  rebuild, `[CAMNAN]`); accepted, the mix overflowed into full-scale static. `PSPRECOMP_SAS_VOL_OLD=1`: accepted.
- **Test:** `PSPRECOMP_AUDIO_DUMP=file` records what is played (six channels wide in 5.1, order FL FR FC LFE BL BR) with `mute_unfocused=0`;
  `PSPRECOMP_SOUND3D_LOG=1` logs each sound's direction.

## Extra BGM tracks

Data-only: no hooks. Works on the native build and the PSP ISO. Tool: `tools/bgm_extra.py`; list: `<mods>/bgm.txt`.

### Game side
- **Track table** `bgm_entry.bin` (MPK member of `general_archive/main/main.bin`, CRC 93307c1c): "BENT", count u32 at +8,
  then 44-byte entries: +0 s16 id (stored in settings/saves), +2 s16 name index, +4 4 x s16 unlock flags (-1 = none),
  +0xC u8 flags (bit 0/1 = BGM picker, bit 2 = DLC/edat), +0xD s8 volume %, +0xE s8 battle category (non-zero = offered
  in battle), +0x10 u64 fighter random-pool mask, +0x18 u32 stage mask (0 = never picked at random), +0x1C char[16] file in DATA/BGM.
  Retail: 131 entries. FUN_0889EE60 copies it into room for 256 (DLC slots); nothing hard-codes 131.
- **Names** `bgm_name.bin` (member of `general_archive/main/en/main_lang.bin`): plain mess_text table, 132 records;
  records 61 and 62 have start word 0 ("no text"), so the table is appended to, never rebuilt (`append_names`).
- **Playback**: FUN_0889F234 looks the id up and opens `DISC0:/PSP_GAME/USRDIR/DATA/BGM/<FILE>` (upper-cased by the
  game); `sceAtracSetDataAndGetID` picks the codec from the file, streamed through a 98000-byte ring
  (`runtime/tests/test_atrac_stream.cpp` reproduces the game's loop).
- **Lists**: BGM picker MENU FUN_08A55D54 (flags & 3, not DLC, unlocks met, max 128, retail ~67); battle list
  BATTLE FUN_08ADE4E0 (category != 0); random pools BATTLE FUN_08ADEBB4 (mask bit). The Museum player reads
  collection_param.bin table #7 instead (not extended).
- A save that selected a removed extra id finds no entry and plays silence (ids 131..255: one of the disc's battle tracks instead, `music_picker.cpp`).

### Files
Retail: ATRAC3plus 96 kbps (560-byte frames), RIFF fmt 0xFFFE + fact {samples, first-sample offset} + `smpl`
loop {start, end} in stream samples (first-sample offset included; end inclusive; the loop runs to the file end).
Extras are **ATRAC3 LP2 132 kbps** (open-source atracdenc; its ATRAC3plus is only full-band at 352 kbps), same chunk
layout, first-sample offset 1093 (sceAtrac skips it + 69 -> source sample 0). Encoder: `music/ffxv/tools/make_bgm.py`
(loop finding: `findloop.py` for pieces that repeat, `findjump.py` + a baked crossfade for ones that don't).
Volume: retail battle tracks play at ~-14.3 LUFS after their volume %; pick vol so the extras match.

### Install
- Native: copy the AT3s to `work/disc0/PSP_GAME/USRDIR/DATA/BGM/`, list them in `work/mods/bgm.txt`, run
  `bgm_extra.py work/disc0 work/mods` (idempotent). `roster_mainbin.py` calls it after rewriting main.bin, so
  roster rebuilds keep the tracks.
- ISO: run bgm_extra.py into an empty dir that has only bgm.txt (retail base), then `tools/build_iso.py SRC OUT
  --replace general_archive/main/main.bin=... --replace general_archive/main/en/main_lang.bin=...
  --add-loose /PSP_GAME/USRDIR/DATA/BGM/XV1.AT3=...` (the BGM directory grows to 5 sectors and moves to the image end).

### NT music (`tools/ntmod/music.py`)

`python3 -m ntmod.music NT_FOLDER OUT_FOLDER` turns 119 tracks of the player's own NT install into a mod folder: `bgm/*.AT3` and `bgm/music.add`
("<id> <file> <volume %> <battle category>:<random pool> <name>"). The program adds them itself at start (`hooks_io.cpp merge_music`, `ability_merge.cpp music_merge`: rows and names
into `<mods>/.merged/`, `[MUSIC] N added track(s)`); the files are read from the mod folder. NT ids count down from 255, `bgm.txt`'s go up from 131; the table holds 256.
Needs atracdenc and ffmpeg (the Linux and Windows releases carry them). The installer runs it with the NT fighters (`nt_mod.py music`; docs/nt-models.md "In the installer").
Test: `tests/test_music_merge.py`, `tools/test_nt_mod.py`.

- **Random**: the track the game preselects before a battle is drawn from the pool of a fighter's game (+0x10: a bit per fighter id) or of the stage (+0x18: a bit per stage; FUN_08ade6a4 and
  its neighbours, at most 32 tracks, weighted by the category). `music.add` names the pool after the category, "1:18" = where the disc's track 18 is (`music.POOLS`). Without it: never at random.
- **Memory:** more rows and names move every block the game allocates after them (0x2180 with 119 tracks). Never tell a heap by its address (rollback-qa.md "split with the NT music mod").
- Where they show: **Battle BGM** on the Opponent Info screen before a battle (left from the first track) and the quest editor's music list
  (`music_picker.cpp`: that list held 128). Not in the Museum's Jukebox (a table of its own).

## Dissidia 012 voice banks

`tools/voice_bank.py` dumps, rebuilds and aliases the voice files. Everything here was measured on the EU disc (ULES-01505; the US disc ULUS-10566 has identical data);
`tools/test_voice_bank.py` is a self-test on a synthetic bank (no game data).

### Files a character's voice is made of

| File (en) | What | Codec |
|---|---|---|
| `voice/en/battle/voice_p_<code>_00.scd` | battle bank: short clips (grunts, reactions), 35-70 slots, ~300 KB | SSCF, PlayStation ADPCM (VAG), mono, 14-22 kHz, played by the SAS |
| `voice/en/battle/voice_p_<code>_a_00.scd` | second set (the `_a` form), ~55 KB | same |
| `voice/en/battle/<abbr>_battle_NN.at3` | long streamed battle lines (attack shouts, quotes), 1-3 s each | RIFF ATRAC3, 66 kbps, 44.1 kHz stereo |
| `voice/en/event/<series>/NNN_<code>_NN.at3` | story/event dialogue | same |
| `voice/en/voice_load_parameter.mpk` | MPK of 32 `voice_load_p_<code>.bin` ("VOLD") cue tables (also stored as separate package entries) | - |

### SSCF container (`.scd`, and the type-14 `snd_` entry of every `obj/p_<code>.objx`)

```
0x00 "SSCF", 10 02 07 02 (version)
0x08 u32 total file size        0x0C u32 slot count
0x10 u16 1                      0x12 u16 bank id (fiv100 18100, its _a bank 18600, gst100 30100; 0 in some banks)
0x20 slot table: count x 32 bytes, then the clips back to back in slot order
```

Slot record (32 bytes):

| off | meaning |
|---|---|
| +02 | 0x20 = empty slot (everything else zero apart from the constant fields) |
| +03 | 0x10 = link: +04 holds another slot index, size field is 2, no data |
| +04 u32 / +08 u32 | offset / size of the ADPCM (16-byte aligned, offsets ascending in slot order) |
| +0C u16 | sample rate in Hz (16000, 14000, 22050 ... the SAS pitch comes from it) |
| +0E u8 | volume (0x14..0x64) |
| +10..+17 | constant `64 00 ff 00 ca 5f 00 00` |
| +18 u8 | per-bank byte (0xd2 in Bartz's voice, 0x05 in Shantotto's, 0xff in the `_a` bank; varies per clip in objx banks) |
| +19 u8 | how much the pitch changes at random each time it plays: 0 for voices and half of the effects, 15 to 50 for the others (30, the most common: played 1 semitone lower to 2 higher) |
| +1A.. | 0, or 5 to 30 in an objx bank (not known) |

Slots may share data (two slots with the same offset and size, e.g. the same grunt at two volumes/pitches): `voice_bank.py` calls
them aliases. The ADPCM of a clip is framed: a silent lead block, the data blocks (the last carries flag 1), and a sentinel
block `00 07 77 77 ...` (flag 7 = end now in the SAS). The objx sound-effect banks additionally use loop flags (6 start, 2, 3 end).
`SSCF` banks in this game are all packed in slot order with no gaps except `sound/snd_menu.scd` (not supported).

`dump` -> `build` is byte-identical for Bartz's `_00` and `_a_00`, Shantotto's `_00` and Bartz's objx `snd_` bank (checked 17 Oct).
The decoder is the one in `runtime/src/hle/psp_hle_sas.cpp` (PPSSPP VagDecoder semantics; ffmpeg's `adpcm_psx` differs by a few LSB).

### VOLD cue table (`voice_load_p_<code>.bin`)

`"VOLD" 14 08 10 20, u32 count, u32 0`, then 24-byte records: `char name[16]`, `u32 cue` (low 16 bits sequential, bits 24+ = group 0/1/2),
`u8 kind`, `u8 0`, `u16 index`. Bartz has 80 records (`bu_battle_47` ...), Shantotto 65 (`sh_battle_41` ...); `name` is the streamed
`.at3` of the line (`bu_battle_49.at3` ...), `kind` 0/5/7/8 with a small index and kind 2 (index 1..32) are in-bank/streamed
variants, kind 6 with a large index refers to an event stream. Timeline ops 0x0303 reference cue numbers `1800000 + NN`
(0x1b7768 + ...: `1800050` is `bu_battle_50`, the attack shout of Bartz); 0x186aa-style ids (100010...) are snd_ effects.

### Tool

```
voice_bank.py dump  voice_p_fiv100_00.scd out/ [--vold voice_load_p_fiv100.bin]   # 000.wav/.vag ... manifest.json
voice_bank.py build out/ new.scd                      # edited WAVs are re-encoded, untouched clips keep their bytes
voice_bank.py build wavs/ new.scd --like retail.scd   # wavs named NNN[_name].wav on top of a retail bank
voice_bank.py alias <disc0> gst100 viv100 <mods> [--events]
voice_bank.py at3 line.wav 101_viv100_00.at3          # event line (needs atracdenc)
```

`build` without a manifest needs `--like`: slot count, header and per-slot parameter bytes come from it, slots without a WAV keep
`like`'s clip (`--fill empty` clears them). WAVs at any PCM rate are accepted (stored at their own rate, capped to 22050 by resampling;
`--rate` forces one); stereo is mixed down. ADPCM encoding is pure Python (per-block filter/shift search, ~60 dB on tones, ~20 dB on noise).
`--bank-id` sets the header id (a new character that shares a bank with its `like` probably wants its own).

#### External encoder (event lines and nothing else)

ffmpeg decodes ATRAC3 but cannot encode it. `at3` calls `atracdenc -e atrac3_lp4 --container riff` (github.com/dcherednik/atracdenc, needs
libsndfile and its `libgha` submodule: `git clone --recursive`, `cmake ../src`); its output headers match the retail event files
(fmt 0x270, 192-byte frames, fact chunk). Alternatively feed a pre-encoded `.at3` made with Sony's `at3tool -e -br 66`.

### Runtime verification (17 Oct)

- Method: `PSPRECOMP_AUDIO_DUMP` (mixed output to WAV) and `PSPRECOMP_SAS_TRACE` (`[SAS] SetVoice ... size=N`). The HLE's `SetVoice`
  size is the slot blob length minus 0x20, so a bank slot can be identified by size.
- Banks of 64 distinct tones were built for several codes and dropped in the mods directory. In a Quick Battle the tones were audible
  in the audio dump, and the `SetVoice` sizes matched the tone-bank slots exactly. A modified bank is therefore read, parsed and played
  by the unmodified runtime.
- An extra character does not reuse `like`'s battle bank; before 28 Oct it loaded **none** (see the next section). `roster.cpp`
  `voiceslot_hook` (`FUN_088A3C98`, called from the menu overlay only) still gives an extra `like`'s record in the 35-slot table
  that `FUN_088A3A94` fills from `voice_load_parameter.mpk`, so menu-side voice (character select) stays `like`'s.

### A character's own voice set (28 Oct)

The fighter loader `FUN_08845230` (one call per battle object: gmo, then cosx, exex, objx, voice) builds the voice paths from
the 8-byte code at chrp `+0x74` (`P_NOC100` for an extra, `roster_mainbin.py`): `voice/<L>/battle/voice_<code>_00.scd`
(`voice_<code>_a_00.scd` for an assist object, objentry flag 8) and, for a non-assist, `voice/<L>/voice_load_<code>.bin` (VOLD;
`prologus_voice_load_` in the prologue). It does so only when the object's costume has a `.cosx`: `FUN_08843460` keeps the cosx
data at obj+8 and `0x08845778` skips the whole voice step when that is 0 (the cosx, 68 bytes, also holds the `_00` suffix).
Retail fighters have `obj/p_<code>_{1p,2p,3p,zako}.cosx`; the extras had none, so the game read no voice bank for them
(load trace of a Noctis battle: Noctis gmo, objx; Lightning gmo, cosx, exex, objx, `voice_p_gst130_00.scd`,
`voice_load_p_gst130.bin`). Their voice events only played when the based-on character was in the same fight.

`charmod.py build` (`voice_set`, list `new_character.VOICE_SET`) now gives every extra the based-on character's cosx files
and voice banks under its own code, plus an **empty** VOLD (header, 0 records: the based-on character's would make it say
that character's streamed `<abbr>_battle_NN.at3` lines; `FUN_088A3914` / `FUN_088A39D4` just copy the file and point at its
records). A folder that lists its own file for any of these keeps it. The exex (EX-mode aura) is not added: it is not needed
for the voice and would change how EX Mode looks.

The bank keeps the based-on character's header id (Noctis: 18100) and its slots byte for byte; new lines are **appended**
(Move Studio, *Browse voices…*). In a mirror match both banks register the same id, the shared cues resolve to identical clips
and the appended cues (past the based-on bank's count) only fit the extra's bank, the same rule as the objx sound bank.
Not yet heard in game (28 Oct).

### Replacing every line of an added character (Dec 2026)

- **Voice event ids are `bank id * 100 + slot`** (`"voice": 3010039` = bank 30100, slot 39). An extra keeps its based-on
  character's bank id, so with changed clips the two characters in one fight speak each other's lines. Give the extra
  its own id (`voice_bank.py build ... --bank-id N`; retail uses 10100..35100 for the main banks, +500 for the assist
  banks; Noctis has 36000 / 36100, his assist 36500 / 36600: `bank` in `tools/ntmod/fighters.py`, the next NT fighter takes 37000) and rewrite every `voice` event in `moveset/p_<code>/timelines` and
  `moveset/p_<code>_a/timelines` (unpack the assist moveset into the folder for that).
- **Streamed lines:** copy the based-on VOLD, rename each record (`sh_battle_NN` -> `xx_battle_NN`, same length) and list
  `voice/en/battle/xx_battle_NN.at3` in `files`. Records of kind 6 point at an event stream by index (the based-on
  character's story line): set kind 0 / index 0 so they play the named file. Group 0 cues = intros (the low numbers are
  the opponent-specific ones), group 1 = wins, group 2 = losses.
- **Event lines:** the build also gives an extra the based-on character's `voice/en/event/<series>/NNN_<code>_NN.at3`;
  list your own files for them, or they stay the based-on character's voice.
- **ATRAC3plus works:** streamed lines may be ATRAC3plus stereo (fmt tag 0xFFFE, what community packs ship): the Atrac
  HLE decodes it (an added character's AT3+ intro line played in a harness fight, 4 Dec 2026). No encoder is needed then; bank (SSCF) clips are encoded from WAVs by
  `voice_bank.py`.
- Community voice packs sometimes number files by an outside tool's list: Shantotto's `NNNN` = `sh_battle_(NNNN-6182)`
  (checked by transcribing both). Transcribing with a small speech model (faster-whisper base.en) is the quick check.

### Slot roles (statistical, not per-action)

Slots 0-1 are the most frequently played short grunts (hit/damage); 2-9 are reaction clips; 10-37 are voiced lines, often longer
and at 14 kHz. VOLD kind-2 indices 1..32 correspond to in-bank slots, and cue `18000NN` corresponds to the streamed `<abbr>_battle_NN`.
No per-action attribution was made.


## Footsteps

A timeline's footstep event (0x060F) plays cue `bank * 100 + slot` of the ground's material (`map_sound_param.bin`; checked in a battle: stone 5000003, its
landing 5000015). The banks `snd_<material>.scd` (ids 50000-52900, the same on every stage that has the material) are in `map_se_<map>-msnd.mpk` inside
`map/maparc_<map>_2.mpk` (world map: `_1`). 28 slots, six clips: 0-2 steps, 15 landing, 20 second impact, 25 impact; 4-6 and 8-10 are the steps at a higher
and lower pitch, 3 / 7 / 11 pick one of three at random, 16/17, 21/22, 26/27 are the others pitched. So the footwear class (1 / 2 / 0) is only a pitch.

**NT's footsteps** (`ntmod/steps.py`, table in its head): the mod `nt-sounds`, one for all fighters, holds NT's six clips of each ground whole, at
NT's 44.1 kHz (108 files, 5.7 MB, read into host memory once at `__sceSasInit`). `nt_mod.py install` writes it; Settings > Mods switches it off.

**Long sounds** (`runtime/src/hle/psp_hle_sas.cpp`, generic): `<mod>/install/long_sounds/<bank id>-<FNV-1a of the guest sample>-<its rate>.wav`
(16-bit mono). At a key-on of a sample with such a file the speakers get the file instead of the sample. The game's voice, end flag, envelope and the
guest's buffer are those of its own sample, so replays, online play and rollback cannot tell. The long sound follows the voice's pitch, volume,
direction and pause while the voice plays, plays on with the last ones when it ends, and stops (10 ms fade) when the game keys the voice off or
reuses it while it still plays. 32 of them at once, none taken from the game's voices (a heavy fight had 15). The bank id is in the key because
different grounds hold the same 012 samples.

Why not rebuild the banks: 012's clips are 0.1-1.0 s at 13 kHz. A rebuilt package with NT's whole clips at 44.1 kHz loads and plays (banks +47 to
+199 KB, a stage's package up to +607 KB), but the game's memory is then laid out differently and its voices stay busy longer, which it reads.

Tests: `tools/test_nt_steps.py`, `runtime/tests/test_sas_keyon.cpp` (guest buffer and end flags unchanged). Checked in game: a Battle Replay of 5565
ticks gives the same fighter states with the mod on and off (the recording's voice-line events differ between any two runs).

### NT hit sounds

The mod `nt-hits` (`ntmod/hits.py`, `TABLE`): 122 hit sounds of 27 fighters, and those of them their assist banks hold, as long sounds (with Hyperdrive's four 172 files,
20 MB). `nt_mod.py install` writes it next to `nt-sounds`; Settings > Mods switches it off. A fighter's bank is 350 KB with the samples far from its
head, and 012's new fighters have bank ids over 16 bits (`u32` at 0x14, the `u16` at 0x12 is 0): `long_start` handles both.

**NT, which sound a hit plays:** `ecb/atkp_p_<code>.ecb`, 235 bytes per hit. Offsets 26-60: the names of its effects (`e_cmn000_hit_cut` slash,
`e_cmn000_hit_hp`, `e_cmn000_magic_<element>_..`). Offset 64: four `s32` sound cues: weapon or element, an extra that plays with it, **what plays instead
when the hit is guarded** (4594 light, 4595 heavy, 4596 blunt, 4591-4593 magic ..), one more (Squall's trigger only). Byte 161: strength (1 light, 2 middle, 3 heavy, 6 HP). A cue is bank * 128 + number; bank 35 is `sound/se/act_hit.sed`
(4480-4607), 36 `act_hit2.sed` (4608-4686), 100 / 450 / 550 / 609 are the own banks of Cloud / Cecil / Squall / Tidus. A sound's record (`KWB2`) holds
1..n waves of 172 bytes: played together with a volume, pitch and wait each, or with flag 0x20 one at random (the mod has the first). Its words 5, 7, 9
are times in ms: how long it plays (0: to its end), the fade in, the fade out after it. From all banks: the second is part of the first (112 of the
113 records with both), and 76 records have only the second, 74 of them less than half their wave long, so it does not end them. The heavy body 4595 fades in over 100 ms.

**012:** a hit's `hit_effect_bit` (atkp +0x0C, a second one at +6) picks the contact records of the effect package (FEPA trigger 0, kind bit 0, mask at
+0x3C); their name index is the FXSE row: 16 x (bank id * 100, slot, delay in frames, 0, flag). The effect's name says what it is (`BLIZZ_HIT`).

**The third cue is the guard** (version 3; versions 1 and 2 mixed it into every hit as "the body"). Measured in three recordings with NT's own sound: at
about 180 heavy and HP hits (the common waves 2243d.. and 14a12.. of 4482, 4483) 4595 is not there (0.00 of its level against the hit's, most within 0.08), and the
moments looked at where 4594 or 4595 is heard clearly all show a guard bubble struck, without a weapon sound.

**The pairs** (version 3): 104 from the same fighter's like hit in NT; 17 of the same element or weapon from another fighter. 012's stays where its clip also serves
something else (casting, a glow, two elements), for EX bursts, and for Laguna, Gilgamesh, Yuna, Chaos and Desperado Chaos, who have nothing close in NT.

**Kain:** NT's hit table has no spear: his thrusts, like Noctis's and Firion's lances and Sephiroth's sword, play the common weapon hit (4480 light, 4481
middle, 4482 heavy, 4483 HP; the blocks of four up to 4537 are mostly the same waves again). The spear is the thrust itself, his own bank `p_for110.sed`,
played by the timeline (event 0x082F) on the frame of the hit. Heard so in a recording (Fang and Claw, NT 710A/B, two hits): his sound 11 or 12 within 2
ticks of 4480, his the louder one. So his last HP hit (slot 36) is his sound 14 with 4583, as in 710B (from the timeline alone, not heard; the user likes it).
His light thrusts (slot 11) were his sound 12 with 4480 in version 3; the user did not like it: it peaks 0.31 s after the hit, 012's clip is over by then. NT's quick stabs (630B) play only a
swish (bank 31, `act_cmn01`, number 3) and 4480. Since version 4: his sounds 0 (a bright ring of metal, 0.3 s, from Gungnir) and 13 (a short blow) with 4480: 012's two halves, chosen by measure; approved by ear (user, 31 Dec).
34 (the kick of Lance Burst and `BR_A_SPIN3_1`) is 4566, the user's pick. The rest stays 012's: 28 Gungnir (NT 4480 alone), 30 the Jump (4589), 35. The numbers are not shifted: 4600, 4601, 4607 are silent.

**Recordings to measure against:** of the user's 39 moveset videos only those of Ardyn and the Onion Knight have the game's sound; the others are one looped
song from the first seconds to the last. In Kain's, with the song taken away from itself, a hit 32 dB below it would still be found two times out of three:
there is none.

**NT move sounds** (`hits.py` `MOVES`): Kefka's Hyperdrive, which also has NT's motion, plays NT's charge and shot (slots 28-31 of his bank, which no other move plays; not his
assist's). NT names a move's sounds in `player/obj/p_<code>.objx`, type 8, a list of timelines as 012's: u16 motion, u8 conditions (12 bytes each), u8 events, u16 offsets; an event is
u16 frame, u8 op, u8 n, f32, n words. Op 0x2F plays a sound: bank (210 = Kefka's own, 211 his voice), 0, number | volume << 16. The n-th timeline is the motion of the n-th clip in
`p_<code>_mot_00.gapk`. What NT plays for the flying wave is not in these data; 012 uses one sample for the shot and the wave, 0.1 s apart, so NT's shot is heard twice.

Level: 012's RMS over 012's length, peaks rounded off by at most 6 dB (three clips stay 1-3 dB under). Mods with a moveset of their own are left alone:
the key holds the sample's bytes (a sample of the original bank that such a mod keeps still gets NT's sound).

Tests: `tools/test_nt_hits.py`, `runtime/tests/test_sas_keyon.cpp` ("a fighter's bank"). Checked in game with version 1: the Battle Replay of 5565 ticks (Ultimecia, Kuja) gives the
same fighter states with the mod on and off, 189 hits played NT's sound, at most 14 long sounds at once, and
the whole recording is as loud (RMS 8425 / 8417) with no more clipped samples; fights against Kain, Tifa and Lightning play them
from banks with ids over 16 bits and from assist banks.

## Japanese voices (undub)

`tools/jp_audio.py --iso <undub.iso|cso> --work <install folder>` takes the voices of an undub (or Japanese) disc image and makes them an
option of the installed game (the installer wizard runs it when "Japanese voices (undub)" is switched on). It compares the undub disc's
`DATA/PACKAGE.BIN` with the installed one and extracts only audio that differs: the `voice/en/*` entries into `<work>/voice_jp/` (same
asset paths: the game asks for the English path and the loose-file layer serves the Japanese file), audio entries whose path is not in
`package_paths.txt` (RIFF / SSCF data) into `<work>/voice_jp/by_crc/<crc>.bin`, and for the `DATA/MOVIE/*.PMF` that differ, the
installed movie with the undub's sound spliced in, into `<work>/movie_jp/`. Menus, text and other languages stay as they are. Checked on the EU image with the USA undub: 5,663 voice files
(177 MB), 316 by-CRC audio entries and 34 movies (488 MB); a second run extracts nothing new.

In the game: Settings > System > Voice (appears once `voice_jp/` exists; `voice=jp|en` in settings.ini, `PSPRECOMP_VOICE=jp|en`), applied at the
next start. The runtime side is `games/dissidia/runtime/hooks_io.cpp` (`extra_dirs` voice pack in `PackageMods::build`, `remap_disc_path`
for movies). Built and linked 2026-11-10; **not yet heard in game**.

**Movies keep the player's picture** (since 18 November 2026, `splice_movie_audio`). The USA undub has another picture in six of its 34
differing movies (`END`, `UP_END`, `UP_GIL`, `UP_OPN`, `UP_PRI`, `DES01_010`), so a whole copy showed it with Japanese voices on. A PMF is
2,048-byte packs of whole PES packets; the sound is private stream 1 (`0xBD`): a 4-byte header (stream number, where the first frame
starts) then 752-byte ATRAC3plus frames, contiguous from the first sound byte on both discs. So the undub's sound byte n goes where the
installed movie's sound byte n is, and every header stays right. `DES01_010`'s undub sound is one frame longer: the last frame is left
out. A movie whose streams do not have that layout is copied whole, as before. Method from VCKing101's port
(https://github.com/VCKing101/Dissidia012-pc, `docs/port/japanese-voices.md`, "Movies"). Checked on the EU disc with the USA undub:
all 34 have the installed picture byte for byte and the undub's sound byte for byte.

**Story scenes are not fixed.** The undub disc changes only sound files: no `talkevent/*.evex` scene script differs from retail. Each
line of a scene waits a fixed time tuned to its own release's recording, and 302 voiced scenes have other scripts on the Japanese disc
(55 with other voice lists, 247 with other waits; VCKing101, same doc, "Story scenes"). On the undub, as on a PSP running it, Japanese
lines play on the English scripts: some are cut off, a few play under the wrong line (012 Chapter 2, Vaan and Terra), and 013's
narrations mix English-only recordings into the Japanese ones. Fixing that needs the Japanese disc (NPJH-50377) for its scripts.
