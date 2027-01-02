# Making the next NT fighter: the guide

For a fighter Dissidia NT has and 012 has not (Rinoa, Locke, Vayne, Snow, Ramza, Ace, Y'shtola, Kam'lanaut, Zenos, Ardyn). Noctis is the first; his entry in `tools/ntmod/fighters.py` is the example for every key named here.
The steps are in the order of the work, each with what goes wrong there. The facts behind them: [nt-moves.md](nt-moves.md) (moves, effects, sounds, EX), [nt-models.md](nt-models.md) (bodies), [ex-burst-design.md](ex-burst-design.md) (bursts),
[roster.md](roster.md) (added characters, roster.txt tokens), [character-mods.md](character-mods.md) (packages, installer extra).

Nothing of NT is ever committed, uploaded or sent: no model, picture, sound, converted file or decompiled code. Code and descriptions of formats are fine. NT's program is protected and stays untouched; all of this comes from its data files.

## 1. Look at the source first
- A recorded match of the NT fighter, and his own game for everything NT lacks (EX Mode, EX attack, EX Burst, the menus). Cut it into sheets of two pictures a second with the time on them, then the frames of each move one by one.
- What was made up instead of looked up had to be done again every time: the burst, Royal Arms, the button display, the trails, the arms of Armiger.
- NT's data says the same thing in other words. Read both: the film shows that the arms rain down and stay in the foe, the tables say how many, how far apart and how long.

## 2. Pick `like`
The 012 fighter he is built on. Choose by rig and by stance, not by story: the rig, the common motions, the sounds of steps, the tables and every file the disc has no version of come from there (the table "What is the like's" below).
`nt_fighter.start` makes the mod folder from him; `--source` is only for a folder somebody has edited.

## 3. Body
1. `python3 -m ntmod.survey CODE` drafts a recipe, `ntmod/fighters.py` holds it. Outfits 2 and 3 are recipes of their own (`cast.OUTFIT`, `survey CODE_2p`).
2. Close-ups of face, hair and both hands at a high resolution: `tools/part_shots.py --full --png --views face,face_3q,face_r` with `BT_WINDOW=1440x816 BT_RENDER_SCALE=3 BT_GPU=1`. At 480x272 a wrong face looks right.
3. Every outfit from the front **and from behind**, in every colour.

What goes wrong:
- **Any step that writes a model again goes before `build.write_faces`, or calls it again.** `.face` knows the mouths and brows by the bytes of their vertices. Afterwards all of them are drawn at once: ghost lips, white scraps at the eyes. `build.check_faces` stops the build.
- Shirt or lining seen through the coat: one NT part holds both. `'apart': (part, ..)` makes each large piece a layer of its own.
- A pad, cord or tassel that hangs in the air: `'cords'` lays it on the cloth it belongs to; `'unused'` names the bones of the like's that swing with something he has not.
- A thumb with a notch at its root: look at the open hand too, not only at the one that holds a weapon (`grip`: `thumb`, `adjust`; nt-models.md "Hands and weapons").
- Trousers seen through the coat in a light colour: film an attack string in the lightest colour. The recipe's `tuck` pulls what lies under the coat 3 cm in, up to the coat's `top` (it fades out over 10 cm above: a shirt that ends under the lapels left a hole there); a second entry with `follow` does the same for chest skin under a collar and gives it the collar's weights (it slid out at the lapel); `tuck` and `apart` belong to one outfit and are not inherited. `coat.outward` drops skin points that face into the leg.
- No bones for a skirt or a cape: `coat.py`, weapon bones he does not use.

## 4. Moves
1. `python3 -m ntmod.moves NT_FOLDER CODE` lists his attacks. `moves` says which one is on which 012 command. Keep the ability numbers of `like` for attacks of the same kind (ground / air, bravery / HP): equipment sets and mastery are then right by themselves.
   An attack beyond those is a `copy` with a number of its own. `learn` gives its level, `weights` the computer's liking for it.
2. `nt_fighter.py NAME --nt .. --disc .. --out OUT --moves-only` (a minute, on 012's body) until every attack runs.
3. `tools/sweep_strings.py`: does every hit of a string connect, near, far, in the air, against a wall? nt-moves.md "Strings that connect" has the reasons when one does not.
4. Side by side films with NT, one file a move: clip, way, weapon in hand, speed, where he ends.

What goes wrong:
- **A column read at the wrong place does not fail, it gives small numbers.** `emit_count` and its neighbours in `magc` were 2 bytes off: every blow left one arm or none, and nothing looked broken. Values like 2e-41, or a column of zeros over all fighters, mean the place is wrong.
  Count in the film what the table says.
- A timeline that is not in `timelines/index.json` is left out without a word. A motion name may be in a model once only.
- Clips that carry the body jump back or end in a T pose: nt-moves.md "Travel", "Height", "Floor moves that end in a fall".
- Clocks: uses, waits and countdowns run on the game's **battle time**. The age of the battle starts again at 0 when the fight stops for a moment (pause, burst), and a use that waits for it never comes back.
- Anything an added fighter keeps in the runtime needs room for twelve of him: six players can all pick him.

**The help texts** are worded as 012's: a range tag, what he does, what is special about it. Two lines of 35 characters; the build adds the line for wall rush or chase from the hits (`moves.extra`).
The tags go by how far off the foe may stand for the first hit to land, measured over 622 abilities of 012:

| | [Close] | [Mid] | [Long] |
|---|---|---|---|
| bravery | to 8 m | to 16 m | beyond |
| HP | to 8 m | to 18 m | beyond |

[Dive] goes down. Measure him with `tools/sweep_strings.py` at rising distances and count only the first attack of a trial: an early next press warps or dashes him closer and makes the reach look longer. A hit that ends in a wall rush or a launch counts too (look for the foe's scripts 700 to 754). HP attacks of 9 and 10 m have either tag in 012; one that warps or dashes to the foe is [Mid]. Ground and air versions of one attack can have different tags.

**Balance**: of 22 fighters of 012, about 40 % of the bravery attacks have a wall rush, 40 % a chase, a quarter neither, and 60 % of the HP attacks a wall rush. NT gives nearly every attack a wall value, so `flight` in `fighters.py` says which keep it (`moves.retuned`): keep it for those that are slow or must get close, take it from those that are safe or reach far. Typical 012 values to hold the rest against: first hit of a bravery attack after 20 ticks (10 to 34), 28 power a string (15 to 39), free again about 50 ticks after the last blow. Noctis is at 12 to 24, 23 to 31 and 63 to 66.

- A weapon that leaves his hand by the clip alone is not a shot and is easily missed: nt-moves.md "A weapon thrown by the clip".

## 5. Sounds and voices
- Every line with all its recordings (`says=`; `lines` in the build's report counts recordings), both languages. Go through jump, dodge, hurt and EX lines one by one: the like's slot numbers do not say what NT's line is.
- A hit has its sound from the hit table, not from the timeline. Listen for it with an attack of our own (`own`), whose `hits` are NT's with other values.
  `sounds` there picks one: bank 35 has NT's blows, `35 * 128 + 0` light, `+ 1` medium, `+ 2` heavy. A light one is not heard under the swing of a large weapon. `PSPRECOMP_TAGTEAM_SNDLOG=1` logs each sound the fight asks for.
- The sound bank is nearly full with a whole moveset: `mute` leaves out a clip's sounds, and one clip can sit in several slots with other loudness and pitch.

## 6. Effects
- `LOOKS` in `move_lights.py` for every attack; the build names what it does not know. Trails, arrival and going of weapons, warps, hits on the foe, wind, dust.
- **The budget is 128 effects a pack**, his burst's included. Noctis uses all of them: `free_group` then ends the build with `StopIteration`. Plan the large users first: the burst (14), ghosts of a warp (a place for each colour), flying weapons (a place for each).
  The other limit is 8,120,192 bytes for all effects of a fighter; one byte more and none of them shows (`[FXPOOL] .. FAILED`).
- Weapons that NT picks at random (`arsenal=`): nt-moves.md "Arms that rain down". 012's own effects of a hit linger 6 to 8 ticks only, so a weapon that stays in the foe is a projectile, not a hit effect.
- **012's camera stands farther off than NT's.** A weapon in NT's size and NT's transparency is not seen on a bright floor: larger, thicker, solid.
- Look at the effects once with ray tracing, HDR and the clock's pacing (step 10). Glowing effects light the floor there, and only there.

## 7. EX Mode
NT has none. What is different in it, its look (`armring`), its attack (`own`), its line, and the page that explains it:
- **`ex_mode`** in `fighters.py`: name and text of the burst and of up to three abilities for Customization > EX Mode, 6 lines of 32 characters. The build needs it. Regen and Critical Boost come by themselves. Button signs: nt-moves.md "EX Burst", last line.
- The EX attack: take it from his own game. Wrong in Noctis' first ones: a warp onto the foe with a hit at once (nobody could avoid it), him standing still, all arms at the same time. Strong means hard to land: a call one can see, half a second between
  his arrival and the first hit, hits that stay in one place, a long time open afterwards. What the weapons do has to be what the hits do: weapons that follow a foe who got away look like a miss that is a fault.
- What goes away during an attack comes back where it belongs and by fading in, not by falling into place.

## 8. EX Burst
Last of the large pieces: it needs the finished body, weapons, effects and lines, and it is the longest. [ex-burst-design.md](ex-burst-design.md) first, then nt-moves.md "EX Burst". What players asked for:
- The wall at the start, the texts and the button display are his own. The display is in the manner of his game, and so is what one has to do.
- **It answers each press**: at once, and right and wrong look different (the wheel turns green or red). The film so far plays to its end: a right press does not cut the motion off.
- A countdown that shows the whole time there is; not one that has begun before the prompt can be read.
- A build with `burst.write(.., fast=True)` has the burst for outfit 1 only: with another outfit it hangs. Judge the burst on outfit 1 or on a full build.
- He never stands or floats without a clip, the foe never flies off before the blow, and he ends in a pose for about 1.3 s.

## 9. What the menus show
Equipment (`gear`), the name box of HP attacks (`box`: a number from 14 on), the text on the select screen (`style`), victory with its weapons, menu pictures (`portraits.FACE` for every outfit: each has its own face in the HUD), and the simple model (`simple.py`).
- **Names are drawn in the retail lettering** (`gim_encode.render_name`) at the game's size and four times as large for `install/textures`. It wants C059 Bold or Liberation Serif Bold; where neither is installed Pillow's own letters are used, which are not like the game's.
- **His name, place by place.** All of it comes from `character.name` / `full_name` of `mod.json`; nothing in the runtime names a fighter.

  | Where | What the package holds | How the game finds it |
  |---|---|---|
  | "VS <name>" as a fight starts (him as the foe) | `menu/en/battle/encount/encount_text_tim2/encount_<code>.gim`, 256x64 (`encounter_text`) | a table of the 32 retail fighters; `vsname_hook` (roster.cpp) gives every added one a row with his code, and the text's movement from his `like` |
  | VS page, HUD plates, select screens | `chara_name/p_<code>_name.gim`, `menu_add/<code>/name.gim`, 128x32 | by code, or the entries `roster.txt` / `menu.txt` name |
  | written text (info panels, EX Mode page) | `menu.txt` | merged into the text packs (`extras_merge.cpp`) |

  "Commencing Battle" in place of "VS <name>" is the game's picture for a foe who is not in its table: the hook did not find him (is he in `roster.txt`?). No text at all: the picture is missing from the package.
  Check: a fight with him as the **foe**, filmed from its start; the player's own name is never shown there.
- Name plates and face strips need a grey block (128, 128, 128) in the bottom corners, 3x3 (4x4 on `_r` strips, at the left only).
- A cut-out with a light rim: look at the HUD face on a dark and on a bright stage.

## 10. Check him
- Every film from the real game at full speed, with the log beside it: `FXPOOL .. FAILED` (effects gone), `LOOKUP_MISS`, `unknown button` (a script that did something else than it says).
- **Film once as people play**: Vulkan, HDR, ray tracing (`PSPRECOMP_VK_RT=1 PSPRECOMP_VK_RT_REFL=1`), a high frame rate and `PSPRECOMP_L30_PACE=clock`, with the other NT mods on. The harness turns ray tracing off and paces by frames, and white flashes of one frame at every move were not in any film for that reason.
  A critical hit flashes white in 012 itself.
- Buttons of a test script are `R`, `R+SQUARE`, `L+R`, `CIRCLE`; a script that presses with `set` has no `padlive` line (that one hands the pad to live presses, as the burst's films need). EX Mode: `gauge` 10000, then `R+SQUARE`. What is only there in EX Mode cannot be judged in a film without it.
- Look at a film in three ways: whole, at full size in the moments of contact, and as the path of one bone in numbers (a hand that does not move for a second is a fighter who floats).
- A quick build that gives only outfit 1 its motions cannot show outfits 2 and 3.
- Test him against someone who dodges, in the air, at a wall, at 1, 3, 5 and 7 m, and locked on to nobody. Near and standing always works.
- Walk through the menus: select screen, Customization with every page (`PSPRECOMP_ROSTER_DEBUG=1` says which picture each header gets), Accomplishments, Story, and a fight as assist.
- Online and replay: nt-moves.md "Checking a fighter online and in a replay". In a group he can be picked only where everybody has the same version of him ([multiplayer.md](multiplayer.md) "Added fighters").
- The spectator site learns which of his attacks are HP attacks from his action records (`raw_action(hp=)`; [spectator.md](spectator.md)): `tools/test_nt_hpflag.py` plays all of them.
- For every fault a player finds: a check that fails on the old package and passes on the new one.
- Try every new control and the EX Burst in a Free-for-all too (`tools/test_nt_ffa.py`): `tagteam.cpp` and `framerate.cpp` hook battle functions of their own. A new hook on a function of the battle overlay goes into `dissidia_roster_hook` (roster.cpp) if `tagteam.cpp` names the same address, or it is skipped with more than two fighters.
- **An attack of several presses** (Noctis's Warp-strike: two bravery hits, then an HP blow if the button is pressed again) is one action per step, and one script per step. A test that presses once, or holds the button, sees the first steps only and calls the last one broken. Press it at several moments (at once and again and again, 100, 250,
  400, 600 ms after a hit), from 1.5, 3, 5 and 8 m, on the ground and in the air at two heights, and write down which scripts ran and which of them hit. A step that runs at every distance and is missing at one moment only is the press window, not a fault of the move.

### Levels and saves
A fighter who learns by level has to be played up once. Work on copies of a save, never on the player's.
- Two starting saves: a plain one, and one whose `like` knows **attacks of a mod** (`0910` and up for Bartz). A new fighter's record is made from the `like`'s, and the same numbers are other attacks for him: he must start with what his own level gives and nothing else (`learn_all_own(.., fresh)`, `tests/run_roster_hooks_test.sh`).
- Two games at once need a mods folder each: both write its `.merged`, and one of them can read a table without his attacks.
- Level 1, one fight, a level up of several at once, 99 to 100; save, quit, load. After each: his level, EXP, AP and known attacks, and that the records of the other fighters did not change by a byte. `PSPRECOMP_LEARN_LOG=1` writes which attacks still wait for their level. His record is in `ms0/PSP/ROSTER/*.roster`, in the order of roster.md's `saverec_hook` part.
- EXP comes from HP attacks that hit: a test that ends the fight with a command gives none. That is so for everyone.
- Equip and use one attack that he has just learned; open every page of Customization, **Adjust Level** and EX Mode too: each has pictures of its own, and another fighter's face in the header means that his are not in that pack (roster.md "Customization > EX Mode").

## 11. In the installer
`nt_mod.py` builds the fighters of `ADDED` with `nt_fighter.py`, beside the 27 with a model only ([character-mods.md](character-mods.md) "Added fighters"). For a new one:
1. `tools/nt_mod.py`: `ADDED` {name: version}, `COST` (seconds of a build, from its `ready` line), `DISK` if he is larger than `DISK_BYTES`. `test_nt_mod.py` counts the fighters.
2. `setup/extras.cpp`: text and `need_bytes` of `nt_models`. `setup/install.cpp` `extra_bytes`: it knows `noctis` by name and takes all others for one of the 27. `setup/tests/test_install.cpp`.
3. Raise `installer.version` in `release/components.json`, above the one on main: `release/check_parts.py` asks for it with every change under `setup/`.
4. Later changes to him alone raise his number in `ADDED`; the others are then not built again. Installed ones follow with the next update (`--if-outdated`).

What goes wrong:
- **Build from a release's folder, not from the repository**: only what `assemble.game_keep` and `copy_dfx` take is there (the add-on's `dfx` is `tools/dfx`). Make that folder with these two functions, and then `nt_mod.py install --work W --nt NT --recipe NAME` in it, without `--source`.
- The build writes its files without naming an encoding, so it needs Python's UTF-8 mode: `nt_mod.py` sets `PYTHONUTF8=1` for it, or Windows would write its own code page.
- `about` in his `mod.json` must not hold the words "from your own NT install": by these the runtime (`mod_json_is_nt`) knows a mod that only changes the look of an 012 fighter, and "HD models for the player only" would switch him off.

## 12. Online, for players without him
`simple.py` writes `share/` with the simple models; `netpack.py guest PACKAGE --version N` puts him on the game's list (multiplayer.md "Added fighters for a match"). An added fighter is never built on the graphics card (`build_one`): its sums differ in the last bits, and the list compares hashes. Record it from an installer build, as the very last step: any later change to his package makes
the list wrong, and then nobody can get him. The log of his owner's game says `not the listed build` in that case. The list names charId 35 for Noctis, and no other fighter gets a listed number (`extras_merge.cpp`, `tests/run_extras_slots_test.sh`): the next one has 36 on every computer, with or without him: `netpack.py guest PACKAGE --version N --char 36`. Tried with Rinoa and two games on one computer (`mp_menus.py --mode ffa --battle --main-char 36,15`, `--env-k "1:PSPRECOMP_MODS=<empty folder>"`): she and Angelo came over, no frame differed. The package's `p_<code>.scenes` and `.shots` are sent too; adding a file to the list changes his mark, so every player needs the new build.
- The four calls in his record (defeat, EX Mode, comeback, assist): hear each one. The assist's is in the assist's bank only.

His files must be the same from every PC, or players cannot send him to each other. `ntmod/same.py` sees to that (docs/multiplayer.md "Added fighters for a match"). New code of a build gets it by itself when it
- calls `np.sin`, `np.linalg.svd`, `a @ b`, `a ** b` and so on through the module: `from numpy import sin` at the top of a file is fine too, as long as `ntmod` is imported first;
- draws random numbers from `np.random.default_rng(seed)`, and walks over sets and folders in `sorted` order;
- uses no function outside of what `tools/test_nt_same.py` covers. Another one of LAPACK, or sums of sines inside scipy, needs its own version there.

## 13. On the spectator website
The site knows an added fighter by his **name**: his number is given out on each computer and means nothing there. Without any work it shows his name and a plain figure. For a look of his own:
1. The game tells by itself which of his attacks are HP attacks (flag bit 15) and sends his name. `tools/test_nt_hpflag.py` checks the first. Letters of a banner that come out as `?` go into `glyph_record` (spectate.cpp).
2. `spectator/web`: a line in `ADDED` (`protocol.js`), a row in `standin_data.js`, a `PROFILES` line, a picture and a face in `public/fighters/`. His key in the front page's `added` list and a picture in `deploy/homepage/fighters/`. Details: [spectator.md](spectator.md) "Character stand-ins". **Draw or render these anew**: nothing of NT (model, portrait, sound) goes on the site.
3. The server needs nothing: it gives each new name a number of its own for the statistics (`added_chars`).
4. Check on a site of your own, never on the live one: a private copy of the database, an online fight with a tag-in, then the list, filter, player page, statistics and replay. The test rig plays faster than real time, so start that server with higher limits (`pub_pps=400,pub_burst=800,pub_bps=200000`), or it drops tag-ins and KOs and shows a wrong
   fighter. Play to the result page and wait out the victory scene, or the fight is not stored. Fights against the computer never are.
5. Before the live site is updated: the old and the new server must give the same answers from a copy of the live database, and the last release's publisher tests must still get through to the new server. Then wait until nobody plays (`/watch/api/live`), back the database up, and run `tools/spectate_server/deploy/install.sh user`.
A player without the mod who watches him gets a button that opens the match on the site.

## What is the like's, and whether that is right
| data | where it comes from | verdict |
|---|---|---|
| HP, bravery, attack by level (`chrp`), CP (`grwp`) | copy / the like's row | fine: 012 balances by these; a number of its own only if the user asks |
| level, experience, sets, equipment until the game first saves him | follows the like's record (`derive_saverec`) | fine, and wanted: a new fighter is as far as the one he is like. From the first change on he has a record of his own. The `like`'s attacks above his own level, and a mod's, are left out |
| attacks by level (`chrl`) | the like's row, `learn` moves and adds | **must be looked at**: three entries of one level are a fault (the game's computer side takes one entry a level; three ids fit in one). With `learns=level` he learns them as he levels; without it he knows all from the start |
| supports by level, shared abilities | the like's row | fine: the same for all 31 fighters |
| follow-ups by mastery (`amas`) | the like's row; `after: None` in `moves` takes one out | look at it: Bartz's 06 -> 07 had to go |
| AP and CP of an attack (`ablt`) | the copied record | fine when the kind is the same |
| start kit (`eqpm`, found by a table of 35 charIds) | none for an added number | fine: his kit is what his `chrl` row does not list |
| what he can wear (`item`) | a bit for each of 32 charIds: number 35 would be Firion | `gear=` |
| battle statistics in the save | 35 places by charId: number 35 and up would write behind them | handled for every added fighter: booked on number 0 (`stats_add_hook`) |
| play style of the ghost, computer's tables (`seco`), growth, assist row | 31 / 32 rows by charId | handled: the like's rows |
| computer's choice of move (`brat`) | the like's weights by command | `weights` for every command that is of another kind than the like's |
| chase attacks, dodges, guard, run, jumps, hurt | the like's motions or events | clips of his own in `chase`; dodges keep 012's ways and safe ticks, only the look changes |
| effects and sounds in banters, victory, defeat | taken out at the build (`SCENES`) | NT's sounds play instead; warps, flashes and crystals of his own go into `move_lights.py` (Noctis: `scene_warp`) |
| sound and voice banks | copies with his own numbers (`own_banks`) | needed, or he and the like cannot be in one fight |
| names of files inside his models and pictures (`p_fiv100..`) | the like's | harmless: labels, nothing looks them up (motions and effects are found by other names) |
| text of the EX Burst, EX Mode, name box, wall at the burst's start | the like's until replaced | all four must be his own; a wall of the like's is the first thing a player sees |
| face patterns (eyes, mouth) | the like's rig | `faces`, `patterns`: see what each number is used for before giving it another picture |
| story and talk pictures, arcade's last picture | made by `portraits` | his own |

`python3 -I` over his package for the like's code (`fiv100`, `fiv200`) finds what is left; a hit outside a model's or picture's own label needs a reason.

## Limits
- 127 of 128 bones used with the ring of arms; 128 effects a pack; 8,120,192 bytes of effects for everything of the fighter; 32 numbers of trails in record 9999; 62 numbers for games; effects a projectile can name: 0 to 63.
- 012 tests hits every 2 ticks, never for fewer than 4. Effects step 30 times a second, bodies are drawn in between.

## What players noticed first with Noctis
The order of their complaints is a good list for the next one: face, one voice line repeated, hits that do not connect, weapons that appear without sparkle or trail, teleports with nothing to see, a T pose after a clip, a move that
misses in range, an attack that cannot be avoided, standing still inside a long scene, things that are still visibly the like's (burst, menu, equipment), no cloth movement.
Then, once he was good: clothes that show through each other or hang in the air, blurred names, a light rim round the portrait, hits without a sound, weapons that are announced but not seen to strike, a skill that works only with a lock-on, an empty page in a menu.
