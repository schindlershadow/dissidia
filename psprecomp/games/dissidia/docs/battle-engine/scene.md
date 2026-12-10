# The battle scene object `bs` (Ghidra-verified)

`bs = *(0x089D6A10)`. It is a **scene task**: `FUN_08889694` registers it with `FUN_0886503C(bs+4, run, finish, destroy)` where
`run = FUN_08889098` (-> `FUN_0888C4C8(bs)`, the loader that also builds the whole battle), `finish = FUN_088890B8` (-> `FUN_0888DFA4(bs)`, tear down every battle singleton, then jump to the next phase callback) and
`destroy = FUN_088890D8` (-> `FUN_08888F90`, frees the `bs+0` heap). [C]

**Runtime address [L]:** in every battle measured (single player, Quick Battle, Group Battle, online lock-step; RP6 / Deck / desktop logs and the headless harness, Nov-Dec 2026) `*(0x089D6A10)` = `bs` = **`0x08B87668`**: the object is the same every battle, so anything kept per battle must key on a battle counter, not on the `bs` pointer (tag-team.md "Batch: v0.1.36", desync 2).

## Life cycle
1. A menu / lobby calls **`bs_set_mode(bs, mode, humanSlot, subMode, flag)` = `FUN_0888964C`**: stores `+0x4C`, `+0x54` (human slot, -1 -> 0), `+0x740`, then `FUN_08889694` which sets `+0x58 = +0x5C = 1`, resets counters (`+0x60` time, `+0x64` retry count: +1 on a retry, `+0x68 = flag` (1 = retry / re-enter), `+0x73C`, `+0x7B8/7BC` = 1) and `+0x50 = 2` (load phase). Mode 9 (replay-like, set by `FUN_08889BAC`) takes a different branch and may skip the fight setup if the record's flag bit 2 is set.
2. `FUN_08889808(bs)` starts the task; first it lets the network layer finish (`FUN_088876B0`) and asks the result object (`DAT_089D8508`, `FUN_0891BA84`) whether the previous result may be skipped.
3. **`FUN_0888C4C8`** (run) allocates the work heap (`bs+0`, 0x2800 bytes), loads the common asset sets, runs the per-mode load step (jump table in flow.md), copies the stage / look ids from the battle block (`0x09AFB8A0 + side*0x1060 + 0xF3A / 0xF3E`), preloads and unloads fighter model entries that changed since the previous fight (`FUN_088444D4 / DE0 / C14 / F50`), builds the object manager, registers every battle task (tasks.md), creates the HUD managers (`FUN_08B20BC8` for mode 5, `FUN_08B1D99C` for every other mode: two-sided versus HUD vs the single one), the stage managers (`FUN_08B04D4C`, `FUN_088CD624`, `FUN_088CCA0C`, `FUN_088DE400` / `FUN_088D6E24` per side, `FUN_088CE430`), then `FUN_0888BA0C` builds the fighters. The coroutine resumes at several labels because loads are asynchronous.
4. During the fight the scene is driven by the **tasks**: `FIELD__MainTask` -> `FUN_088886F8(bs)` = a **phase state machine on `bs+0x48`** (table of 9 member-function pointers at `0x089D6A48`, see "Fight phases"). Phase 3 (`FUN_0888C048`) is the fight itself: every frame it ticks the stage / camera and adds the frame step to `bs+0x60`, and returns early until the judge (`DAT_089D69F8`, referee.md) reports "decided"; then it computes `retry / continue`, calls `FUN_0888B21C(bs)` (stops the fight's modules, clears the actors' "in battle" bit `+0x188&8`) and `FUN_08B09D88(rules, winnerIdx, ...)` (the result), sets `bs+0x48 = 4` and `bs+0x50` to the next scene phase.
5. **`FUN_08889CDC(bs)`** is the **phase dispatcher**: by `bs+0x50` (0 = none, 1 = pre, 2 / 3 / 4 = post fight / result, >=5 = leave) it calls the callback registered with `FUN_08889ED4(slot, fn, playBgmFlag)`: `bs+0x744/0x748/0x74C` (slot 0, 1, 2). The online lobby registers `FUN_08917BF4 / 08917C34 / 08917C70` this way (`FUN_08917830`: mode 1, sub-mode 3).
6. `FUN_0888DFA4` (finish): runs the end-of-battle cleanup of every singleton (`FUN_08A620B0`, `FUN_08B533E4`, `FUN_08A3E8E0`, ... about 70 calls: HUD, camera, effects, assist, EX revenge, sound), frees tasks `bs+0x808/0x80C`, then `FUN_08889CDC`.

## Fight phases (`bs+0x48`, table at `0x089D6A48`) [C]
| `+0x48` | Function | What it does |
|---|---|---|
| 0 | `FUN_088887A4` | wait until both slot fighters are ready (`FUN_08B2F9E0` per fighter); then freeze-lock them (`FUN_0882FA10`) and go to 1 |
| 1 | `FUN_08888868` | **start**: set BGM (`FUN_0889F234(bs+0x804)`), start the judge (`FUN_08886824`), the intro bookkeeping (`FUN_08873DB0`, `FUN_08ABB570`), go to 2 |
| 2 | `FUN_08888978` | **intro / entrance**: runs the judge update and the entrance camera (`DAT_08B11E28`, `FUN_08B0DE14`) while the "ready" HUD runs; when the intro object says done (`+0x94 != 1`) it unfreezes the fighters (`actor+0x380 &= ~2`), mode 5 sets `*DAT_08B212E8 = 1`, starts the fight timer (`FUN_08ABB4BC`), and goes to 3 |
| 3 | `FUN_0888C048` | **the fight** until the judge decides (above), then -> 4 |
| 4 | `FUN_08888AC0` | **result**: waits for the result object (`DAT_08B0CF20`, `FUN_08B05DEC`); depending on mode / retry flags either shows the result menu (6) or skips to 7 (modes 7, 10, 12 never show it) |
| 5 | `FUN_08888C44` | mode-5 special wait for the result object's state (0 or 4), then `FUN_0888A7E0` (leave) |
| 6 | `FUN_08888CA0` | wait until the result menu closes (`FUN_08B12C48`) -> 7 |
| 7 | `FUN_08888CEC` | **teardown**: stops audio / HUD / camera / effect singletons (about 25 calls), mode 5 online: `FUN_08906F6C` + `FUN_0890E948` (net session), `FUN_08888550` destroys the slot fighters and assists (vtable `+0xF8` of each), judge `FUN_08886934 / FUN_08886AA8`, sets 8 |
| 8 | `FUN_08888F2C` | `FUN_088898AC` -> `FUN_08865158(bs+4)`: end the scene task (its finish function `FUN_0888DFA4` then runs) |

> **Runtime (9 Dec, fast start, 1v1 and 2v2):** `bs+0x48` reaches **3 only after the intro**: at the first frame with `+0x48 >= 3` the fight HUD is fully drawn
> (2v2 screenshot taken at that frame) and the fighters move. `direct_battle.cpp`'s comment and the earlier testing.md text ("+72 = 3 once the intro runs") call
> it the intro: it is the fight. The harness's old HUD probes (two dark screenshots 0.5 s apart) accepted the fight ~120 game ticks later (1v1: phase 3 at poll
> ~595, GO at tick 730 with the probes, 610 without), so `battle_test.walk_direct` now starts the test clock at phase 3 (`BT_HUD_PROBE=1` = the probes).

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

> **Confirmed at runtime (see runtime-data.md):** mode **4** = Quick Battle (1v1 menu and Party; tag 2v2 via the party app), mode **5** = online Group Battle, mode **1** with sub-mode **3** = world-map event battle (corrected: not the online lobby). Statements elsewhere that guess other numeric ids are superseded by this note.

> **Correction (menu-other.md section 2.1):** `FUN_08889CDC` maps `bs+0x50` 0 -> slot 0 (`+0x744`), 1 -> slot 1 (`+0x748`), 2/3/4 -> slot 2 (`+0x74C`), >=5 -> start menu.
