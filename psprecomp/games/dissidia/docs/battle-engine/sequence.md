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

## Runtime findings (from runtime/tagteam.cpp comments) [L]
Base `B = *(0x089D8508)` (the match sequencer). Group-battle booking records:
| Address | Fact |
|---|---|
| `FUN_0891C7E8(B, winner record, winner actor, loser actor, ..)` | Books ONE round. Adds one win to the winner's member (index: byte at `0x08B82499 + 13*record`) and books the loser's member as lost with its level. |
| per-record entry `R = B + 10756 + 13*record` (also `0x08B82204 + 0x295 + 13*record`) | `+0` team wins / members lost, `+1` the member index on the stage, `+2` the last one booked, `+3..` one result per member (1 won, 2 lost). Written by `FUN_0891A1A0` when the battle is booked. |
| tally block `G = B + 10208` (`0x08B82274`) | `+4` format (0 = Tournament), `+8 + 104*record` one record per team; per member a 20-byte row `+20*member`: `+0` charId, `+1` level, `+2` round wins, `+3` flags (4 not fought yet, 2 lost, 1 ..), `+8 / +12` status `+8 / +12`, `+18` status `+24` as integer. Member count at record `+100`. Read by the Tournament tally scene (menu overlay `FUN_08B543D0` -> `FUN_08B5764C`). |
| `FUN_0891A44C(G)` | Verdict: a team has won once the sum of its members' round wins reaches the number of opposing members, else -1 = the DRAW banner; the score is the two sums. The result scene `FUN_08B543D0` compares its answer with its own "my record" word (scene object `+328`) to show VICTORY / DEFEAT. |
| Job powers (Quick Battle Party > Job Settings) | Per record a 19-byte block `P = B + 10832 + 19*record`: `+2i` job of member i, `+2i+1` "power received", `+10` the member on the stage, `+11..+14` powers gathered, `+15..+18` advanced ones. `FUN_0891ED04(P, out, won, B[1])` once for the winner (won = 1: member `P[10]` gives the party his job's power; `FUN_0891EBA0` / `FUN_0891EC10` against the combination tables `*(0x089D7718)` / `*(0x089D771C)` make advanced jobs) and once for the loser (won = 0: `P[10]` moves on). |
| `FUN_089132A4` | Returns the battle's record whose halfwords at `+72` are the characters (6 slots, negative = end) the loading screen loads. |
| match-up block `0x09AFDFB0` | Per team stride `0x38` (`PARTY_STRIDE`): `+0x25 - 7` byte = member index on the stage, `+0x25 - 6` = member count, `+0x25` = charIds (also read at `0x09AFDFD5` + stride*side before the battle: `mids - 6` count). `FUN_08B0D7F4` takes it as the intro-line matchup data. |
| `0x08C64F58` | Round 1's record of the setup screen: byte `+3` stage, `+6` rules, `+7` judgement (found by diffing; retail's dialog writes it at `0x08AB1D64`). |
| Round block on the Tournament screen | One 0x16DC block per round (screen `+0xA58 + 0x16DC*i`); round 1: `+0xA58` stage, `+0xA5B` CPU strength tier, `+0xA5C` judgement, `+0xA5D` rules, `+0xA5F` = 0x65. The stage byte is a POSITION in the round dialog's list of unlocked stages, not the stage number: block `+6` = number of listed stages, block `+17 + k` = k-th listed stage's number (`FUN_08AB0F80` / `FUN_08AB0FB8`; the lobby's order, 0 = Random). Stage-list block `FUN_08AB0F80/0FB8`. |
| `FUN_088D72E8(list, text index, action id, ..)` | Menu list add-row; result menu of a decided match: "Proceed to next battle" (text 0x2B, action 0x0A), "Return to Battle Setup" (text 9, action 2). |
| `FUN_08A7046C(screen)` | Party Select "both parties have a member" test (list p at `screen+280+12p`, count at `+10`). `FUN_088F6FFC` publishes the owners. |
| `FUN_088F29C4` | Returns the constant `0x09B698D8` = the battle-result record (u16 arrays at `+504 / +524 / +544`). |
| Battle block | `0x09AFB8A0` filled by the menu (`FUN_088FB1A4` copies it): per side a 0x1060-byte fighter record that starts with a copy of the character's 0x778-byte save record (byte 0 charId, then level, abilities ..); team struct per side at `+0x272F`, stride 0x38 (count byte, five bytes, charIds, 0xFF filled). Save records: `*(0x089D712C) + 0xF58 + 0x778 * index`, index in the 31-entry id list at `0x089CBC98`. The loading screen (`FUN_0888C4C8`) loads the record's `+0xF3A` halfword = the object table id of the model entry (`P_<code>_1P`: byte 6 charId, byte 7 costume, byte 8 type 0; Prishe 16; table `*(0x089D4968)`); assist model at `+0xF3E`. [L: direct_battle.cpp] |
| Save | Player name UTF-16 at `0x08BCEB40`; save records start `0x08BAFC90` (48 records of `0x778`; +0xD5 = level 1..100); Adjust Level table: byte per charId at `0x08BCE343 + id`; money words at `0x08BBFA00`; inventory counts / learned states `0x08BBE410`, `0x08BBF8A0`. [L: tagteam.cpp] |
