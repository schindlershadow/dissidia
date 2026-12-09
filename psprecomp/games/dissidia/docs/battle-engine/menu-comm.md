# Communications menu apps (menu overlay): lobby app `LBY`, `MULTI_LOBBY`, hand-off to the battle

Written 9 Dec 2026 from the fresh Ghidra export of the **menu overlay** (`~/dissidia/ghidra_out_menu`, read with
`DISSIDIA_GHIDRA_OUT=~/dissidia/ghidra_out_menu python3 tools/gh.py ADDR`; note that export names are lower case hex, so `-g` regexes must be lower case) and the
overlay image (`~/dissidia/work_tsgen6/overlays/menu/data_sections.cpp`, segment `0x089DD4C0`, for vtables and tables).
Tags: **[C]** confirmed from the code read (address given), **[G]** guess. The menu overlay shares `0x089DD4C0+` with the battle overlay: every address
`0x089Exxxx..0x08B5xxxx` here is a *menu* function. EBOOT / shared functions (`0x0888xxxx-0x089Cxxxx`) are as in [lobby.md](lobby.md) and
[multiplayer.md](multiplayer.md). No text pak (`mess_pk_network_0`, `mess_pk_multi_lobby_0`) is available here, so **screen names are inferred from behaviour** [G];
the on-screen names the user knows from play ("Group Battle", "Online Lobby", "Create Room", "Search for a Room") are matched below only where the code allows it.

## 1. Entry: which start-menu entry runs which app [C]
Start menu (`FUN_089E4A60` region, items written to `DAT_09B6D838` at `0x089E0000.c:2401-2452`): the **Communications column** (category `+0xA88 == 2`, items 0..4) selects

| item | `DAT_09B6D838` | enter (`FUN_089E0CEC`, `FUN_089E0D94` is the same switch) | app / screen class |
|---|---|---|---|
| 0 | 6 | `FUN_088ECF90(); FUN_0890E61C(); DAT_09B6D848 = 0; FUN_08A1B278(lobbyApp, 0, 0)` | `LBY` app, mode 0, screen class A |
| 1 | 7 | `FUN_088ECF90(); FUN_0890E61C(); FUN_08A6CF2C(DAT_08A6D710)` | **`MULTI_LOBBY`** app (section 6) |
| 2 | 8 | same prologue, `FUN_08A1B278(lobbyApp, 2, 0)` | `LBY`, mode 2, class A |
| 3 | 9 | same, `FUN_08A1B278(lobbyApp, 4, 0)` | `LBY`, mode 4, class C |
| 4 | 10 | same, `FUN_08A1B278(lobbyApp, 5, 0)` | `LBY`, mode 5, class D |

(`FUN_0890E61C` is the net init of lobby.md section 1: `sceUtilityLoadModule`, `sceNetInit`, task `NETWORK_MANAGER__Update`. Every Communications entry calls it, every other start-menu
entry never does. `FUN_089E3DB8` (the start menu's own "enter") calls `FUN_0890E704` = net teardown first, so **returning to the start menu always shuts the net layer down**.)
Which item carries which printed name is unknown (texts not available) [G]. By behaviour (sections 3-4): item 0 / 2 open the room-based **Group Battle / Duel** lobby, item 1 is the
10-member **MULTI_LOBBY** ("Online Lobby"), item 3 and 4 are profile / record screens (class C, class D with "DISCOVER").
The `DAT_09B6D848` that these entries zero is the **lobby (group) number**, see 3.3.

## 2. The `LBY` app: object, tasks, glue states [C]
Singleton `DAT_08A23FF0` (app object `A`), started by `FUN_08A1B278(A, mode, x)`: sets `DAT_09B6D840 = DAT_09B6D844 = mode` (call with 7 means "return from a battle": mode 1, or 2 if the
previous mode was 2; call with 8 = mode 0 and `DAT_09B6D860 = 1`), `DAT_09B6D85C = x`, then registers the task pair `FUN_08A1B3CC` (init -> `FUN_08A20AE8`) and `FUN_08A1B3EC` (exit -> `FUN_08A20F90`)
and the per-frame task `FUN_08A1B40C -> FUN_08A1B1F0` (task name "Update").

* **Init** `FUN_08A20AE8`: heap `LBY__BUF` (0x270800, `FUN_08A1B33C`), big state struct **`S = A+0x154`** (0x25CD0 bytes), text pak `mess_pk_network_0.bin`, then `FUN_08A1CBC4` creates the net objects (below).
  `S+0xD84` = mode (`DAT_09B6D840`), `S+0xD88` = next screen, `S+0xD8C` = argument for it.
* **Per frame** `FUN_08A1B1F0`: jumps through the 10-entry member-pointer table `0x08A23FF4` indexed by `S+0xD7C` (the **app state**), then `FUN_08A1D0C4` (net poll, section 3.1).

| app state `S+0xD7C` | function | what it does |
|---|---|---|
| 0 | `08A1B42C` | start: build own profile row (`FUN_08A1C07C`) -> state 1 |
| 1 | `08A1B464` | create screen object `table[S+0xD84]` (table `0x08A23A84`, section 2.1) -> state 2 |
| 2 | `08A1B4BC` | step the screen (vtable `+0x14` returns a result code, 0 = still running); on a result: destroy it and switch on the code (2.2) |
| 3 / 4 | `08A1B6DC` / `08A1B734` | same as 1 / 2 but for a *sub-screen* `table[S+0xD88](S+0xD8C)` (result code ignored, back to 1 when done) |
| 5 | `08A1B7C4` | leave: wait until no dialog is open (`FUN_08A1D90C` not 1 / 3) and `FUN_08A1DA90` (room object not active), free the 27 text objects, -> 6 |
| 6 | `08A1B8C8` | wait for the save-data busy flag, then end the task (-> exit task `FUN_08A20F90`) |
| 8 / 9 | `08A1B938`, `08A1B9C0` | variant leave (text frees) and the system-error screen (`FUN_08AF3130`) |

### 2.1 Screen classes (factory table `0x08A23A84`, indexed by mode) [C]
| mode (`S+0xD84`) | class | size | vtable / step | states (table) | role [G] |
|---|---|---|---|---|---|
| 0, 1, 2, 7 | **A** `FUN_08A0E368` -> ctor `08A0E220` | 0x1330 | `08A11510`, step `08A0E2E0` (state `+0xFD0`, result `+0xFDC`, arg `+0xFCC`), 16 states `0x08A11E58` | `0E3C0 0C354 0C38C 0C3C4 0E674 0E98C 0C5B4 0D67C 0F1BC 108A4 10BA0 0D9B4 10F04 0DB90 0DD48 0DD88` | the **room lobby** (lobby number, room list, room screen, host options) |
| 3 | B `08A19774` -> `08A19638` | 0x17C0 | `08A1AB08`, step `08A196EC` (state `+0x10E8`), 4 states `0x08A1B1A8` | `18F7C 1A4A8 19258 19308` | offline profile / record viewer (`FUN_08A1D90C`, no net: `FUN_08A1CBC4` skips the net setup when `DAT_09B6D840 == 3`); **no static caller passes mode 3** |
| 4 | C `08A25A38` -> `08A258F4` | 0x2900 | `08A28560`, step `08A259B0` (`+0x1E6C`), 4 states `0x08A28B24` | `26EC4 271B0 248DC 2498C` | record list / profile screens (item 3) |
| 5 | D `08A13F0C` -> `08A13DB0` | 0xF70 | `08A15A88`, step `08A13E7C` (`+0xC8C`), 16 states `0x08A15F90` | `1400C 12140 142AC 12184 14724 12214 122B4 14A0C 1230C 14D18 14F38 131B0 12374 1269C 12914 129B4` | history / friends list + **DISCOVER** (`FUN_08A12D1C` builds the `DISCOVER` object, section 5), checks the WLAN switch (`FUN_08A1D29C`) |
| 6 | E `08A17688` -> `08A17540` | 0xD90 | `08A181E0`, step `08A17600` (`+0xC80`), 4 states `0x08A18938` | `163E4 176E0 1663C 166B0` | detail / profile card of one member (reached with result code 2) |

### 2.2 Screen result codes (`FUN_08A1B4BC`) [C]
`2` -> sub-screen `S+0xD88 = 6` (class E, state 3); `3` -> leave with flag `S+0xD80 |= 1` (= return into the character-select family `FUN_08A86A2C(app,3)`, see exit); `4` -> leave to the
start menu; `5` -> leave + `FUN_08A1DA4C` (stop the room object: `FUN_088F7988`, `FUN_08900BE4(DAT_089D8140)`); `6` -> `FUN_089E1014(startMenu, 0)`, mode 0, back to state 1; `7` -> `FUN_089E1014(…,2)`, mode 2
(also copies `DAT_09B6D840/44 = 2`); `8` -> `FUN_089E1014(…,3)`, mode 4; anything else (1) -> leave, and if `*DAT_089D7280 == 0` (WLAN switch off) `S+0xD80 |= 0x10`.
(`FUN_089E1014` only sets the start menu's cursor, so the Communications screens go back to the menu column they came from.)

### 2.3 Flags [C]
* `S+0x8E60` (**net flags**): bit0 room object alive / joined (`FUN_08A1D8E4` tests it), bit1 "I sent a join request", bit2 "incoming request popup shown" (`FUN_08A1DD64`), bit3 "connected, link up",
  bit4 "net session (`FUN_088F68E8`) started", bit5 **battle start requested (Group Battle)**, bit6 room list changed, bit7/0x400/0x100/0x800 dialog open / done, bit9 (0x200) "start in progress",
  bit12 (0x1000) "request snapshot valid", 0x2000 busy, 0x10000 "request denied".
* `S+0xD80` (**screen flags**): bit0 -> return into `FUN_08A86A2C(…,3)` on exit, bit1 -> **duel start requested**, bit2 popup done, bit4 WLAN off, 0x8000 dialog.
* `S+0x6968` net UI state (written by the listener callbacks): 0 idle, 1 waiting for a dialog, 3 in room / idle, 5 incoming request, 6 request sent (`FUN_08A1DAB0`), 7 connected, 8, 9 (start pressed, flag 0x20), 0xD error dialog.
* `DAT_09B6D858` = "battle start in progress" byte (set by `FUN_08A1C88C`).

## 3. Net layer glue in the `LBY` app [C]
### 3.1 Objects created by `FUN_08A1CBC4` (init, unless mode 3)
1. `S+0x6960` = heap block 0x31970 bytes, `S+0x6964` = **room object**: ctor `FUN_088F7834(room, listener = A+0x15C)` (lobby.md section 3: room class + facade; `+0x14C70` = the UI listener).
2. The adhocctl session `DAT_089D8360` gets a listener node (`A+0x16C`, vtable slot `+8` -> `FUN_08A20ACC -> FUN_08A1CA60(A, errorCode)`: stores the PSP error code in `S+0x25B80` and shows the system error dialog,
   `S+0x6968 = 0xD`; e.g. the PSP adhoc error `0x80410B03` is raised by `FUN_08A20414`).
3. `FUN_088F78B0(room, heap)`: creates the matching instance (`FUN_08909758` with the port from `FUN_0890E9BC`).
4. `FUN_088F6798()` (allocates the 0xDBDC setup block and the slot table, **and creates the battle net object `DAT_089D8364` via `FUN_0890E888`, owner `+0x1660 = &DAT_09B69AFC`**) and `FUN_088F707C(A+0x164)`
   (the UI's listener for the setup module: events 1..5 of the net object are forwarded by `FUN_088F70A8 / FUN_088F7108` to its vtable slots `+0x1C / +0x24`).
Per frame `FUN_08A1D0C4`: `FUN_088F795C(room)` (room update + `FUN_088F8984`), and if the room list changed `FUN_08A1CF60 -> FUN_08A1CD14` refreshes the UI rows.
Teardown `FUN_08A1D134` (exit task): `FUN_088F7920(room)`, `FUN_088F6860(flag)` with `flag = (S+0x8E60 & 0x20)` (battle start: keep the net object, setup block and slot table; otherwise
`FUN_0890E948`, free the block and table), unlink the listener node, free `S+0x6960`.

### 3.2 UI listener vtable `0x08A23410` (the room facade calls it; slot numbers = the facade slots of lobby.md section 1) [C]
| slot | thunk -> function | facade source | effect |
|---|---|---|---|
| `+0x0C` | `08A20998 -> 08A1C3FC` | `088F80A8` | `S+0x8E60 |= 1` (in a room); lobby number < 8: `FUN_08900BE4(DAT_089D8140)` (clear the rule record), >= 8: `FUN_08900B7C(DAT_089D8140)` (pick a random special rule from `FUN_0890115C(.,4)`, set record flag bit0, stamp the time) + `FUN_08A207B0(A,0)`; `S+0x6968 = 3` |
| `+0x14` | `08A209B4 -> 08A1C480` | `088F80E0` (search ended) | clear bit0 / 0x200; state 4 -> 1, 7 -> 8 |
| `+0x1C` | `08A209D0 -> 08A1C504(roomIdx)` | `088F8118` = matching event 2 (join request) | copy the requester's room entry (0x1270) to `S+0x7BE0`, name (0x18) to `S+0x25B64`, flag 0x1000 -> the room screen shows the accept / deny popup (`FUN_08A1CF60`: state 5) |
| `+0x24` | `08A209EC -> 08A1C5C4` | `088F8254` (event 3 leave) | clear bit1, state 3 |
| `+0x2C` | `08A20A08 -> 08A1C5F0` | `088F828C` (event 4 denied) | if bit1: `|= 0x10000` (shows "denied"), state 3 |
| `+0x34` | `08A20A24 -> 08A1C628` | `088F82C4` (event 5 cancelled) | clear bits 2 / 12 / 13, state 3 |
| `+0x3C` | `08A20A40 -> 08A1C654(idx, mac16, info)` | `088F82FC` (event 6 accepted / peer message: MAC, 8-char name, flag) | copy the host's room entry to `S+0x6970`, the 16-byte key (6-byte MAC + name tail + **byte 15 = "I am the lower MAC / host" flag**) to `S+0x8E50..0x8E5F`; if that byte is 0 copy two halfwords (the joined room's max / mode) to `S+0x25B5C`; clear bits 1,2,9,16; connected: `|= 8`, state 7 (or 3 if bit 9) |
| `+0x44` | `08A20A5C -> 08A1C7E8` | `088F8454` (event 7 established) | clear 0x200, open the "connection established" dialog (`FUN_088B1354(DAT_089D727C, 2, FUN_08A20688,…)`), state 1 |
| `+0x54 / +0x5C / +0x64` | `08A20A94 -> 08A1C88C`, `08A20AB0 -> 08A1C8DC`, `08A20A78 -> 08A1C910` | further facade events | `1C88C`: clear bits 3,4 and set bit5 (**start**), `DAT_09B6D858 = 1`, state 9; `1C8DC`: clear 3,4, state 0; `1C910(code)`: dialog by code 0 / 1..3 (leave / lost), state 1 |
`S+0x8E5F == 1` therefore means **"this PSP is the host"** (lower MAC) and is used for `FUN_088F68E8`'s `ownId` and for the host flag handed to the battle (4.2).

### 3.3 Lobby number, room creation [C]
`FUN_08A1D964(A, n)` (class A state 0 / 4 / 5 ...): if no room object is active: `FUN_08A1CB58(A)`, `DAT_09B6D848 = n`, clear the room flags, **`FUN_088F8578(room, n)`** = the host creates the room, and `n` is the
**group-number argument of `FUN_089098DC`** = the number in the adhocctl group name `LOBBY%d` (lobby.md section 2): [C] it is `DAT_09B6D848`. The player chooses it in class A state 3/4: two selectors (`FUN_088D46E4`), index
0..15 (two columns of 8) and a page value `n >> 4`; the entries (see 2.1) zero it. `n < 8` plain lobbies, `n >= 8` lobbies with a **random special rule** (3.2 `+0x0C`) [C code, G naming].
Search / join (guest): class A shows the room list (`S+0x2BC0`, 25 rows of 0x24C, built by `FUN_08A21530` from the room entries), a join is `FUN_08A1DAB0(idx, flagBit0, character)`: `FUN_088F7A70(room, idx, &S+0x25B5C)` =
select-target with the guest's own block; `S+0x25B5C` bit0 = "group join", bit1 + `S+0x25B5E` = chosen rule / entry; state 6. The host accepts / denies from the popup (state 5).
Leaving / cancelling: `FUN_088F7B4C / 7B68 / 7B84` (cancel, start, stop matching), `FUN_08A1DA4C` stop the room (`FUN_088F7988`, `FUN_08900BE4`).
Start of the net session: `FUN_08A1DF84` -> **`FUN_088F68E8(&S+0x8E56, &S+0x8E50, 1, S[0x8E5F] != 1, 0, isNonFat && S[0x7BBC])`**: the peer key, the MAC, 1, `ownId = 0` for the host / 1 for the guest, flag 0,
non-fat flag (`FUN_089C5808`), then `S+0x8E60 |= 0x10`. State `FUN_08A1DE54`: stop the session `FUN_088F69F8` (`FUN_08906F6C`) when bit5 was set, wait until bit9 clears.

### 3.4 Rules / judgment chosen by the host [C code, G meaning]
The host's room screen (class A states 8, 12; `FUN_08A1D350 = DAT_089D8140+0x1C & 1`) toggles a **"judgment" variant** (text ids 7 / 8 / 9 / 10 depending on `FUN_08A1D350` and `DAT_09B6D859`).
The record is `DAT_089D8140` (the event / rule record, modes.md mode 10): `FUN_08900C04(rec, 7, ruleA, ruleB)` selects a type-7 rule from the table `FUN_088B37C0(7)` with the up-to-3 variants listed by
`FUN_0890119C / 089012BC`; `FUN_08A207B0(A, i)` does it for choice `i`. Bit0 of `rec+0x1C` = the variant flag that the battle reads (`bs_set_mode` mode 5 uses rule kind 6 when it is set, modes.md). It is also copied into the
setup block (`FUN_088F6D80` instead of `FUN_088F6A58`, 4.3). The same bytes are held in `DAT_09B6E052..055` of the party record (4.3).

## 4. Hand-off to the battle [C]
### 4.1 Leaving the lobby app (`FUN_08A20F90`, exit task)
* `S+0x8E60 & 0x20` (**Group Battle**): `FUN_08A9CC78` (or `FUN_08A9CD44` when `S+0x25B5C & 1`) with the 0x1A-byte room name (`S+0x25B64`), the 0x1258 room block (copied `S+0x6970`, 0x24B x 8 bytes), the 6-byte MAC list
  `S+0x8E50..55` and `bVar10 = (S[0x8E5F] != 1)` = **"guest"**. They call `FUN_08A97E34(app 0x08AA3F44, kind 3, sub 0 / 1, guest, 0)` and store the room name in `DAT_09B6EFB8` and the MAC in `DAT_09B6F184..89`.
* `S+0xD80 & 2` (**duel**): `FUN_08A97EFC(app, word, name, 0xD4-byte entry)`: `DAT_09B6EFB4 = word`, name -> `DAT_09B6EFB8`, 0x1A8 bytes -> `DAT_09B6EFD4`, then `FUN_08A97E34(app, kind 2, DAT_09B6EFD4 != 0, 0, 0)`.
* otherwise: `DAT_09B6D85C == 1` -> `FUN_08ABC158(app, 1, 1, 6)`; else `FUN_089E0BDC(startMenu, 0)` (bit0 of `S+0xD80`: `FUN_08A86A2C(app, 3)`).
The room, setup block and slot table survive for the battle only in the first case (3.1 teardown).

### 4.2 The shared battle-prep app (`DAT_08AA3F44`, scene kinds) and the mode table
`FUN_08A97E34(app, kind, a2, a3, flag)`: `DAT_09B6EFB0 = kind`, `DAT_09B6F17C = a2` (if >= 0; "+460"), `DAT_09B6F180 = a3`, `DAT_09B6F450 = flag`. Table **`0x08AA3F30` = {4, 4, 8, 5, 5}** (kind -> battle mode), as in modes.md.
Kinds from the Communications apps: **kind 2** (`FUN_08A97EFC`, duel from the lobby) -> mode 8, **kind 3** (`FUN_08A9CC78 / CD44` sub 0 / 1 from `LBY`, `FUN_08A9CE10` sub 2 from `MULTI_LOBBY`) -> mode 5.
In the prep app (`S' = app+0x154`) `S'+0x81B4` flags: bit0 **online**, 0x20 1-vs-1 duel party, 0x40 group (5 slots per side), 0x80 "continue" (re-entered after a fight), 0x10 "setup sent",
0x1000 / 0x2000 transfer states. The party-setup object `P` (`app+0x894`, ctor `FUN_08AB7644`, called from `FUN_08A9C068` with kind 0 local / 1 duel / 2 group, `DAT_09B6EFB0` pointers and the six host MAC bytes) owns the net work:
 * ctor: `P+0x2C` flags (0x10 / 0x20 / 0x40 = kind), `FUN_088F707C(P+0xC)` (becomes the setup module's listener), `FUN_088F70A8 / 7108` (flush pending events), listener node `P+0x18` on `DAT_089D8360`; for online it
   creates an embedded **MULTI_LOBBY room view** (`FUN_08A6F940 / 08A6F998(P+0x14, name, DAT_089D8364+0xAE8, heap, macList, n)`, flag 4) so the room stays visible while the parties are chosen.
 * `FUN_08AB4930(P)`: after a fight (flag 0x80) `FUN_08907300(DAT_089D8364, 0x32)` = **ready barrier with a 50 s timeout** (lobby.md section 5), `P+0x30 |= 0x20`.
 * **`FUN_08AB78E8(P)`** (called by the prep screens `FUN_08A9E5E0`, `08A9F190`, `08A9F904` when `FUN_08AB5F14(P)` (flag 0x100 = the host / all parties confirmed) is 1): the **only writer of the setup-block header**, see 4.3.
 * `FUN_08AB5FA8` = `FUN_088F69F8` (stop session `FUN_08906F6C`), used on cancel (`FUN_08AA1C1C`).
Finaliser **`FUN_08A9D72C`** (prep app exit): `FUN_08A9C490`, builds the sequencer lists from the confirmed parties (`FUN_0891B8C0 / 0891B96C`), then
* not started (`cVar1 == 0`): kind 3 with `+460 == 2` -> `FUN_08A6CF2C` (back into `MULTI_LOBBY`); kind 2 / 3 -> `FUN_08A1B278(A, 7, 0)` (back into `LBY`); else start menu.
* started and online (`S'+0x81B4 & 1`): **`FUN_08AB74FC(iVar4)`** = `FUN_088F6FB0()` (sequencer init `FUN_0891B8C0(DAT_089D8508, &DAT_089CCDB8)` + `0891B96C`), `FUN_08889ED4(2, FUN_08AB74E0, 1)` (phase-2 / "leave" callback: **`FUN_08AB70BC` = `FUN_0890E704` net teardown + `FUN_089E0BDC` start menu**),
  `FUN_0888964C(bs, 5, slot, 0, 0)` and `FUN_08889808(bs)`: **mode 5** is hard-coded here, not taken from the table; `iVar4 = FUN_08AB47BC(P)` = the player's own slot.
* started and offline: `bs_set_mode(table[kind])`.
After the fight the EBOOT's default phase callbacks re-enter via `FUN_08A97FA4` (modes.md) with kind 3 (mode 5) / 2 (mode 8): the prep app then comes back with flag 0x80 and `FUN_08AB4930` re-runs the ready barrier.
The Party Battle result screen (`FUN_08B57A50`, `PARTY_BATTLE_RESULT`) has an online path (flag `+0x48 & 4`): `FUN_08907300(net, 0)` then waits; if the link is down for twice `DAT_089C9F54` it calls `FUN_08906F6C` and leaves.

### 4.3 Who fills the setup block [C]  (answers an item of lobby.md "Unknowns")
`FUN_08AB78E8(P)` runs on **every** member (host and guests):
1. For each of the 5 slot entries of the shared party record `DAT_09B6E056 + member*0x3A + slot*6` of the *own* side-table (`DAT_09B6E056`: 2 sides x (5 x 6-byte entries + 0x1A-byte **team name** + 2 pad) = 0x3A stride) whose first byte == own member id
   (`FUN_08AB6D58(P)+0x210`) and whose second byte (character id) is > 0: write the 0x1548-byte slot record with `FUN_088F6D80(side, slot, charId, seatCode, 0)` if `DAT_089D8140+0x1C & 1` (judgment variant: also copies the rule record `FUN_08900CBC`, byte `+0x774` = rule byte, `+0xA76 = 1`),
   else `FUN_088F6A58` (same without the rule data). `seatCode` (third byte of the entry) becomes slot byte `+0x1544`.
2. **Host only** (`own id == 0`), all through the EBOOT setters:
   * `FUN_088F6E20(&hdr)`: block `+0x000` u16 = **`(P+0x2C & 0x20) == 0`** (0 = duel, 1 = group; the "battle kind" `FUN_088F75FC` reads), `+0x002` u16 = **`DAT_09B6E050`** (party format byte of the party record: 0 / 1 / 2), `+0x004` u16 = `FUN_088F47E0(10) & 0xFF` (a per-id byte of the save, `DAT_089D712C+0x1DE04[10]`, or the id's table default; [G] a rank / level class) [C values];
   * `FUN_088F6E44(i, &entry)` for every member `i` (< 5, or 1 in a duel): **member entry** at block `+0x08 + i*0x15C` = `{u16 charIcon = FUN_08AB15EC(member,2), u16 P+0x80, u32 time (FUN_089C5FB8), 0x154-byte profile comment entry (FUN_0892A13C default, or the member's copy at P+0xAC + i*0x154)}`;
   * `FUN_088F6EB0(side, &name)` for sides 0 / 1: the 0x1C-byte **team name** record at `+0x6D4 + side*0x1C` (0x1A bytes from `DAT_09B6E056 + side*0x3A + 0x1E` + 2 zero).
3. Both: `FUN_088F6FFC(side, slot, member or -1)` for every (side, slot) (slot table), then **`FUN_088F6A24(0)`** = `FUN_089072DC(net, 0)`: start the setup exchange (state 8, lobby.md section 5) with timeout argument 0.
So the guests only upload their own slot records; the host additionally supplies header, member entries and team names [C]. Then the sequencer reads the block through source type 6.

## 5. DISCOVER (class C / D support) [C]
Class D allocates a `DISCOVER` heap (0x200000) and an object of 0x6B408 bytes: `FUN_08A28B74` -> EBOOT `FUN_08908960` (a **sceNetAdhocDiscover** session class, `FUN_08908A30 / 08908B58 / 08908C38 / 08908CD0 / 08908D30`, name string `DISCOVER`).
`FUN_08A2907C(obj, kind, ?, buf)` sends one of: kind 1 = own profile card (`FUN_088F58C4` profile record + the history list entries with `flags & 0xC == 0`: the same 0x1258-byte layout as the hello of lobby.md section 2, key u32 + 6-byte MAC + two `s16` per entry) , kind 2 = a caller-supplied 0xD61 x 8 = 0x6B08-byte buffer.
This is independent of the room code (own session, no `DAT_089D8364`).

## 6. `MULTI_LOBBY` app (start-menu item 1, the 10-member lobby) [C unless marked]
`FUN_08A6CF2C(A2)` (`A2 = DAT_08A6D710`) registers the tasks `FUN_08A6D284` (init `FUN_08A6CCA4`, heap `MULTI_LOBBY`, 0x270800), `FUN_08A6D2A4` (exit `FUN_08A6D3A8`) and the per-frame `FUN_08A6D2C4 -> FUN_08A6CFA8`.
Init: lobby object `FUN_08A6EB58 / 08A6EBDC` (0xA29C bytes: 16 lobbies x 0x970 info records, each = u16 count, s16 id, byte, 8 ASCII digits at `+0xB8C`, 10 member entries x 0xF0 (8-byte `FUN_08905848` handle + 0xE8 profile header `FUN_088F4B68` + flag)), screens
`FUN_08A745C4` (+0x148), `FUN_08A72428` (+0x184), `FUN_08A79C58` (+0x1B0, the screen manager `FUN_08A79D18 / 08A79E7C`), `FUN_08A6D718(DAT_08A6D7E0)` (shared list at `0x08A6D7E0`: it is the `FUN_08AB6D58` "current room" used by `P`),
`FUN_088F6798()` + `FUN_088F707C(A2+0x244)` (setup module and listener, same as `LBY`), listener node on `DAT_089D8360`.
Net: `FUN_08A6ED20(obj, host, id)`: **`FUN_0890E9BC()` port**, **`FUN_0890A4E0(room, DAT_089D8360, isGuest, max 10, port, 0x970, heap)`** (EBOOT class at `0x0890A4xx-0x0890AC..`: matching with room info record 0x970 bytes, max **10** members) and
the adhocctl group name **`MLOBBY`**: `FUN_0890A8C4(room, "MLOBBY", info, 0x970)` (host with the 0x970 record: members list + a random 8-digit tag from the LCG) / guest with a 0xF0 record (own player card; `FUN_08A6F76C` fills it via `FUN_088F58C4`).
Helpers `FUN_0890AA80 / 0890AB4C / 0890ABC4 / 0890ABE0 / 0890AC34 / 0890A470 / 0890A69C / 0890A984 / 0890ACD0 / 0890A7A8` = member list access, create / leave / event poll (`FUN_08A6F03C` copies the member entries, the lobby list of up to 16).
Exit (`FUN_08A6D3A8`, result in `A2+0x274`): `0` = back to the start menu (`FUN_08900C04` untouched, `DAT_089D8140+0x1C &= ~1`, `FUN_088F6860(0)` net objects freed, `FUN_089E0BDC`); `1` = start a battle: if `DAT_09B6E052 == 1`
`FUN_08900C04(DAT_089D8140, e053, e054, e055)` and `+0x1C |= 1` (judgment rule from the lobby), else clear; then **`FUN_08A9CE10(heap, ptr, 0,0,0,0)`** = prep app, **kind 3, sub 2** (`+460 == 2`): the net objects stay alive.
Returning from the fight / prep app without a battle comes back through `FUN_08A9D72C` (4.2). `FUN_08A6F998(obj, role, DAT_089D8364+0xAE8, heap, macList, n, continue)` is the **"MULTI_LOBBY_CONTINUE" room view** also embedded in `P` (4.2).

## 7. Disconnects, leave and watchers [C]
* Link lost during setup / ready: net-object owner events (lobby.md section 5: event 2 timeout, 3 ready timeout, 4 not ready, 5 connection lost) arrive at the listener installed by `FUN_088F707C` (`LBY`: `A+0x164`; `P`: `P+0xC`; `MULTI_LOBBY`: `A2+0x244`); `FUN_088F70A8 / 7108`
  flush the stored codes (`DAT_09B69B04`, `DAT_09B69B08`) once a screen is ready to show a dialog.
* In the lobby the PSP error / leave dialogs come from the adhocctl listener (3.1 item 2) and `FUN_08A1C910` (codes 0 -> "member left", 1..3 -> "connection lost" dialog, state 1).
* `FUN_08A1DDE8` (set `0x200`, and when the session is up and `0x8 / 0x10` hold sets `net+0x16E5 = 1` = **restart handshake**) is the "start" step while the link is being re-established; `FUN_08A1DEE8 / DF04` test the connected bits.
* **Watchers (members not fighting)**: the menu never distinguishes them: it puts *every* member into the slot table (`FUN_088F6FFC`); `FUN_08907000` (EBOOT, lobby.md section 5) derives fighters / watchers from the two fighter indices at fight start [C].
* Leaving a running match (pause menu "quit" / link loss in mode 5): battle-side hooks (multiplayer.md); the menu only sees the phase-2 callback `FUN_08AB74E0` -> `FUN_08AB70BC` (net teardown + start menu).

## 8. Unknowns of lobby.md settled here
| Unknown | Answer |
|---|---|
| Menu overlay lobby screens | this file (`LBY` app `0x08A1xxxx-0x08A2xxxx`, `MULTI_LOBBY` `0x08A6xxxx-0x08A7xxxx`, party setup `0x08AB4xxx-0x08AB7xxx`) |
| Who fills the setup-block header (`+0..+4`), member entries (`+8`) and side records (`+0x6D4`) | `FUN_08AB78E8` on the host via `FUN_088F6E20 / 6E44 / 6EB0` (4.3). `+0` = group flag, `+2` = party format byte, `+4` = `FUN_088F47E0(10)` |
| Group-number argument of `FUN_089098DC` | the lobby number `DAT_09B6D848` (0..15), name `LOBBY%d` (3.3). `MULTI_LOBBY` uses the fixed name `MLOBBY` |
| Channel 1 (port 0x65, `net+0xAE8`) | the **message channel of the room view `FUN_08A6F998`** (EBOOT `FUN_08904C08..089050F8`: 0x4000-byte buffers, 12-byte header + payload, per-member 0x1C-byte state, chained at `net+0x2D4`): lobby / room sync messages in `MULTI_LOBBY` and the prep screens while parties are chosen. Used between fights (sections 4.2, 6); not used by the setup exchange (channel 0) or the ready barrier (channel 2) |
| `FUN_0890A4E0` | the `MULTI_LOBBY` room class: matching with 10 members and a 0x970-byte info record (section 6) |
| Profile record fields | section 9 |
| Whether 0x1249 overlaps the second mask | not settled by the menu (it only copies the block) |
| `0x555` token | not touched by the menu |
| `0x08A11ED8` white screen in `multiplayer.md` | a 6-instruction leaf (`lw a0,[0x08A23FF0]; lw a0,[a0+0x154]; a1 = [a0+0xD80]; a1 |= 4; sw`) = `S+0xD80 |= 4`, directly after class A's state table. It is the **fade-out completion callback** passed to `FUN_08873D34(time, 3, &LAB_08A11ED8, …)` by class D states 2 and 13 (`0x08A142AC`, `0x08A1269C`) i.e. the Communications menu item 4. The recompiler missed the entry point (no `jal` to it): add `0x08A11ED8` as a function entry in the menu overlay |

## 9. Profile record (0x10A8 bytes, block `+0x08`), as read by the UI (`FUN_08A21530`, `FUN_08A1BF00`) [C copies, G meaning]
| Offset | Use |
|---|---|
| `+0x0C` u32, `+0x10` 6 bytes (+2) | key: id + MAC (UI row `+0x2BC4..CC`); compared by `FUN_088F5EA0` |
| `+0x1C` u32 | last-met time (sort key `FUN_08A1C208`), `+0x20` u32 second value |
| `+0x24` s16 | portrait / character icon id (clamped to `FUN_088CC22C()-1`), `+0x26` s8 background / title (clamped 0..7) |
| `+0x27` byte | flags: bit0 marked (favourite), bit1 / 2 / 3 -> row flags 0x10 / 0x20 / 0x40 (relationship kind), bit4 / 5 -> 0x200 / 0x400 |
| `+0x2C` u32 | 20 achievement / feature bits (UI array `+0x2DD4`) |
| `+0x30` 0x1A bytes | **player name** (13 UTF-16 chars) |
| `+0x4A` 0x98 bytes | **greeting / profile text** (up to 76 chars) |
| `+0xE4,+0xE6,+0xE8,+0xEA,+0xEC,+0xEE,+0xF0,+0xF2` s16 | **counters**: shown as `E4+E6` (cap 20000), `E4` (cap 9999), `E8+EC`, `EA+EE`, `E8+EA`, `F0+F2`, `F0` (each part capped 9999) [G: played / won totals, the second member of each pair = the counts since last upload] |
| `+0xFC` .. `+0xF54` (0xE58) | **party card**: 5 x 0x2D8 character cards (`FUN_088F51DC`: id, level, 4 equipment ids, ...), `+0xE28..` extra, `+0xE38` s32 count, `+0xE3C` 0x1A-byte **party name**; the single-character variant `FUN_088F51AC` |
| `+0xF54` 0x154 | comment entry (`FUN_0892A1E0` != 0 -> "has message", row halfword `+0x2C9A = 0`) |
Room entry (0x1270): `+0x1258` four words = rank-style counters from `FUN_088F6554` (copied to the row at `+0x2DE8..F4`; if the first two are non-zero the row flag 0x80 is set) [C], `+0x1268` state 1 = free, `+0x126C` valid.

## Open
* The printed names of the start-menu items and the exact per-state screen layout of classes A..E and `MULTI_LOBBY`'s screens (`FUN_08A79xxx`) are not worked out beyond the net calls above.
* The member-entry halfword `FUN_08AB15EC(member, 2)` and `P+0x80`, the exact meaning of `FUN_088F47E0(10)`.
* The listener slots `+0x54..` (`FUN_08A1C88C / 08A1C8DC / 08A1C910`) are labelled from their effect; the facade function that calls them is not identified.
