# The match sequencer (`DAT_089D8508`): parties, rounds, and how each fight's records are filled

Everything above the single fight (Party Quick Battle / "Tournament", Group Battle, story battles, the lobby's rounds) goes through one
global object, **`*(0x089D8508)`** (ctor area `0x0891A290..`, code `0x0891B8C0-0x0891D000`). The single-fight engine (scene.md) only sees what this object
writes into the **battle block `0x09AFB8A0`** before each fight. [C unless tagged]

## Layout (byte offsets from the object)
| Offset | Meaning |
|---|---|
| `+0` | active flag (1 = a sequence is running; the fight handler tests `*DAT_089D8508 == 1`) |
| `+1` | **sequence kind**: 0 = free / 1-vs-1 style (member counter = sum of both sides' counters, `FUN_0891BDB8`), 1 = **versus lists** (each side has a party list; this is the Party / Tournament / Group Battle kind) [G on the names] |
| `+2` | sub-kind (1 = round-robin style where side 1 uses half the list, 2 = alternative builder `FUN_088FAB10`, 4 = a recorded-result flow) |
| `+3` | flag bits: 1 = per-side data copied by `FUN_0891EB38` (lists given), 2 = result screen via `FUN_08B54184` (ranking screen) instead of going straight on, 4 = (passed to the result screen), 8 = "member-count majority" rule (see `FUN_0891BDFC`) |
| `+4` | pre-battle talk event id (`talkevent_%s_evex` scripts, `FUN_0891C230`, `FUN_0891C098`) |
| `+0x48 + side*0xEA8` | **party list of a side**: `+0` member count, member records `+0x20 + n*0x2E8` (stride 0x2E8) |
| `+0x68 + side*0xEA8 + n*0x2E8` | member record: **u16 type** (selects the builder), then type-specific parameters (`+0x6C..+0x80`) |
| `+0x24A0..0x2740` | event tables (talk events before / after rounds: stride 0x24 / 0xB4 / ...) |
| `+0x27E0..` | match **statistics**: `+0x27E8 + side*0x68 + member*0x14`: char id (u8), flags, bravery / HP left, ... (filled by `FUN_0891C7E8` after every fight) |
| `+0x2A04 + side*0xD` | **per-side progress**: `[0]` current member index (side 0), `[1]` current member index, `[2]` last index, `[3..7]` "already played" flags (5 members), `[8..12]` ... (13-byte records) |
| `+0x2A1E / +0x2A1F` | pre / post event step counters (0..3) |
| `+0x2A20 / +0x2A21` | the two sides that just fought / opponent index (set by `FUN_0891C7E8`) |
| `+0x2A24 / +0x2A28` | the current talk-event record and its completion callback |
| `+0x2A2C..0x2A3E` | pending fight parameters (event ids) |
| `+0x2A44` | **state bits**: 1 = pre talk done, 2 = intro event done, 4 = a further round exists, 8 = back-to-scene requested, 0x10 = fight records written |
| `+0x2A48 / +0x2A4C` | the two arguments given to `FUN_0891B96C` (init) |
| `+0x2A78..0x2A84` | saved phase callbacks (`bs+0x744..`) of the scene while an event runs (`FUN_0891C3F4` saves, `FUN_0891C45C` restores) |

## Flow
1. **`FUN_0891B8C0(obj, listBuilder)`** initialises the object and lets a "list builder" (a virtual `+0xC` object created by the menus) fill the party lists; **`FUN_0891B96C`** zeroes the progress (`+0x2A04...`).
2. Per round the scene calls **`FUN_0891BA84(obj, retryFlag, pad)`** (from `FUN_08889808`): runs the pre-battle events (`FUN_0891C098`, `FUN_0891C124`), and if the current member of a side is `-1` / a pending result it calls **`FUN_0891C7E8`** (record the finished fight, advance); otherwise **`FUN_0891CFC4`** writes the next fight into the battle block.
3. **`FUN_0891CFC4(obj, ...)`** walks the two sides; for the current member of each (`+0x2A04+1`) it marks "played" and calls a **builder chosen by the member's type** [C structure, G names]:
   | Type | Builder | Fills |
   |---|---|---|
   | 0 | `FUN_088F9BB0(side, a, b, c, d, e)` | one of the **player's own save characters** (record at `*(0x089D712C)+0xF6E0..`): the 0x1060-byte fighter record |
   | 1 | `FUN_088F9F88(side, charId, ..., ..)` | a **scripted opponent by object-table id** (`FUN_088BBD8C(id)`; writes `+0xC7D4/C7DC` words) |
   | 2 | `FUN_088FA11C(...)` | scripted opponent with gear (`FUN_089029D4`) |
   | 3 | `FUN_088FA9A8(side, id, flag)` | object-table entry -> record (`FUN_088470B8`), then type 0 |
   | 4 | `FUN_088FAA4C / FUN_088FAB10` | entry looked up by (a, b), with assist (`+0xC7DE / +0xC8FA`) |
   | 5.. | (more cases in `FUN_0891CFC4`, not read) | |
   Each builder ends in the same place: `DAT_09AFB8A0 + side*0x1060`. The later `FUN_088FB1A4` copies the block into `bs+4` at battle start (flow.md).
4. After the fight, `FUN_0891C7E8(obj, side, ...)` stores the result (the actor's status block `+0x52C`: HP, BRV, kills) in the statistics, bumps the winner's progress index and sets "next round exists" (`+0x2A44 & 4`) via **`FUN_0891BDFC(obj, side)` = "does this side still have members"**: normal rule `index < count-1`, **majority rule** (`+3 & 8`, kind 1): the first side to reach `count/2 + (count & 1)` wins (the Tournament / party "best of N").
5. `FUN_0891C4C4 / C4F0 / C55C / C5FC / C634 / C690` are the callbacks the scene calls between phases (pre-talk done -> start fight; post-talk step; **retry**: `FUN_0891C55C` calls `bs_set_mode` again with the same mode, human slot 0, same sub-mode, flag 0). `FUN_0891C330` ends the series: result screen `FUN_08B54184` (flag +3&2) or straight to `FUN_08889CDC`.

## Quick Battle vs Group Battle
- **Quick Battle (1v1)**: no list; the menus fill the block once (`FUN_088FB1A4` copies it) and the scene starts with mode 4 [L logs]; the sequencer is idle (`+0 != 1`).
- **Quick Battle (Party)** / **Tournament**, **Group Battle**: the menus build party lists (member type 0 = the player's saved characters, `tagteam_menu.cpp` writes these lists for the tag-team modes: `kPartyHead`, 0x13C bytes) and start the sequencer; each member fights in turn with the **majority rule**; mode 5 appears in the tag-team (2v2) logs [L].
- The tag-team extension keeps the retail sequencer: it only substitutes who stands in the slots (tag-team.md).

> **Confirmed at runtime (see runtime-data.md):** mode **4** = Quick Battle (1v1 menu and Party; tag 2v2 via the party app), mode **5** = online Group Battle, mode **1** with sub-mode **3** = world-map event battle (corrected: not the online lobby). Statements elsewhere that guess other numeric ids are superseded by this note.

## Open
Exact type 5+ cases of `FUN_0891CFC4`, the event (talk) record format, the statistics layout beyond the first fields, what `+1` kind 0 vs 1 exactly mean in the menus.

## Builder classes (added 9 Dec 2026)
The menu overlay's list builders (vtables `0x089CE620` explicit 1 member/side, `0x089CE630` quest record, `0x089CE640` battle-table id, menu-ovl `0x08B43260` Labyrinth), the member setters per type and the per-app result callbacks (`0x088F2978` Colosseum, `0x0891F338` Labyrinth) are listed in [menu-other.md](menu-other.md) section 1.
