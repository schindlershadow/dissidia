# Battle flow: from the menu block to the per-frame update

All of this is EBOOT code (resident); the fighter / AI / camera code is in the battle overlay (`0x089DD4C0+`, see actor.md).

## Globals [C]
| Address | What |
|---|---|
| `0x09B00000-18272` = `0x09AFB8A0` | the **battle block**: what the menus fill (per side a 0x1060-byte fighter record + team structs). Copied by `FUN_088FB1A4(bs+4)` ([L] direct_battle.cpp) |
| `*(0x089D6A10)` (`0x089D0000+27152`) | **bs**, the battle state object ("battle scene"). Most accessors in `0x08888FBC-0x0888B804` read it |
| `*(0x089D6A18)` (+27160), `*(0x089D6A08)` (+27144) | other battle-scene singletons read by the setup (not decoded yet) |
| `*(0x089D6A00)` (`+27136`) | the scene / network descriptor: byte `+24` (kind), `+25`, word `+4` (role / count) used by the update to pick the next state |
| `*(0x089D4958)` (`+18776`) | object manager (the task `FUN_08841798` resets it and runs its list through `FUN_088825B4`) |
| `*(0x089D69E0)` | frame timer; `*(0x089D69A8)` the system object that owns the task list (list at `sys+8192`) |

## The task scheduler [C]
The engine is a cooperative **task list**. A task is a node: `+0` function (called with `a0 = task`; 0 = `FUN_088828BC` default),
`+40` flags, `+44` priority, `+52` next, `+68/+72` copy of the mask / value of the pass that runs it.
`FUN_0888245C(list, mask, value)` (task runner) walks `list->head(+4)` and runs every task with `(flags & mask) == value`;
`*(0x089D69B0)` (`+27056`) holds the currently running task. `FUN_08882250` and `FUN_088825B4` also call it (nested lists);
the battle's list is recognised by its object-manager task `FUN_08841798` ([L] framerate.cpp `battle_scene_list`).
Diagnostics: `PSPRECOMP_TASK_DUMP=<n>` prints the list, `PSPRECOMP_TASK_RUNLOG`.
The frame pump `FUN_088EC010` calls, per displayed frame: input (`FUN_08871BD0`-family), `FUN_0890E794` (network manager),
`FUN_088CED34/50`, ... and `FUN_08883F9C` (frame end) [C callee list].

## bs layout seen so far [C unless noted]
| Offset | Meaning |
|---|---|
| `+0` | work heap (0x2800 bytes, `FUN_088820D8`) |
| `+4` | start of the copied battle block (`FUN_088FB1A4` copies two 0x1060-byte side records here: `bs+4`, `bs+4+0x1060`, plus the extras listed in direct_battle.cpp) |
| `+0x2C`, `+0x30` | set to 1 by the loader |
| `+0x38`, `+0x3C` | the two fighter actors (slot 0 / 1), built by `FUN_0888BA0C` |
| `+0x48` | state counter used by the per-frame update (`+72 = 4` after the fight starts, `+80` = result phase: 0..3) |
| `+0x4C` (76) | **battle mode id** 0..14 (jump table below) |
| `+0x54` (84) | slot the human plays (-1 = none -> 0) |
| `+0x60` (96) | float: battle time accumulator (frame dt added each update) |
| `+0x68` (104) | byte: "skip first-load" flag (0 = fresh battle) |
| `+0x7D0..0x7E0` (2000..) | per-side requested / current / previous stage-object ids (pairs, two sides; used by the preload diff in the loader) |
| `+0x7D8` / `+0x7DC` | the two fighters' setup records (char info) |
| `+0x740` (1856) | **sub-mode** 0..3 (compared with 1, 3, 2 in `FUN_0888C048` to choose the result / retry behaviour); meaning of each value not decoded [G: 1 and 3 = online / lobby kinds] |
| `+0x7C8` (1992) | pointer to the stage description (`FUN_088C9938` is called with it) |
| `+0x20C0` / `+0x20E0` (8384...) | the tail written by `FUN_088FB1A4`: per-side halfword pairs, 0x2D / 0x1D copied tables (rules, team structs) |

> **Confirmed at runtime (see runtime-data.md):** mode **4** = Quick Battle (1v1 menu and Party; tag 2v2 via the party app), mode **5** = online Group Battle, mode **1** with sub-mode **3** = world-map event battle (corrected: not the online lobby). Statements elsewhere that guess other numeric ids are superseded by this note.

## Entry points [C]
- `FUN_0888964C(bs, mode, humanSlot, subMode, flag)`: **set battle mode** (`bs+76`, `+84`, `+1856`), then `FUN_08889694`. Callers: `0888B804` (reads them from the scene object `+256`), `08917830` (sets mode **1**, sub-mode **3**; a comm-overlay function, online lobby side [G]), `0891C55C` (keeps the current mode, used by the lobby code).
- `FUN_08889098` (no direct caller, a scene callback): `FUN_0888C4C8(*(0x089D6A10))` = the **battle loader coroutine**.
- `FUN_0888C4C8(bs)`: huge (1747 compact lines). It is a **resumable coroutine** (the generator emits `ctx->entry_point` resume labels at `0888C6BC, 6CC, 6DC, 6EC, 70C, 71C, 72C, 748, 758`): each call runs until a load step has not finished, and the scene calls it again next frame. Sequence: allocate the work heap, load the common resource sets (`FUN_08844890/B58/C14/DE0`), preload the stage objects of both sides (the 2000..2040 pairs), then switch on the mode:

| bs+76 mode | resume point | load-step function | Notes |
|---|---|---|---|
| 0, 4, 6, 13, 14 | `0888C6BC` | `FUN_088F96C0` | |
| 1, 2, 3 | `0888C6DC` | `FUN_088F94A4` | |
| 5 | `0888C6EC` | `FUN_088F9850(bs+84, *(*0x089E0000-32448 + 28) & 1)` | **1v1 fighters**: `FUN_0888BA0C` mode 5 builds side 0 and side 1 |
| 7 | `0888C6CC` | `FUN_088F95C0` | |
| 8 | `0888C70C` | `FUN_088F9788` | |
| 9 | `0888C71C` | `FUN_088F98E0` | also treated specially in `FUN_0888C048` (`bs+84` read from the stage record) |
| 10 | `0888C72C` | `FUN_088F9974` | |
| 11 | `0888C758` | `FUN_088F9B40` -> `FUN_088F9A7C` | |
| 12 | `0888C748` | `FUN_088F9A7C` | the update special-cases mode 12 (0xC) |

  Jump table at `0x089CA540` (`rd.py 0x089CA540 15 p`). All load steps share `FUN_088FB3C0 / FUN_088FB434` (open / poll an asset set) and `FUN_088FAE70 / FUN_088F90F4 / FUN_088F9054 / FUN_088FB5D0`. The numeric mode <-> menu mapping (which id is Quick Battle, Party, Communications...) is **not decoded statically**: it is set by the menu code before `FUN_0888964C`; log `bs+76` with a hook to settle it ([G] 5 and 6 = the plain 1v1 with the two sides swapped, because `FUN_0888BA0C` handles exactly 0, 5, 6, 0xD).
- `FUN_0888BA0C(bs)`: **fighter construction** for the battle (called from the loader after loading). For mode 5: `FUN_08831320(0x12D0)` alloc, `FUN_088729A0(side)`, `FUN_088470B8(setupRecord)`, constructor `FUN_08B39E5C(mem, a, b, side, 0)` for side 0 then side 1; the actors go to `bs+0x38/+0x3C`; foes are cross-linked (`FUN_08836DA4`: `a+0x300 = b`). Mode 6 does the same with the records swapped; 0xD and 0 are further variants. See [../tag-team.md](../tag-team.md) "What the battle looks like today".

## Per-frame update (CORRECTED with the Ghidra decompile, see scene.md / referee.md / tasks.md)
The per-frame work is done by the **named tasks** (tasks.md); `FIELD__MainTask` runs the 9-phase machine on `bs+0x48` (scene.md "Fight phases"); `FUN_0888C048(bs)` is phase 3 (the fight, which also handles the end of the fight). The description below is the register-level reading, kept for the details:
1. asks the network / replay layer (`FUN_08B1DBD0`, `FUN_08B21018`, `*(0x08B1DA...)` objects in the battle overlay) whether a decided fight is in progress;
2. if running: ticks the stage / camera (`FUN_08B0DE14`, `FUN_08886C88`, `FUN_08B158C8`), adds the frame dt to `bs+96`, marks both slot fighters' flag word `+896 |= 2`;
3. on a decided result computes the **result code** (win / lose / draw / retry) from `FUN_08886A58` (winner side) compared with `bs+0x38` / `bs+0x3C` / `bs+60`, with the mode special cases (modes 12, 5, 10, 11, 3, 9) and sub-mode (`+1856` in 0..3);
4. hands over to `FUN_0888B21C` (finish) and `FUN_08B09D88(overlay obj, winner, ...)` (result screen / next round), sets `bs+72 = 4`, `bs+80` (values 0..3 written by the update; meaning [G]: 0 continue, 1 retry, 2 end of match, 3 next round) and calls `FUN_088C9938(stage)`.
The exact rules (what ends a round: KO, time up, Break) live in the overlay's battle rules object; they are only partly mapped: see "Open".

## Quick Battle vs Group Battle
- **Quick Battle (1v1)**: a single `FUN_0888BA0C` build; the menu block holds one record per side (`+0x1060` stride). Party Quick Battle ("Tournament") keeps the same engine: each member is its own fight with the party list in the team structs (`+0x272F`, stride 0x38) [L tag-team.md "Group battle: the real 2nd party members"].
- **Group Battle** (Communications): same fight, but the pad exchange is the network manager (`FUN_0890D664` role 0 per-frame handler, `FUN_0890DF58` role 1 = watcher). The room / lobby machinery is in the `0x0890xxxx-0x0892xxxx` comm overlay area. See [multiplayer.md](multiplayer.md).

## Open
- numeric mode ids <-> menu entries; the meaning of `bs+1856` values; the full set of round-end conditions; the result structure written by `FUN_08B09D88`; the stage / rules object.

## Runtime findings (from tag-team.md)

Retail facts collected from runtime notes. Tags: [L] = from the repo doc named; [C] = checked in the Ghidra decompile.

- Battle controller `FUN_08886C88` -> `FUN_08AFCDAC` -> `FUN_08AFD424` -> `FUN_08AFD170` -> `FUN_08AE1830` -> `FUN_08AE17FC` (burst-module dispatcher; Shantotto code `0x08ADC000-0x08AF1000`) -> `FUN_08AE45B8`. [L]
- Battle heap object = `world+8` (`0x08E4D000` in one run), block chain from object+20 (`+0` next, `+8` size). Blocks are freed with `FUN_0883133C`. FILE staging heap range `0x08E4D030..0x090C2800` (0x275800). Loading screen path `FUN_0888C4C8 -> 08B13B70 -> 08B13EB4 -> FUN_08890938` allocates via `FUN_0885C6CC`. [L: 'Retry / Leave freeze']
- Chase camera start `FUN_08AB6348(ctl 0x09AEEFB0, attacker, opponent, 0)`: ctl `+0` state (0 = none), `+28/+32` the pair. Chase gate real `FUN_08B33580` needs `+0x190` bit 0x10; `FUN_08B35018(foe)`, `FUN_08B333F0(att)`, `FUN_08ABB458(*(0x08ABBDF8), att != FUN_08841FA4(0))`. [L]
- Chase controller `ctl` = `*(0x08AB6738)` = `0x09AEEFB0`: `+0` state 0..8, `+16` camera resource, `+24` timer, `+28` attacker, `+32` opponent. Per-frame state machine `FUN_08AB58A4`. End = `FUN_08AB54E4(ctl)`: stop resource `+16`; if `+0 != 0` run `FUN_08AB564C(ctl)` then `+0 = 0`. `FUN_08AB564C` gives both fighters back their lock blocks (`actor+0x5AC`): `FUN_08B3AF54(lb)` (block `+281`), clears `+900` bit `0x8000`... Cancels on distance/timer and `FUN_08AB518C` (the chaser's script not in 800..816); no check for the OPPONENT being hit by someone else. A chained chase start by a third fighter rewrites `+28/+32` under a running chase. [L: 'Chase', read from generated `overlays/battle/generated/batch_0079.cpp`]
- Fighter's camera lock block release: `mgr+0x6D0 + 4*slot`: `FUN_08B3BCF4 -> FUN_08B3AD98(old, 3)`, `FUN_08B3B934` frees; block created by `FUN_08B3C4C8` (0x310 bytes), which passes the char byte to camera set-up `FUN_08B3FDE0`. [L]
- Side-1 party source written by `FUN_088908F0` through `FUN_088FB1A4 / 088C990C / 0887B944` (party menu flow). Called-in enemy member uses the player's save record (`0x08B99034 / 0x08B9A094`). [L]
- Player name in save: `0x08BCEB40` (UTF-16). Load of the fighter: init record 1912 bytes `FUN_088CB9E8(buf)`, `FUN_088CBA10(buf)`, `FUN_088CBA54(buf, char)`, buf[1] = level byte; `FUN_088BCA50 -> FUN_088BC17C` (costume). File group `LOAD_FILE_GROUP(id, FUN_088908E0(), 0)` via `FUN_0888C4C8`; row `FUN_088470B8(id)` (char = row[6], costume row[7]). [L]
- Heaps: FIELD heap `0x08C15F80` (`FUN_0888204C(0x275800)`, 'FIELD::MEMORY', ~2.5 MB; used 0x2704E0 at the first failure) holds loading staging, every fighter's constructor blocks, the file manager's small records (caller `0x0884212C`, ~500 B each, ~900 blocks), 40 x 11 KB HUD blocks. "FUNCTION" heap `0x099B7E30` (`FUN_0885C40C(block, 0x26E0, "FUNCTION", 4)` from `FUN_088BD8xx` at boot, remade over the same block at each loading screen; alloc caller `0x088BD990`, free `0x088BD9E8`; one group of 8-608 B objects per fighter, 12 allocs, 0.8 KB). [L]
- Info record table `*(0x089D4968)` (0x44-byte records; `info_for_char`). Party Select (menu overlay): `FUN_08A7D500` picks the status text, `FUN_08A7046C(base)` = 1 only when every member has chosen a party and both party lists are filled. Party blob at `[0x089D7F38]` (0x09B18E50), 56284 bytes: header 0x70C (party commands, 5 x 348) then 10 blocks. Side record literal `0x09B00000 - 18272` (set 0 side 0 = `0x09AFB968`; stone byte set `+0xB8`; copied by `FUN_08835468` (from `FUN_08B2EAC0`), `FUN_088FB1A4`, snapshot `FUN_088C990C` = `0x08B99034`, rule block `REC_BASE + 9640..`). [L]
- Popup pool (124-byte slots near `0x08CE6F4C`) started by `FUN_089EB7D0(buf, 2)`; the record list `+1520`, count `+1584` from `FUN_08B15D70` (call ra `08B15E88/08B15F20`), entries pushed by `FUN_08AEDF5C / 08AEDA5C / 08ADDAD8` through `FUN_088BF4CC`; that list carries the ability-activation messages ("EXP to HP activated!") via `FUN_0888ACE4`. Other `FUN_089EB7D0` callers `08ADD828 / 08AEBE38 / 08AECF30`. [L]
- Pause: control made by `FUN_08B1D99C` registering tick `FUN_08B1DAB0`; the pause control never runs in online battles (retail). Start packs as `0x0400` in `FUN_0890CE58`, unpacked by `FUN_0890D090`. [L]
- Floor query: `FUN_0880496C` puts an object on the ground using `FUN_08899300()` (the world). [L]
- Graphics object table: `*(0x089D5F94)+28`, 192 entries x 0x13C bytes (actor `+0x394` points at an entry; `+12` = held/filled flag). `FUN_0886D0D8(name)` claims an entry by model name ('P_SIX100_1P'...); `FUN_0886D2C4(name)` (from `FUN_0884333C`, name 'P_xxx_1P_A') is a SECOND allocator for the assist's model (`0886D2C4 > 0886DFC0 > 08869CA0`) taking the first entry with `+12 == 0`; with four fighters made in one frame the order mixes entries. [L]
- Intro-line caption: `FUN_08B11334` (retail intro event, "play line k") plays the line `FUN_08B0D938(obj)` then the caption: text id is the halfword at `name + 16`; `FUN_08B1209C(sub, textId)` builds (sub = banter ctx `+160`), `FUN_08B122CC(sub, ticks)` arms, `FUN_08B12248(sub)` per-frame state machine (`08B1234C` draw/count, `08B122E4` stop). Line start `FUN_0889F8D4` (from `FUN_08B0D938`) makes the ATRAC stream. Camera smoothing `FUN_08B3B950` is a VFPU lerp (zero-length input vector gives NaN). Sound player release `FUN_089922FC(player)`. Voice record count `FUN_088A3A48(*(actor+912)+212)`; line picker `FUN_08B0D7F4 -> FUN_08B009A0 -> FUN_08B00B2C`. Speaker emitter `actor+3312`, `FUN_0884EA08` from `FUN_08B33F8C`. [L]
- Menu overlay: `FUN_08AA9350` picks the Enter Battle stage preview (row 0-4: the round block's stage; row 5: "?" picture at base+35). VS page per-frame `FUN_08AF324C` (a0 = page object; Cross -> Opponent Info -> battle). Party Select join message `FUN_08A6FC24(owner, 1, rec, 4)`, rec = `(party<<16) | member order` (A 0, B `0x00010001`, C 2). [L]
