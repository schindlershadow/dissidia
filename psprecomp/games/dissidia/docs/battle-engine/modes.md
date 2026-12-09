# Battle modes: `bs+0x4C` (0..14) and sub-mode `bs+0x740` (0..3)

Written 9 Dec 2026. Tags: **[C]** confirmed from code read (generated MIPS of the EBOOT, `overlays/menu/generated`, `overlays/battle/generated`, Ghidra export),
**[G]** guess (menu names come from where the caller sits in the menu overlay and from resource names, never from a runtime log).
Runtime-confirmed ids (runtime-data.md): 4 = Quick Battle, 5 = online Group Battle, 1 + sub 3 = Online Lobby (code only).

## 1. Where the mode is set

`FUN_0888964C(bs, mode, humanSlot, subMode, retryFlag)` = `bs_set_mode` (scene.md). Its only static callers are:
* EBOOT: `0888B804` (re-enter, keeps mode / slot / sub), `08917830` (mode 1, slot 0, sub 3), `0891C55C` (keeps the mode, slot 0). [C]
* **menu overlay (ovl_menu, not in the Ghidra export; read with `fn_view.py --gen ~/dissidia/work_tsgen6/overlays/menu/generated`)**: 14 call sites, table in section 2. [C]
  The README says "menus call in through function pointers": they do not, they call directly; the callers are only missing from the EBOOT call graph because the menu overlay shares the address window `0x089DD4C0..` with the battle overlay.
* `FUN_08889BAC(bs, record, flag)` is the **mode 9 setter that does not go through `bs_set_mode`**: it loads a replay record into the stage object (`FUN_088C96E8`), optionally sets the stage-object flag `+0xBDE8 |= 2` and stores `bs+0x4C = 9` directly. Callers: menu `08A40C98`, `08A499A0` (both also call `bs_set_mode(9, 0, 0)` first). [C]

### The scene-kind indirection (Quick Battle app, Communications lobby)
Menu code does not pass a mode to the Quick Battle app; it asks the scene launcher **`FUN_08A97E34(app=*0x08AA3F44, kind, a2, a3, flag)`** (menu overlay) to run the "Quick Battle app" in a given *scene kind*.
It stores `kind -> 0x09B6EFB0 (+0)`, `a2 -> +460 (only if >= 0; slot / role)`, `a3 -> +464`, clears `+756 bit 0`, `flag -> byte +1184`. [C]
When that app finishes it calls its finaliser **`FUN_08A9D72C`**, which calls `bs_set_mode` with `mode = table[kind]`, table `0x08AA3F30` (menu overlay data, 5 words) = **{4, 4, 8, 5, 5}** [C]:

| scene kind | requested by | mode | meaning |
|---|---|---|---|
| 0 | start menu entries 2 and 3 (`FUN_089E0CEC`: `E34(app,0,0,0,0)` = Quick Battle 1v1, `E34(app,0,1,0,0)` = Quick Battle (Party); `+460` = 0 / 1 = "party" flag handed to `FUN_08AA2628`) | **4** | Quick Battle [C] (runtime: 4) |
| 1 | nobody (no caller passes 1) | 4 | unused [C] |
| 2 | `FUN_08A97EFC` (called by `FUN_08A20F90`, the Communications lobby "start battle" with lobby flag `+3456 & 2`, variant word 8) and `FUN_08A97FA4` (mode 8 -> kind 2) | **8** | Communications 1-vs-1 versus [G] |
| 3 | `FUN_08A9CC78 / CD44 / CE10` (`+460` = 0 / 1 / 2, called by `FUN_08A20F90` with lobby flag `+0x...&0x20`, variant word 5) and `FUN_08A97FA4` (mode 5 -> kind 3) | **5** | online / ad-hoc Group Battle [C] (runtime: 5) |
| 4 | nobody | 5 | unused [C] |

`FUN_08A9D72C` details [C]: if the app flag `(app+340)->[0x10000-32332] & 1` (online) it calls `FUN_08AB74FC(slot)` which does `bs_set_mode(5, slot, 0)` + `FUN_08889808` (so Group Battle ignores the table); otherwise `bs_set_mode(table[kind], s6 = 0, sub 0)`.
Afterwards, per kind: kind 3 with `+460 == 2` -> `FUN_08A6CF2C(app)`; kind 2 or 3 -> `FUN_08A1B278(commApp, 7, 0)` (back to the Communications app); else `FUN_089E0BDC(startMenu, 0)` (start menu).
**After** a battle the EBOOT's default phase callbacks `FUN_0888A5B0 / 0888AB28 / 0888E898` call `FUN_08A97FA4(app, mode, slot, sub, flag)`, which re-enters the Quick Battle app with kind `3` for mode 5, kind `2` for mode 8, kind `0` for any other mode. [C]

Start menu: the 19-entry jump table at `0x089E7360` (index = `*(0x09B6D830+8)`, dispatcher `FUN_089E0CEC`) launches: 0 = `FUN_089DE910` (title / prologus app), 1 = Story app (`FUN_08A88EDC(app,0,-1)`), 2 / 3 = Quick Battle (kind 0), 4 = `FUN_089E7DF0` (the "arcade" app), 5 and 17 = `FUN_08A86A2C(app, 1 / 0)` (character-select family), 6 / 8 / 9 / 10 = `FUN_08A1B278(commApp, 0 / 2 / 4 / 5)` (Communications), 7 = `FUN_08A6CF2C`, 11 = `FUN_08A42C84`, 12 = `FUN_08A4AC64` (the two replay entry points, see mode 9), 13 = `FUN_08ABC158` (option / calendar app), 14 / 16 / 18 / 15 empty. [C for the table, G for which label is which]

## 2. Mode table (`bs+0x4C`)

"Rule kind" = `DAT_09AFDE50 byte0` written by the per-mode load step (section 4; consumed by the referee, referee.md). "Result" = the `retry / lose` flag computed in `FUN_0888C048` and the result-phase behaviour (scene.md).

| Mode | Name | Conf. | Load step (jump `0x089CA540`) | Who sets it | Quirks |
|---|---|---|---|---|---|
| 0 | **none / default (never started)** | [G] | `FUN_088F96C0` | nobody: no call site passes 0; `bs` starts zeroed | Shares step with 4 / 6 / 13 / 14; `FUN_0888BA0C` skips the per-side AI preset block for 0 and 13 (`0x0888BA0C` `(mode != 0 && mode != 0xD)` test) [C]. Result flag = "true" class (default branch). Probably a cut / debug mode. |
| 1 | **Online Lobby battle** (sub 3 only seen) | [C] ids, [G] name | `FUN_088F94A4` | EBOOT `08917830` (slot 0, sub 3, sets phase callbacks `08917BF4 / 08917C34 / 08917C70`); `0891C55C` re-enters keeping mode | Rule kind 0. With sub 3 the result is "retry flag = lost" (`!humanWon`). Runtime id note in runtime-data.md. HUD: single-side (`FUN_08B1D99C`), pause menu items for sub 3 (`FUN_08B0C5F4`): 1 / 0x2B / 4 with text 0x50 / 0x52 / 0x53. |
| 2 | **Labyrinth (dungeon) battle**, sub 1 | [C] sub 1 call sites + result assets, [G] name | `FUN_088F94A4` | menu `08B3D42C`, `08B40FBC`, `08B41330`: `bs_set_mode(2, 0, 1)` (three battle kinds in the dungeon app; the app's rodata is `menu_pk_dungeon_*`, `dungeon/floor/*.dgn`, `dungeon/piece/*`) | Rule kind 0 with flags byte3 = 0xFF (0 if the Prologus flag `DAT_089D5F20 == 1`). Step also moves `DAT_09AFD838` by {0, -2, +2}`[DAT_09AFD967]` clamped 0..10 (a per-battle level / danger meter, [G]). Result: lost = retry (sub 1). Result screen assets `dungeon/dungeon_entry_due...` + `obj/R_SYM100.gmo` (sub 1). |
| 3 | **Story battle** (scenario / Destiny Odyssey) | [G] (caller is in the story app region `0x08A8...-0x08A9...`, rodata `menu_pk_upper_story_mode_*`) | `FUN_088F94A4` | menu `08A96940` (called from `08A89AD8`): `bs_set_mode(3, 0, 0)`, then registers phase callbacks with `FUN_08889ED4(2, 08A9xxxx, 1)` and uses the result object `FUN_0891ACF0 / 0891B8C0 / 0891B96C` (sequencer, sequence.md) | Same step as modes 1 / 2 (rule kind 0, Prologus flag clears byte3). "Must win": result flag = `!humanWon` (retry offered on loss, `FUN_0888C048`). Pause menu `FUN_08B0C5F4`: items 1 / 0x2B / 0x32 (text 0x50, 10, 0x56); pause choice 0x32 (give up) maps to `0x33` in `FUN_08B0AA58`. |
| 4 | **Quick Battle** (1v1 and Party / Tournament) | [C] (runtime) | `FUN_088F96C0` | Quick Battle app finaliser `FUN_08A9D72C` via kind 0 / 1 (table above) | Rule kind 2, byte3 = 0xFF, applies the rule-table stripping (`FUN_088FB5D0`, section 5), per-side AI preset block built. Result flag true / sequencer-dependent. Default pause menu (sub 0): items 9 / 0xC (text 2 / 3) or 0x2B / 9 when a match sequencer is active (`*DAT_089D8508 == 1`). Party battles are the same mode, the party list lives in the sequencer (sequence.md). |
| 5 | **Online / ad-hoc Group Battle** | [C] (runtime) | `FUN_088F9850(bs+0x54, DAT_089D8140+0x1C & 1)` | menu `08AB74FC` (`bs_set_mode(5, slot, 0)`, called from `FUN_08A9D72C` when the app is online) and via kind 3 (table) | Rule kind 3, or **6 if `(*(DAT_089D8140+0x1C) & 1)`** (byte3 = 0 then, 0xFF otherwise): the two judge / rule variants of group battle [C]. `FUN_0888BA0C` builds side 0 / side 1 from setup records 0 / 1 (slot-dependent via `bs+0x54`). HUD `FUN_08B20BC8` (all other modes use `FUN_08B1D99C`). Special pause / result code in `FUN_08889138`, `FUN_08B07324`, `FUN_08B09014`, `FUN_08B09D88` (`DAT_089D8364`), `FUN_0891C7E8`; result flag false. Pause menu: items 0xC / 0xD only (text 0x1C / 0x20). Teardown `FUN_08906F6C` + `FUN_0890E948` (net session). |
| 6 | **unreachable (network "client" variant of 5?)** | [G] | `FUN_088F96C0` | nobody (no call site, table or tail value produces it) | `FUN_0888BA0C` mode 6 = mode 5 with the **two sides swapped** (side 0 is built from record 1, `FUN_088729A0(1)`, and the per-side AI-preset block runs for side 0 too) [C]. Probably the legacy client-side counterpart of 5. |
| 7 | **Quest / condition battle** (bonus objectives), sub 2 | [C] step + kind, [G] name | `FUN_088F95C0` | menu `089EEDD0` (inside `FUN_089EF1A8`): `bs_set_mode(7, 0, 2)` in the arcade-ish menu block `0x089E7xxx..0x089FAxxx`; ends with `FUN_08A86A2C(..,3)` / `FUN_089FA658` | Rule kind **1**, byte3 = 0xFF, **no rule stripping** (the step clears the loadout override lists `DAT_09B69B10` and never calls `FUN_088FB5D0` / `FUN_088F9054`). Only kind 1 triggers `FUN_08887CBC`: after a decided fight it evaluates up to `DAT_09AFE058` objective records (`DAT_09AFE030`, types 0..8) against the result and posts them to the result screen (`FUN_0888ACE4` -> `FUN_089DDD74`). Never shows the result menu (`FUN_08888AC0`). Pause: `FUN_08B094D8` case 7 -> 6 for modes 7 / 8. |
| 8 | **Communications 1v1 (lobby duel)** | [G] | `FUN_088F9788` | via kind 2 (`FUN_08A97EFC`, from the Communications lobby start) | Rule kind **4**, byte3 = 0xFF. Pause menu `FUN_08B0C5F4` uses item 9 with text 6 (instead of 2) only for mode 8; `FUN_08B094D8` case 7 -> 6. After the battle `FUN_08A97FA4` returns to scene kind 2. Judge A kind 4 is the special loss check (referee.md). |
| 9 | **Replay playback** | [C] | `FUN_088F98E0` | `FUN_08889BAC` (menu `08A40C98` and `08A499A0`) | Pads come from the replay (`FUN_0888948C`: `FUN_088CA9A8(stage, pads)` instead of `FUN_088CA680`), `bs+0x68`-style skip of setup if stage flag `+0xBDE8 & 2` and `bs+0x68 != 0` (`FUN_08889694`), `bs+0x54` humanSlot read from the record (`+0xBDB4`, loader), the step only re-resolves the model entry ids from the record (`FUN_088FB934`) instead of building rules. Pause menu replaces the fight items with 0x1D / 0x1E / 0x1F (text 0x43 / 0x44 / 0x45; 0x1E has callbacks `FUN_0888AD50 / 0888B014`). Many HUD / result functions skip mode 9. Result flag: true. |
| 10 | **Event / mission battle with campaign state** (Arcade or Story event battles) | [C] state object, [G] name | `FUN_088F9974(*(DAT_089D8140+0x18), *(DAT_089D8140+0x14))` | menu `089E7BD0` (first plays `talkevent/rt_free/r_strt_op.evex`), `089E8B58` (both slot 0), `08A874FC` (slot -1 -> 0, in the character-select app region) | Rule kind **5**, byte2 = 0, byte3 = 0xF9 unless `DAT_09AFE024 & 0x40`; `DAT_09AFE028 / DAT_09AFE026` = the event's time limit / counter (rule kind 5 with `DAT_09AFE024 & 1` starts the countdown `FUN_0888A1D4(DAT_09AFE028)`). `DAT_089D8140` is the **campaign / event state object** (event record via `FUN_08900D68`; flag tests `FUN_08900E60` = bit 1, `FUN_08900ED8` = bit 0x10, `FUN_08900E9C`); the result phase adds the fight time to `+0x18` and burns a life (`+0x14 -= 1`) on retry. Result flag `!humanWon` (retry on loss). Pause: dialog id 0x3D for modes 10 / 12, many items by event flags (`FUN_08B0C5F4`). Judge B kind 10 (bit-mask objectives). |
| 11 | **Party battle (Quest / story party)** | [G] | `FUN_088F9B40` (= mode 12 step, then rule kind **8**) | menu `08B53DD8` (`bs_set_mode(11, 0, 0)`, app has `party_battle-pbtl.bin`, `prologus_party_battle-pbtl.bin`, `not_resident_lot_reward_quest.bin`, result `menu_pk_party_battle_result_*`) | byte3 = 0, no module flags; result flag false; ends with `FUN_088C5C94` / `FUN_089E0BDC`. No pause-menu extras in `FUN_08B07974` (modes 9 / 11 / 12 draw no extra HUD). |
| 12 | **Colosseum / Original Quest duel**, sub 2 | [C] sub 2 + step, [G] name | `FUN_088F9A7C` | menu `08A505C0` (`bs_set_mode(12, 0, 2)`, region `menu_pk_original_quest_*`) | Rule kind **7**, byte3 = 0. Result flag `!humanWon` for mode 12 in any sub-mode. Never shows the result menu. Pause: items 1 / 0x38 / 0x34 (text 0xB / 0x5B / 0x57); choice `0x34` -> `0x35` (`FUN_08B0AA58`), dialog 0x3D. |
| 13 | **unreachable** | [G] | `FUN_088F96C0` | nobody | Skips the per-side AI preset block like mode 0 (`FUN_0888BA0C`). |
| 14 | **unreachable** | [G] | `FUN_088F96C0` | nobody | Only appears in the load jump table. |

Evidence for "unreachable": every static `bs_set_mode` call passes a constant (1, 2, 3, 5, 7, 9, 10, 11, 12) or `table[kind]` with the table {4, 4, 8, 5, 5}; no other module stores `bs+0x4C`. The tag-team / rollback runtime code might set others (not checked).

## 3. Sub-mode (`bs+0x740`)

The sub-mode only selects the **kind of end-of-battle assets** and the retry / result rules. It is *not* the same axis as the mode.

| Sub | Result screen asset set (`FUN_08888FBC`) | Conf. | Who | Meaning |
|---|---|---|---|---|
| 0 | `general_archive/field_menu.bin` (`FUN_088FEB60`) | [C] | default (Quick Battle, arcade-ish, replay ...) | general |
| 1 | `dungeon/dungeon_entry_due...` + `obj/R_SYM100.gmo` (`FUN_088FEAEC`) | [C] | mode 2 (Labyrinth) | **dungeon** |
| 2 | `colosseum.bin` (`FUN_088FEA84`) | [C] | modes 7 and 12 | **Duel Colosseum** result |
| 3 | `sound/snd_menu.scd` (`FUN_088FEC30`) | [C] assets, [G] meaning | mode 1 (EBOOT lobby) | **online lobby** menu sound set |

Behaviour in `FUN_0888C048` (result flag `bVar6` passed to `FUN_08B09D88`, and next scene phase `bs+0x50`) [C]:
* `bVar6 = !humanWon` for **mode 12, sub 1, sub 3, mode 10, mode 3**; `false` for sub 2 (when mode != 12), mode 5, mode 11; `true` for the rest (modes 0, 2, 4, 6, 7, 8, 9, 13, 14, sub 0) except that when the match sequencer (`*DAT_089D8508 == 1`) is active and the human lost, the flag follows `FUN_0891BDFC` (next-fight-exists).
* Offline next-phase (`bs+0x50`): sub 1 -> `1` if the human lost or the fight was interrupted else 0; sub 2 and sub 3 -> `1` when the fighter flags `+0x388 & DAT_089CA0B0` or `+0x38C & DAT_089CA0B4` are set (a "defeated by script / forfeit" bit pair), else 0; other subs -> 2. With the net layer (`DAT_089D6A00+0x18 == 1`) sub 1 / 2 pick 0 / 1 differently (host side keeps `bs+0x50 = 2`, with `+0x19 = 1` marks "result seen").
* Pause: `FUN_08B1DFB8` selects the confirm-dialog text id: sub 1 -> 3, sub 2 (not mode 12) -> 0x39, modes 10 / 12 -> 0x3D, else 3.

## 4. Per-mode load steps (what `DAT_09AFDE50` and friends get)

`DAT_09AFDE50` = the battle **rule header word**: byte0 = rule kind, byte1 (0x09AFDE51) read by `FUN_08B0D5B4` (camera / HUD), byte2 = `FUN_088900B0` argument (rule sub-kind, selects a table row at `auStack + b2*4 + 0x86` in the HUD code), byte3 = optional-module flags. All steps also reset `DAT_09AFE024 / E026 / E028 / E02C / E02E` (event flags, counter, time) and call `FUN_088FB3C0` (begin asset load), `FUN_088FB434` (open stage) and, except 1/2/3, `FUN_088FB5D0` (apply the rule table to both setup records).

| Modes | Step | byte0 (kind) | byte3 (flags) | Extra |
|---|---|---|---|---|
| 0, 4, 6, 13, 14 | `FUN_088F96C0` | 2 | 0xFF | `FUN_088FAE70(side)` for both sides; `FUN_088F9054` (setup `+0x85C..0x86E` from player-profile bonuses `FUN_088F0AFC / 0C18`) unless `DAT_09AFDE98 & 1` (a rule is active); `FUN_088F90F4` (setup `+0x105C` flag word, 9 bits from the profile flags `DAT_089D726C+0x74` bits 17..23 and two save counters); `FUN_088FB5D0(0,1,1,1,0)` |
| 1, 2, 3 | `FUN_088F94A4` | 0 | 0xFF, **0 if `DAT_089D5F20 == 1`** (the Prologus game flag, also selects `prologus_system.bin`) | like above, plus the 0..10 meter `DAT_09AFD838 += {0,-2,2}[DAT_09AFD967]`; `FUN_088FB5D0(1,1,1,1,0)` |
| 5 | `FUN_088F9850(arg, flag)` | 6 if flag else 3 | 0 if flag else 0xFF | `FUN_088FB434(arg)`; `FUN_088FB5D0(0,1,1,1,1)` |
| 7 | `FUN_088F95C0` | 1 | 0xFF | no `FUN_088FB5D0`: `DAT_09B69B10` loadout override lists = 0xFFFF |
| 8 | `FUN_088F9788` | 4 | 0xFF | like mode 4, `FUN_088FB5D0(0,1,1,1,1)` |
| 9 | `FUN_088F98E0` | (not set; read from the replay record) | | re-resolves per-side model entry ids with `FUN_088FB934` into setup `+0xF3A / +0xF3E`; opens stage |
| 10 | `FUN_088F9974(a, b)` | 5 (byte2 = 0) | 0xF9, or 0 if `DAT_09AFE024 & 0x40` | `DAT_09AFE028 = a` (campaign `+0x18`), `DAT_09AFE026 = b` (`+0x14`); `FUN_088FAE70`; setup `+0xC = 0`, `+6 = 0` per side |
| 12 | `FUN_088F9A7C` | 7 | 0 | like mode 4 but `FUN_088FB5D0(0,1,1,1,1)` |
| 11 | `FUN_088F9B40` | 7 then **8** | 0 | = `FUN_088F9A7C` + `byte0 = 8` |

Byte3 flag bits (consumers in `FUN_0888700C`, referee.md): 0x01 -> random-bonus module, 0x02 -> small per-side module, 0x08 -> the 0xDC "score / item-order" module, 0x10 -> the 0x19C "HP-ratio watcher". The other bits (0x04, 0x20, 0x40, 0x80) are not read by the referee; mode 10's 0xF9 sets bits 0, 3, 4, 5, 6, 7 and clears bits 1 and 2. [C for bits, G for module purpose]

## 5. Rules-menu data (what "Rules" means in the code)

* **Rule table** (`REC_BASE + 9720 = 0x09AFDE98`, the object `+0x44` of the comm / Quick-Battle setup object, cleared by `FUN_088C53A0`): word0 bit 0 = "rule active" (the profile-bonus step `FUN_088F9054` is skipped when it is set), bit 1 = "keep non-restricted entries"; `+4` 128-byte allow-bitset **abilities** (id < 0x400, `FUN_088C53FC`), `+0x84` 128-byte allow-bitset **accessories** (`FUN_088C54BC`), `+0x104` 8-byte allow-bitset **EX skills** (`FUN_088C5534`). A bit set = allowed; the record builder `FUN_088FB5D0(param1, s0, s1, ...)` removes every ability / accessory / EX skill of the side's record whose bit is clear, writes the removed ids into `DAT_09B69B10 + side*0x20` and caps by level. `FUN_0892A424(table, record)` = "is the record legal under the rule" (needs at least one allowed ability, one accessory or EX skill). [C] This is the **Official / Official (Skill) / EX-Assist-BRV Centric** rule set that the runtime notes call "rules"; which Rules-menu index fills which table is not decoded (the table is filled from the rule records `FUN_088C50D4(ruleId)` of `system.bin`, 0x1C bytes each, `FUN_088F4454 / 4518 / 4900`).
* The round record (menu-side) holds `+0 stage, +3 CPU strength, +4 judgement (0 None, 1 Cosmos, 2 Chaos, 3 Double, 4 Random), +5 rules` (tag-team.md / testing.md); how they land in the battle block is the copy `FUN_088FB1A4 / FUN_088F8E14` (block size 0x22E0: setup records at `+0x0` / `+0x1060`, rule header `+0x20C8` -> `0x09AFDE48..`, judge words `+0x2228` -> `0x09AFDFA8..AE`).
* `DAT_09AFDFA8 / AA / AC / AE` (halfword pairs) are the **judge specs**: `(kind, value)` for judge A and judge B, created by `FUN_08886744` (referee.md). A kind of -1 = none.
* Scaler s16 globals at `0x09AFDE6E..0x09AFDE94` (percent, default 100): consumer map in referee.md section "Global rule scalers".
