# Battle engine notes (Dissidia 012, recompiled)

Reverse-engineering notes for the battle engine, focused on Quick Battle, Group Battle (party / Communications) and the
multiplayer modes. Started 9 Dec 2026. Addresses are PSP virtual addresses (EBOOT `0x0880xxxx-0x089Cxxxx`, battle
overlay `0x089DD4C0+`). There is no Ghidra database in this repo: the only code source is the generated MIPS->C++ in the
work folder (`<work>/output/generated/batch_*.cpp`), so the tools below make it readable.

| File | Content |
|---|---|
| [scene.md](scene.md) | The battle scene object `bs` (Ghidra-verified): life cycle, phases, callbacks, field table |
| [tasks.md](tasks.md) | The named per-frame task table with priorities (the engine's own debug names) |
| [referee.md](referee.md) | The judge object: per-side modules, round end, winner / win type |
| [flow.md](flow.md) | Boot of a battle: menu block -> battle state `bs` -> loading -> setup -> per-frame update; mode ids; the task scheduler |
| [multiplayer.md](multiplayer.md) | How the online / ad-hoc modes plug into the same flow (map to the existing docs) |
| [actor.md](actor.md), [fighter-update.md](fighter-update.md), [damage-model.md](damage-model.md) | The fighter side (written by the second analyst): 0x12D0 actor, per-frame update, bravery / HP / break / EX |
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
