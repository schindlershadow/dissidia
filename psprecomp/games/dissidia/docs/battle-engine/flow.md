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
