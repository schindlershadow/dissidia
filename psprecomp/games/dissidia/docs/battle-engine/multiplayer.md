# Multiplayer modes in the engine (Communications: Online Lobby, Group Battle; ad-hoc)

The online / ad-hoc modes do **not** have their own battle engine: they run the same battle (scene.md, `bs`, the 9-phase machine, referee.md) and replace
**who supplies each slot's pad** with a per-frame lock-step exchange. Wire-level detail (verified with real traces) is in [../multiplayer.md](../multiplayer.md)
("Battle protocol", "Real PPSSPP vs this game") and `runtime/netplay.cpp` / `comm_battle.cpp`; this file adds what the decompile confirms about the
game side and how it plugs into the rest of the engine.

## Objects [C]
| Global | Object | Role |
|---|---|---|
| `DAT_089D8360` | adhoc / lobby session (`FUN_08902D58` is its per-frame update) | rooms, peer discovery (the lobby screens use it) |
| `DAT_089D8364` | **battle net object** (size > 0x16E8) | the connection to the other PSPs for one match; per-frame update `FUN_08907F14` |
| `DAT_089D8508` | match sequencer (sequence.md) | lists / rounds, same as single player |
| frame pump `FUN_088EC010` -> `FUN_0890E794` | **`NETWORK_MANAGER__Update`** | calls both updates above once per displayed frame, before the battle tasks |

### The battle net object (`DAT_089D8364`) layout
| Offset | Meaning |
|---|---|
| `+0x04 + n*0x80` | member records (MAC + name data, 0x80 each), count at `+0x804` |
| `+0x808 + n*0x2E0` | three **PTP channel objects** (ports 0x64 / 0x65 / 0x66 in the traces: setup blocks, hello, answer), updated with `FUN_08906740`, started by `FUN_089065D4` (host) / `FUN_0890661C` (guest) |
| `+0x10D8` | the **pad exchange object** (role dispatcher `FUN_0890C5BC`; per-frame handlers `FUN_0890D664` role 0 = fighter, `FUN_0890DF58` role 1 = watcher) |
| `+0x1644` | 0 = host, nonzero = guest |
| `+0x1658` / `+0x165C` | session state / last handled state; table-driven: enter table `0x089D8150` (run once when the state changes), per-frame table `0x089D81B8` (corrected, see lobby.md) (13 entries each, member-function pointers) |
| `+0x1660` | owner screen object (gets "event" calls on timeout / failure: vtable `+0x1C`, codes 1 and 5) |
| `+0x16DC..0x16E5` | retry counters / timers (`+0x16E0` counts frames without a link: at 900 frames (15 s) the owner gets code 5 = connection lost), `+0x16E4` "link is down" flag, `+0x16E5` "restart handshake" flag |

### Session states (`+0x1658`) [C: addresses; names are guesses]
| State | Enter (table 0x089D8150) | Per frame (table 0x089D81B8) | Meaning |
|---|---|---|---|
| 0 | `0x089074CC` | `0x089078C4` | idle |
| 1 | `0x089074D4` | `0x089078CC` | **wait for all members** to answer the ping (`FUN_089C5980`, 0x98 bytes); timer `+0x166C` counts down by the frame time; all answered -> 4; timeout or restart flag -> 2 |
| 2 | `0x0890751C` | `0x089079E8` | start the session (`FUN_08906F6C`), -> 2 loop / 3 |
| 3 | `0x08907548` | `0x089079F0` | build the member list (6-byte MACs) and run the **connect handshake** `FUN_08906E08` |
| 4 | `0x08907608` | `0x089079F8` | create the 3 PTP channels, set the pad exchange object's slots (`FUN_0890C404`) |
| 5 | - | `0x08907A04` | wait until all three channels report all members connected (`FUN_08906A98`), then -> 6 |
| 6-9 | `0x08907718..0x08907778` | `0x08907AC0 .. 0x08908628` | setup-data exchange, "ready", start of the battle (enter functions are large: `0x089080C0`, `0x08908628`) |
| 12 | `0x08907780` | - | keep-alive / re-handshake loop (`FUN_08903098` with callback `FUN_08907E78`; up to 50 retries then give up) |

## Per frame in a fight [C]
`FUN_0890D664(netObj)` (role 0, replaced by `comm_battle.cpp`): the 36-byte (0x24) record = word 0 checksum (`FUN_0890D444`) + 8 words, received with `FUN_08905728`, validated by that checksum, stored in the peer's window (`+0x4C + n*0x54`, `+0x08..`). 0x10-byte and 8-byte records are the frame-check and control (bit 1 = "start") messages. The run-ahead limit is `seq - lastPlayed < 4` (`FUN_0890D214`); a frame is delivered when every player's word is present (it returns 0 = run one battle update, 1 = wait, 2 = no battle, 3 = checksums disagree = match ends).
During a fight the game ticks the **pad switcher** tasks (tasks.md: `ExecPadInitByChangeTask`, `FIELD__ReplayRecordAndPlayTask`) which map the exchanged words onto the per-side pad objects (`actor +0x5A0`).

Battle-level hooks of the net layer in the scene [C]: phase 7 teardown calls `FUN_08906F6C` + `FUN_0890E948` (close the session) in mode 5 when `bs+0x69 == 1`; phase 0 / 3 in mode 5 query `DAT_089D8364+0x10E8 / 0x16E4` (link down -> pause: `bs+0x2C = 0x10`, "waiting for the other player" state `0x40` via `FUN_08889944`); `FUN_0888A7E0` is the "leave battle" path.

### Net owner (listener) pointer, `net+0x1660` [C decompile, M measured with PSPRECOMP_MEM_WATCH, 9 Dec]
- `DAT_089D8364` = the battle net object; `+0x1660` = the owner/listener. Every net event goes to it: ready-barrier done (owner slot `+0x34`), link closed (sets `0x200` in the app link object's `+0x2C`), connect (bit 0 of `+0x2C`), connection lost (code 5). The app's link object P = app `+0x894` (flags `+0x2C`, `+0x30`); the pending barrier flag is `P+0x30 & 0x20`, set by `FUN_08AB4930` (`FUN_08907300(net, 0x32)`) and cleared by the owner event `FUN_08AB71C0`. [C]
- The static listener (the app's) is `0x09B69AFC`, installed by `FUN_088F6798`. [M]
- Owner push / pop pairs [C]: battle scene push `FUN_08B132A0` (old owner saved at `obj+0x14`, "pushed" flag `obj+0x3DC = 1`) / pop `FUN_08B13314` (a mid-entry of `0x08B13234`; restores the saved owner); end-of-fight barrier `FUN_08B0801C` / `0x08B09324..` (scene `+0x38B8`); result screen `FUN_08B543D0` / `FUN_08B540D4` (`+0x158`, only if `+0x14E == 1`); `FUN_08AF3864` / `0x08AF2E70`.
- Quirk [M]: a mid-battle KO runs the finish machine, so a match with a tag-in pops twice. The second pop restores the already cleared saved slot (writes owner = 0) and every later barrier / close / connect event reaches nobody (app waits forever, white screen). Our fix: `ownerpop_hook` on `0x08B13314` skips the pop when `obj+0x3DC == 0`.
- The PTP layer itself buffers received bytes in order (`Ptp::rxq`); no message is lost or consumed early. [M]

## Modes (decompile-level view)
- (Note: `FUN_08917830` is the world-map event battle starter, see lobby.md section 0.) **Online Lobby 1v1 / Group Battle**: the lobby screens (comm overlay `0x0891xxxx`) build the party lists into the sequencer, `FUN_08917830` starts the scene with `bs_set_mode(bs, 1, 0, 3, 0)` and its own phase callbacks (`FUN_08917BF4/C34/C70`); the fights then run as above. The "watchers" (members not fighting) use role 1 and receive the leader's pads.
- **Mode 5** = the two-sided HUD (`FUN_08B20BC8`) and the net hooks above, so it is the mode used for fights with a net object (versus) [L logs: the tag-team 2v2 runs report mode 5; plain Quick Battle 1v1 reports 4].
- Determinism: all fighting code must produce identical state from identical pads (no wall-clock, one RNG; see damage-model.md RNG). The only state words exchanged are checksums every 10 frames.

## Our extensions (not retail)
`comm_battle.cpp` (pad link, 2 pads, rollback provider), `tagteam_net.cpp` (N-player lock-step 2-10, handovers), `rollback.cpp`, `spectate.cpp`, `net_pause.cpp`; docs: ../multiplayer.md, ../tag-team.md, ../rollback-qa.md, ../spectator.md.

## Open
Names and exact behaviour of session states 6-9 (the large enter functions), the menu-overlay lobby screens. Room / matching code and the setup block formats: see [lobby.md](lobby.md) (note: `FUN_08917830` is the world-map event battle, not the lobby).
