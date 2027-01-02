# NT Extras Rollout Implementation Plan

> **For agentic workers:** Steps use checkbox (`- [ ]`) syntax for tracking. From Task 4 on by subagents (user, 30 Dec: Opus for design, Sonnet for code; no work done twice).

**Goal:** Sharp, uncropped NT portraits and no sword in Vaan's idle, then every approved NT proof of concept (stances, cloth, summons, effect pictures) in the normal build, the installer and the settings menu.

**Architecture:** The converter (`games/dissidia/tools/ntmod/`) writes extra files next to each fighter's model; the runtime draws them and never touches the simulation. Portraits change source from NT's cropped `icon_chr` to its whole `img_form`, enlarged with Real-ESRGAN. The proofs of concept get one entry point, `nt_mod.extras`, and one settings switch each.

**Tech Stack:** Python 3 (numpy, scipy, PIL), C++20 runtime.

**Spec:** the user's messages of 30 Dec 2026: "remove the sword from vann for idle" / "Portraits: did you downscale these to a lower resolution? they look low res. for the ingame icons, I think you may be cutting off too much with a fade, you can make them larger like the original WoL one. same for the player select one, I think your cutting out too much. test to see how much you can keep ingame" / "continue with the other work" (= `~/dissidia/ntmod/HANDOFF_NOW.md`, "Left" and "Next").

## Measured before planning (test cards in the texture slots, 480x272 screen)

| Slot | Size | What the game shows |
|---|---|---|
| fight portrait `chara_image/p_<c>_<1p,2p,3p>` | 128x128 | left side x 29..127, right side x 0..104, rows 0..109; HP numbers are drawn over x > 92 on the left and x < 32 on the right; ring centre (66.5, 79.6) |
| select `character_select/chara2/p_<c>_1p` | 256x256 | x 0..220 with the game's own fade over x 0..48; match setup screen: left x 48..224, right x 16..208; rows 0..235, menu boxes over rows > 112 there |
| grid tile (`menu_pk_free_battle_gim_2`) | 32x64 | 012's tile carries its own frame and background, which NT's lost |

- Nothing was scaled down by more than 4 % except the grid tile (0.8). NT's `icon_chr` is only 360x676 and cut at the top and sides; the select picture was made at 3x while the user's screen shows it at about 5x, so it is stretched.
- NT's `img_form_p_<code>_NN` (772x772, 38 fighters) is whole, in colour, one per outfit and colour. Enlarged 4x with `realesrgan-x4plus` it is clean at the size shown.

## Global Constraints

- Worktree `~/code/dissidia-ntvaan/psprecomp`, branch `nt-vaan-arms`; commit and push every commit; no PRs; commits end with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.
- "NT assets are for personal use only: never commit them." No NT picture, sound or model in git or online.
- No headless agents, no Gemini. No decimated models. Golbez's look stays as approved.
- Desktop 192.168.2.131: claim in `~/dissidia/tt/headless/claims.md` first, release after; `bash s/playing.sh` (exit 0 = user is playing: pause); hidden runs only; `nice`, `SDL_AUDIODRIVER=dummy`, `PSPRECOMP_RUMBLE=0`; write only in `~/dissidia/work_ntv10`.
- Installing on any of the user's devices needs their yes, each time.
- Test with the user's settings: Japanese voice, texture pack `recomp-hd` on.
- Drawn only: replays and online matches must not change. Settings rows apply offline and to one's own screen.

## Review Focus

- No upscaler on the machine (Windows, Android, most Linux users): portraits are still made, whole, only softer. Pinned in Task 2.
- A costume whose NT outfit has no `img_form`: falls back to the fighter's first form, never a missing picture. Pinned in Task 2.
- A file from an older build (`.poses` without SHOW, no `.cloth`): the fighter shows as before, no crash. Pinned in Task 4.
- A setting switched during a fight: takes effect without a stale pose or a cape left hanging. Pinned in Task 4.
- Cloth or summon on a slow handheld: stays in budget or is off there by default. Pinned in Task 7.

---

### Task 1: Vaan's hands are empty while he stands

**Files:** Modify `games/dissidia/tools/ntmod/cast.py:944`, `games/dissidia/docs/nt-models.md` ("Weapons in the hand")

**Interfaces:** Produces: only `CAST['six100']` has `idle_shows`.

- [x] **Step 1:** Remove `gst120` from the `idle_shows` line; the doc says Terra only, and "Vaan: taken out again (user, 30 Dec)".
- [x] **Step 2:** Rebuild his poses: `python3 -m ntmod.poses NT DISC <copy of m39>/vaan-nt`. Expected log: "limbs N cm apart from 012"; if it ends in "the same stance, left out", delete the old `p_gst120_*.poses` from the mod.
- [x] **Step 3:** Stance film of Vaan (`atrac/pfm.sh`) and of Terra: his hands empty, hers with the sword; one attack of Vaan: the weapon still appears in it.
- [x] **Step 4:** Commit "Vaan stands with empty hands".

### Task 2: Whole, sharp portraits

**Files:** Modify `games/dissidia/tools/ntmod/portraits.py`; create `games/dissidia/tools/test_nt_portraits.py`; modify `games/dissidia/docs/nt-models.md` ("Portraits")

**Interfaces:**
- Produces: `form(pics, code, outfit) -> ndarray | None` (RGBA of the outfit's first colour); `enlarge(pictures: list[ndarray], esrgan: str | None) -> list[ndarray]` (4x; Lanczos when `esrgan` is None or the program fails); `make(pics, disc, code, esrgan=None) -> {picture id: Image}`.
- (30 Dec: the upscaler is out, the user found it bad; `enlarge(pictures)` is a plain resize.)

**Redone 30 Dec (user: the poses changed and it looked worse):** every picture is `icon_chr` again, completed by `whole()`; no `img_form`, no `no_rim`, no upscaler. What follows is the thrown-out version.

Decisions:
- Fight and select pictures come from `img_form`; tile, strips and VS square stay on `icon_chr` (a close face), enlarged first.
- Output: fight 8x (1024), select 6x (1536), tile 8x, strips and VS 8x.
- Fight: no ellipse and no fade at the sides or top. The head is as wide as now (012's), its centre at (66.5, 78 minus what the horns need); everything above and beside it inside x 32..92 stays, thin tips may reach x 29..104. Below row 80 the chest follows 012's ring curve, so nothing covers the HP bars.
- Select: hair or horn top at row 6 or lower, figure down to the thighs, face near x 128, whole weapons inside x 24..216; cut only by the picture's own edge, the bottom 12 rows soft.
- The tile keeps 012's own frame and background: NT's head goes over 012's tile, inside its frame.
- White rim of `img_form`: alpha pulled in by 1 source pixel.
- Outfit -> form number: the numbering is read from NT's files and written as a table only if it is not regular.
- `whole()`, `align()`, `one_piece()` and `FACE` entries no longer used are deleted.

- [x] **Step 1: Failing test** `test_nt_portraits.py`, made-up pictures, no NT data:

```python
def test_enlarge_without_upscaler():
    a = np.zeros((20, 10, 4), np.float32); a[5:15, 2:8] = 255
    assert P.enlarge([a], None)[0].shape == (80, 40, 4)
    assert P.enlarge([a], '/nowhere')[0].shape == (80, 40, 4)      # a broken path is not a failed install

def test_fight_keeps_horns():       # figure with 2 px wide horns up to the top of the source
    q = P.fight(figure_with_horns(), head=HEAD)
    assert q.shape == (1024, 1024, 4)
    rows = np.nonzero(q[..., 3].max(1) > 200)[0]
    assert rows[0] <= 16 * 8 and rows[-1] <= 102 * 8               # up to the top; not over the HP bars
    assert q[: 50 * 8, :, 3].max() == 255                          # no fade over the head

def test_missing_form_falls_back():
    assert P.form(Fake({'img_form_p_six100_00': A}), 'six100', 2) is not None
```

- [x] **Step 2:** Run it, expected: FAIL (no `enlarge`).
- [x] **Step 3:** Implement the functions above.
- [x] **Step 4:** Run it, expected: PASS.
- [x] **Step 5:** All 27 fighters, 3 outfits: two sheets (fight, select) with 012's row above NT's. Check: no cut horns, hair, hats or weapons; heads of one size; outfit matches the model of that costume.
- [x] **Step 6:** In game with the user's texture pack: fight as player and as CPU (Warrior of Light, Garland, Exdeath, Terra, Kefka, Cloud), select screen and match setup. Numbers and bars readable, frames on the tiles.
- [x] **Step 7:** Commit "NT portraits: whole figures, sharper, per outfit"; send the user the sheets.

### Task 3: Stances, cloth and summons in the normal build

**Files:** Modify `games/dissidia/tools/nt_mod.py` (`extras`, `MOD_VERSION` 32), `games/dissidia/tools/ntmod/poses.py`, `cloth.py`, `creature.py` (`main` split into an in-process call), `games/dissidia/tools/test_nt_mod.py`

**Interfaces:**
- Produces: `poses.write(nt, disc, recipe, folder)`, `cloth.write(...)`, `creature.write(...)`, same arguments, each returning the file names it wrote ([] when the fighter has none). `extras(nt_dir, disc, built, recipe)` calls all three after voices and portraits.
- An extra that fails prints `WARNING: <extra>: <reason>` and leaves the model usable; it does not fail the install.

- [x] **Step 1:** Test in `test_nt_mod.py`: `extras` with stand-ins, one of which raises: the others' files exist, the output has the WARNING line, exit 0. Run: FAIL.
- [x] **Step 2:** Implement. Run: PASS.
- [x] **Step 3:** Cloth for the 14 fighters with a cape (`bake` finds them); filmed in run, jumps, dodges, dash and an attack; none left out, since a cape swings at most 70 degrees from where it hangs.
- [x] **Step 3b:** (user, 30 Dec) What hangs on a weapon (Tidus's tassel was stiff and spun): joints and ropes for 11 fighters (`strands.py`). Open: the user sees it in the game.
- [x] **Step 3c:** (user, 30 Dec) Terra's neck, collar and hair fused: `_attach` and `_tuck` took the ponytail's bones; also Shantotto, Zidane, Sephiroth.
- [x] **Step 4:** Full build of all 27 (`atrac/b46`, the four above `agents/main/out`): in-game models too large 0, damaged UVs 0 of 141, fewer files than m39: only Ultimecia's assist voice (stricter picks). Installed on the desktop as `atrac/m47`.
- [x] **Step 5:** Committed.

### Task 3b: NT's ways of moving, Kuja's red orbs, stricter voices (user, 30 Dec)

- [x] **Step 1:** `poses.MOVES`: run, jump, fall, landing, air hop, dash, dodges, recovery. Only drawn; replay on and off the same in every tick.
- [x] **Step 2:** Films of all 27, faults fixed (Cloud of Darkness's tentacles grew: they keep 012's motion). Open: the user sees them in the game.
- [x] **Step 3:** Kuja: fire and ice orbs, at 012's glows, the glow a rim.
- [x] **Step 4:** Voices: the user's picks up to Cloud of Darkness, the other 21 as strict.

### Task 4: A switch for each

**Files:** Modify `games/dissidia/runtime/camera.cpp` (`nt_poses_step`), `games/dissidia/runtime/hooks_io.cpp` (beside `kScenes`), `games/dissidia/tests/test_nt_poses.cpp`, docs `loose-file-mods.md`

**Interfaces:** Produces settings, all `PspModOption` and on by default: `nt_stances` "NT Stances", `nt_cloth` "NT Cloth Physics", `nt_summons` "NT Summons". The `PSPRECOMP_NT_*` variables win over them.

- [x] **Step 1:** Test in `test_nt_poses.cpp`: a state that was mid-blend and is switched off gives 012's pose on the next step; an empty `.cloth` or an old `.poses` file loads as "nothing". Run: FAIL for the switch.
- [x] **Step 2:** `nt_poses_step` reads the three options each tick; on a change it drops `state`, `beside` and `cape`. Run: PASS. A `.poses` / `.cloth` / `.summon` whose bone count is not the model's gets a line in the log instead of silence.
- [x] **Step 3:** Hidden run: settings menu shows the three rows; switch each off and on in a fight (Golbez), a picture after each.
- [x] **Step 4:** Replay of a fight recorded with all on, played with all off: same result. Commit "Settings: NT stances, cloth, summons". Done 30 Dec: 5565 of 5565 frames the same with all on, all off and all off again. Four rows (`nt_stances`, `nt_cloth`, `nt_summons`, `nt_effects`), at once, also with NT's scenes off. Installed on the desktop.

### Task 5: NT effect pictures

**Files:** Modify `games/dissidia/tools/ntmod/sparks.py`, `nt_mod.py` (`extras`), `test_nt_sparks.py`, docs

**Interfaces:** Produces `sparks.write(nt, disc, recipe, folder)`: the 16 shared pictures (same bytes in every mod) plus the fighter's own, as `install/textures/<id>.png`.

- [x] **Step 1:** Test: two fighters' folders have identical shared files; a fighter without own entries gets the shared ones only. FAIL, then implement, PASS.
- [x] **Step 2:** Sort the ~370 other pictures (`atrac/fx/all`) into "has a like in NT" and "glow or gradient: smooth". Add entries only where the shape is the same thing; 012's colours and brightness stay.
- [x] **Step 3:** Fight film with and without for six fighters, side by side; an effect that reads worse is left out. Setting `nt_effects` "NT Effect Pictures".
- [x] **Step 4:** Commit; send the film.

### Task 6: Effects still missing

**Files:** Modify `ntmod/effects.py`, `scenes.py`, `cast.py`, `build.py`; docs

- [x] **Step 1:** Terra's victory in Trance (`rtm/p_six100_30000`, has a `.gepk`). List every fighter's 30000 / 30100 with and without `.gepk`; find how 012 picks the victory after an EX Burst or in EX Mode (does the script differ from 1200?). Written into the docs either way. Done: `30000` is an INTRO version, not a victory; Terra's and Garland's intros now end with the version that has effects, Kuja has the flash. Table in docs/nt-models.md.
- [x] **Step 2:** (closed 30 Dec: the Paladin's victory is in, m51; no other fighter has one) If 012 can tell them apart: the second victory for the fighters NT has one for, played when they win in EX Mode; the normal one otherwise. If it cannot, the runtime picks by the EX flag at the end of the fight. Found: 012 plays 1200 in EX Mode too, and only Cecil's Paladin has a really different NT victory (`for100_40000`). Open: needs a clip, camera and sounds per form in the runtime.
- [x] **Step 3:** (format read, `gepk.py`; approved 30 Dec; NT effects in 012's moves are a session of their own, `nt-move-effects`) NT's effect shapes (meshes in `.gepk`): write down the format for Golbez and Terra from the files; one proof of concept each, with a film. No more fighters until the user has seen it.
- [x] **Step 4:** Garland's cape in EX Mode: picture of 012's EX body beside NT's; if 012's is not white, find the cause and fix it. Nothing to fix: 012's own is white with violet markings (user, 30 Dec, with a picture).

- [x] **Step 5:** (closed 30 Dec: 012's own dress lifts the same way, no change made; the grey dress was a wrong material reading, fixed) Yuna's dress train in outfit 1 swings up stiff like a tail in jumps and landings: as cloth (`cloth.py`), or limit how far it swings. (30 Dec: only her 3rd outfit, the white dress; 1 and 2 filmed and good.)

### Task 7: Installer, speed, devices

**Files:** Modify `setup/extras.cpp`, `games/dissidia/tools/nt_mod.py`, docs

- [x] **Step 1:** End to end on the desktop from an empty folder: install two fighters with the real installer; same files as in b40.
- [x] **Step 2:** Dropped: no AI upscaler (user, 30 Dec: "look really bad, go back").
- [ ] **Step 3:** Cost of cloth, summons and stances: desktop first, then Deck and RP6 (claimed, game closed, own folder). Over 1 ms a frame: off by default there. Cloth on the RP6 (test_nt_cloth, 30 Dec): 0.06-0.43 ms a fighter on the fastest core, 0.1-0.7 on the next ones: stays on. Stances and summons not timed there. Deck, 31 Dec, real 3v3 fights: 11.2 ms with all mods, 9.6 without; capes 0.3, effects 0.2, summons nothing clear: all stay on. Left: stances and summons on the RP6
- [x] **Step 4:** NT music in the installer on Linux and Windows (atracdenc / ffmpeg), or a clear message when they are missing (done). User, 30 Dec: ship both programs in the installers when their licences allow (LGPL 2.1: yes), else download them. `nt-music` belongs to every install too (forgotten on 30 Dec). Done 30 Dec: both built from pinned sources into `toolchain/bin` (`toolchain/music_tools.py`), 119 of 119 tracks with the Linux programs and with the Windows ones under wine; +1.2 / +1.5 MB. Open: a real Windows PC, done too: the four source tarballs are attached to each release (`release/source_archives.py`; user: "sure").
- [ ] **Step 5:** Ask for the go: desktop (installed), RP6 (installed 31 Dec), Deck (installed 31 Dec), laptop (installed 31 Dec), Quest (user, 31 Dec: not now).

### Task 8: What else NT has (looked through 30 Dec, user: "look into what else could be taken from NT"; nothing here starts without the user's pick)

Picked 30 Dec: "do 1,2,4 and 5. terra's NT tornado looked fine to me / 3: the fighters would have to use their NT moves as 012 moves do not suit them, if we cannot do that then skip this". So: colours, summons, sounds, effect shapes (the tornado too); new fighters only with NT's own moves, tested first (NT's `player/obj/p_*.objx` is 012's ARC container with script map, timelines and hit volumes, version 3).

- [x] colours (nt-x-colours, fcf7fd74, merged): a picture per colour, picked with the LOOK button; not styles, so the 8 skins stay free
- [x] summons: DROPPED (user, 30 Dec: NT's Ifrit, Shiva and Bahamut are its summon system's, not Yuna's; "valfore may be the only one that show up in NT, if this is the case drop the idea"). Checked: `item/w_ten110_02` (Valefor, in the build already) is her only creature in NT
- [x] footsteps (nt-x-sounds, 9903cf5d, merged; installed on the desktop, "sound good" in game): footsteps and landings approved by ear (30 Dec: "sound good, can we use the full ones?"): now NT's full clips instead of ones cut to 012's length. Hit sounds not done: NT's 207 clips have no names
- [x] effect shapes (nt-x-shapes2, ab5a93fb, merged): 8 effects, Black Materia approved by the user; not installed yet
- [x] hit sounds, matched to 012's (nt-x-hits, ade8393d, merged, mod `nt-hits` installed on the desktop); the user noticed the change in game (30 Dec), verdict open; page: agents/hits/page/index.html there
- [x] missing scene flashes: Firion, Golbez's victory, Cloud of Darkness's ring, Jecht's kick (nt-x-flashes) merged, installed with the next build
- [x] Cecil's Paladin victory (nt-x-paladin) installed (m51)
- [x] can NT's moves run in 012? Melee yes: three ground hits of Noctis land in a real fight on Cloud's body (nt-x-moves, 50b7563c, `docs/nt-moves.md`). Projectiles not shown yet (Rinoa, Ace, Y'shtola need them)
- Noctis as a whole fighter and NT's battle systems: a session of its own (user, 30 Dec), branch `nt-fighters`; not part of this plan
- [x] Golbez's Shadow Dragon in fights bugs out at some points (user, 30 Dec): review and polish (nt-x-dragon): merged, installed (m51)
- [x] Garland's other weapon forms with the new blade (nt-x-garland): done, see his axe below
- [x] colours: if they come as styles, more than 8 styles must fit (user): they do not come as styles

All 10,306 files of the archive by kind. Used so far: models, weapons, scenes, stances, voices, music, portraits, effect pictures, Golbez's dragon, Yuna's aeons.

| What | How much | In 012 |
|---|---|---|
| Colours | 3 per outfit; we use the first of each | about 160 more looks on the bodies already made: only pictures change (to check per fighter) |
| Fighters 012 lacks | 11: Y'shtola, Ace, Ramza, Noctis, Snow, Kam'lanaut, Vayne, Locke, Rinoa, Zenos, Ardyn; 2-3 outfits, voices, scenes, portraits each | as added characters on a donor's moves (docs/roster.md); NT's own attacks are not converted. First try: Noctis, who has a slot (charId 34) |
| Summons | 7 whole creatures with motions and effects (Alexander, Bahamut, Ifrit, Leviathan, Odin, Ramuh, Shiva), Shinryu in two forms | shown beside the fighter while 012's summon plays, as Golbez's dragon is |
| Stages | 16 worlds, Materia's and Spiritus's realms, the last battlefield, summon arenas: 90-425 MB each | the heaviest: as a look over an 012 stage of like shape, or a new stage with its own collision (`.cod` not read) |
| Sounds | 20 kinds of footstep by ground, hits, menu, stage ambience, chat lines per fighter | footsteps and hits by replacing 012's clips |
| Films | opening, story and ending, 40 files | title / opening film |
| Effect shapes | read (`gepk.py`); solid things gain (Golbez's rock), wind and light do not | 10-20 picked by hand |
| Materia, Spiritus, the Moogle, the crystal | models | extra bodies |
| Not worth it | menus, fonts, story text, shaders, missions, collision | 012 has its own or cannot use them |

### User's report of 30 Dec, evening

- [x] Garland's axe: his blade folds as in 012 (three attacks filmed beside 012)
- [x] Stage pieces missing in the F2 camera, their shadow still there: the game hides what its own camera does not see
- [x] Broken stage pieces left their ray-traced shadow (all stages but World of Darkness)
- [x] Tag battles: the partners' opening banters are 012's (user, 30 Dec): all NT scene code knows only the two main fighters (nt-x-tagbanter). Online too: the scenes are shared with the match. Merged, installed (m51)
- [x] Tag battles: Kefka's death voice when Cloud was killed (user, 30 Dec): the slot's first fighter is looked up, and a fighter parked off the stage still plays his defeat scene (nt-x-tagbanter). Merged, installed (m51)
- [x] Stage parts in the F2 camera, second cause: the game fades what its OWN camera is inside of (`stage_fade`, camera.cpp); filmed old and new
- [x] Lock-on: after a kill the moves still went to the dead foe while two others were in a chase (`lock_govern`, tagteam.cpp; check `sp_ffa_lockchase`)
- [x] HUD: locked on Kuja, the panel showed Yuna: the HUD heap had no room for the 7th portrait (check `sp_ffa_portrait_full`)
- [x] Tag battles: partners have no NT stances or cloth during the fight (same cause as the banters: two main fighters only). Every partner is in the drawn list now (`nt_actor` from side 3 on, camera.cpp); filmed with Golbez, Exdeath, Kain, Warrior of Light as partners. Installed (program only). Assists still have none
- [x] Check `sp_ffa_banter_order` failed when the CPU knocked the player out before the forfeit walk: the CPUs stand still in it now (`PSPRECOMP_DBG_NOAI`; 8 of 8 runs)
- [x] Exdeath: his navy sash came through the cape (not his back) after ~2 s of standing. Hanging pieces were fixed to the hips in the cape's collision skin while 012 swings the drawn ones; `cloth.py` `swung()` puts them on the built model's bones. Filmed old/new. 27 of 42 capes change (Emperor, Golbez, Kain, Warrior of Light, Onion Knight ...); only `.cloth` files. Installed 30 Dec, set m52, version 36, with the flashes for Firion, Golbez, Jecht and Cloud of Darkness. Not reproduced: the fold in the air that shows the lining
- [x] 012 itself (no mods) draws Golbez's attack effects as a picture as big as the sky when a test forces the attack 9 m away and the debug camera looks at the throne (30 Dec). Not seen with the game's own camera. Find out whether the program does it or retail too **Neither: the test command `DCAM LOOK` blew up what the game places in front of its camera (7f045619). Filmed again with the fix: rocks and orbs have their size**
- [x] Two NT Tifas in one team had a grey polygon on the vest: not the mod. The game's weapon trail table has 8 rows, a 3 vs 3 with assists has more actors, and the 9th wrote zeros to random addresses (`tagteam.cpp`, `trail_pass_hook`; check `sp_trail_rows`). Any 3 vs 3 could be hit, with or without mods. To install with the next program
- [x] Capes: a move that turns the body up to 70 degrees in one step passed through the cloth for 0.1 to 0.4 s. The cape goes along with the skin it lay on (`nt_cloth.cpp`, `follows`; not Golbez's). Merged (7e4da7ba); eight fighters filmed with it; installed 30 Dec, set m53
- [x] Yellow sheet in debug camera films: the quickmove (wall run) marker seen from where the game never looks (user, 30 Dec). Not a fault
- [x] Order's Sanctuary, centre: the bowl is gone except loose faces, its shadow is whole (user, 30 Dec): a second fight in the same stage; the finer basin's triangles were shared out between both loads (`stage_meshes.cpp`, copies). Photographed old and new; installed
- [x] The target ring gave way to the game's own marker in the pause menu (user, 30 Dec): nothing places the crosshair there (`lock_ring.cpp`; check `sp_lock_ring_pause`). Tag, Training and plain fights; installed
- [x] Kain's hit sounds do not sound like a spear (user, 30 Dec): pairs are by like hit, not by move (nt-x-hits, with a page to pick from). 012's own again; installed. The other sword users keep NT's until the user has tested them (user, 30 Dec)
- [ ] hit sounds checked against recordings (nt-x-hits2, version 3): the guard sound was mixed into every hit, taken out; Kain's light and last HP hit are his thrust with the common hit. Page to listen: agents/hits2/page/index.html on the desktop; not merged, not installed
- [x] Debug camera pictures taken by a test (`DCAM LOOK`): blue cast, a cyan bar and a diagonal edge. A small glow near the player: the game places and scales it with a view matrix of its own, which `DCAM LOOK` threw away, so 17 cm became 60 m in the middle of the stage. It moves along with the world now (`psp_debug_cam.cpp`, `runtime/tests/run_debug_cam_test.sh`). The camera steered by hand was right all the time. Neither ray tracing nor the render scale has to do with it
- [x] Two Tifas in a match: a large grey polygon: the weapon trail table, fixed above (`sp_trail_rows`), installed
- [x] Gaps in capes: Terra's third outfit and "a lot of fighters" (user, 30 Dec). `ntmod/tops.py`: the top of a hanging cape stays under what holds it. Merged; nine fighters rebuilt as version 37; installed 30 Dec, set m53
- [x] The desktop's test builds told other players "unknown" as their version: the build folder was configured before `GIT_COMMIT` was there. Configured anew (30 Dec); the build script stops when the program does not carry the stamp
- [ ] NT's surface pictures on a 012 stage (user, 31 Dec: "Try the one stage"): Lunar Subterrane made and photographed old and new from the same places; 14 pictures, shape and colours stay 012's. Approved and installed on the desktop (user, 31 Dec: "Put it on desktop"), mod folder `nt-stages`, checked in the game. Other stages: ask first; Pandaemonium and the Rift have no fitting NT material
- [x] NT's skies (user, 31 Dec): M.S. Prima Vista, Sky Fortress Bahamut, Dream's End and Pandaemonium - Top Floor approved and installed on the desktop (`nt-sky` version 2)
- [x] More skies ("find others", 31 Dec): Lunar Subterrane and Old Chaos Shrine approved and installed on the desktop; 3 vs 3, HD Textures off and online with the sky on one side (2 of 2 each) pass. Lunar Subterrane's sun drawn anew as seen from the moon (`nt-sky` version 5; written up in `games/dissidia/docs/nt-stages.md`). Dropped: Ultimecia's Castle, Kefka's Tower. Edge of Madness not photographed
- [x] Stages and skies in the installer (user, 31 Dec: "yes but dont send to rollback session yet"): choice "NT stages and skies", `nt_mod.py stages`; same files as the approved ones
- [ ] Hand `nt-vaan-arms` to the rollback session for `main`: only when the user says so
- [x] Dodges back to 012's, Exdeath's and Ultimecia's walks back to 012's, NT loops at NT's speed (user, 31 Dec; 67e4150f); installed on the desktop
- [x] Kain's hit sounds version 4 (user, 31 Dec: "kain sounds good now"); `nt-x-hits2` merged into `nt-vaan-arms`. The other fighters' sounds still wait for the user's ear
- [ ] NT's surfaces on the other stages (user, 31 Dec): 13 stages made, photographed old and new, installed on the desktop (`nt-stages` version 2). User: "looks good", but the surface depth had to be worked out again: done with shape pictures (`<id>.shape.png`, e6eb240f), version 3 + program e6eb240f installed on the desktop, all 19 stages photographed or fought on, 0 mismatches. Waiting for the user's look at the depth; speed not measured. RP6, Deck, laptop still have 22b453f1 (online shows a version warning). Skipped, nothing alike in NT: Pandaemonium, Crystal World, Edge of Madness, Order's Sanctuary, Empyreal Paradox
- [ ] NT's stage MODELS (user asked, 31 Dec): Lunar Subterrane compared from above. Different layouts: 012 an island about 107 x 93 m with pillars, NT a crater with a rock rim about 140 m wide inside, over 1.5 million triangles. Not usable as the floor (collision); possible as scenery only: the rim round 012's island, single boulders. Waits for the user's word

## Order

1 and 2 first (the user's corrections), shown to the user; 3 to 5 next; 6 and 7 after that.

## Proof of concept: an NT effect in a 012 move (31 Dec, waits for the user's look)

- [x] Warrior of Light's Shield of Light with NT's shield (`ntmod/move_effects.py`, branch `nt-move-effects`, not in the normal build, not installed). NT's shapes, pictures, colours, size; motion by hand.
      `only_drawn` passes (moves, hits, places, sounds byte for byte 012's); fighters' positions the same with and without, ground and air; a 3v3 start has no errors.
- [ ] User: keep it, and go on with other moves? Known: smaller than 012's ring, which shows the reach (the reach is unchanged); the moveset file grows from 1.4 to 3.7 MB; speed on phones not measured.
