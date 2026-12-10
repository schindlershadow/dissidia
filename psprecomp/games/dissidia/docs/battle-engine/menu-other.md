# Menu overlay: the other battle apps (Party Battle, Duel Colosseum, Arcade, Story / Labyrinth, Original Quest), pause, result and post-battle flow

Written 9 Dec 2026. Tags: **[C]** confirmed from code read (Ghidra export of the menu overlay `~/dissidia/ghidra_out_menu`, EBOOT / battle overlay export `~/dissidia/ghidra_out`, recompiled C++), **[G]** guess (names come from resource strings and call positions; nothing here was run).
Quick Battle 1v1 is in `menu-quickbattle.md`, Communications in `menu-comm.md`. Mode ids and sub-modes: `modes.md`. The match sequencer and its member types: `sequence.md`.
**Address warning:** the menu overlay and the battle overlay share `0x089DD4C0..`. Every `08Axxxxx / 08Bxxxxx` address in this file is **menu overlay** unless it says "(battle ovl)"; `0888xxxx..0891xxxx` are EBOOT.

## 1. How a menu app starts a fight (common pattern)

Every app does the same five steps right before `bs_set_mode(bs = *0x089D6A10, mode, slot, sub, 0)` (= `FUN_0888964C`), then `FUN_08889808(bs)` (start the scene task) [C]:

1. **Fill a "list builder"** (a small stack object with a vtable; the sequencer calls its virtual `+0xC` = "fill") and hand it to `FUN_0891B8C0(seq = *0x089D8508, builder)`; then `FUN_0891B96C(seq, resultCb, 0)`. Nothing in the menu overlay touches the battle block `0x09AFB8A0` directly: the sequencer's builders (sequence.md) write it per fight. [C]
2. Optionally register phase callbacks `FUN_08889ED4(slot, fn, playBgm)` (slots 0 / 1 / 2 = `bs+0x744 / 748 / 74C`).
3. `bs_set_mode`.

Builder classes found (vtable at `0x089CE620 + 0x10*n`, fill method = word 3 of the vtable) [C]:

| Vtable | Ctor | Fill (`+0xC`) | Source data | Used by |
|---|---|---|---|---|
| `0x089CE620` | `FUN_0891A810` | `FUN_0891AC28` | explicit: builder `+4 + side*0x2E8` = **one member record per side** (setters `FUN_0891A8A0` type 0, `A8DC` type 1, `A91C` type 2, `A970` type 4, `A9B4 / AA50` type 5), `+0x5D4` = the 0x168-byte **round block** (`FUN_0891AB94` copies one; `ABD0` = stage id halfword `+0x5D4`, `ABD8` = BGM halfword `+0x5D6`). Fill copies each record to `seq+0x68+side*0xEA8` (member count 1), seq kind byte `+1 = 1`, round block to `seq+0x1D98`. | Duel Colosseum (1 member / side), Arcade (state object `+0x68`) |
| `0x089CE630` | `FUN_0891ACC8(buf, questRec, a, b)` | `FUN_0891AD08` | a whole **quest record** (two teams x 5 members of 0x2E0 bytes at `+0x8A0 / +0x1700`, five 0x164-byte round entries from `+0x1AC`, kind byte `+0x1A8`, title `+0x50`); `b` = 1 sets seq flag `+3 |= 4` | Original Quest (mode 12) |
| `0x089CE640` | `FUN_0891ACF0(buf, id)` | `FUN_0891B420` | one record of the **battle table** `pbtl.bin` (`FUN_088C5B34(id)`, loader `FUN_088C5988`): two teams (`FUN_088C5B90`), stage list (`C5BE8`), talk events (`C5C3C`) | Story battle (mode 3), Party Battle (mode 11) |
| `0x08B43260` (menu ovl) | `FUN_08B42C30` | (not read) | Labyrinth encounter (9292-byte buffer) | Labyrinth (mode 2) |

`pbtl.bin` layout (from `FUN_088C5988`) [C]: header `+8` n battles (0xC8 bytes each, from `+0x14`), `+0xA` n teams (0x2C), `+0xC` n stage lists (0xC), `+0xE` n talk events (0x184), `+0x10` n rank / reward thresholds (0x14), `+0x12` n **party groups** (0x14; `FUN_088C5C94`). The Story app loads the same file (`FUN_08A88A70`: `party_battle.pbtl.bin`, or `prologus_party_battle.pbtl.bin` when the Prologus flag `DAT_089D5F20 == 1`).

Member type to member record, by setter [C]: type 0 `A8A0(builder, side, slotId)` = own save character; type 1 `A8DC(side, a, b, c)` = scripted opponent id triple; type 2 `A91C(side, id, b, b, d0, d1)`; type 4 `A970(side, a2, a3)` = own character by index + byte (the Colosseum player side); type 5 `A9B4` = fully specified opponent (ids at `+0x14..0x1B`, flags `+0x24..0x2A`, assist `+0x28`). `FUN_0891B420` maps pbtl team member kind 1 -> type 4, kind 2 -> type 1, kind 0 -> none (0xFFFF).

## 2. Phase callbacks and what runs after the fight

### 2.1 The three slots
`FUN_08889CDC` (scene end) picks the callback by `bs+0x50` [C, corrects scene.md / modes.md wording]:

| `bs+0x50` | callback | note |
|---|---|---|
| 0 | slot 0 `+0x744` | |
| 1 | slot 1 `+0x748` | |
| 2, 3, 4 | slot 2 `+0x74C` | `bs_set_mode` initialises 2; sub 0 always ends with 2 |
| >= 5 | none: `FUN_08933C00` + start menu `FUN_089E0BDC(startMenu, 0)` | |

`FUN_0888C048` writes it after a decided fight (non-net case) [C]: sub 1 (Labyrinth) -> **1 if the human lost or the result code (`iVar8`) is non-zero, else 0**; sub 2 and sub 3 -> **1 if the human fighter has a forfeit bit** (`+0x388 & DAT_089CA0B0` or `+0x38C & DAT_089CA0B4`), else 0; sub 0 -> 2. So slot 0 = "won / normal end", slot 1 = "lost / forfeited / interrupted", slot 2 = everything for sub 0.
Callback is called with `FUN_08933C00` first when its play-BGM flag byte (`bs+0x750+slot`) is set.

### 2.2 Result screen and retry
* `FUN_0888C048` computes `retry` (`bVar6`) and calls `FUN_08B09D88(resultObj, winnerSide, resultCode, retry, subIs2)` then `bs+0x48 = 4`. Exact rule [C]: mode 12 `!humanWon`; sub 1 or sub 3 `!humanWon`; sub 2 (any mode except 12, so **mode 7 = false**); mode 5 false; mode 10 `!humanWon`; mode 11 false; mode 3 `!humanWon`; mode 9 true; the rest true, except that an active sequencer (`*seq == 1`) and a human loss give `FUN_0891BDFC(seq, side) != 0` (does the side still have members). (`humanWon` = side `bs+0x38` equals the judge's winner.)
* Phase 4 (`FUN_08888AC0`) shows the result **menu** (state 6, `FUN_08B129E0`) unless: modes 1 / 2 / 3 and (`bs+0x68 == 1` or `bs+0x50 == 4`), or `bs+0x50 == 3` (any mode), or mode 7 / 10 / 12, or an active sequencer with no further round (`seq+0x2A44 & 4 == 0`), or the Prologus flag is set. Mode 9 only goes on when the replay object says done. [C]
* **The four result-screen kinds** = sub-mode `bs+0x740` selecting an asset set in `FUN_08888FBC` (EBOOT): 0 `general_archive/field_menu.bin` (`FUN_088FEB60`), 1 `dungeon/dungeon_entry_due*` + `obj/R_SYM100.gmo` (`FEAEC`), 2 `colosseum.bin` (`FEA84`), 3 `sound/snd_menu.scd` (`FEC30`). Sub-mode users: 0 = Quick Battle / Party Battle / Story / Arcade / replay, 1 = Labyrinth (mode 2), 2 = Colosseum (mode 7) and Original Quest (mode 12), 3 = mode 1 (`FUN_08917830`). [C]
* Per-battle statistics (`FUN_0891C7E8`) are recorded by `FUN_08B0A644` (battle ovl, result-object finish) with `forfeit = (pauseState == 4)` as an argument; for mode 10 it also adds the fight time (`FUN_0885ECF4(judge+0x5C)`) to the arcade state `+0x18` when the course flag `0x2` is set, and on a human loss lowers the life counter `state+0x14` (floor 0). [C]

### 2.3 Retry mechanics
Retry is pause state 1 (= leave handler `FUN_0888A434`, table below): sets `bs+0x68 = 1` (re-entered: `bs_set_mode` then adds 1 to the retry counter `bs+0x64`), restores `bs+0x50` (2, or 4 under the net layer), re-copies the two 0x1060-byte setup records through `FUN_088FAD0C` + `FUN_088F8E14` (rebuilds the working block from the pristine copy), sets `bs+0x48 = 7` and registers slot 2 = `FUN_0888A3F8`. [C] The sequencer's own retry (`FUN_0891C55C` = `bs_set_mode` again with the same mode / sub, flag 0) is in sequence.md. The Arcade battle consumes a life per loss; Story / Labyrinth / Quest offer "retry on loss" via the `retry` flag above.

### 2.4 Leave-handler table (battle ovl data `0x08B0D04C`, 17 entries, index = **pause state** `pauseObj+0x98`)
Used by `FUN_08B0A644` (`copy 0x44 bytes, call table[state]`). Entry 0 = NULL. [C]

| State | Handler | Effect |
|---|---|---|
| 1 | `0888A434` | **retry** (see 2.3) |
| 2 | `0888A5F4` | `FUN_0891BA74(seq)` (`seq+0x2A44 |= 8`), `bs+0x48 = 7`, slots 0 / 1 / 2 = `0888A5B0` = `FUN_08A97FA4(qbApp, mode, slot, sub, 0)`: back to the Quick Battle app (kind 3 for mode 5, 2 for mode 8, else 0) |
| 3 | `0888A688` | start menu (`FUN_089E0BDC`) via slot 2 `0888A664` |
| 4 | `0888A778` | Labyrinth return: slot 2 = `0888A75C` -> `FUN_08B3CC50` -> `FUN_08B3CBD8` (the "lost" return) |
| 5 | `0888A70C` | title / prologue app `FUN_089DE910 + 089DE94C` |
| 6 | `0888A884` | Communications app `FUN_08A1B278(commApp, 7, 0)` |
| 7 | `0888A8EC` | replay / quest-list app `FUN_08A49BDC(app, 1)` |
| 8 | `0888AA78` | Arcade campaign: slot 2 = `0888A9A8` (see 3.3) |
| 9 | `0888AAE4` | Arcade app, state 0: `FUN_089009D4(arcadeState)` + `FUN_089E7DF0(app, 0, 0)` |
| 10 | `0888AB6C` | like 2 but flag 1 (`0888AB28` = `FUN_08A97FA4(..., 1)`) |
| 11 | `0888ABDC` | `bs+0x48 = 7` only: **keep the callbacks the app registered** |
| 12 | `0888A578` | `bs+0x48 = 7`, slot 2 = `0888A544` (`FUN_0888B8FC/B970(DAT_089D6A14)`, next scene) |
| 13 | `0888AC14` | slots 0-2 = `0888ABF0` = `FUN_0888E734(obj, 0)` (an EBOOT task) |
| 14 | `0888ACA0` | Story app `FUN_08A88EDC(app, 0, -1)` |
| 15 | `0888A958` | Original Quest app `FUN_08A50160` |
| 16 | `0888A7E0` | slots 0-2 = `0888A7BC` = `FUN_0888E734(obj, 1)` (also used by the mode 5 leave) |

A normal end of fight leaves state 0, which `FUN_08B0A644` turns into **11** (for any mode but 9), so the app's own callbacks (section 3) run. Pause item id -> state is `FUN_08B094D8` [C]: 1 -> 1, 4 -> 4, 6 -> 8, 7 -> (mode 8: 6, mode 10: 9, else 2), 9 -> 10, 10 -> 2, 0xB -> 6, 0xC -> 1, 0xD -> 3, 0x1D -> 1, 0x1F -> 7, 0x22 -> 5, 0x2B / 0x38 -> 11, 0x32 -> 14, 0x34 -> 15. Item lists per mode are in `FUN_08B0C5F4` (modes.md); confirm-dialog hooks in `FUN_08B0AA58` (mode 10 item 7 -> dialog 8; item 0x22 with course flag 0x10 -> 0x23; mode 12 item 0x34 -> 0x35; mode 3 item 0x32 -> 0x33; sub 2 item 4 -> 0x31, or 0x3B when `DAT_09AFDFB1 != 0`).
A second small dispatcher `FUN_08B1DC94` (battle ovl, run when the fade `FUN_08B1E4AC` ends, id in `obj+0x1C`) calls handlers directly: id 1 and 0x19 -> `A434`, 4 -> `A778`, 7 -> `AAE4`, 0xD -> `A688`, 0x1C -> `A8EC`, 0x22 -> `A70C`, 0x34 -> `A958`, others -> -2 (no-op). The mode 10 "give up" fade `FUN_08B06F68` calls `0888AA78` itself (state 8).

### 2.5 Pause ownership and forfeit, runtime findings [L]
From the runtime hooks (runtime/tagteam.cpp `pause_open_hook`, `phasechg_hook`, `[FFAFORFEIT]`; headless logs 9 Dec 2026):
* **START check** `FUN_08B1E298` (battle ovl) walks the global actor list (`FUN_08841FA4(prev)`, NULL = first; returns the next actor or 0) and asks each actor's controller object (actor `+0x5A0`) whether START was pressed. The first actor that says yes **owns** the pause: written to pause control `+12`. `FUN_08B1DE34(control, 0)` then opens the pause list `FUN_08B1EBE8` on that actor's controller (cursor / confirm / cancel come from it). Retail has one actor per controller, so the owner is the pad's fighter. [L]
* **Forfeit bit.** After pause > Forfeit > YES the human's slot fighter carries the bit pair that `FUN_0888C048` reads for the result (`+0x388 & DAT_089CA0B0`, `+0x38C & DAT_089CA0B4`, section 2.1). Measured at runtime: `DAT_089CA0B0 = 0x00000002`, `DAT_089CA0B4 = 0`; the fighter's `+0x388` was `0x00007002` (live HP untouched, script still 1 on the first request). [L, measured]
* The phase-3 step `FUN_0888C048` then asks for the finish: `FUN_0888B21C(bs)` with return address **`0x0888C2C4`**. Its caller writes `bs+72 = 4` after the request and calls `FUN_088C9938` from **`0x0888C310`**. After that, retail runs the fall script (1210) on the forfeiting fighter with its HP above 0. This is how a forfeit differs from a lethal hit (HP 0, the judge's over-test `FUN_0888696C` on `*0x089D69F8` reports decided). [L, measured]

## 3. The apps

### 3.1 Story (mode 3) [C site, C label]
* Entry: start menu entry 1 -> `FUN_08A88EDC(storyApp, 0, -1)` (heap names / strings `mess_pk_story_mode_0`, `story/main_scenario_param.bin`, `story_report_*`). The app loads `party_battle.pbtl.bin` in `FUN_08A88A70`.
* The app's finaliser `FUN_08A89AD8` switches on `app+0x15C` (scene to start) [C]: 0 / 1 start menu; 2 **map / event battle** (`FUN_08916E50` or `FUN_08916ED8`, EBOOT field object `DAT_089D83D8`, whose battle hook `FUN_08917830` does `bs_set_mode(1, 0, 3)`, see the mode 1 note below); 3 **story battle** `FUN_08A96940(app, id = app+0x160)`.
* `FUN_08A96940`: builder `FUN_0891ACF0(id)`, `FUN_0891B8C0`, `FUN_0891B96C(seq, 0, 0)`, **slot 2 = `FUN_08A96A08`**, `bs_set_mode(3, 0, 0, 0)`, `FUN_08889808`. [C]
* Reads back: only through the sequencer / callback; `FUN_08A96A08` -> `FUN_08A969D4`: `FUN_08933C00` then `FUN_08A88EDC(app, 0, -1)` (back to the story map, the story script reads the result itself). Retry: `retry = !humanWon` (mode 3). Pause items for mode 3: 1 (text 0x50 = retry), 0x2B (only if a next member exists), 0x32 (give up -> confirm 0x33 -> state 14 = Story app). [C for ids, G for the text meaning]
* **Mode 1, sub 3**: the EBOOT starter `FUN_08917830` builds the party with `FUN_08B448A0(buf, FUN_0891705C(-1) party, count, field+0x60, +0x64, +0x768, flag, field+0x574)` (**battle overlay** address, the class is `0x08B4xxxx` of the battle ovl, not the menu one), `bs_set_mode(1, 0, 3, 0)`, slots 0 / 1 / 2 = `08917BF4 / 08917C34 / 08917C70` (play-BGM 0). Runtime ids confirm mode 1 + sub 3 (runtime-data.md). [C]

### 3.2 Labyrinth / dungeon (mode 2, sub 1) [C site, G name]
* Three call sites, all `bs_set_mode(2, 0, 1, 0)` with the same tail: builder = menu-overlay class `0x08B43260` (9292-byte stack object, ctor `FUN_08B42C30`), `FUN_0891B8C0`, `FUN_0891B96C(seq, &LAB_0891F338, 0)` (**EBOOT result callback `0x0891F338`**, a sequencer hook like `0x088F2978`), **slot 0 = `FUN_08B3CB60`, slot 1 = `FUN_08B3CBD8`, slot 2 = `FUN_08B3CC50` (-> `3CBD8`)**, play-BGM 1. [C]
  * `FUN_08B3D42C`: single encounter (`DAT_09B6DB80` enemy id, `DAT_09B6DB84`, `FUN_08922F24(DAT_09B6DB74, 0)`).
  * `FUN_08B40FBC`: group encounter: builder kind helper `FUN_08B42D14` (`+4 = 1, +8 = 0`) when two or more party members are on the floor, `D24` (`+8 = 1`, byte `+0x2448 = 1`) for state `+0x94` 3 or `DAT_09B6DAC8 == 1`, `D3C` (byte `+0x2449`) for state 6; up to 5 opponents from the table at `DAT_09B6DB74`.
  * `FUN_08B41330`: boss / fixed team: `D24`, `DAT_09B6DB78` opponents with ids, stats (`DAT_09B6DB54/56`) and the player's own record (`FUN_088CB164(save+0xF58, id)` bytes `+0xC`, `+6`).
  * These three are reached through function pointers (no direct static caller).
* Reads back: slot 0 (**won**): `DAT_09B6DCDF = 1`, `DAT_09B6DCDE = 1`, then `FUN_08B3E004(app, 1)`, `FUN_08B361D8`, `FUN_08B363A0(app, 1)`, `FUN_08B363E8(app, 0)`, `FUN_08B3C900(4, -1, -1, -1)`; slot 1 / 2 (**lost / interrupted**): `DAT_09B6DCDE = 0`, `FUN_08B3E004(app, 0)`, `FUN_08B363E8(app, 1)`, `FUN_0891FEC0(DAT_089D8528)`, `FUN_08B3C900(5, ...)`. [C]
* Pause: sub 1 items 1 (text 0x50) / 0x2B (0x54, only with a next member) / 4 (0x55); item 4 -> state 4 (Labyrinth return, slot 2). Rule kind 0, byte3 0xFF (0 in Prologus); retry = `!humanWon`; no result menu for modes 1 / 2 when re-entered. [C]

### 3.3 Arcade (mode 10) [C site, C label]
* Entry: start menu entry 4 -> `FUN_089E7DF0(arcadeApp, 0, 0)` (strings `ARCADE_MENU`, `menu_pk_arcade_*`, `mess_pk_arcade_0` / `_prologus_`, talk events `talkevent/rt_free/r_strt_op.evex` and `r_strt_ed.evex`). `param_2` stored at `app+0x148` = entry state: **0** from the start menu, **1** after a normal run, **2** Prologus build, **4** course flag `0x8` (`0888A9A8`). [C]
* State object **`DAT_089D8140`** (campaign): `+0` course id (record `FUN_088B37C0`, flag halfword `+0xE`: `0x2` = timed course (`FUN_08900E60`), `0x8` (`E9C`), `0x10` (`ED8`), `0x200` = no character select, `0x400`), `+4` stage-set id (`FUN_088B36FC`, first halfword = number of battles), `+8` `-1`, `+0xC` chosen character, `+0x10` index of the current battle (`FUN_08900A40` advances it; returns 1 while battles remain, else sets the course-clear profile bit and returns 0), `+0x14` lives, `+0x18` accumulated time, `+0x1C` flag bits (1 = free-route run, 2 = a bonus fight was rolled in Prologus course 0x12), `+0x40` random seed (`FUN_089C5FB8 & 0x7FFFFFFF`), `+0x68` an embedded explicit builder (class `0x089CE620`, ctor `FUN_0891A848`). `FUN_08901EA4(state, 1)` (`FUN_089008F0` calls it) fills the builder for battle `+0x10`: opponent weighted-random from the stage set (`FUN_08901614 / 017D0`), player member via `FUN_0891A8A0` (type 0, slot = chosen char) or `FUN_0891A91C` (type 2) for scripted courses. [C structure, G for the exact draw rules]
* Three `bs_set_mode(10, ...)` sites, none registers callbacks (so the **leave table + the app's own entry points** do the return: normal end -> state 11 keeps whatever slots are set; give-up -> state 8 / 9): [C]
  1. `FUN_089E7BD0` (slot 0): free route: first call plays `r_strt_op.evex` (`FUN_088E980C`, completion `FUN_089E94C0`), second call picks a course (`FUN_0890113C(list, 4)`, `FUN_08901568`), sets `state+0x1C |= 1`, `FUN_08900C04(state, course, 0, 0)`, `state+0xC = list[0]`, `FUN_089008F0`, `bs_set_mode(10, 0, 0)`. Cancelled / flag `profile+0x3B948 & 1` -> start menu.
  2. `FUN_089E8B58` (slot 0): route picked in the app (`app+0x160` course, `+0x164 / +0x168` route / piece): `FUN_08900C04(state, course, stageIdx, charIdx)`, seed, then if course flag `0x200` is clear **character select** `FUN_08A86A2C(csApp, 2)` else (`FUN_089008F0`, `bs_set_mode(10, 0, 0)`).
  3. `FUN_08A874FC` (slot -1 -> 0): the character-select finaliser (purpose 2): `state+0xC = selected character`, `FUN_089008F0`, `bs_set_mode(10, -1, 0, 0)`. Cancel returns to the arcade app `FUN_089E7DF0(app, 0, 1)`.
* Reads back after the fight: `FUN_08B0A644` (time, lives, see 2.2), `FUN_08900A40` (next battle?). The next step comes from the pause state: 8 -> `0888AA78` -> slot 2 `0888A9A8`: if `FUN_08900A40(state) == 1` (more battles) `FUN_0888B8FC / B970(DAT_089D6A14)` (next scene = next fight), else `FUN_08933C00` and `FUN_089E7DF0(app, 4 / 2 / 1, 0)` for course flag `0x8` / Prologus / normal. State 9 -> `FUN_089009D4(state)` (reset to -1) + app state 0. [C]
* Pause (mode 10, `FUN_08B0C5F4`): course flag 0x10: items 1 (text 0xB), 0x22 (0x37); flag 0x8: 6 (text 10), 1 (0xB); flag 0x2: 1 (0xD), 7 (0xC); otherwise 1 (0x14, or 0xB when `state+0x1C & 1`), 7 (0xC). Rule kind 5, byte3 `0xF9` (see modes.md), result flag `!humanWon`, no result menu. [C]

### 3.4 Duel Colosseum (mode 7, sub 2) [C site, G name; supported by strings `CLSUM__BUF`, `mess_pk_colosseum_0`, `colosseum.bin`]
> **Disputed (main-menu.md):** the start-menu hub item reaching this app (Battle Mode item 3 via character select, `FUN_089EF05C`) is labelled Labyrinth in `mess_pk_start_menu_0`, and `mess_pk_colosseum_0` starts with "Select a start point." The mode 7 / Duel Colosseum label here and the Labyrinth label for mode 2 sub 1 (dungeon app) may be swapped or share text paks. Unresolved: check which hub item calls `FUN_08A874FC` against the start-menu text order.
* Entry chain: start menu entry 5 -> `FUN_08A86A2C(csApp, 1)` (character select, purpose 1 = `DAT_09B6CD88`) -> `FUN_08A874FC`: `FUN_089EF05C(colosseumApp, 0, chosenChar)` [C]. (Entry 17 = the same app with purpose 0 = just the character list, falls back to the start menu.)
* App state `DAT_09B6DA40` (arg 2 of `FUN_089EF05C`): 0 = fresh, **1 = returned after a win, 2 = returned after a loss / draw**, 3 / 4 = battle selected (record snapshot taken). The selected match is a 0x9AC-byte record at `app+0x14C ... +0x2724`, copied to `DAT_09B6DA50` (allocated `FUN_08A04E84`), which is reloaded by `FUN_089FAB54` when the app is re-entered (this is what makes "fight again" work). [C]
* Fight start: `FUN_08A01E50(app)` (1284 bytes) builds the opponent description: `cVar == 1` case (a normal duel) uses **builder class `0x089CE620`** (stack object `auStack_7D8`, `FUN_08A0BA30`): player side `FUN_0891A970(b, 0, charId = app+0x328C, byte of the player's save record +0x774)`, round block fields `FUN_0891AB5C / AB78` (set from `app+13000 - app+0x32A0`, `app+0x32B4`), opponent `FUN_0891A8DC(b, 1, ...)` or `FUN_0891A9B4(b, 1, ...)` (type 5 when `rec+0 & 1`), stage `FUN_0891ABD0 <- DAT_08A0B1AA[idx*2]`, BGM `FUN_0891ABD8 <- DAT_08A0B196[idx*4]`, `FUN_08A0BA70` copies the rest; **team duel** (record flag `0x808`) uses `FUN_08A0B990 / B9D8` and up to 5 members per side; then `FUN_0891B8C0` and **`FUN_0891B96C(seq, &LAB_088F2978, 0)`** (EBOOT `0x088F2978` = the Colosseum result callback = the "missed function" of the #82 note). [C]
* Start: `FUN_089EEDD0` (called when the app closes with flag `+0x3280 & 0x10`): copies the 0x9AC record to `DAT_09B6DA50`, frees the app, **slots 0 / 1 / 2 = `FUN_089FE618`** (play-BGM 1), `bs_set_mode(7, 0, 2, 0)`. [C] If the flag is not set it goes `FUN_089FA658` + character select purpose 1.
* Reads back: `FUN_089FE618`: `FUN_088F29D0()` = `FUN_0891A44C(&DAT_09B698D8) == 0` (the **sequencer statistics at `0x09B698D8` give winner side 0**): true -> `FUN_089EF05C(app, 1, -1)` (win), false -> `FUN_089EF05C(app, 2, -1)` + `FUN_088F29F4()` (`FUN_0891A44C < 0` = draw). `FUN_0891A44C` is the series winner: sequencer kind 0 compares total remaining member points, kind 1 the sum of per-member byte `+2`. [C for the code, G that `0x09B698D8` is a copy of `seq+0x27E0`]
* Bonus objectives: the mode 7 step is the only one that runs `FUN_08887CBC` after the fight (modes.md, rule kind 1) and posts the results to the `colosseum.bin` result screen. Retry flag false; no result menu; pause sub 2 items 0x2B / 4 (forfeit: state 4 sets `pause forfeit = 1`). Because `bs+0x50` is 0 / 1 for sub 2 (forfeit bit), a forfeit calls slot 1 = the same `089FE618`. [C]

### 3.5 Original Quest / Creation Room (mode 12, sub 2) [C site, C label]
* Apps: Creation Room (`CROOM`, `mess_pk_creation_room_0`, region `08A4C...-08A4F...`) edits quests; the **Quest play app** is `0x08A50118..0x08A51...` (heap `ORG_QUEST__BUF`, `menu_pk_original_quest_*`). Entries: `FUN_08A50134(kind)` is called from the Creation Room (`FUN_08A4D41C`: kind 0, or 1 when `DAT_09B6DCF9 != 0`) and from the quest list / replay app exit `FUN_08A499A0` (kind 2 when the list item is 2). `kind` is `DAT_09B6DD00`. [C]
* Battle start `FUN_08A50524(app)` (once the quest is loaded at `app+0x58`): `FUN_0891ACC8(buf, questRecord = (app+0x58)+8, a, b)` with `(a, b) = (0, 1)` for kind 0 / 1 and `(1, 0)` for kind 2, `FUN_0891B8C0`, `FUN_0891B96C(seq, 0, 0)`. The app finaliser `FUN_08A502B8` then calls `FUN_08A505C0` when `app+4 == 1`: `*(DAT_089D7E88+0x184D) = 1`, **slots 0 / 1 / 2 = `FUN_08A50160`**, `bs_set_mode(12, 0, 2, 0)`, `FUN_08889808`. [C] (`0x184D` is a "quest battle running" flag, cleared by the callback).
* Reads back: `FUN_08A50160` clears the flag and `FUN_08A50650`: kind 0 -> `FUN_08A4D57C(0)`, kind 1 -> `FUN_08A4D57C(1)` (Creation Room editor, `FUN_08A4C2B8(app, flag)`), kind 2 -> `FUN_08A49BDC(listApp, 0)` (the quest / replay list). Retry = `!humanWon`; no result menu; pause items 1 (text 0xB) / 0x38 (0x5B) / 0x34 (0x57): 0x34 -> confirm 0x35 -> state 15 (`0888A958` -> `FUN_08A50160`). Rule kind 7 byte3 0. The victory / defeat conditions come from the quest record's round entries (see `FUN_0891AD08` copying them to `seq+0x1D98`, referee.md). [C]
* The quest / replay list app (`FUN_08A49BDC` / exit `FUN_08A499A0`, text `mess_pk_collection_0`): list item 2 = play quest (kind 2), items 4 / 5 = replay (`bs_set_mode(9, 0, 0)` + `FUN_08889BAC(bs, record = app+4's +0x2C90, flag = item == 5)`), else back to the Creation Room. Replay entries from the start menu: 11 `FUN_08A42C84`, 12 `FUN_08A4AC64`. [C]

### 3.6 Party Battle (mode 11) [C site, C label, G on how it is reached]
* The battle starter is **`FUN_08B53DD8`** (a per-frame "Update" task of the app at `0x08B53xxx`, heap name `TUTORIAL`, loads `party_battle.pbtl.bin`): state `DAT_089D8590` = party group id, `DAT_089D8592` = index of the current battle in the group (0..4). `FUN_088C5C94(group)` returns the 0x14-byte group record: `+2 + idx*2` = battle id (halfword, -1 = end of group), `+0xC / +0xE` = two follow-up group ids, `+0x10 / +0x12` = their unlock bits in the profile bit array `DAT_089D726C`. If the next battle id is < 0 it tries the follow-up groups (unlocked ones) and restarts at index 0, else returns to the start menu. [C]
* Per battle: `FUN_0891ACF0(buf, battleId)`, `FUN_0891B8C0`, `FUN_0891B96C(seq, 0, 0)`, **slot 2 = `FUN_08B54004`**, `bs_set_mode(11, 0, 0, 0)`, `FUN_08889808`. [C]
* Reads back: `FUN_08B54004 -> FUN_08B53F60`: `DAT_089D8592 += 1`, and when the app's own "update running" byte (`app+0x140`) is 0 it re-enters `FUN_08B53D24(app, -1)` (which re-registers the task: if the profile flag `*DAT_089D726C & 0x800000` is set it exits to the start menu instead). The result screen (`menu_pk_party_battle_result`, `FUN_08B547CC`) is the sequencer's end-of-series screen (`seq+3 & 2`): it sums per-member byte `+1` of the two sides in `seq+0x27E8` (statistics), compares the difference to the rank thresholds (`pbtl` table `+0x10`) and rolls a reward from `not_resident_lot_reward_quest.bin`. Retry false, no extras. [C]
* Reached from: `FUN_089DE548` (finaliser of the title / prologue app `FUN_089DE910`, case `+0x4C == 1` with Prologus off: `FUN_08B53D24(app, 0)`) and `FUN_08ABBE74` (finaliser of the options app `FUN_08ABC158`, `iVar6 == 0` and Prologus off). The heap name `TUTORIAL` suggests this series is the **new-game tutorial / first battles** rather than a repeatable menu item; the start-menu jump table has no entry for it. [C for the callers, G for the meaning]

### 3.7 Replay (mode 9), only the site list
`FUN_08A40C98` and `FUN_08A499A0` (`bs_set_mode(9, 0, 0, 0)` + `FUN_08889BAC`); the post-battle default for mode 9 is state 7 (`0888A8EC`: back to the replay app).

## 4. Dispatcher and scene-kind switching (menu overlay)

* **Start menu** `FUN_089E0CEC` (index `DAT_09B6D838`): 0 title app `FUN_089DE910` / `089DE94C`; 1 Story `FUN_08A88EDC(app, 0, -1)`; 2 / 3 `FUN_08A97E34(qb, 0, 0 / 1, 0, 0)`; **4 Arcade** `FUN_089E7DF0(app, 0, 0)`; **5 Duel Colosseum** via `FUN_08A86A2C(cs, 1)`; 6 / 8 / 9 / 10 Communications (`FUN_08A1B278(comm, 0 / 2 / 4 / 5, 0)`); 7 `FUN_08A6CF2C`; 11 / 12 replay lists; 13 options (`FUN_08ABC158(app, 1, 1, 0)`); 17 character select view (`FUN_08A86A2C(cs, 0)`); 14 / 15 / 16 / 18 nothing. [C]
* **`FUN_08A97E34(app, kind, a2, a3, flag)`** (scene launcher for the QB app) sets the task functions `FUN_08A98128` (init = `FUN_08A9D0E8`) / `FUN_08A98148` (finish = `FUN_08A9D72C`) and stores `kind -> DAT_09B6EFB0`, `a2 -> DAT_09B6F17C` (if >= 0), `a3 -> DAT_09B6F180`, clears `DAT_09B6F2A4 bit 0`, `flag -> DAT_09B6F450`. [C]
* **`FUN_08A97FA4(app, mode, slot, sub, flag)`** is the return-to-menu helper called by the leave handlers 2 and 10 (`0888A5B0 / 0888AB28`) and by `FUN_0888E898`: mode 5 -> `E34(DAT_08AA3F44, 3, DAT_09B6F17C, slot, 0)` and `DAT_09B6F2A4 |= 1`; mode 8 -> `E34(app, 2, DAT_09B6F17C, 0, flag)`; **everything else (including modes 7, 10, 12, 3 if they ever reach state 2 / 10) -> kind 0**, i.e. the Quick Battle app. [C]
* **`FUN_08A9D72C`** (QB finaliser) writes the sequencer from either the QB builder (`app+0x158`, or the 08AB24B8 variant) with `FUN_0891B96C(seq, 0, 0)`, then calls `bs_set_mode(table[kind], 0, 0, 0)` (table `0x08AA3F30` = {4, 4, 8, 5, 5}); online uses `FUN_08AB74FC(slot)` = `bs_set_mode(5, slot, 0)` (modes.md section 1). [C]
* Other direct `bs_set_mode` sites seen in this pass (all constants): `08B53DD8` (11), `08A96940` (3), `08A505C0` (12, sub 2), `089EEDD0` (7, sub 2), `089E7BD0 / 089E8B58` (10), `08A874FC` (10, slot -1), `08B3D42C / 08B40FBC / 08B41330` (2, sub 1), `08A40C98 / 08A499A0` (9), `08AB74FC` (5). 15 sites in total; none of them passes 0, 6, 8 (except through the QB table), 13, or 14. [C]

## 5. Effect on the mode labels (modes.md)

| Mode | Before | Now |
|---|---|---|
| 2 | Labyrinth [C site, G name] | unchanged label; callbacks 08B3CB60 / CBD8 / CC50, builder class in the menu overlay, three encounter shapes |
| 3 | Story [C] | confirmed; builder = battle-table id class, slot 2 only |
| 7 | Duel Colosseum [C] | confirmed by the start-menu entry 5 (char select purpose 1 -> colosseum app) and strings; **retry flag is false** (sub 2), not true |
| 10 | Arcade [C] | confirmed (start menu entry 4, `rt_free` talk events); callbacks come from the leave table |
| 11 | Party Battle [C] | confirmed; actually the tutorial / new-game flow caller (heap `TUTORIAL`) [G] |
| 12 | Original Quest [C] | confirmed; kinds 0 / 1 / 2 of the quest app (editor test play / list play) |
| 1 | online lobby / world map | builder `FUN_08B448A0` is in the **battle** overlay; sub 3 is only started by EBOOT `FUN_08917830` after the Story app's map case 2 hands over to the field object |

## 6. Open

* `FUN_08B1DC94` ids 0x19, 0x1C: who produces them (pause items 0x19 / 0x1C are not in `FUN_08B0C5F4`).
* The exact fields of the Colosseum 0x9AC record, the Arcade course / stage tables (`FUN_088B37C0 / 36FC / 3524`), `LAB_0891F338` and `LAB_088F2978` bodies (not in the Ghidra function list; recompiled, not read here).
* Who reaches the Party Battle app besides the title / options finishers (no start-menu entry), and the text ids behind the pause items (text paks not extracted).

## Runtime findings (from tag-team.md)

Retail facts collected from runtime notes. Tags: [L] = from the repo doc named; [C] = checked in the Ghidra decompile.

- Setup screen app (Battle Mode list): `FUN_08AAB8B4(screen, 0)` = `M+0x624 = 1, M+4 = 5` (sound 0x11); `FUN_08AAB8B4(screen, 1)` = screen teardown (result 2). `FUN_08AA1C1C(app)` network poll (states 5 / 29 call it first; 1 = leave the app; offline -1). List confirm: `FUN_089E4A60` Cross branch at `0x089E4BE8`: cursor memory `0x09B6D830 + 4` = row, sound 1, `+8` = the screen to open (Battle Mode: row + 2...). Single-player team-mode screen starts on STRENGTH: cursor helper `M+0x5CC` (index + 4); row-changed step `FUN_08AAD670(screen)`; preview step `FUN_08AA9350(screen)`. Communications screen Cross step: `FUN_08AAEF00` at `0x08AAF010`: flags `screen+0x7CC0` bit 1; `FUN_08AAA608(screen, +0x7CC8)` must accept (else sound 4); then flags `|= 8`, `M+4 = 5`, cursor object `+8 / +12` = `screen+0x7CC4 / +0x7CC8`, `FUN_08AAB0B8(screen)`, sound 1. Single-player path `0x08AABD1C`: sound 1, `FUN_08AA9634(screen)`, `M+4 = 3`. [L]
- Format dialog ("Select a battle format": Tournament / Round-Robin 3 / 5): list input handler `FUN_08A7AE08`; list init `FUN_08A7ADD8` (state `+184` = 1; same dialog address `0x08D975C0` every match of a session). Dialog post `FUN_08A6FC24(owner, 0x0A, {0,0,enabled,7,0,state}, 6)`, owner = `**0x08A6D7E0`. [L]
- Result screen: scene requests from `0x08B543D0..0x08B57700`; retail result verdict call from the scene at ra `0x08B54534 / 0x08B545A0`; menu SE 28, 25, 29 at +0 / +0.47 / +0.93 s (requests 10028 / 10025 / 10029) and win jingle `400005`, then Cross = SE 1; a defeat has none of the jingle. [L]
- Retail leave of a net battle: `FUN_0888A7E0` (net state bit, `bs+72 = 7`, phase notifications, then 7 -> 8) plus `FUN_08908DC4(net object)` (closes the battle PDP socket, AdhocctlDisconnect). Writing `bs+72 = 8` alone skips both. [L]
- HUD roll code `089ECB50` -> `FUN_089E9D84` -> break sound request 10011 (ra `089E9DC4`); `100096` (ra `08ADF74C`), hit stop `SLOWSET ch 3` (`08ADF7B0 / 08AE010C`), then panel burst type 2 ~1.1 s later (cross-side break of a slot fighter). Float-state function chain seen: `FUN_0889D994 / 0889740C / 08899968 / 0889877C`. [L]
- Burst special path: burster script machine `0x08A4F454` sets stage sub-stage word `S+1232` to 2 (org97, pink space), world flag via `FUN_0889991C(0)` (world `+528 = 0`), hides stage object `FUN_08A500D0(0)`; controller then ends (`+0x278 = 0`) at `0x08A3F448` with burst id `0x2136`, burster record byte 6 = 0x13, skipping the `FUN_08892F08(S, -1)` reset normal bursts do. [L]
