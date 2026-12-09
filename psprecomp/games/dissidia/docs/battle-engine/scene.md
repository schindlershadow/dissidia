# The battle scene object `bs` (Ghidra-verified)

`bs = *(0x089D6A10)`. It is a **scene task**: `FUN_08889694` registers it with `FUN_0886503C(bs+4, run, finish, destroy)` where
`run = FUN_08889098` (-> `FUN_0888C4C8(bs)`, the loader that also builds the whole battle), `finish = FUN_088890B8` (-> `FUN_0888DFA4(bs)`, tear down every battle singleton, then jump to the next phase callback) and
`destroy = FUN_088890D8` (-> `FUN_08888F90`, frees the `bs+0` heap). [C]

## Life cycle
1. A menu / lobby calls **`bs_set_mode(bs, mode, humanSlot, subMode, flag)` = `FUN_0888964C`**: stores `+0x4C`, `+0x54` (human slot, -1 -> 0), `+0x740`, then `FUN_08889694` which sets `+0x58 = +0x5C = 1`, resets counters (`+0x60` time, `+0x64` retry count: +1 on a retry, `+0x68 = flag` (1 = retry / re-enter), `+0x73C`, `+0x7B8/7BC` = 1) and `+0x50 = 2` (load phase). Mode 9 (replay-like, set by `FUN_08889BAC`) takes a different branch and may skip the fight setup if the record's flag bit 2 is set.
2. `FUN_08889808(bs)` starts the task; first it lets the network layer finish (`FUN_088876B0`) and asks the result object (`DAT_089D8508`, `FUN_0891BA84`) whether the previous result may be skipped.
3. **`FUN_0888C4C8`** (run) allocates the work heap (`bs+0`, 0x2800 bytes), loads the common asset sets, runs the per-mode load step (jump table in flow.md), copies the stage / look ids from the battle block (`0x09AFB8A0 + side*0x1060 + 0xF3A / 0xF3E`), preloads and unloads fighter model entries that changed since the previous fight (`FUN_088444D4 / DE0 / C14 / F50`), builds the object manager, registers every battle task (tasks.md), creates the HUD managers (`FUN_08B20BC8` for mode 5, `FUN_08B1D99C` for every other mode: two-sided versus HUD vs the single one), the stage managers (`FUN_08B04D4C`, `FUN_088CD624`, `FUN_088CCA0C`, `FUN_088DE400` / `FUN_088D6E24` per side, `FUN_088CE430`), then `FUN_0888BA0C` builds the fighters. The coroutine resumes at several labels because loads are asynchronous.
4. During the fight the scene is driven by the **tasks**, not by `bs`: `FIELD__MainTask` -> `FUN_088886F8(bs)`. The judge (`DAT_089D69F8`, referee.md) decides the end; **`FUN_0888C048(bs)`** is the **end-of-fight handler** (called once the judge reports "decided"): computes `retry / continue` for the result screen, calls `FUN_0888B21C(bs)` (stops the fight's modules, clears the actors' "in battle" bit +0x188&8) and `FUN_08B09D88(rules, winnerIdx, ...)` (the result), sets `bs+0x48 = 4`, `bs+0x50` to the next phase.
5. **`FUN_08889CDC(bs)`** is the **phase dispatcher**: by `bs+0x50` (0 = none, 1 = pre, 2 / 3 / 4 = post fight / result, >=5 = leave) it calls the callback registered with `FUN_08889ED4(slot, fn, playBgmFlag)`: `bs+0x744/0x748/0x74C` (slot 0, 1, 2). The online lobby registers `FUN_08917BF4 / 08917C34 / 08917C70` this way (`FUN_08917830`: mode 1, sub-mode 3).
6. `FUN_0888DFA4` (finish): runs the end-of-battle cleanup of every singleton (`FUN_08A620B0`, `FUN_08B533E4`, `FUN_08A3E8E0`, ... about 70 calls: HUD, camera, effects, assist, EX revenge, sound), frees tasks `bs+0x808/0x80C`, then `FUN_08889CDC`.

## bs fields (verified in the decompile) 
| Offset | Meaning |
|---|---|
| `+0x00` | work heap (0x2800) |
| `+0x04` | the scene task (run / finish / destroy) + the copy of the battle block (`FUN_088FB1A4`) |
| `+0x2C/+0x30` | scene state words (0x10 = paused-ish, 0x40 = ...; `FUN_08889944` sets them, mode 5 pause logic in `FUN_08889138`) |
| `+0x38 / +0x3C` | fighter actors slot 0 / 1; `+0x40 / +0x44` the two assist actors (`FUN_08888354` builds them: `FUN_08A61C3C(actor, ..., side+2)`, `+0x1108` links partner <-> assist) |
| `+0x48` | fight phase: 2/3/4 = pad sync active (`FUN_0888948C`), 5/7/8 mode-5 specials, 4 = result shown |
| `+0x4C` | mode id (see flow.md) |
| `+0x50` | scene phase (above) |
| `+0x54` | human slot |
| `+0x60` | float, battle time (frame step added by `FUN_0888C048`'s running branch) |
| `+0x64` | retry counter |
| `+0x68` | "re-entered" flag: skips the first-time intro / setup |
| `+0x740` | sub-mode 0..3 (`FUN_08888FBC` branches 0/1/3/2 to `FUN_088FEB60 / FEAEC / FEC30 / FEA84`: four **end-of-battle result screen kinds**); in `FUN_0888C048` 1 and 3 mean "winner is side 1 -> not retry", 2 = result decided by flags `+0x388/+0x38C` |
| `+0x744..0x74C` | phase callbacks; `+0x750..0x752` their play-BGM flags |
| `+0x7A4` | the result-screen object (`FUN_089DDC54 / DC10 / DC98 / D954` forward UI events to it) |
| `+0x7C0..0x7C4` | per-side pad-kind bytes (previous / current), `+0x7C4` pad-change flag |
| `+0x7C8` | stage / field description object (flag word `+0xBDE8`: bit 1 = replay-like, bit 2 = skip rules) |
| `+0x7D0..0x7E0` | requested / current / previous model-entry ids, two sides (preload diff in the loader) |
| `+0x7F0` | assist id (side), `+0x7D8` fighter setup ids |
| `+0x800` | stage object id |
| `+0x808 / +0x80C` | helper tasks freed at finish |
