# NT Fighters: Rinoa and Angelo Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rinoa (NT code `eht110`) as an added character in 012 with her NT moves in both forms, Angelo as a creature of her own, every NT outfit, colour and weapon, and simple models for distance and for players without her.

**Architecture:** As Noctis: `tools/nt_fighter.py` + an entry in `tools/ntmod/fighters.py` convert the user's NT files into an ordinary character folder. She is built on Yuna. Angelo is a 012 spawned object (`summon_object`, `wpnp` row). Angel Wing is a second form in 012's own form table, as Cecil's and Lightning's. Only the waiting Angelo and the HP drain are new runtime code, behind roster.txt tokens, off for everyone else.

**Tech Stack:** Python 3.11 (`tools/ntmod`), C++ runtime (`games/dissidia/runtime`), the existing test harness.

**Spec:** the user's words of 2 Jan 2027 (below), `games/dissidia/docs/nt-fighter-guide.md` (the steps and traps, read it first), `docs/nt-moves.md`, `docs/spawned-objects.md`, `docs/research/vcking101/battle-moveset.md` 3.1-3.2 and `docs/archive/event-ops/M.md` 0x011E (forms), the Noctis plan `2026-12-30-nt-fighters-noctis.md`, and the wiki page (readable through `api.php?action=parse&page=Rinoa_Heartilly_(Dissidia_NT)&prop=wikitext&format=json`).

**What the user asked for**
1. The same requirements as Noctis, following his documentation.
2. A simplified model of every outfit, for LoD and for players who do not have the fighter. Later one for the website.
3. All NT looks with their colours, weapons included.
4. Angelo converted too: many of her attacks use her.
5. Angel Wing depends on balance: if it is very strong, only in EX Mode with R + Square; otherwise she changes at any time with L + R. It drains her HP. Change the moveset the way 012's Cecil and Lightning do.
6. EX Burst only after everything else works.
7. The NT projectile system is already ported: extend it, do not build another.
8. Weapon looks 4 and 5 as two more LOOK entries. A website stand-in, following how Noctis was added there.

## Global Constraints
- Worktree `~/code/dissidia-rinoa`, branch `nt-rinoa` from main d26555f51. Commit and push each step; no PR, no merge into main (that is the rollback session's step, on the user's word).
- NT files, converted files and NT text stay on the user's computers: none in git, none on the website.
- Code `rin200`, `like` `('ten110', 28)`. Banks: sound 36700, voice 36800, assist 37200 / 37300 (Noctis has 36000 / 36100 / 36500 / 36600).
- Limits: 128 bones a model, 128 effects a pack, 8,120,192 bytes of effects, model file under 19.92 MB, projectile numbers and effects as in the guide's "Limits".
- Matches without her behave byte for byte as before. Every new battle variable has a row in `docs/rb_hoststate.tsv`; run `tools/rb_hoststate_check.py`.
- Full-quality models are never decimated; only `simple.py` output is.
- Hidden test runs only (`docs/testing.md`), `hosts.sh` before each job, claim the device. Finished rounds go on the desktop; other devices need the user's yes.
- Scratch over 100 MB in `/var/tmp`.

## What the data says (read 2 Jan 2027)
| Thing | Found |
|---|---|
| Bodies | `p_eht110_{1,2,3}p{1,2,3}c`: 3 outfits x 3 colours. No fourth body |
| Wings | one part in each body: 18 (1p), 12 (2p), 15 (3p), 30,292 vertices, always part of NT's model, so the converter must split it off |
| Skirt / coat | cloth parts 19 (1p); 16, 17 (3p); 2p has none flagged |
| Weapon | `w_eht110_00` + `_2p1c` .. `_5p1c`: 5 looks, effects `e_eht1102p1c` .. `5p1c` to match |
| Angelo | `w_eht110_02`: 77 bones, 10 parts, 34 clips of her own (`w_eht110_02_mot_00.gapk`), one look only. Parts 0, 5, 6 look alike, and part 7 (54k vertices) is probably fur: to check |
| Other items | `w_eht110_01` (3 bones), `w_eht110_03` (11 bones): use unknown, task 1 |
| Moves | 62 attack motions, only 4 with a hit of their own, 40 fire projectiles; 87 projectile rows, 34 hits |
| Refused shots | 8407, 8409, 8420, 8422, 8470, 8481: a child at birth **and** at the end |
| Refused volumes | boxes (shape 2) and NT bones 8, 9, 10, 12, 59. Which of her attacks use them: task 1 |
| Clips seen in the action table | 600-620, 630-650, 750 / 751 bravery; 700-731 HP; 850 / 851, 860 / 861, 890-893 skills |

**Why Yuna:** ten110 has about 58 bones (Terra 70, Bartz 75), so wings and skirt fit; she already has `l_wing` / `r_wing` and the spawn points `summon1` / `summon2`; her moveset is ranged; and the `summon_object` event is made for her.

## Her moves (behaviour from the user's NT video, English names from the wiki)
| 012 command (as Noctis') | Combine (default) | Angel Wing |
|---|---|---|
| ground bravery 1 | Harpy Shoot: 3 straight shots, 25 m | Firaga: 3 larger shots, 30 m |
| ground bravery 2 | Vega Blast: 4 homing shots, 30 m | Water: 4 homing shots, 35 m |
| ground bravery 3 | Call Angelo: column close by; **sets Angelo**, who then charges | Holy: column at up to 30 m |
| ground bravery 4 (NT: dash) | Angelo Strike: many hits, 25 m; takes Angelo back | Tornado: larger, 30 m |
| air bravery 1 | Harpy Shoot | Blizzaga |
| air bravery 2 | Angelic Shot (the video: Cherubim Shot): wall rush, 20 m | Thundaga: wall rush, 20 m |
| air bravery 3 | Angelo Cannon: aimed, 30 m; **sets Angelo** where it ends | Flare: 5 homing shots, 30 m |
| air bravery 4 (NT: dash) | Angelo Strike | Tornado |
| bravery button held while Angelo waits | Angelo Rush: she charges from where she waits, 20 m; uses her up | not available |
| HP, ground and air, both forms | Meltdown (hold delays it, 25 m), Apocalypse (6 meteors, 20 m), Meteor (falling wave, 30 m), Wishing Star (melee, 10 m; ends both Angel Wing and Angelo's wait) | the same |

Unlike Noctis, whose two sets share clips, the two forms use different actions, so the form has to change which action a command starts. 012's form table does that.

Angelo is a she. In NT she waits 20 s, and heals Rinoa (200 HP) when an HP attack takes 2000 or more in Combine, called or not. Angel Wing lasts 30 s and drains 16, later 24 HP every 0.6 s (1000 in all). Her Blaster Edge is gone meanwhile. Her voice is colder in that form, and she has lines of her own for it.

## How 012 changes form
- `chrp` +8 names a record of `jobp` (system.bin, 10 records of 0x70 bytes). A form has: the model variant to draw, a stats row, and up to four script remaps; the current form is actor +0xD60. Commands, ability sets and timeline events can each belong to one form (Lightning has 48 commands for three).
- **L + R** changes form when the record's +6 is 1. **R + Square in EX Mode** does it when `chrp` +0xC has bit 0x8 (Cecil, Chaos). So both of the user's versions are data.
- `switch_form` (0x011E) changes it from a timeline: Wishing Star ends Angel Wing with it. Leaving EX Mode resets the form with bit 0x2.
- Yuna has no form record. Rinoa needs an eleventh `jobp` record, and no tool of ours adds one yet.

## Decisions
1. **Key:** task 5 measures, then this rule decides. Angel Wing counts as *very strong* when its bravery attacks are in the top quarter of 012's 31 fighters in at least two of: power a string, tick of the first hit, reach. Then: EX Mode only, R + Square. Otherwise: L + R at any time. The user has the last word after trying it.
2. **Drain, in both versions:** NT's rate (16, after 15 s 24 every 0.6 s) as a share of her max HP. It never takes the last HP. In EX Mode Regen pauses while the wings are out. With L + R there is no time limit and no wait: the drain is the price.
3. **Wings and weapon:** form 1 draws the wings and not the Blaster Edge, form 0 the reverse.
4. **Weapons:** outfits 1-3 carry Pinwheel, Valkyrie and Rising Sun; Cardinal and Seraphic Heart are two more LOOK entries of outfit 1 (agreed).
5. **EX Burst:** the prompt is not offered for her until the burst plan; Yuna's burst must never show.
6. **Website:** added by the same steps as Noctis (guide step 13). The stand-in is an original figure in the site's style, with its own shape and colours, not a likeness of her.

## Review Focus
1. She is hit, KOed or EX Mode runs out in the middle of the change: wings, form and button set agree again within 30 ticks; never wings with Combine attacks (task 5).
2. Angelo waits and the fight pauses, a chase, an assist or a tag-in starts: she stays once, in place, and leaves after 20 s of battle time (task 4).
3. Two Rinoas, or Rinoa against Yuna: each Angelo and each pair of wings belongs to its own fighter, and Yuna's aeons are untouched (task 4).
4. Rollback over the tick where Angelo is set or the form changes: both sides agree (task 9).
5. Shots from 30 m at a foe in the air, below her or behind a pillar: they hit, or visibly miss; no invisible hits (task 3).

## Files
| File | For |
|---|---|
| Modify `tools/ntmod/fighters.py` | `RINOA` recipe, `FIGHTERS['rinoa']`, `cast.OUTFIT['eht110_2p' / '_3p']` |
| Create `tools/ntmod/companion.py` | Angelo: NT item + clips -> object `w_rin201` (`.gmo`, `.objx`), `wpnp` rows |
| Modify `tools/ntmod/moves.py` | extends the projectile converter: double-child shots, box volumes; two-form action map |
| Modify `tools/roster_mainbin.py`, `runtime/extras_merge.cpp` | an added `jobp` record, `chrp` +8 / +0xC for her |
| Modify `tools/nt_fighter.py` | calls the companion, writes the new tokens |
| Create `runtime/nt_companion.cpp` | tokens `companion=` (Angelo waits) and `formdrain=` |
| Modify `runtime/roster.cpp` | reads the tokens; battle-overlay hooks go in `dissidia_roster_hook` |
| Modify `tools/netpack.py`, `tools/nt_mod.py`, `setup/*`, `release/components.json` | a second added fighter |
| Create `tools/test_nt_rinoa.py` | converter checks; those on a built package need `NT_FIGHTER_OBJX`, as Noctis' |

---

### Task 1: The move map, checked against the film
**Files:** Modify `tools/ntmod/moves.py`; create `tools/test_nt_rinoa.py`, `~/dissidia/ntbuild/rinoa/movemap.md` (not in git)
**Produces:** `moves.forms(actions, scripts, charge, second) -> {action: (form 0 / 1, [(script, motion), ..])}`

Found: an action of Angel Wing (8232-8261, `RINOA_FORM`) plays its script + 20000 where there is one (clips `ex1_*`); NT has no column for the form. 710 is Meteor, 720 Apocalypse. The HP attacks have shots of their own in Angel Wing that reach farther (Meltdown 34 ticks for 28), so they need both forms too. Shots 8414 / 8436 end Angelo's wait. Still open: items 01 and 03.

- [x] Cut the move video (`~/Downloads/NTmoves`, 1:36 to 10:30) into sheets of two pictures a second per move
- [x] Test `test_forms`: every one of the 16 bravery entries in the table above has exactly one starting action, and no action is without a form
- [x] Run `test_nt_rinoa.py`; expected: FAIL, `forms` is not defined
- [x] Implement `forms` from `combo`, `playerattack` and `chargeparam`; settle each name by shot count, hit powers and clip against the film
- [x] List in `movemap.md` for each move: clip, script, projectiles, hits, weapon or Angelo clip, and what items 01 and 03 are for. Mark what the film does not settle
- [x] Run the test: PASS. Commit

### Task 2: Body, weapon and hands, all looks
**Files:** `tools/ntmod/fighters.py`, `tools/nt_fighter.py`, `tools/test_nt_rinoa.py`
**Consumes:** survey drafts (`python3 -m ntmod.survey --nt NT eht110 --out DIR`, also `_2p`, `_3p`)
**Produces:** `FIGHTERS['rinoa']`; a part group `wings` on `l_wing` / `r_wing` plus free bones

- [x] Test `test_bones`: each of the three models has at most 128 bones; the wing triangles are in draws of their own; `build.check_faces` passes
- [x] Recipe for 1p: face 13, hair cards 24-26, eye caps 20 and 22, lashes and shells by close-up; drop the duplicate 27 and the stubs 100, 200. Skirt by `coat.py` or Yuna's cloth bones, whichever films better
- [x] Recipes for 2p (dress) and 3p (coat with two cloth parts, blonde hair)
- [ ] Lips (user, 2 Jan: strange on her, Noctis had the same): the guide's "ghost lips", several mouth shapes drawn at once. In the picture shown it was the preview; in the package `write_faces` has to run again after the wings are added (`check_faces` stops the build). Look at her closed and speaking mouth in the game, and compare the lip colour there with NT's menu picture
- [x] The weapon is two items on NT's bone_308 (left wrist): the launcher `_01` and the blade `_00`; each on a weapon slot of its own, hidden and shown apart
- [ ] Wings: one part for all outfits with NT's wing bones on a draw bone of its own, hidden in Combine (not a second body variant)
- [ ] Weapon look 1-3 per outfit, held as in the film; colours 1-3 with `colours.write`; looks 4 and 5 on outfit 1
- [ ] Close-ups of face, hair, both hands, front and back, every outfit in every colour (`part_shots.py`, guide step 3)
- [ ] Run the test and `test_nt_colours.py`: PASS. Commit. **Show the user the pictures before going on**

### Task 3: Combine moves and HP attacks
**Files:** `tools/ntmod/moves.py`, `tools/ntmod/fighters.py`, `tools/test_nt_moves.py`, `tools/test_nt_rinoa.py`
**Produces:** `moves`, `learn`, `weights`, `flight`, `chase`, `gear` for her; the HP attacks with `copy` as Noctis'

- [ ] Test `test_double_child`: for 8407, 8409, 8420, 8422, 8470 and 8481 the converted table fires both NT children, one at birth and one at the end
- [ ] Run: FAIL with "no known counterpart"
- [ ] Implement: 012 has one slot, so the birth child becomes its own shot fired by the same timeline event on the same tick. Where the parent is itself a child (8409), the event of the first shot fires it with the added delay
- [ ] Test `test_box_volume`: a shape 2 box becomes spheres that cover its corners within 10 cm. Implement in `volumes()`; add NT bones 8, 9, 10, 12 and 59 only if task 1 shows that her attacks use them
- [ ] `nt_fighter.py rinoa --moves-only` until all Combine and HP moves run
- [ ] `sweep_strings.py` at 2, 5, 10, 20, 30 m, foe on the ground, in the air, 5 m below and behind a pillar. Pass: first hits land inside the range in the table above, or the shot is seen to end on the obstacle
- [ ] Hold on Meltdown by `charge=`; help texts and range tags by measurement (guide step 4)
- [ ] Balance against the guide's 012 values (first hit, power, recovery, share of wall rushes). Commit

### Task 4: Angelo
**Files:** create `tools/ntmod/companion.py`, `runtime/nt_companion.cpp`; modify `tools/nt_fighter.py`, `runtime/roster.cpp`, `docs/rb_hoststate.tsv`
**Consumes:** the movemap's Angelo clips; `objs=` (roster.md) for the `wpnp` rows
**Produces:** `companion.write(nt, disc, package, recipe) -> [wpnp row]`; token `companion=WAITROW,SECONDS,RUSHACTION`

- [ ] Test `test_companion`: `w_rin201` has at most 128 bones, all 34 clips, no duplicated part, and the rows name its objentry and Rinoa's charId
- [ ] Convert body and clips (as `creature.py` does for Valefor, but a model and motions of its own); film all 34 clips alone
- [ ] Angelo Call, Cannon and Strike spawn her with `summon_object` at NT's frames; her hits are the converted projectiles, so she herself has no hit volumes
- [ ] Waiting: the let-go argument leaves her in the world; `nt_companion.cpp` keeps {place, battle-time end} per fighter, room for twelve, saved with a rollback. 20 s of battle time
- [ ] Angelo Rush: bravery button held while she waits starts `RUSHACTION` from her place. Also as a cancel out of Harpy Shoot, Vega Blast and Cherubim Shot, as in NT
- [ ] Angelo Recover: an HP hit of 2000 or more heals 200 x (012 HP / NT HP) and ends the wait
- [ ] Checks in the harness: pause, chase, assist, tag-in, KO while she waits; Rinoa against Rinoa; Rinoa against Yuna with aeons. Pass: exactly one Angelo per Rinoa, gone when her time is up
- [ ] Run `rb_hoststate_check.py`. Film beside NT. Commit

### Task 5: Angel Wing
**Files:** `tools/roster_mainbin.py`, `runtime/extras_merge.cpp`, `runtime/nt_companion.cpp`, `tools/ntmod/fighters.py`, `tools/ntmod/moves.py`, `tools/nt_fighter.py`; tests `tools/test_nt_rinoa.py`, `tests/run_roster_hooks_test.sh`
**Produces:** `fighters.py` key `'form': {'key': 'ex' | 'always', 'actions': {command: (combine, angel)}, 'draws': ..}`; token `formdrain=PERMILLE1,PERMILLE2,TICKS,AFTER`

- [ ] Read Cecil's and Lightning's `jobp`, `chrp`, `plya` and `comb` rows and write down in `docs/roster.md` which bytes make a command, an action and an ability set belong to a form
- [ ] Test `test_form_record`: her record is appended as number 10, the ten retail ones are unchanged byte for byte, her `chrp` +8 is 10; `key='ex'` sets mask bits 0x8 and 0x2 and record +6 not 1; `key='always'` sets +6 to 1 and not 0x8
- [ ] Run: FAIL, no `jobp` support. Implement in `roster_mainbin.py` and the runtime merge; check that the game's lookup (`0x088C1B68`) takes an eleventh record, and raise its limit if it has one
- [ ] The Angel Wing actions (bravery and HP) as form 1, the Combine ones as form 0
- [ ] The model's second variant: wings on, Blaster Edge off. If body and wings twice go over 19.92 MB, both variants share the body's draws
- [ ] NT's clips for the change (850A / 851A, back 860A / 861A, pairs confirmed in the movemap) with `switch_form` on NT's tick, so a hit before it cancels the change
- [ ] Wishing Star, a KO and the end of EX Mode (`key='ex'`) put her back to form 0. Turning it on sends Angelo away; Angelo Rush and Recover are off while it is on
- [ ] Test in `test_roster_hooks.cpp`: `formdrain` takes the given share each TICKS in form 1 only, the second rate after AFTER, never the last HP, not while the battle clock stands. Implement; row in `rb_hoststate.tsv`
- [ ] All eight Angel Wing bravery attacks by the same sweep as task 3; wings move with NT's clips in idle, run, dash, attacks and hurt
- [ ] Both keys play in the game, also by the computer (AI command 0x1D), in a mirror match and against Cecil and Lightning, who are unchanged
- [ ] Measure decision 1's three values for both forms and for 012's fighters; set `key` by the rule. Commit. **The user tries both versions**

### Task 6: Effects, sounds, voices
**Files:** `tools/ntmod/move_lights.py`, `move_sounds.py`, `voices.py`, `fighters.py`
- [ ] Budget first: a table of planned effects, at most 114 of 128, so 14 stay free for the burst. The spells of both forms are the large users
- [ ] `LOOKS` for every attack and the change (feathers, light), the sleeve weapon's flight, Angelo's arrival and going; weapon looks 2-5 use NT's matching effect colours where the budget allows
- [ ] Sounds on NT's frames, Angelo's bark and steps from NT's banks, the Angel Wing lines in that form only; every voice line with all recordings, both languages; the four called lines (defeat, EX Mode, comeback, assist)
- [ ] `test_nt_move_lights.py`, `test_nt_banks.py`, `test_nt_voices.py` pass with her package; log free of `FXPOOL .. FAILED`
- [ ] Film as people play (Vulkan, ray tracing, HDR, clock pacing). Commit. The user listens

### Task 7: Scenes, cloth, menus
**Files:** `tools/ntmod/fighters.py`, `scenes.py`, `portraits.py`, `tools/test_nt_portraits.py`
- [ ] Banters, victory and defeat from NT's `rtm/p_eht110_*` events, with Angelo in those that have him. Compare with the user's reference video (youtu.be/h27w4I2rOiQ, 3:19): list each of its scenes and where it plays in 012, or why it has no place
- [ ] Idle and run `.poses`, `.cloth` for skirt and coat in all outfits, written after the last step that changes bones
- [ ] Portraits and HUD face per outfit, name in the retail lettering, VS name, `box` 8 with her colours, `style`, EX Mode page (Angel Wing, Angelo, no burst yet), equipment `gear`
- [ ] EX Burst prompt withheld for her; check that an HP hit in EX Mode ends normally
- [ ] Walk every menu of guide step 10. Commit

### Task 8: Simple models
**Files:** `tools/ntmod/simple.py`, `tools/ntmod/companion.py`, `tools/test_nt_simple.py`
- [ ] Test: each outfit has a simple model with the full one's bones, body at most 1800 triangles; the wings are draws of their own there too; Angelo has one of at most 900 triangles
- [ ] Extend `simple.py` for the wings (flat shapes with a raised middle, as `blade` does) and for an object that is not a fighter
- [ ] `.lod` for Rinoa and Angelo; `share/` for the transfer, with Angelo in it
- [ ] Look at both with `PSPRECOMP_MODEL_LOD_SIZE=99`, form on and off. Commit

### Task 9: Online, replay, rollback, devices
**Files:** `tools/netpack.py`, `runtime/net_packs.cpp`, `net_guests.json`, `tools/test_netpack.py`, `tools/test_nt_ffa.py`
- [ ] Test: `netpack.py guest` with a second fighter gives it charId 36 and leaves Noctis' entry unchanged byte for byte. Add `--char N` to `cmd_guest` (default 35)
- [ ] `test_nt_same.py`: the package is the same from Linux and Windows
- [ ] `mp_fast.py` with `PSPRECOMP_ROLLBACK_FORCE=7`, then `PSPRECOMP_NET_SIMLAG=100,20,2`, in a script that sets Angelo and changes form often. Pass: `checks agreed`, no `check at frame .. differs`
- [ ] Transfer to a copy without her, for one match; replay of a fight with both forms; Free-for-all and tag fight; levels on save copies (guide, "Levels and saves")
- [ ] Speed on the Deck and RP6 with two Rinoas, wings and Angelos out, against two Noctis (ask before installing there). Commit

### Task 10: Installer and docs
**Files:** `tools/nt_mod.py`, `tools/test_nt_mod.py`, `setup/extras.cpp`, `setup/install.cpp`, `setup/tests/test_install.cpp`, `release/components.json`, `docs/nt-fighter-guide.md`, `docs/nt-moves.md`, `docs/roster.md`, `docs/spawned-objects.md`
- [ ] Test: with both added fighters chosen, `extra_bytes` counts each one's size; today only `noctis` is known by name and a second one would count as one of the 27
- [ ] `ADDED`, `COST`, `DISK` for `rinoa`; raise `installer.version` above main's
- [ ] Build from a release folder on Linux and Windows, then record her with `netpack.py guest` as the very last step
- [ ] Guide: what was new (companion, two forms, a fighter of projectiles). Commit, install on the desktop, tell the user

### Later, in plans of their own
- **EX Burst: "Wishing Star"** (the user's pick, 2 Jan), once all of the above works: `docs/ex-burst-design.md` first. Made from NT's own Wishing Star clips (730 / 731, Angelo's clips with them), with camera, staging and prompts of our own; the FF VIII scene the user linked is not copied shot by shot. 14 effects are kept free for it.
  - Second reference (user, 2 Jan): her FFBE limit burst, youtu.be/hsfCkZjua18, 16 s. Its order: flower field, she speaks to the camera; Angelo leaps in and lands on her launcher; she fires him, he bursts on the foe; then both fly through space as a green comet, through a purple and an orange explosion; white light, feathers. Order and mood only, staging our own.
  - The formula is already worked out (12 retail bursts filmed for Noctis): `docs/ex-burst-design.md`, measures, nine rules, what spoils one. Start from it, no new study; film only Squall's and Ultimecia's button parts.
  - The button part must use something of FF VIII, as Squall's and Ultimecia's bursts do. Compare both first. Candidates: her Angelo limit (Combine) as a list of tricks, Draw, or the trigger bar of Squall's Renzokuken; pick one that no retail fighter has already.
- **Simple model, black square over her eye** (user, 2 Jan): a fringe lock stood upside down; fixed (`simple.hanging`).
- **Simple model's hair in 012's own way** (user, 2 Jan: "just use the hair texture", "simple but doesn't look bad", "012 retail style"): hair longer than `LONG` is a smooth solid body, its fringe and ends strips of NT's own hair picture with cut-out tips (`simple.long_hair`), a band of light as on Tifa's, nothing of a covered top on the vest (`simple.covered`). Done, all three outfits seen in the game. Noctis' simple model stays byte for byte the same.
- **Over-bright, reddish fighters in test games**: 012's own pulse (Back to the Wall gave the CPU 10 % HP; a fighter who can be finished blinks red, the one who can do it white). Nothing to fix.
- **Victory: she raises a finger** (user, 2 Jan): the finger joints' keys went to her wing bones in every scene; fixed (`scenes.renumbered`). Look at it in the game with the next package.
- **Strength measured** (31 fighters, bravery attacks, median): power Combine 28, Angel Wing 35 (top quarter from 28); reach 18 and 20 m (from 12); first hit tick 38 and 42 (top quarter up to 24; rank 25 and 27 of 31). The user picks the key.
- **Research: the look of EX Mode** (user, 2 Jan). She can be in EX Mode and in Angel Wing at once, so the two must look different and stack. After the first three ideas (halo, two rings, light from above): it has to be **based on FF VIII lore**, each idea with its source (user, 2 Jan). **Direction (user's picture, 2 Jan): the light of FF VIII's own Angel Wing limit**: rose-white shafts, sparks, drifting feathers of light; in Angel Wing her wings glow pale yellow too.
  - **Strength** (user, 2 Jan): quiet look A is the base but not enough; B's drawn shafts do not look like light. So A plus NT's own light pieces (method from the NT effects session), and the **feathers fall out of her wings**. Without wings a few come from behind her shoulders. The user picks from a sheet of real game pictures.
  - Four states to tell apart at fight distance: Combine, Angel Wing, EX Mode, EX Mode + Angel Wing. The wings belong to Angel Wing alone; EX Mode needs a sign of its own that works with and without them. The user's idea: a Holy-like light.
  - Look at: how 012 marks EX Mode on each fighter (aura, weapon, body), above all on Cecil and Lightning, who also have forms; NT's own lights for her (`varyaura`, `vary_*`, `recovery_01_flash`, Holy's ring and column, her awakened state); FF VIII (sorceress power, Holy, Angel Wing's feathers, her ring).
  - Limits: 128 effects a pack, 99 used and 14 kept for the burst; speed on the Deck and RP6; not to be mistaken for Holy the attack.
  - Result: two or three proposals with a mock picture of all four states, for the user to choose.
- **Research: what goes into the EX Burst** (user, 2 Jan), before its scene list: elements, actions, animations. **Chosen (user, 2 Jan): "Combine"**, three of Angelo's tricks, all right unlocks Wishing Star; picked in a menu like FF VIII's own (grey COMMAND window, hand, direction pad + X) with FF VIII's yellow time bar. As they fly as the star her wings open and magic joins it (user, 2 Jan); she ends in the form she began in. The left stick moves the hand too, one push one step (phones hide the D-pad in a fight, the Quest has none). **Noctis' wheel reads only the D-pad as well** (`nt_burst.cpp` PRESSED): check it on a phone and the Quest and give it the stick with the same code.
  - **Pointer** (user, 2 Jan): 012's own menu hand in place of a drawn one, the HD picture when a pack is installed: `dissidia_menu_draw_hand` does both. Check in the game with and without a pack.
  - **D-pad on touch screens, sticks on the Quest** (user, 2 Jan): every burst has to turn them on, Noctis' too. Handed to the rollback session (psp_touch.cpp hides the D-pad in a fight, framerate.cpp gives VR the stick only in menus); her menu uses the same switch. Check it on the RP6 and the Quest.
  - Sources: her limits in FF VIII (Combine with each Angelo trick, Angel Wing), NT's clips of her and Angelo (730, 731, intro, victory, the Wishing Star steps), the FFBE limit burst, her story scenes (the flying star in the ballroom, space, the flower field).
  - For each idea: which NT clip has the pose, what Angelo does, which lights exist, how the presses would work from FF VIII, and which of the nine rules of `ex-burst-design.md` it serves. It must work from both forms and agree with the look chosen for EX Mode.
  - Result: one table of ideas and two or three scene orders, for the user to choose.
- Adel (in EX Mode or in the burst): dropped by the user, 2 Jan.
- **Website:** name, list entry, icon and an original figure in the site's style (decision 6); guide step 13.

## Answered by the user (2 Jan 2027)
Key by strength, drain yes, weapon looks 4 and 5 as planned, website as with Noctis, forms as 012 does them, projectiles on the existing system.

Still built as in NT unless they say otherwise: Angelo's healing, scaled to 012's HP.
