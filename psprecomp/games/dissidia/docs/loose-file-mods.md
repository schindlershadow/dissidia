# Loose-file mods

How the runtime replaces files of `PACKAGE.BIN` with loose files, the model size budget, model file checks, and the package index internals. Character mod folders (the normal way to add a character) are described in [../mods/README.md](../../../../mods/README.md); this is what happens underneath.

## How overrides work

Verified in game (16 Oct): a `mods/obj/p_gst130_1p.gmo` (Lightning's 1P model, `gst130`) with scrambled textures replaced the packaged one in the first battle. Character codes seen in the binaries: `one/two/thr/for/fiv/six/sev/eht/nin/ten` + `100/110/120/200/210` (FF number + variant), `gst100..130` for the 012 newcomers (`gst130` = Lightning), `org200/210` for Chaos.

Drop files in a mods directory and they replace the matching entry of `DATA/PACKAGE.BIN`; no ISO rebuild.
The directory is `PSPRECOMP_MODS`, default `<ms0's parent>/mods` (`<workdir>/mods` with `run.sh`). Nothing
changes (and nothing is intercepted) when it is missing or empty.

```
mods/obj/p_fiv100_1p.gmo          replaces that asset (path is case-insensitive, '/' or '\\')
mods/obj/p_fiv100.objx
mods/menu/jp/battle/chara_image/p_fiv100.gim
mods/by_crc/0a1b2c3d.bin          replaces the entry with that CRC32 (hex) - for assets not in the path list
```

**Installed mod folders (one toggle per mod, any platform):** a folder in the mods directory with a `mod.json` and an
`install/` folder holding files at their game paths is one mod the settings menu can turn on and off (*Settings > Mods*,
applies at the next start). While its `mod.json` does not say `"enabled": false`, `install/` counts as one more mods
directory: its `obj/`, `by_crc/` ... files override the game's, its `textures/` wins over the texture pack (loose
`<mods>/textures/` only adds pictures the pack has not, see texture-packs.md "Textures that join the applied pack"), and its `obj/`
counts for the model budget. Loose files in the mods directory itself win over a folder's, and folders go in name order.
Its `mod.json` may carry `"display"` (the row's name) and `"description"` (the row's help text in Settings > Mods; `\n` breaks a
line). A folder with a `mod.json` is never read as part of the loose-file tree. An `install/roster.txt` adds characters too (roster.cpp reads `<mods>/roster.txt`, then each folder's that is on;
a slot or code already taken is skipped with a `[ROSTER] ... skipped` line), so an added character ships as one folder with its built
files (character-mods.md, "Sharing a built character"). **`install/menu_add/<code>/`** (the menu pictures and names of an added character, with a slot-less `* code like ...` line in `install/roster.txt`) is merged at
the same start into the Quick Battle select pack, the Customization, Story and world map packs and the name texts, and `<mods>/.slots.json` keeps each
code's charId (roster.md, "Added characters: runtime slots"). **`install/abilities.add`** (mod folders that add abilities: an added
character, Bartz's Dissidia (2008) moves) is not a package file: at every start `ability_merge.cpp` merges the additions of the
folders that are on into `main.bin`, the ability names and the ability help pack (base: the loose whole file of an older install,
else the disc's) and serves the result from `<mods>/.merged/` ahead of all other files (log: `[MERGE] ...`), so any number of such
folders can be on together; a folder that is off adds nothing. Whole copies of those three files, in the mods folder or in a
folder, still work as before (they are the base). This is how a finished mod ships to a game with no
build step at start (Android, a release install):

```
mods/nt-lightning/mod.json                     {"name": "Lightning: Dissidia NT model", "enabled": true, ...}
mods/nt-lightning/install/obj/p_gst130_1p.gmo
mods/nt-lightning/install/textures/fc0807432147e17e.png
```

The log says `[MODS] mod folder on: ...` / `[MODS] mod folder <name>: off` and `[TEXPACK] mod folder pack ...`. (`hooks_io.cpp`
`mod_roots`, `package_mods.cpp` `walk`, `hooks_models.cpp` `prescan_mods_for_budget`, `psp_tex_pack.cpp` extra dirs.)

**Install Mod (.zip / folder):** *Settings > Mods > Install Mod (.zip)* and *Install Mod (folder)* open the system file picker
(Android: the document picker; Steam Deck game mode: the newest `.zip` in the mods folder, or the folder `_modzip_import`) and
write the result as one of these folders at the next-start rule above (`modzip_import.cpp`; `PSPRECOMP_MODZIP_IMPORT=<folder or .zip>`
installs at start and exits). It takes a mod folder (`mod.json` + `install/`, also inside one top-level folder of a zip: copied, an
update keeps `"enabled": false`), a loose-file tree (`obj/`, `by_crc/`, `menu/`, `text/`, `voice/`, `textures/` ... : wrapped
as `install/`, `mod.json` written) or a zip of PACKAGE.BIN entries named by CRC as communities share them (`9a5fad56.edat`: each
becomes `install/by_crc/9a5fad56.bin`; names that are no entry of the game's PACKAGE_INFO.BIN are skipped and listed). It refuses,
installing nothing, anything with a program or script in it (`.py .sh .exe .dll .so .bat .cmd .app .js .blend` ...) and a character
source folder (`mod.json` + `moveset/`, no `install/`: build it with `charmod.py build` first). Paths that leave the archive are
refused, the unpack is capped at 512 MB, and the folder is written to a temp folder and renamed into place. A costume pack or other DLC
(`<8 hex>.edat` files of which none is an entry of the disc's index, nothing of a mod beside them) goes to the DLC installer instead, which takes up to
4 GB ("Skins" below); `is_dlc` tells by the names, before anything is unpacked. Test: `tests/run_modzip_test.sh`.

**Share Mods:** *Settings > Mods > Share Mods* copies installed mods between any two devices on the same network, in either direction (PC,
Deck, Android; `mod_transfer.cpp`, its header has the protocol). The page has *Receive Mods*, *Send N Mods* with the total size, and a switch and
size for every mod and texture pack: what is on is sent (first those that are on in the game; the choice says nothing about the game). While it
works it shows what it does, a progress bar and *Stop*. Two ways to pair:

- **QR code:** the sender shows one while it waits. *Scan QR Code* (only on a device with a camera: the Android app, not the VR one) reads it inside
  the game (`QrScan.java` + `psp_qr_scan.cpp`, decoder `third_party/quirc`), and the copy starts without a question. It holds `DSMODS2:<secret>:<port>:<addresses>`.
- **6-digit code:** *Receive Mods* on the other device; both show the other's name and the code, and the players confirm it on both within a minute.

With several devices waiting on the network, the one that sees more than one lists them by name and its player picks one; the others say whom they
wait for. The list stands instead of the QR code (*Show QR Code* brings it back). One found is connected to after 1.6 s without asking. Devices with
a version from before the list are shown by address and can be picked too. One sender serves one receiver at a time.

- **Security:** X25519 keys made for that one copy, compared through the code (a device in between has one chance in a million per try) or proven
  by both sides with the QR code's 16-byte secret (HMAC over the connection's own key; made new for every copy), then
  ChaCha20-Poly1305 for everything (mbedTLS; a build without it has no row). Only private network addresses are answered. The receiver
  checks every name, path and size, and refuses programs. Nothing listens unless the row was chosen.
- **Copied:** the whole mod folder, any kind (characters, models, DLC, ISO patches), and its part of the shared `fx_shaders/`, merged by mod
  into the receiver's manifest. Only files that differ travel (size and hash). Not copied: loose files in the mods folder.
- A mod waits in `<mods>/.transfer_new/` once it arrived whole and replaces the receiver's folder of that name at the next game start
  (all of it or nothing); one that is off there stays off. Broken off: whole mods are kept, and the next try goes on from there. Files of `install/`,
  `dlc/` and `bgm/` that the sent version no longer has go. A waiting copy is thrown away when a file of it is not whole (power cut) or when it was an
  update of a mod that has been removed meanwhile.
- A file whose name does not work on every system (`a:b.png`) is left out and named at the end; a folder with such a name is not offered.
- **Pictures on a phone:** the receiver makes `.astc` files of a mod's replacement pictures (`install/textures/<16 hex>.png`) and does not keep the
  PNG (`nt-models.md`, *On a phone*). The file holds the hash of its PNG, so an unchanged picture is not sent again. One that was copied by hand has
  no hash and is sent once more. A phone sends its ASTC files as they are; a PC uses them too, unpacked by the CPU, but keeps its own PNG when the file was made from it. Test aid:
  `PSPRECOMP_TRANSFER_ASTC=1` / `0` (default: on for Android only).
- `PSPRECOMP_MODS_TRANSFER=receive` / `send:` / `send:<folder>` / `send:texpacks/<id>` (several: one per line) / `receive:<QR text>`
  starts it with the game and confirms by itself (tests). `PSPRECOMP_TEST_OPEN_PAGE=share:4` opens the page.
  Test: `tests/run_mod_transfer_test.sh`.

**ISO patch (xdelta) mods:** a community mod shared as an `.xdelta` patch for the disc image is installed as one of
these folders by `tools/xdelta_mod.py import` (or the setup's *ISO patch* option): the changed `PACKAGE.BIN` entries
go into `install/`, data appended to `PACKAGE.BIN` into `package_tail.bin` (served past the retail end), and changed
game code is recompiled at build time and swapped in while the mod is on. Details: [xdelta-mods.md](xdelta-mods.md).

**Blender add-on:** `blender/` holds the Dissidia character add-on (import from the ISO, model, animate, edit move events, export); `python3 blender/build_addon.py` builds the installable zip. Guide: [blender/README.md](../../../../blender/README.md).

**Move Studio:** `studio/index.html` (open in Chrome): one place for a character's moves: the animation in 3D, its events on a timeline, each hit's damage and knock-back, saved straight into the mod folder. Guide: [studio/README.md](../../../../studio/README.md). What every event does: [docs/moves-and-events.md](moves-and-events.md).

**Character mod folders:** each extra character lives in `mods/<name>/` (moves, hits, avatars, body as editable files; guide in [mods/README.md](../../../../mods/README.md)). `tools/run.sh` builds every folder there into the mods directory before the game starts, and adds a new one to the roster (`PSPRECOMP_CHARMOD=0` skips it; by hand: `tools/charmod.py build`).

New characters: `tools/new_character.py --work <workdir> --mods <mods> --slot 35 --code viv100 --like eht110 --name "Vivi" --series "FINAL FANTASY IX"
--logo logo.png --portrait face.png --slidein render.png [--model body.gmo --objx moves.objx]` writes the roster line and every file a roster slot needs
into the mods directory (`--dry-run` to preview, re-run to update, `--remove` to take it out); slots 35..42 need `PSPRECOMP_ROSTER_EXPERIMENTAL=1`
(`docs/roster.md`, "new_character.py").

The file may be any size, with one caveat for models: the game stages each model file (`obj/*.gmo`, `*.objx`)
in a fixed 2,506,752 B (0x264000) block, so a retail-sized limit applies unless the budget is raised. The runtime
raises it by itself to the largest `obj/` override (rounded up to 4 KiB, at most 11 MiB) and logs
`[MODS] ... exceeds the retail model budget ...: staging budget raised to N B`; `PSPRECOMP_MODEL_BUDGET=<bytes>`
sets it explicitly. A file beyond the 11 MiB ceiling logs `[MODS] warning: ... exceeds the game's model budget (N B)`.
The Museum's View Character and talk events read model files into a buffer of their own, which grows with the budget too
(`[MODELS] model read buffer in the pool`; `PSPRECOMP_MODEL_READBUF_OLD=1` = retail size, a big model freezes the viewer).
Details in `docs/roster.md` ("Model size budget"). Watch the log for `[MODS] override ...` lines; `PSPRECOMP_MODS_TRACE=<n>`
logs the first n package reads that were served from loose files.

Model files (`obj/*.gmo`): the game's loader takes the address of each vertex stream from two words in the
*chunk header* of every Arrays block, not from the array payload: chunk `+8` must be the chunk size and chunk `+12`
the offset of the first vertex from the chunk start (header size + 16, the 16 bytes being the array's own
`vtype/count/morphs/flags` header). Retail files always have them; a writer that puts the generic block header
(both words = header size) there makes every vertex stream start 16 bytes early, which renders as a blow-up of
huge triangles for 6- and 8-weight vertices (strides 18 and 20) and as subtly wrong triangles for 16-byte
vertices. The number of weights per vertex or per BlendSubset is not limited (verified in game with 4, 6 and 8, 8
bones per BlendSubset, merged parts and 1,766-index draws; see `tools/synth_weight_variants.py`).
`tools/gmo_arrays_check.py FILE.gmo [--fix OUT.gmo]` lists and repairs the headers.

Extra draw bones start visible. A modded character with extra drawn parts (the warp-dash ghost copies of the body,
a hovering sword, trail parts) shows them permanently, and ghost copies with their bright white-blue palettes
drawn over the real body make it look flat pale blue. The battle code keeps a per-character visibility table
(3-byte `{draw bone, state, arg}` entries, one slot per Part, at controller `+0x10c`, count at `+0x8e`); a draw bone
that is not in it is drawn unconditionally. It is pre-filled at battle start from the 18 bytes of the current
`atkp` record (retail lists wep0..wep15, wep17, wep18 only) and a bone is otherwise registered when an event
0x011B (show) or 0x011C (hide) first runs for it. `tools/objx_hide_bones.py IN.objx OUT.objx --gmo MODEL.gmo
[--skip-motions 16-19]` adds a whole-motion ranged 0x011C for each extra draw bone to every timeline that does not
already show or hide it (self-test: `python3 -I tools/test_objx_hide_bones.py`). Verified in game with the Noctis
GMO: dark outfit, no ghosts, no hovering sword. The warp-dash motions' own show/re-hide were not exercised.

How it works. `PACKAGE_INFO.BIN` is `{u32 0x20090218, "pack", u32 count, u32 0}` followed by `count` 12-byte
entries `{u32 crc, u32 sector, u32 size_flags}`, sorted by `crc`: the BZip2-style CRC32 (polynomial
`0x04C11DB7`, MSB first, init and final xor `0xFFFFFFFF`) of the lowercase asset path; `sector` is
the byte offset in `PACKAGE.BIN` divided by 2048; `size_flags` is `flags << 28 | byte size`. The entries tile
`PACKAGE.BIN` with no gaps. The game reads the whole index into memory at boot and then seeks to
`sector * 2048` and reads exact sizes. The game module intercepts reads of both files through the
`PspIoPolicy::classify_open` / `overlay_read` seam (`runtime/include/hle/psp_hle_io.h`): the index the game
sees has the new size patched in, and a read inside an overridden entry is served from the loose file
(zero-padded to the sector). A replacement that needs more sectors than the original is moved to virtual
sectors past the end of the real `PACKAGE.BIN`, so it never overlaps a neighbour. The `flags` nibble is kept.

The game keeps 20 bits of a sector, so nothing can be served from 2 GiB or more: past the 1.03 GB retail package that
leaves about 1.1 GB for moved files. Model files (`obj/`) go last; when they do not all fit together (the 27 NT
fighters: 189 files, 1.3 GB), none has a fixed place. Each gets one in that room when the game looks its entry up
(`hooks_index.cpp` find / entry hooks -> `dissidia_mods_bind` -> `PackageMods::bind`, written into the game's index),
taking the place of the files placed longest ago (log `[MODS] placed <asset> at sector N`). Before 18 Dec the files
scanned last stayed retail (`[MODS] skip (no room below 2 GiB ...)`): every fighter after Squall in the mods folder.
`PSPRECOMP_MODS_LAZY_OLD=1` = the old layout. Files only the runtime reads (`fx_shaders/`, `.face`, `.lod`) are no longer
index entries.

A file whose path hashes to no existing entry is appended to the index as a new entry. It is only reachable if
the game asks for that path (every file `tools/new_character.py` writes is one the engine requests; verified in
game with eight scaffolded slots, see `docs/roster.md` "Package index capacity"). The game reads the index into a fixed
`0x20F8C`-byte buffer, which held about 210 new entries; `hooks_index.cpp` lifts that: once the patched index no
longer fits, the loader reads it into a host-heap block of `0x26400` bytes (13,054 entries: the 11,043 retail ones
plus up to 2,000 new ones; the boot log prints `[MODS] package index capacity ...`) and the four functions that
touch the buffer use that block. Retail and small mod sets keep the original buffer and code path. More than 2,000
new entries are dropped with a warning (first ones kept). `PSPRECOMP_INDEX_EXTENDED=0` goes back to the old
~210 ceiling, `PSPRECOMP_INDEX_RELOCATE=1` relocates even when the index fits (test aid).

`package_paths.txt` lists the 8474 asset paths (of 11043 entries, 76.7%) whose CRC matches the EU index. They
came from strings in the EBOOT, the overlays and the package contents, expanded with the game's own path
templates (`obj/%s.gmo`, `voice/en/event/...`, ...). It is documentation only: overrides hash your path, so
a path missing from the list works the same. Unnamed entries are mostly `.objx`/`.arc` containers (ARC),
`.gim` textures and a few hundred `.at3`.

Tests (host, no game run, need your extracted disc: `PSPRECOMP_DISC0`):
`games/dissidia/tests/run_package_mods_test.sh` (index parsing, CRC, ranges, relocation, and the glue against the real `PACKAGE.BIN`).

## HD Models: Player Only (Settings > Mods)

A model mod far heavier than retail (the NT ports: ~48k triangles where retail fighters have a few thousand) costs a phone most of
its frame: contact shadows and ray-traced reflections skin every vertex of every fighter on the CPU. With **HD Models: Player Only**
on (saved as `player_only_models` in settings.ini; `PSPRECOMP_PLAYER_ONLY_MODELS=0/1` overrides it), only the player's fighter and
its assist use the mod's model (in tag team and free-for-all also this player's tag-ins and their assists); everybody else, team mates
run by the CPU or other players included, gets the retail one. It works on file names, for any character and any model mod
(`runtime/player_models.cpp`):

- Every override of `obj/p_<code>_<n>p.gmo` / `_a.gmo` is relocated to virtual sectors even when it would fit
  (`PackageMods::set_keep_retail`), so the retail bytes stay readable, and its retail index entry is kept.
- The find-by-name hook (`hooks_index.cpp`) matches a model lookup (`obj/P_GST130_2P.gmo`) against the battle setup blocks
  (`0x09AFB8A0 + side * 0x1060`: model object id +0xF3A, assist +0xF3E; the object table entry's name at +36). A name only side 1
  uses gets a copy of the retail entry; side 0's names, and names no side uses (menus, story scenes), keep the mod's.
- A mirror match gives the CPU the second costume (`P_GST130_2P`), so it is told apart; two sides in the same costume both keep the
  mod's model.
- Tag battles: "the player's" are this player's own fighters (`tagteam.cpp pm_mine`: offline the human's team record without its CPU
  rows, plus both players' picks in split screen; online the lobby rows of this copy's player). The extras and tag-ins have no setup
  block, so each file is decided while `load_character` / `xas_build` loads it, and later questions (NT scenes, cloth) get that answer.
  A file the player's fighter shares with somebody else's keeps the mod's model. A copy with no fighter of its own keeps every model.
  Split screen: a player who takes a fighter the game picked for the CPU sees its retail model. `PSPRECOMP_PLAYER_ONLY_TAGTEAM_OLD=1`:
  only the two setup blocks count.
- Online "the player" is this copy's own fighter (the game's net object: session + 0x10D8, local index +0x44;
  `comm_battle.cpp dissidia_comm_local_side`); a watcher keeps every model. A loose-file model mod does not change matchmaking
  (only xdelta mods do), so one player may have it and the other not. The model only changes what is drawn.
- Checked 10 Dec, desktop, `mp_fast.py --mode duel`, Lightning vs Lightning, the mod on copy A only (B: no mods): option on
  (A plays side 1: `[PMODELS] obj/P_GST130_1P.gmo ... retail model (this copy plays side 1, online)`) 1,306 frames compared,
  0 mismatched; option off (A draws both NT, B both retail) 3,124 frames, 0 mismatched.
- Checked 10 Dec on the desktop: Lightning NT vs Lightning, `[PMODELS] obj/P_GST130_2P.gmo: the other side's fighter, retail model`,
  both fighters drawn. `PSPRECOMP_FIND_LOG=1` logs every package lookup with its caller.

Game modules add such saved on/off rows to the Mods page with `psp_settings_add_mod_option` (`psp_settings.h`): read at the next start, or at once when the
option has a `changed` callback. There are at most 8 rows, and Dissidia uses all of them.

## NT's drawn extras: a switch for each (Settings > Mods)

For the NT ports (nt-models.md). All on by default, applied at once, only drawn: replays and online matches are the same with any setting. A row is there only
when a mod that is on has such files. The environment variable wins over the setting (`0` = off, anything else = on).

| Row | Setting | Files | Environment |
|---|---|---|---|
| NT Stances (stance, run, jumps, dash, dodges) | `nt_stances` | `obj/p_<code>_<n>p.poses` | `PSPRECOMP_NT_POSES` |
| NT Cloth Physics (capes, what hangs on weapons) | `nt_cloth` | `.cloth`, `.strands` | `PSPRECOMP_NT_CLOTH` |
| NT Summons | `nt_summons` | `.summon` | `PSPRECOMP_NT_SUMMONS` |
| NT Effect Pictures | `nt_effects` | `<mod>/install/nt_effects.txt`, `<mod>/shapes/obj/p_<code>.objx` and `.shots` beside it (at the next start) | `PSPRECOMP_NT_EFFECTS` |

- They work with *NT Intro and Victory Scenes* off too (then the capes are cloth during the original scenes as well). A switch drops all of the fighter's drawn state and
  reads the files anew, so no half-blended pose or hanging cape is left (`nt_poses_step`, camera.cpp). A file made for another number of bones than the
  model has is not used and is named once in the log.
- `nt_effects.txt` names the pictures of the mod's `install/textures/` that are NT's effects: one texture id a line, spelled as the file name without `.png`, `#`
  starts a comment. With the row off they are not used from that mod, so the texture pack's picture or the game's own shows
  (`psp_texpack_set_mod_skip_provider`; the folders are read again and every texture reloads).
- `<mod>/shapes/` of an NT mod is a root of its own behind all other mods' (nt-models.md "Effect shapes"): a moveset file holds moves *and* effects, so a mod with its own
  `obj/p_<code>.objx` (bartz-dff, an ISO patch) wins and only that fighter's NT shapes are lost.

## Skins: costume packs beside each other

A costume pack made for the PSP game reuses the official DLC's rows and file names, so two packs replace each other. *Install a Skin Pack* on the Skins page (or *Install DLC*, the same importer) takes such a pack apart (`runtime/skins.cpp`): files identical to the official DLC (hash table `dlc_official.inc`) are installed as the DLC, every other player costume becomes a **skin** in

`mods/skins/<id>/{skin.json, model.gmo, assist.gmo, aura.exex, face.gim}`

with id = the first 16 hex digits of the model's SHA-256, so the same skin in two packs is kept once. Music and unknown files are left out and counted; damaged models are left out and named.

- **Viewer**: the Skins page shows the chosen skin as a turning model in its idle pose, without its weapons (`skin_view.cpp`: drawn on the processor by a thread of its own, from the skin's `model.gmo`; the game is not involved). It starts after a short rest on a row.
- **On and off**: Settings > Mods > Skins, by fighter, with the skin's battle picture. Up to 8 per fighter are on (costumes 5..12; 4 stays the official DLC's) and 195 rows in all, a skin with an assist model taking two (rows 55..249; 1..54 are official, 250..255 are for online matches). New skins are switched on in turns over the fighters until the rows run out. Changes apply at the next start.
- **At start** the skins that are on are shown to the game as more DLC: `dlc_mod.cpp` answers the memory stick look-ups with made-up row files (`mods/skins/.rows`) and the skins' files. The row is a copy of the disc's first costume, so only model, aura and picture differ. The first time, the model gets the disc's travel and hit bones ([formats.md](formats.md): a skin never changes hits) and the disc's `.cosx` is put next to it.
- A skin that is on but cannot be prepared keeps the usual look; its help text on the Skins page says why (`skin_problem`). The page lists up to 256 skins per fighter.
- What a crash during an install leaves behind (`mods/.dlc_unpack`, half-written skins) is removed at a start more than an hour later (`skins_clean`).
- **Extra weapon rows** of a pack are not used: such a skin shows the fighter's usual weapon (18 of the 665 costumes looked at).
- A costume number without a row (a skin that was switched off or deleted) falls back to the first costume.
- When two fighters of the same character need different outfits, the game picks from the disc's and the official DLC's only.
- **Online** the other players see the skin too, for that match only: [multiplayer.md](multiplayer.md) "Skins".
- Skins are off in PPSSPP-compatible play with Extras off.
