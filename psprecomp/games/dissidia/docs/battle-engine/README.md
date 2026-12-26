# Battle engine notes (Dissidia 012, recompiled)

Reverse-engineering notes for the battle engine, focused on Quick Battle, Group Battle (party / Communications) and the
multiplayer modes. Started 9 Dec 2026. Addresses are PSP virtual addresses (EBOOT `0x0880xxxx-0x089Cxxxx`, battle
overlay `0x089DD4C0+`). There is no Ghidra database in this repo: the only code source is the generated MIPS->C++ in the
work folder (`<work>/output/generated/batch_*.cpp`), so the tools below make it readable.

| File | Content |
|---|---|
| [scene.md](scene.md) | The battle scene object `bs` (Ghidra-verified): life cycle, phases, callbacks, field table |
| [tasks.md](tasks.md) | The named per-frame task table with priorities (the engine's own debug names) |
| [sequence.md](sequence.md) | The match sequencer `DAT_089D8508`: party lists, rounds, how each fight's records are filled (Party / Group Battle) |
| [referee.md](referee.md) | The judge object: per-side modules, round end, winner / win type |
| [modes.md](modes.md) | Battle mode ids 0..14, sub-modes 0..3: who sets them, load steps, per-mode behaviour, scene-kind indirection, rule table |
| [flow.md](flow.md) | Boot of a battle: menu block -> battle state `bs` -> loading -> setup -> per-frame update; mode ids; the task scheduler |
| [multiplayer.md](multiplayer.md) | How the online / ad-hoc modes plug into the same flow (map to the existing docs) |
| [actor.md](actor.md), [fighter-update.md](fighter-update.md), [damage-model.md](damage-model.md) | The fighter side (written by the second analyst): 0x12D0 actor, per-frame update, bravery / HP / break / EX |
| [states.md](states.md) | Fighter action-state table (ids, vtable slots, flags) |
| [ai.md](ai.md) | CPU brain: command set, play style, level/strength; **section 6 incomplete** (agent stopped) |
| [camera-hud.md](camera-hud.md) | Camera controller (actor+0x5AC), lock-on as camera mode 1, HUD managers |
| [ex-assist.md](ex-assist.md) | Assists, summons / bullets, EX Mode / Burst / Revenge, command mapping, wall rush / chase |
| [stage-objects.md](stage-objects.md) | Stage parts: file formats, breaking and regrowing, links between parts, Omega stage switches |
| [intro-camera.md](intro-camera.md) | The intro's per-character camera rigs and the stage's intro script |
| [finish.md](finish.md) | The victory / defeat scene: place, pose, camera, music |
| [runtime-findings.md](runtime-findings.md) | Retail facts collected from the runtime hooks' comments: heaps, file / sound loading, package index, frame timer + effect steps, net object, menu widgets, Labyrinth |
| [runtime-findings-assets.md](runtime-findings-assets.md) | Retail facts moved from the runtime docs and roster.cpp comments (charId tables, grid, VS screen, timeline events, frame step, audio, netplay, formats) |
| [symbols-flow.tsv](symbols-flow.tsv), [symbols-fighter.tsv](symbols-fighter.tsv) | Proposed names: `address<TAB>name<TAB>meaning` |

Confidence tags used everywhere: **[C]** confirmed from the code read, **[L]** from an earlier log / doc of this repo, **[G]** guess.

## Ghidra
A full decompile (15,146 functions) is in `~/dissidia/ghidra_out`; `tools/gh.py ADDR` prints a function, `gh.py -g REGEX` searches (tools/ghidra/README.md regenerates it). Prefer it to `fn_view.py`.

## Tools (psprecomp/games/dissidia/tools)
- `fn_view.py 0xADDR [...] [--calls]`: compact pseudo-C of a generated function (registers by name, `w[reg+off]` loads / stores,
  `call FUN_x(a0..a3)`; labels only where branched to). Reads `~/dissidia/work_tsgen6/output/generated` (or `$DISSIDIA_GEN`).
  MIPS delay-slot effects are kept as the generator emits them, so a store after a branch line belongs to the branch.
- `callgraph.py build|callers A|callees A|tree A [depth]`: static direct-call graph (cache `/tmp/dissidia_cg.json`; build once).
  Indirect calls (vtables, jump tables, task function pointers) are not in it: read those from data with `rd.py`.
- `rd.py ADDR [N] [w|h|b|p|s]`: static data from the decrypted EBOOT ELF (tables, strings). Overlay data is not in that ELF.

## Method
1. Start from the names the runtime hooks already carry (`runtime/framerate.cpp` constants, `tagteam.cpp` comments).
2. `callgraph.py` for who calls what, `fn_view.py` to read; state machines are usually `switch` via jump table at a `0x089Dxxxx` base: read it with `rd.py`.
3. Prefer a [C] statement with the address over a long guess; list open questions at the end of each doc.

## Status (9 Dec 2026)
Done: scene / phases / tasks / referee / sequencer, multiplayer layer, actor, update order, damage model, states, camera + HUD, AI (partial), EX / assist / summons.
**Not done:** EX Burst mini-game types 3-6, 8, 11-15, 17-19 in detail (types 0-2, 7, 9, 10, 16 read), assist.bin sub-record `+5/+6` readers, menu source of CPU level/strength, EX spec block `*(0x08B4AFA8)` (runtime data), numeric mode id <-> menu entry mapping (menus call in through function pointers; needs a runtime log of `bs+0x4C`), judge classes and rule flags, Group Battle sequencer details (type 5+ members, event records; main flow is in sequence.md), multiplayer lobby / room code (`0x0891xxxx`), runtime-only tables (crit spec block at `*(0x08B4AF14)`, global parameter table, effect ids).

Note: ex-assist.md corrects `runtime/tagteam.cpp` comments: the assist call buttons are L+Circle (kind 1) and L+Square (kind 2); R+Circle is the summon request / EX-chance answer.

## Runtime data
See [runtime-data.md](runtime-data.md): confirmed mode ids (4 = Quick Battle, 5 = online Group Battle, 1/sub 3 = world-map event battle), crit/EX spec blocks, rule scalers, assist.bin summary (full table in ex-assist.md 1.1), seco CPU-style data in ai.md section 6.
Open: judge classes, Rules-menu flag mapping, lobby screens, modes 0/2/3/6-14, EX Burst mini-games (detail for 11 types), ai.md sections 3-5 unwritten.

## Menu overlay and lobby docs
| Doc | Content |
|---|---|
| [menu-quickbattle.md](menu-quickbattle.md) | Quick Battle menu app: state table, option cursors, Judgement / Stage flow, Enter Battle, CPU Select |
| [menu-comm.md](menu-comm.md) | Communications menu: LBY room app, MULTI_LOBBY, battle start |
| [menu-multilobby.md](menu-multilobby.md) | MULTI_LOBBY (Group Battle room app): screens, net state machine, room-view message types, start / return paths |
| [menu-other.md](menu-other.md) | Story, Labyrinth, Arcade, Colosseum, Original Quest, Party Battle, pause and result screens |
| [menu-sheets.md](menu-sheets.md) | Which sheets each menu draws (background, panel, text, cursor), logged live |
| [lobby.md](lobby.md) | Lobby net layer, room and player blocks, 0xDBDC setup block |
| [truncated-functions.md](truncated-functions.md) | Functions the decompiler truncated, read from MIPS |
| [runtime-data.md](runtime-data.md) | Values read from a live fight |

The menu overlay shares the battle overlay's address range. Its decompile is in `~/dissidia/ghidra_out_menu` (read with `DISSIDIA_GHIDRA_OUT=~/dissidia/ghidra_out_menu tools/gh.py`).
