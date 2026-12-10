# Online lobby / room code and the setup blocks (Communications mode)

Written 9 Dec 2026 from the Ghidra export (`~/dissidia/ghidra_out`), `tools/gh.py` and the generated MIPS (`tools/fn_view.py`).
Tags: **[C]** confirmed from the code read (address given), **[G]** guess. Wire-level traces, ports and our own replacements
(`comm_battle.cpp`, `tagteam_net.cpp`) are in [../multiplayer.md](../multiplayer.md); the per-frame pad exchange and the session
states of the battle net object are in [multiplayer.md](multiplayer.md). This file does not repeat them.
The numeric import names below come from `~/dissidia/work_tsgen6/output/syscall_table.cpp` (stub address -> `sce*` name).

## 0. Correction: `FUN_08917830` is not the network lobby
The task note (and `multiplayer.md`, `flow.md`, `scene.md`, `runtime-data.md`) take `FUN_08917830` / `bs_set_mode(bs, 1, 0, 3, 0)` as the
Online Lobby entry. The code says otherwise:

- **[C]** `FUN_08917830` (the whole `0x0891xxxx` block) belongs to the **world map / event scene**, not to the net layer: its strings are
  `WORLDMAP_CHAIN__MainTask`, `talkevent/%s.evex`, `PARTY_BATTLE_TITLE`, `ExecTalkEventTask`, `map_unique/MAP_UNIQUE_MANAGER...`, `worldmap_bgm`
  (`0x089CE4xx-0x089CE7xx`). The scene object is `DAT_089D83D8`; nothing in `0x0891xxxx` touches `DAT_089D8360` / `DAT_089D8364` (the net objects).
- **[C]** It is reached from the event handler `FUN_08915834` (event type 4: `+0x768 = battle id`, then `FUN_08916f78(0, FUN_08917830)`) and from
  `FUN_08914D18`. The party it passes is the save's party list (`FUN_0891705C(-1)` = `DAT_089D712C + idx*0x280 + 0x3E8C8`, up to 5 `s16` character ids)
  plus `FUN_08B448A0` (a 0x170-byte battle request), handed to the sequencer `DAT_089D8508` with `FUN_0891B8C0 / FUN_0891B96C`.
- **[G]** So `bs_set_mode(1, 0, 3, 0)` (mode 1, sub-mode 3) is the **story / world-map ("Party Battle" event) battle**, not the lobby. The mode id of the
  online lobby fights is **5** (confirmed at runtime: online Group Battle, `runtime-data.md`); `FUN_0888C4C8` (battle start) runs the net hooks when `bs+0x4C == 5`.
  The existing sentence "mode 1 / sub-mode 3 = Online Lobby" should be read as unconfirmed and probably wrong.
- **[C]** Also corrected: in `FUN_08907F14` the **enter** actions come from the table at `0x089D8150` and the **per-frame** actions from `0x089D81B8`
  (the first table is indexed when `+0x1658 != +0x165C`, then `+0x165C` is updated; the second is run every call). `multiplayer.md` lists them the other way round.

## 1. Layers, from the wire up
| Layer | Object / address | Notes |
|---|---|---|
| Net init | `FUN_0890E61C` | once: `sceUtilityLoadModule(0x100)` and `(0x101)`, `sceNetInit(0x19000, 0x1E, 0, 0x1E, 0)` [C]; registers the task `NETWORK_MANAGER__Update` (priority 7000, `FUN_0890E794`) [C]; teardown `FUN_0890E704` [C] |
| adhocctl session | `DAT_089D8360` = static `0x09B69B50`; created by `FUN_0890E7D8`, freed `FUN_0890E850`; per-frame `FUN_08902D58` | wraps `sceNetAdhocctl{Scan,Connect,Create,Join,Disconnect,GetScanInfo}`; state at `+4` [C] |
| matching wrapper | `FUN_08903684` (create), `FUN_08903BB8` (start), `FUN_08903C58` (stop), `FUN_08903CAC` (select target), `FUN_0890380C` (delete) | wraps `sceNetAdhocMatching{Init,Create,Start,Stop,SelectTarget,CancelTarget,SetHelloOpt,Delete,Term}`; event callback `FUN_08904980` [C] |
| room class (host/guest facade) | ctor `FUN_088F7834` + `FUN_089096B0`; update `FUN_089097E4`; create `FUN_088F78B0` / `FUN_08909758` | one object holds the matching instance, the member list and the room list (section 3) [C] |
| room search | `FUN_089090F0` (+ class at `0x08908xxx`, states 0-5 in `FUN_08908FDC`) | polls `sceNetAdhocctlGetPeerList`, keeps up to 16 peers x 0x20 bytes, listens on a PDP socket for their replies [C] |
| lobby UI | menu overlay: `LBY` app `0x08A1xxxx-0x08A2xxxx`, `MULTI_LOBBY` `0x08A6xxxx`, party setup `0x08AB4xxx-0x08AB7xxx` | read in [menu-comm.md](menu-comm.md) (UI listener vtable `0x08A23410` for the facade, setup-block header writer `FUN_08AB78E8`) [C] |
| setup blocks | `0x088F6798-0x088F75FC` and `FUN_088F715C` | the data module (section 5) [C] |
| battle net object | `DAT_089D8364` = static `0x09B69CF0`; `FUN_0890E888` creates it with 4 ports from `FUN_0890E9BC` | ports `100 + n` (0x64..0x67 observed) are handed out from a bit mask `DAT_09B6B3D8` [C]; see `multiplayer.md` |

### Matching events (`FUN_08904980`) [C: numbering is the PSP SDK's, the game dispatches 1..13]
`1` hello (`FUN_089041F0`: peer seen, stored), `2` join request (`FUN_08904218`: adds the peer, forwards 0x1258 bytes), `3` leave, `4` denied, `5` cancelled,
`6` accepted, `7` established, `8` timeout, `9` error, `10` bye, `11-13` data / ack / data timeout. After the wrapper handles an event it calls the owner's
vtable slot `+0xC` with `(event, MAC, optLen, optData)` (`FUN_08904980` tail). The room class (`FUN_08909CF0`) turns it into owner calls:
`2` -> `FUN_08909DE0` (join request: copies 6-byte MAC at `+0x139F8` and **0x1258 bytes at `+0x13A00`**, owner slot `+0x1C`, state 5),
`3` -> owner `+0x24`, `4` -> `+0x2C`, `5` -> `+0x34`, `6` -> `FUN_08909FC0` (same 0x1258 copy, owner `+0x3C`), `7` -> `FUN_0890A080` (owner `+0x44`
with the peer MAC, an 8-byte nickname and the "I am the lower MAC" flag), `8` -> `+0x4C`, `10` -> `FUN_0890A1FC`.

`FUN_08903684` creates matching with mode `{3,1,2}[a]` (P2P / host / client), max peers, port, `maxdata*2`, hello interval 5 s, keepalive 10 s, retries 0x1E,
ack timeout 2 s; `FUN_08903BB8` starts it with the hello option `(+0x198, 0x1258)` (the room info block, section 2); `FUN_08903CAC` / `FUN_08903E20`
call `SelectTarget(mac, 0x1258, +0x198)` (a join request carries the joiner's own 0x1258 block). So **both the hello and every join request carry one
0x1258-byte "player / room" block** [C].

## 2. The 0x1258-byte room / player info block
Built by `FUN_088F8578` (host: create room, ends in `FUN_089098DC(room, n, block)`, which also names the adhocctl group **`LOBBY%d`** [C]: string
`0x089CDD30` = "LOBBY%d") and copied by `FUN_089098DC / 089099D8 / 08909DE0 / 08909FC0` (all `0x24B * 8` = 0x1258 bytes, or `0x24C * 8` = 0x1260 with a 6-byte MAC prefix).
It is also the "lobby hello of 4.7 KB" in `../multiplayer.md` (0x1258 = 4,696 bytes) [C by size].

| Offset | Size | Content |
|---|---|---|
| 0x0000 | 8 | 64-bit feature / unlock mask: `FUN_088AD574` ORs a bit per entry of a table at `0x089D6F58` whose flag bit is set in the save's flag array `DAT_089D726C` [C code; meaning of bits G] |
| 0x0008 | 0x10A8 | **player profile record** (same record type as the 25-entry history list at `DAT_089D712C + 0x1FECC`, stride 0x10A8): see below |
| 0x10B0 | 25 x 0x10 = 0x190 | one 16-byte entry per history record whose `flags(+0x27) & 0xE == 0`: 12 bytes copied from record `+0x0C..+0x17` (key: u32 + 6-byte MAC + pad) and two `s16` (`+0xE8 + +0xEA`, `+0xEA`); count at 0x1244 [C code; "friends / known players", G] |
| 0x1240 | 2+2 | zero (`s16`, `s16`) [C] |
| 0x1244 | 4 | count of the 16-byte entries above [C] |
| 0x1248 | 4 | second feature mask (`FUN_088AD7BC`, table `0x089D70FC`) [C code, G meaning] |
| 0x1249 | 3 | **overlaps**: bytes 0x1249..0x124B hold up to three byte ids (the first byte of each of up to 3 selected `FUN_0890119C` items, default 0xFF) [C: written as `local_5f[0..]`; the stack layout makes 0x1248 and 0x1249 collide, so treat 0x1248 as 3 bytes + a byte, G] |
| 0x124C | 1 | 1 if `scePower_IsPSPNonFat` (import `0x089C5808`) returns 1 [C] |
| 0x124D | 8 (+NUL at 0x1255) | 8 random ASCII digits from an LCG (`x*0x343FD + 0x269EC3`, seeded from `sceKernelGetSystemTime`-like `FUN_089C5FB8`) [C]; a room tag / key [G] |
| 0x1258 | -- | end of block |

**Profile record (0x10A8)**, built by `FUN_088F58C4(out, src, save, ...)`, initialised by `FUN_088F4FC8` (all [C] by the copies; field meaning G):
`+0x000..0xE4` copy of 0xE4 bytes of the save's player profile (`DAT_089D712C + 0x1FDD8`; flags byte `+0x27`: bit0 = "marked"(`FUN_088F5188/5198`), bits 1-3
= kind, bit 6 = "use `FUN_088F5AE8` instead of `FUN_088F5C40`"; u32 `+0x1C` = timestamp used to evict the oldest entry; s16 `+0x28` = "met count" capped 9999),
`+0x2C` word = `FUN_088F5EFC()`, `+0xF4` sub-block (init `FUN_088F4FB4`), `+0xE4` sub-block (`FUN_088F4F90`), `+0xFC..+0xF54` 0xE58 bytes = the player's **battle
character(s)** (`FUN_088F5C40` / `FUN_088F5AE8` fill them from the save character records `0x778`), `+0xF54..+0x10A8` = one 0x154-byte comment / message entry (`FUN_08929CCC` list,
index from `s16 +0xF2`). The profile key compared by `FUN_088F5EA0` is `u32 +0x0C` + 6 bytes `+0x10` (MAC).

## 3. The room class (`FUN_089096B0` layout, size >= 0x14C68) [C unless marked]
| Offset | Meaning |
|---|---|
| `+0x000` | adhoc session pointer |
| `+0x004..` | matching wrapper (peer table `+0x08 + n*0x10` (MAC at +0, opt data ptr at +8), count `+4`, state `+0x190`, previous `+0x194`) |
| `+0x198` | **own** 0x1258 block (hello option) |
| `+0x13D8` | halfword pair copied from the select-target argument |
| `+0x139F0` | member count; `+0x13F0 + n*0x1260`: member `n` = MAC (6) + 2 pad + 0x1258 block (filled by `FUN_0890A358` from matching peers) |
| `+0x139F8 / +0x13A00` | last join request: MAC + 0x1258 block |
| `+0x14C58` | "I am the lower MAC / host" byte |
| `+0x14C64` | listener (owner) pointer (vtable calls above); `+0x14C68..0x14C70` facade listener (vtable `0x089CCDC8`, self, UI object) |
| `+0x14C78 + n*0x1270` | **25-entry room list** (`FUN_088F7EF4` insert; replaces the oldest unmarked entry when full): 0x1258 block, then 4 words at `+0x1258` (`FUN_088F6554`: four numbers derived from the profile; G: score ranges), `+0x1268` state word (1 = free / removed), `+0x126C` byte "valid"; count at `+0x31968` |
| `+0x3196C` | port / handle from `FUN_0890E9BC` |

Facade functions (all [C], owner vtable `0x089CCDC8`, slots `+0x0C..+0x44`: start / stop / select / cancel / send hello opt ...): `FUN_088F7B4C/68/84` (cancel / start / stop matching),
`FUN_088F7BA0` (remove entry), `FUN_088F7C70/7CD4` (mark / unmark entry; at most 8 marked, `FUN_088F7D0C`), `FUN_088F7E78` (refresh `FUN_088F64DC`), `FUN_088F7A70`
(accept: find the member with the same key and `FUN_089099D8` select-target), `FUN_088F7988` (per frame: update, then bump the met-count of every known profile),
`FUN_088F82FC` (chat / nickname message: 6-byte MAC + 8-char name + 1 byte to the UI, owner slot `+0x3C`), `FUN_088F8118` (find member by key, owner slot `+0x1C`).

## 4. Room search (guest side)
`FUN_089090F0` (class state in `FUN_08908FDC`, table `0x089D8250`, 6 states) [C]: reads the peer list (`sceNetAdhocctlGetPeerList`, buffer 0x980 bytes), keeps up to 16
`{MAC(6) @ +0x38, reply flag @ +0x48, data ptr/size @ +0x40/+0x44, last-seen tick @ +0x50}` entries (stride 0x20), expires entries 
(`DAT_089CDCE0/E4`) and every `DAT_089CDCE8/EC` ticks sends a PDP probe to the next peer (`FUN_0890569C`), storing replies into the per-peer buffer (`FUN_08905728`).
A peer without a reply is not listed; when nothing is left state 3 is entered (owner slot `+0x14`). The pointer in the entry (`+0x40`, size `+0x44`) receives the host's room
info block, which is what the room list shows [G].

## 5. The setup blocks (what is exchanged before the fight)
Module `0x088F6798-0x088F7108` and `FUN_088F715C` [C]. One heap block `DAT_089D7F38` of **0xDBDC bytes** (56,284) is allocated by `FUN_088F6798` (`FUN_08862758(0xDBDC)`), plus a 10-byte
**slot table** `DAT_089D7F40` (2 sides x 5 slots) whose bytes are the **member index (0-based, +1 in the lists) that owns that slot, `0xFF` = empty**
(`FUN_088F6FFC(side, slot, member)` writes it and rebuilds the transfer lists; `FUN_088F7030` reads it). `DAT_089D7F44` = own member id (0 = host) and `DAT_089D7F48` = a mode
flag (`1` increments the stat at `save+0x10D18` in `FUN_0891C7E8`); `FUN_088F68E8(a,b,c,ownId,flag,isNonFat)` starts a session (`FUN_08906E08` connect handshake, resets the slot table).

```
0x0000  header, 0x70C bytes
0x070C  side 0: 5 slots x 0x1548   (0x6A68 per side)
0x6D74  side 1: 5 slots x 0x1548
0xDBDC  end
```
slot `n` of side `s` = `block + 0x70C + s*0x6A68 + n*0x1548` (confirmed by `FUN_088F715C`, `FUN_0891C7E8`, `FUN_0891E8A4`, `FUN_088F6F48`).

### Header (0x70C) [C for the reads of `FUN_088F75FC`, which copies it into the scene's result struct]
| Offset | Size | Content |
|---|---|---|
| 0x000 | u16 | battle kind (copied to byte 0 of the result; `1` sets result flag bit 0) |
| 0x002 | u16 | second value (byte 1 of the result) |
| 0x004 | u16 | copied into every member entry (`+8` of each) |
| 0x008 | 5 x 0x15C | **member entries** (the players of the room): `+0 u16`, `+2 u16`, `+4 u32` (bit 31 masked off), `+8 0x154 bytes` (the profile's 0x154-byte comment / message entry, section 2) |
| 0x6D4 | 2 x 0x1C | per-side 0x1C-byte record (probably team name / line-up; copied to `result+0x4C + side*0xEA8*...`) [G] |

### Slot record (0x1548) [C: offsets from `FUN_088F6A58` / `FUN_088F6D80` / `FUN_088F6F48`; names G]
| Rel. offset | Size | Content |
|---|---|---|
| +0x000 | 0x778 | the character record (same `0x778` as `+0x000` of the per-side battle setup `0x09AFB8A0 + side*0x1060`); `+0` char id (`FUN_0891E8A4` source type 6 returns this byte), built by `FUN_088F8D34/8E8C/8FB0/9054/90F4/9290/9320` from the save record |
| +0x773 | 1 | selected set index (`*0xC6` offset into equipment ids) |
| +0x774 | 1 | set by `FUN_088F6D80` from `DAT_089D8140 + 0x44 + id` |
| +0x778 | 0xE8 | copy of `DAT_089D712C + 0x1FDD8` (the player's profile header) |
| +0x7A4 | 4 | `FUN_088F5EFC()` |
| +0x870 | 4 x 0x80 | four 0x80-byte tables from `FUN_088C75B4(DAT_089D712C + 0x39F38, id & 0x1F)` (per equipped item / ability) |
| +0xA70 | 4 | `*(DAT_089D712C + 0x3B798)` |
| +0xA76 | 1 | 1 for the host's own record (`FUN_088F6D80`) |
| +0x1060 | 2 | halfword cleared; `+0x1062` byte cleared; `+0x1063` byte cleared |
| +0x1064 | 4 x 0x138 | four 0x138-byte blocks (`FUN_088C7218` init, then copied from the same `0x39F38` table) [G: summon / assist data] |
| +0x1544 | 1 | `param_4` of `FUN_088F6A58` = a controller / seat code (0 human; read as `result +0x1C50 - 0x70C` in `FUN_088F75FC`: copied to the result slot's halfword) |

The record is almost the 0x1060-byte per-side battle setup (see `docs/research/vcking101/roster-and-save.md` 1.7, source type 6 of the sequencer builder `FUN_0891CFC4`) plus
0x4E8 bytes: the receiver feeds `block + 0x70C + ...` to `FUN_088FABA4` and the setup is then used like a local one [C]. The runtime's tag-team code reads the live copy
at `0x09AFB8A0 + side * 0x1060` (`tagteam.cpp`).

### Transfer lists (`FUN_088F715C`, called after every slot change) [C]
Each member has up to **5 send entries** (`+0x0C + i*8` = pointer, size; count `+0x5C`; `FUN_08907400`) and up to **5 receive entries** (`+0x34 + i*8`, count `+0x60`;
`FUN_08907454`) in its 0x80-byte member record of the battle net object (`DAT_089D8364 + 4 + n*0x80`; `FUN_089074A8` clears all 16).
- **Host** (`DAT_089D7F44 == 0`): for every member a send entry `(block, 0xDBDC)` = the whole block; for every slot `(s, k)` whose table byte `m > 0` a **receive** entry on member `m-1`:
  `(block + s*0x6A68 + k*0x1548 + 0x70C, 0x1548)`. (The host's own slots are filled locally.)
- **Guest** (id `g`): a send entry `(slot record, 0x1548)` on member 0 for every slot whose table byte equals `g`, and one receive entry `(block, 0xDBDC)` from member 0.

So a guest uploads only its own 0x1548-byte slot record(s) (5.4 KB each; with a header of 4 bytes of 0x555 tokens, below) and receives the complete 56,284-byte block once the host has merged them.
The "20 KB blocks" seen on port 0x64 in traces are therefore PTP stream chunks of these 0x1548 / 0xDBDC messages (our trace tool splits at the socket buffer) [G].

### Exchange protocol (session state 8, `FUN_089080C0`, started by `FUN_089072DC(net, seconds)` from `FUN_088F6A24`) [C]
All on **channel 0** (PTP object `+0xAD8`; the 3 channel objects are at `+0x808 + i*0x2E0`). Send = `FUN_089067D8(chan, ptr, size, mac)`, receive = `FUN_08906848(chan, ptr, size, mac)`
(vtable slots `+0x1C` / `+0x24` of the PTP object); completion polled with vtable `+0x3C` (send done) / `+0x44` (receive done). Timer `+0x1688` = `seconds * 60`, counted down by the frame delta (`DAT_089D69E0 + 0x18`); expiry -> owner event 2 and state 6.

| Step | Host (`+0x1644 == 0`) | Guest |
|---|---|---|
| per member `m`, buffer `i` | `m` has receive entries: send the 4-byte token **0x00000555** to `m` (`+0x1684`) | wait for the 4-byte token |
| | wait send done; receive buffer `i` of `m` from `m` | send its buffer `i` |
| | next buffer; after the last buffer of `m` go to the next member | after the last buffer wait for the host's block |
| after all members | send `(block, 0xDBDC)` to each member in turn | receive `(block, 0xDBDC)` from the host |
| end | owner slot `+0x2C` ("setup received"), state 6 | same |

### Ready barrier (state 9, `FUN_08907300` start / `FUN_08908628` per frame) [C]
`FUN_08907300(net, seconds)`: sets magic **0x12345** (`+0x1690`), clears a 0x40-byte table (`+0x1694`, 16 words). Channel 2 (port 0x66, `+0xDC8`, PTP object `+0x1098`).
Guests send the 4-byte magic to the host; the host receives one word per member into the table, then sends the whole **64-byte table** back (`FUN_089067D8(..., 0x40, 0)`);
every guest receives it. A side is "ready" when all `+0x804` words equal 0x12345: owner slot `+0x34` (all ready) otherwise owner event `4`; timeout -> event `3`. This is the "4-byte hello + 64-byte answer" of the traces.

### Starting the fight (`FUN_08907000`) [C]
Called from `FUN_0888C4C8` when `bs+0x4C == 5`, only if the net state is 6, with the member ids of the two fighters `FUN_088F7030(0, seqA)` and `FUN_088F7030(1, seqB)`
(`seqA/B = DAT_089D8508 +0x2A05 / +0x2A12`, the current fighter index of each side). It builds the **fighter MAC list** (the two members) and the **watcher MAC list**
(every other member) and hands them to the pad exchange object (`FUN_0890C43C(+0x10D8, hostFlag, hostIdx, fighters, n, watchers, m)`), then `FUN_0890C640` starts it.
`FUN_08B13484` (battle overlay) restarts the session when the pad combination `0x100|0x200|8|1` (Select + Start-like chord, `FUN_089C5AA8`) is held while waiting [C by mask, G meaning];
`FUN_08B13678` does the same for owner code 5 (connection lost).

### Results back into the scene (`FUN_088F75FC`) [C]
After the exchange the scene copies the block into its own per-side tables: for each side, `result + 0x48 + side*0xEA8` gets the count of used slots, the 0x1C-byte side record, and for
each used slot an entry `{short 6, short seat}` at `+0x20 + slot*0x2E8`; the member entries go to `result + 0x1D98 + i*0x168` (0x168 = 8 + 0x154 + 0x10, header fields then the 0x154 blob).
The sequencer builder then uses source type **6** (`FUN_0891E8A4`, `FUN_0891CFC4`) to read slot `n` of side `s` directly from the block.

## 6. Flow of one online Group Battle, as far as the code shows
1. Net init `FUN_0890E61C`; adhocctl session `FUN_0890E7D8` (`DAT_089D8360`) [C].
2. Host: `FUN_088F8578` builds the 0x1258 block from the save (profile `FUN_088F58C4`, history list, masks) and `FUN_089098DC` creates the adhocctl group `LOBBY<n>`, then `FUN_08909984`
   starts matching with the block as hello data. Guests: room search (section 4) + matching join with their own block as the request data [C].
3. UI: accept / deny / cancel / leave through the owner vtable events of section 1 [C names; the UI code itself is in the menu overlay, G].
4. `FUN_088F6798` allocates the setup block, `FUN_088F68E8` starts the net object (`FUN_0890E888` creates it, `FUN_08906E08` connect handshake with the member list); the screens call
   `FUN_088F6FFC` to put members into the 2 x 5 slots and each member's `FUN_088F6D80` / `FUN_088F6A58` to write their own slot record(s) [C functions, G who calls them].
5. `FUN_088F6A24(seconds)` -> state 8 (token / upload / block download), then `FUN_08907300` -> state 9 (ready barrier), then the sequencer is filled from the block (source type 6)
   and the battle starts (`FUN_0888C4C8` -> `FUN_08907000` -> pad exchange, `multiplayer.md`).
6. After the fight `FUN_0892A958` ("MULTI_LOBBY_CONTINUE" screen) rebuilds the member MAC list from the net object and passes `+0xAE8` of it (the pad-exchange side data) to the menu overlay `FUN_08A6F998`
   to return to the room [C addresses, G purpose].

## Unknowns
- The menu overlay's own lobby screens (room list, create / join, member list, chat): not in the Ghidra export; their address range and the exact calls into the facade are unknown.
- Which functions fill the setup-block **header** (member entries at `+8`, side records at `+0x6D4`) and write `DAT_089D7F38+0` / `+2` / `+4`: only the reader `FUN_088F75FC` is known.
- Meaning of most profile-record fields (section 2) and of the four words at room entry `+0x1258`; whether the three bytes at 0x1249 really overlap the second mask (section 2 table).
- Exact use of channel 1 (port 0x65) of the battle net object; which rooms use matching mode `{3,1,2}` P2P (mode 0) vs host / client; `FUN_0890A4E0` and the `0x0890B824 / 0x0890BF94` helper classes (0x138 / 0x110 bytes) that `FUN_08906C98` / the net object sets up per member.
- The 8-byte constants at `0x089CCE18` (read as zero in the static image; probably overwritten at run time), the group-number argument of `FUN_089098DC`, and the meaning of the `0x555` token.
- Whether the numbers in the 20 KB trace blocks equal 0x1548 / 0xDBDC messages exactly: needs a `PSPRECOMP_NET_TRACE=1` log with sizes next to this layout.
- Mode id for the lobby fights is 5 by runtime evidence; the mode-1 / sub-mode-3 claim elsewhere should be re-checked (section 0).

## Update (menu overlay read, see [menu-comm.md](menu-comm.md), section 8)
- Menu lobby screens: read. Setup-block header / member entries / team names: written by the menu function `FUN_08AB78E8` on the host through `FUN_088F6E20 / 6E44 / 6EB0`.
- Group-number argument of `FUN_089098DC` = lobby number `DAT_09B6D848` (0..15, group `LOBBY%d`); the 10-member Online Lobby (`MULTI_LOBBY` app) uses group `MLOBBY` and `FUN_0890A4E0` (max 10 members, 0x970 info record).
- Channel 1 (port 0x65, `net+0xAE8`) = message channel of the room view `FUN_08A6F998` (EBOOT `0x08904C08-0x089050F8`), used between fights.
- Profile-record fields: menu-comm.md section 9.
- The `0x08A11ED8` white screen: a missed 6-instruction leaf (`S+0xD80 |= 4`), the fade-out callback of class D screens.
- Mode 5 is hard-coded by `FUN_08AB74FC` for online starts (not taken from table `0x08AA3F30` = {4,4,8,5,5}).
