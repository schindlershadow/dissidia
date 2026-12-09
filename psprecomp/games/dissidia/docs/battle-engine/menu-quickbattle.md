# Quick Battle menu app (menu overlay): screens, option storage, hand-off to the battle

Written 9 Dec 2026. Source: the fresh Ghidra decompile of the **menu overlay** (`~/dissidia/ghidra_out_menu`, read with
`DISSIDIA_GHIDRA_OUT=~/dissidia/ghidra_out_menu tools/gh.py ADDR`), the overlay data segment
(`work_tsgen6/overlays/menu/data_sections.cpp`, one segment from `0x089DD4C0`), and the EBOOT decompile for the sequencer / referee.
**The menu overlay shares the address window `0x089DD4C0+` with the battle overlay: every address below `>= 0x089DD4C0` is a menu function
unless it says "battle ovl".** Tags: **[C]** confirmed from code / data read, **[G]** guess (names of screens, text meaning; no text pak was read).

Companion docs: modes.md section 1 (scene kinds, `bs_set_mode`), sequence.md (the match sequencer `*0x089D8508`), referee.md (judge, rule header),
ai.md section 6.1 (level / strength / type -> brain). menu-comm.md / menu-other.md (other agents) cover the Communications and the other apps.

## 1. The app object and how it is started

* Singleton app object `DAT_08AA3F44` (pointer in menu data; runtime-filled). Launcher **`FUN_08A97E34(app, kind, a2, a3, flag)`** stores
  `kind -> DAT_09B6EFB0`, `a2 -> DAT_09B6F17C` (only if >= 0), `a3 -> DAT_09B6F180`, clears `DAT_09B6F2A4 bit 0`, `flag -> DAT_09B6F450`, and registers
  the scene callbacks `FUN_08A98128` (init -> `FUN_08A9D0E8(app)`) and `FUN_08A98148` (exit -> **`FUN_08A9D72C(app)` = the finaliser**). [C]
* Callers (modes.md section 1): start menu entry 2 = `E34(app, 0, 0, 0, 0)` = Quick Battle **1v1**, entry 3 = `E34(app, 0, 1, 0, 0)` = Quick Battle **Party**;
  kinds 2 / 3 come from the Communications lobby. `DAT_09B6F17C` (called "+460" in modes.md) = **page variant**: 0 = 1v1, 1 = Party, 2 = Tournament (only with kind 3). [C]
* Scene kind -> battle mode table `0x08AA3F30` = **{4, 4, 8, 5, 5}** [C] (I re-read the five words from the overlay data).
* The per-frame update is `FUN_08A97DA8(app)`: it indexes the **state table `0x08AA3F48`** (53 entries of 8 bytes: `s16 this-adjust, s16 vtable-slot, u32 fn`;
  all adjusts are 0, so each entry is a plain `void fn(app)`) with the state word in the screen block (`screen+0x910`), calls it, then `FUN_08A9C140(app, 0)`
  (per-frame online / network extras for the flag bits `0x20 / 0x40 / 0x80`). [C]
* Init `FUN_08A9D0E8`: allocates a `0x93BC`-byte **screen block** (`app+0x154`, called `screen` below), sets `screen+0x8048 = 1`, `+0x804C = 0x1F` (player character
  default), clears `+0x970` (party flag), zeroes the round blocks (`FUN_08A9BDE0`), `+0x914 = 2` (next state), `+0x8050 = (kind == 2) ? DAT_09B6EFD8 : 0`,
  loads the text pak `text/JP/mess_pk_chara_select_0.bin`, and for `kind == 3` sets the online flag word `+0x81B4` (bit0, plus `0x20` = comm 1v1 variant, `0x40` = comm party,
  `0x80` = comm tournament, chosen from `DAT_09B6F17C = 0 / 1 / 2`). For the offline Quick Battle `+0x81B4 == 0`. [C]

### Screen block fields used here [C unless tagged]
| Offset | Meaning |
|---|---|
| `+0x000` | work heap (0x40000) |
| `+0x004` | UI work (`FUN_088D38F0`), `+0x404` second UI work |
| `+0x884` | text pak handle |
| `+0x910` | **current state** (index into the 53-entry table); `+0x914` = **next state** (set by a leave state, consumed by the "resume" state); `+0x918` / `+0x91C` / `+0x920` transition bookkeeping: `+0x91C` bit 0 = fading, bit 2 = fade done, bit 3 (8) = "preview with rule copy A", bit 5 (0x20) = "preview B" (see 5.4) |
| `+0x924` | byte, "returning from preview" (state 0 re-uses it to skip the first fade) |
| `+0x928 / +0x92C` | the character-select object (`FUN_08A80D24` / `FUN_08A80D8C`), used for **both** the player and the CPU character screens |
| `+0x970` | byte: 1 = Party page is active (set in state 2 when `DAT_09B6F17C == 1/2`) |
| `+0x974 / +0x978` | the **setup page widget** (0x1EEC bytes, ctor `FUN_08AA4FF0`; `+0x978` is the typed pointer) |
| `+0x804C` | **player character** chosen on the first character screen (default 0x1F) |
| `+0x8050` | **CPU character** chosen on the CPU-select screen (0 for kind 0 until picked) |
| `+0x8048` | copy of `+0x804C` for the preview launcher |
| `+0x8058` | byte **go flag**: 1 = "Enter Battle" was confirmed, 0 = the app was left / cancelled. Read by `FUN_08A9D72C` and state 48 |
| `+0x805C` | 0xC8000 buffer for the preview launcher |
| `+0x8060` | 0x154-byte **copy of the selected rule slot** (see 4.3) used by the preview launcher |
| `+0x81B4` | online / variant flag word: bit0 = online lobby route, 0x10 = leave-pending, 0x20 / 0x40 / 0x80 = comm 1v1 / party / tournament, 0x100 / 0x1000 / 0x1000000 / 0x8000000 = setup-page button handshake bits |
| `+0x82E8` | **party request block** (0x7C8 bytes; copied into the party list builder, see 6) |
| `+0x9C4 + i*0x16DC` | **round block i** (i = 0..4; 0 = the only one used by 1v1): 0x16DC bytes, the setup page's whole option state (section 4) |
| `+0x1F44` | word, **index of the "active rule cursor"** returned by `FUN_08AA55CC` (widget `+0x1DF4` = focused row) |
| `+0x1F48 / 49 / 4A` | = round block `+0x1584 / 85 / 86`: resolved stage cursor / resolved judgement index / rule cursor |
| `+0x1F4C` | = round block `+0x1588`: the 0x154-byte rule slot copy |

## 2. State machine (table `0x08AA3F48`)

Screens are built from **groups of four states**: *enter* (N), *loop* (N+1), *leave / fade out* (N+2), *resume* (N+3). A resume state is either a real function or the
16-byte stub `{a0 = app->screen; a1 = screen+0x914; screen+0x910 = a1}` = **"state = next"** (the entries that Ghidra shows as "not found": `0x08A988A8`, `08A98998`, `08A98D10`). [C]
Common helpers: `FUN_08AA1C1C` = **online watchdog** (returns -1 offline; online it returns 1 when the net layer asks to leave, which makes every loop state start its exit fade; corrected in section 15), `FUN_08A9A460` = "character-select object returned a result", `FUN_08A9BEA0` = per-frame UI tick,
`FUN_08A9C538`, `FUN_08A9C55C/5A0` (background / music cue), fade = `FUN_088D54DC` + `FUN_08873D34/DB0`.

| State | Fn | Role |
|---|---|---|
| 0 | `08A9DA38` | **init**: opens the transition layer, clears `+0x91C / 0x92C / 0x978 / 0x9B0 / 0x9B8 / 0x802C / 0x8044 / 0x9C0`; goes to `+0x914` (= 2), or to 1 when `+0x81B4 & 0x80` |
| 1 | `08A98188` | online only: wait for the net layer, then `state = +0x914` |
| 2 | `08A9DD14` | **route** by `DAT_09B6F17C`: 0 (1v1 and comm 1v1) -> state **4** (or 12 when `+0x81B4 & 0x20` and the CPU is already known, `FUN_08AA276C` fills it); 1 (Party) -> **16**; 2 (Tournament) -> **36**. Offline 1v1 also resets the cursor memory with `FUN_08A9C62C` when `DAT_09B6F450 == 0` (zeroes `DAT_09B6F2B4..` stage / level / type / judgement defaults except the "1" defaults). Online (`+0x81B4 & 1`): saves the target in `+0x920` and enters state 3 first |
| 3 | `08A98208` | online: wait for the peer, then `state = +0x920` |
| **4** | `08A9832C` | **Character select (player)** enter: `FUN_08AA0D48(app, 0)` creates the select object (`FUN_08A80D8C`, mode table `0x08AA3C84[kind]` = {2,2,2,4,4}); `state = 5` |
| **5** | `08A9E0E8` | loop. `FUN_08A9A460` result: 2 = **confirmed** -> `+0x804C = FUN_08A81188()` (selected id), `+0x914 = 8` (CPU screen; 0xC for kind 2), `state = 6`; 4 = back (online only); 5 = random-select variant (copies rule slot to `+0x8060`). Fade-out sets `+0x91C` |
| 6 / 7 | `08A983D4` / `08A98420` | leave (free select object, `FUN_08A9A4CC`) / resume (`state = +0x914`) |
| **8** | `08A98458` | **Character select (CPU opponent)** enter: `FUN_08AA0D48(app, 1)` (mode table `0x08AA3C98[kind]` = {6,6,6,4,4}), `state = 9` |
| 9 | `08A984BC` | loop. result 2 = confirmed -> `+0x8050 = FUN_08A81188()`, `+0x914 = 0xC`, `state = 10`; result 4 = back -> `+0x914 = 4`, `state = 10` |
| 10 / 11 | `08A98650` / `08A9869C` | leave / resume |
| **12** | `08A986D4` | **Setup page** enter: `state = 13`, `FUN_08AA0FBC` (create the widget, below), `FUN_08A9CF8C`, `FUN_08A9C55C(app, 4)`, first call of the loop `FUN_08A9E5E0`; sets `DAT_09B6F3E0 \|= 1` online |
| **13** | `08A9E5E0` | **Setup page loop** (section 4.4). Results of the widget (`FUN_08A9A6E0` -> `FUN_08AA53D8`): 1 = **Enter Battle**, 2 = back, 3 = preview A, 4 = preview B |
| 14 | `08A987BC` | leave: destroys the widget (`FUN_08A9A750`), `state = 15` |
| 15 | stub | `state = +0x914`: **0x30** (exit) when 1 / 3 / 4 was pressed, **4** (or 8) when back |
| 16-47 | | Corrected and expanded in section 11-14: 16-19 **Party A-E select**, 20-23 **CPU party select**, 24-27 **battle-method page (unreachable offline)**, 28-31 **party setup page** (5 round blocks), 32-35 **Edit Party**, 36-39 **comm group setup page**, 40-43 **comm slot character pick**, 44-47 **comm Edit Party**. Names [G], transitions [C] (the earlier guess "16-19 party member pick, 20-23 member detail, 24-27 confirm" was wrong) |
| **48 (0x30)** | `08A99EB8` | **exit teardown**: frees the UI objects, the text handles, calls `FUN_088FE9CC` + `FUN_088AC8C8(DAT_089D712C, 0)` **only when the go flag `+0x8058` is 0** (cancel), `state = 49` |
| 49 | `08A9A0D0` | wait for the fade and for the loader (`FUN_0887E718(DAT_089D6998)` idle, `FUN_088AC9A8`), `FUN_08A9A4CC`, then **`FUN_08865158(app + 0x100)` = end the scene** -> exit callback `FUN_08A98148` -> **finaliser `FUN_08A9D72C`** |
| 50 / 51 | `08A9A1D4`, `08A9A210` | prepare the preview (see 5.4) |
| 52 | `08A9A2DC` | **preview launcher**: frees the screen heap, allocates `+0x805C` (0xC8000) and calls `FUN_08AF3130(DAT_08B01CF8, +0x8048, 0, FUN_08A9CEE0, buf, 1, 1, +0x8060, FUN_08A9CF04, 0, 0)` when `+0x91C & 0x20 == 0` (preview A) or `FUN_08AF2F88(DAT_08B01CF8, +0x8060, FUN_08A9CEE0, buf, 0, FUN_08A9CF04, 0)` (preview B); then `FUN_08865184(app + 0x100)` (suspend the scene). `FUN_08AF2F88` initialises `DAT_09B6CDA0..` and `FUN_08B0C074/13C(DAT_08B1CB00 ...)`, i.e. it runs a **battle-engine style sub-scene with the rule slot** [G: the Rules preview / practice]. |

### 2.1 Quick Battle 1v1 screens in order [C transitions, G names]
1. **Character Select (you)** = states 4 -> 5 -> 6 -> 7. Writes `screen+0x804C`.
2. **CPU Select (the opponent)** = states 8 -> 9 -> 10 -> 11. Same select object class (`FUN_08A80D8C`) in mode 6 (the first screen uses mode 2). Writes `screen+0x8050`. **This is what the user-visible "CPU Select" is: there is no separate builder for it**; the opponent is a plain type-5 member record (section 5.3). Back from here goes to state 4.
3. **Setup page** = states 12 -> 13 -> 14 -> 15 (STAGE, STRENGTH (CPU), LEVEL (CPU), TYPE (CPU), RULES, JUDGMENT; section 4). Back goes to state 8.
4. **Exit** = state 48 -> 49 -> scene end -> `FUN_08A9D72C` (section 5). Battle start; after the fight the EBOOT's phase callbacks re-enter via `FUN_08A97FA4(app, mode, slot, sub, flag)` (modes.md).

Party (variant 1) after state 2 goes to 16 (party member screens, section 6). Tag-team (2v2) has **no screens of its own in the retail overlay**: tagteam.cpp / `tagteam_menu.cpp` reuse the Party request (`kPartyHead`, sequence.md) [L, not re-checked here].

## 3. The option lists (what the user sees)

The setup page keeps all choices in the **round block** (0x16DC bytes; `rb` below) inside the widget (`widget->inner + 0x710`, `inner = *(widget + 0x1EE4)`), and the screen holds a copy at `screen + 0x9C4`
(`FUN_08AA5544` copies it out on confirm, `FUN_08AA2628` saves it to the cursor memory `DAT_09B6F2B4...`). [C]

### 3.1 Round block layout [C]
| `rb +` | Size | Meaning |
|---|---|---|
| `+0` | s8 | **STAGE cursor** = position in the stage list (0 = Random) |
| `+1` | s8 | **LEVEL cursor**: 0 = Auto, `n` (1..max) = level `n`. No list table: the value is the cursor itself |
| `+2` | s8 | **TYPE cursor** = position in the type list (0 = Random) |
| `+3` | s8 | **STRENGTH cursor** = strength tier 0..8 (screen "1..9", default **4** = "5 Average": `FUN_08A9BDE0` writes `+3 = 4`, all others 0) |
| `+4` | s8 | **JUDGMENT cursor** = position in the judgement list (0 = None) |
| `+5` | s8 | **RULES cursor** = position in the rules list (0 = None) |
| `+6..+0xA` | s8 x5 | element **count** of the five lists (stage, level, type, strength, judgement) |
| `+0xB` | s8 | count of the rules list |
| `+0x11 + 0x40*k` | s8[] | **list k** (k = 0 stage, 1 level, 2 type, 3 strength, 4 judgement): each byte = an **entry index** into the static table of that kind (`PTR_DAT_08AB2344[2k]`, 12-byte entries `{value, text id, flag}`); `FUN_08AB0F80(rb, k, i)` returns the entry of list position `i` |
| `+0x151` | s8[] | **rules list**: 0 = None, `n` = slot `n - 1` (built-in slots 0..4 first, then the active user slots) |
| `+0x194 + 0x154*s` | 0x154 | rule **slot** `s` (copy of the slot struct, `FUN_08ab11a8`/`12e8`, built from the `orru` data, modes.md section 5) |
| `+0x1584` | s8 | resolved stage cursor, `-1` when Random was rolled (written by `FUN_08AB1510`) |
| `+0x1585` | s8 | resolved judgement cursor, `-1` when Random (written by `FUN_08AB1610`) |
| `+0x1586` | s8 | resolved rules cursor (written by `FUN_08AB16A8`) |
| `+0x1588` | 0x154 | **selected rule slot copy** (zeroed by `FUN_0892A13C` when the cursor is None); the byte at `+0x1584..86` plus this block are what the screen block `+0x1F48..` / `+0x1F4C` see |

The init `FUN_08AB0CC8(rb, rulePreset, ruleSlotOrNull, a, b)` (offline) / `FUN_08AB0E30(.., net peer)` (online): fills each list with `0..count-1`, then
rebuilds **stage list** with `FUN_08AB1030(rb, mask)`, **judgement list** with `FUN_08AB1100(rb, mask)`, **rules list** with `FUN_08AB11A8`. [C]

### 3.2 Per-option data
* **STAGE** (kind 0, table `0x08AB21A0`, 35 entries `{value, text, flag}`): entry 0 = Random (value 0, text 0x1E); entries 1..34 have value = own index and text ids
  `0xC..0x21` shuffled for display. **The list shows entry 0 plus every entry whose unlock bit is set**: `FUN_088AD574()` returns a 64-bit mask built from the EBOOT table at `0x089D6F58`
  (12-byte rows `{bit, profile flag or -1, stage id}`; `-1` = always open, otherwise the profile flag word `*DAT_089D726C` bit). The "1/20" in the screenshot is Random + 19 open stages.
  Real battle stage ids come from the **map tables** `PTR_DAT_08AB24A8[type][list value]` (35 s16 each, `0x08AB23A0 / 23E8 / 2430`; `-1` for Random):
  type 0 = `[-1,21,22,24,26,27,28,29,30,31,32,37,36,33,34,35,140,139,137,138,4,5,7,9,10,11,12,13,14,15,20,19,16,17,18]`;
  type 1 (CPU char `0x17`) replaces list value 12 (36) by **74** and 31 (19) by **71**; type 2 (online group page) replaces 2 / 4 / 21 / 23 / 5 ... by 23 / 25 / 6 / 8 (the other-time / other-version ids).
  Type = `2` for page mode 2, `0` for page mode 1, else `(opponent char == 0x17)` (`FUN_08AA54B8`). [C]
* **STRENGTH (CPU)** (kind 3, table `0x08AB205C`, 9 entries value 0..8, text 0xD..0x15): list value = **tier row 0..8** = screen value - 1. [C]
* **LEVEL (CPU)** (no table): cursor 0 = **Auto**, 1..`max` = level. `max = FUN_08AB1470(rb, X) -> rb+7 - 1` where the count is `X + 1 + 10 * (number of profile flags 0x3A2..0x3A9 set)` capped at 101 (so max 100). `X` is `inner+0x1E54` = `byte[char record + 1]` offline (the player's character value, `FUN_08AA4230`), or a table value online [G: the character's own level / level cap]. The cursor is clamped to `count - 1`.
  **Auto level** (`FUN_08AB13A0(rb, playerLevel)`): `playerLevel + s16[tierRow*0x14 + 10]` of the strength table (`FUN_088B6688` = `DAT_089D7304 + tier*0x14`, +10), at least 1; when `playerLevel == -1` it returns `0xFF`. The Auto value is **shown** in the page; the in-game builder repeats the same rule from the member record (5.3). [C]
* **TYPE (CPU)** (kind 2, table `0x08AB20D4`, 9 entries): entry 0 value `-1` = **Random**, entries 1..8 value 0..7 (text 4..0xC). [C]
* **RULES** (cursor `+5`, list `+0x151`): None + 5 built-ins + active custom slots (modes.md section 5). [C]
* **JUDGMENT** (kind 4, table `0x08AB2158`): value 0 = None (text 0x1A), 1 (0x1B), 2 (0x1C), 3 (0x1D), `-1` = Random (0x1E). The list is `None`, then entry `k+1` for every set bit `k` of the mask from `FUN_088AD7BC()` (EBOOT table `0x089D70FC`: **bit 0 <- profile flag 0x399, bit 1 <- 0x398, bit 2 <- 0x39A**), then **Random only if at least one real judgement is unlocked**. The "1/5" in the screenshot = all three unlocked. Display order matches the user's "None, Cosmos, Chaos, Double, Random", so value **1 = Cosmos, 2 = Chaos, 3 = Double** [C order, G names: the text pak was not read]. [C]

### 3.3 Rows of the page
The page's row-to-cursor map is a word table chosen in `FUN_08AA6F0C` (page build) and `inner+0x71C`, row count `inner+0x720` (row 0 = the **Start / Enter Battle** row, rows 1.. map to cursors):

| Page | Table | Rows after row 0 (cursor offsets in `rb`) |
|---|---|---|
| mode 0, CPU not char 0x17 (**Quick Battle 1v1**) | `0x08AA8790` | Stage `+0`, Strength `+3`, Level `+1`, Type `+2`, Rules `+5`, Judgment `+4`. Row count 7, **6 if the judgement list has < 2 entries** (Judgment row hidden) |
| mode 0, CPU char 0x17 | `0x08AA87C4` | Stage `+0`, Level `+1`, Rules `+5` (no Strength / Type / Judgment; Judgement is forced to 0 in 5.2) |
| mode 1 (comm 1v1) | `0x08AA87A8` | Stage, Rules, Judgment |
| mode 2 (comm group) | `0x08AA87B4` | Stage, Type?, Rules, Judgment (`{0, 2, 5, 4}`) |

Page mode = `inner+0x58C` = `0x08AA3CAC[kind]` = {0, 0, 1, 2, 2}. [C]

## 4. Setup page widget

* Created in state 12 by `FUN_08AA0FBC`: `FUN_0885C6CC(..., 0x1EEC)` + ctor `FUN_08AA4FF0`; `FUN_08AA5124` (offline) copies a 0x30-word config `{page mode, player char, CPU char, DAT_09B6EFE0, DAT_09B6EFDC, + the saved rule slot}` to `inner+0x58C`
  and the saved round block `screen + 0x9C4` to `inner+0x710`. The widget runs its own state machine (`inner+4`, 6-entry table `0x08AA8A6C`: 0 / 1 = init, **2 = `FUN_08AA58D4` main loop (offline)**, 3 / 4 = leave transitions, 5 = `FUN_08AA5B6C` main loop (online)). `FUN_08AA53D8` dispatches it. [C]
* The main loop polls button masks `DAT_08AA8808..882C` through the pad object (`FUN_088729A0(0)` vslot `+0x14`): mask **4** (confirm) -> result **1** (if no row popup is open; with a popup open it closes it), **8** (cancel) -> result 2, **0x1000** -> result 3, **0x10000** -> result **4 only if `FUN_08AA5524 >= 0`** (a rule other than None is selected) [masks are the engine's logical bits, the physical mapping was not traced: G]. Row changes: `FUN_088D688C(inner+0x1DF0)` -> **`FUN_08AA637C`** opens the choice popup for the focused row (list `inner+0x1E1C`, cursor = `rb[rowTable[row-1]]`, count = `rb[6+k]`), the popup item choice writes back the cursor in **`FUN_08AA6994`**. [C]
* Before the result is returned `FUN_08AA58D4` writes `0x558 = result` and the widget state (3 for cancel, 4 otherwise). In the online loop the resolve calls `FUN_08AB1748(rb)`, `FUN_08AB16A8(rb)`, `FUN_08AB1610(rb)` run and the cursors are copied to the net block (`+0xF0 / +0x104 / +0x118`).
* **State 13 reaction** [C]: first `FUN_08A9A890`: `FUN_08AA5544(widget, screen+0x9C4)` = **resolve + copy**: runs `FUN_08AA54B8` (stage), `FUN_08AA5504` (judgement), `FUN_08AA5524` (rule slot into `rb+0x1588`) and then copies the 0x16DC bytes of `rb` to `screen+0x9C4`; also `screen+0x1F44 = FUN_08AA55CC`.
  * result **1** (offline): `FUN_08A9A8DC(app)` **builds the 1v1 request** (5.2), sets `+0x8058 = 1`, and starts the fade (`+0x91C |= 1`). When the fade is done (`+0x91C & 4`): `+0x914 = 0x30`, state 14.
  * result **2**: `+0x1F44 = 0`, state 14 with `+0x914 = 4` (player select) for kind 2, else **8 (CPU select)**.
  * result **3** / **4**: copy `screen+0x1F4C -> +0x8060` (0x154 bytes), `+0x91C |= 8` / `0x20`, fade, then `+0x914 = 0x32` (**preview**, states 50-52).
* A rule other than None also makes `FUN_08A9A8DC` call `FUN_0891ABE0(request, screen+0x1F4C)` (5.2).

Resolution detail (what Random does) [C]:
* **Stage Random** (`FUN_08AB1510`): list value 0 maps to `-1`; then `rand % (count - 1) + 1` -> a uniformly chosen **non-Random** list position; `rb+0x1584 = -1`. LCG is the menu's `DAT_09B6F454` (`x = x*0x343FD + 0x269EC3`, `>>16 & 0x7FFF`).
* **Judgement Random** (`FUN_08AB1610`): value `-1` -> `list[rand % (count - 1)]` over the positions **0..count-2, which includes None**; `rb+0x1585 = -1`. (So in 1v1 Random can pick None, Cosmos, Chaos or Double.)
* Each of these runs **twice** on confirm (once in `FUN_08AA5544`, once in `FUN_08A9A8DC`): **the second roll is the one used** (the builder call). [C]

## 5. Enter Battle path

### 5.1 `FUN_08A9D72C(app)` (the finaliser, scene exit callback) [C]
1. `FUN_08A9C490(app)` zeroes `screen+0x9390..` (UI state), frees the text pak (`+0x884`).
2. Reads `go = screen+0x8058`, `party = screen+0x970`, `online = screen+0x81B4 & 1`; if online `idx = FUN_08AB47BC(app+0x894)`.
3. `FUN_08A9C328` clears the per-slot result globals (`DAT_09B6EFB0 + 0x77..0xA0` words).
4. **If go != 0** and `kind != 3`:
   * `party == 0` (1v1): **`FUN_0891B8C0(*DAT_089D8508, app + 0x158)`** = the 1v1 request (builder, 5.2) is applied to the match sequencer.
   * `party != 0`: `FUN_08A9BD8C(app)` (registers three event callbacks `FUN_08889ED4(0..2, FUN_08A9CF48, 1)`), builds a **party list builder** `FUN_08AB24B8(buf, screen+0x82E8)` (vtable `0x08AB2820`, apply = `FUN_08AB2500`, 6) and hands it to `FUN_0891B8C0`.
   * `FUN_0891B96C(seq, 0, 0)` resets the sequencer progress.
   * offline: `FUN_08AA2628(app, DAT_09B6F17C != 0)` saves the choices to the cursor memory (`DAT_09B6F2B4..`, restored next time by the page init); online: `FUN_08AA1FA8` mirrors them into the net globals.
5. `FUN_08A9C1FC`, `FUN_0887E684(DAT_089D6998)`, frees `screen`, `FUN_08A980C8`.
6. **go == 0** (cancel): kind 3 with variant 2 -> `FUN_08A6CF2C`; kind 2 / 3 -> `FUN_08A1B278(commApp, 7, 0)`; else `FUN_089E0BDC(startMenu, 0)`.
7. **go != 0**: online -> `FUN_08AB74FC(idx)` (`bs_set_mode(5, slot, 0)` + `FUN_08889808`); offline -> **`FUN_0888964C(bs, *(0x08AA3F30 + kind*4), 0, 0, 0)` then `FUN_08889808(bs)`** = mode 4 for kinds 0 / 1, 8 for kind 2, 5 for kinds 3 / 4 (modes.md). 1v1 and Party both end in **mode 4**.

### 5.2 The 1v1 request (builder at `app + 0x158`) [C]
Built by `FUN_08A9A8DC` (state 13, result 1). The object is class `FUN_0891A810` (vtable `0x089CE620`, apply = **`FUN_0891AC28`**), ctor `FUN_0891A848`: two **member records of 0x2E8 bytes at `+4 + side*0x2E8`** plus a **round record of 0x168 bytes at `+0x5D4`**.
* Side 0 (you): `FUN_0891A970(builder, 0, char = screen+0x804C, form = char record +0x774)` = a **type-4 member record** (`+0 = 4`, `+0x10 = char`, `+0x11 = form`, `+0x12 / +0x13 = -1 / 1`). It is built through `FUN_088FAA4C` in the sequencer (the player's saved character, with assist). 
* Side 1 (CPU): `FUN_08A9A828` first (`FUN_0891A970(builder, 1, ...)` for the visual pre-roll), then **`FUN_0891A9B4(builder, 1, char = screen+0x8050, strength tier = list value of kind 3, level cursor = rb+1, type = list value of kind 2, -1, -1, 0xFFFF, 0xFF)`** = a **type-5 member record**: `+0 = 5`, `+0x10 = char`, `+0x14 = strength tier`, `+0x15 = level cursor (0 = Auto)`, `+0x16 = type (-1 random, else 0..7)`, `+0x11 / 0x12 / 0x13 / 0x17 = ...`. The CPU char `0x17` branch skips Strength / Type (the page hides them) and passes `FUN_08AA5504(..) = 0` for Judgement.
* Round record (all three are written by tiny EBOOT setters):
  * `FUN_0891ABD0(builder, stage)` -> `builder+0x5D4` (s16) = **battle stage id** from `FUN_08AA54B8` -> `FUN_08AB1510` (the map tables of 3.2) = **round record `+0`**;
  * `FUN_0891ABD8(builder, judgement)` -> `builder+0x5D6` (s16) = **judgement value 0..3** (`FUN_08AA5504` -> `FUN_08AB1610`, forced 0 when the CPU is char 0x17) = **round record `+2`**;
  * `FUN_0891ABE0(builder, screen+0x1F4C)` -> `builder+0x5E8` = the selected **rule slot** (0x154 bytes) = round record `+0x14` (only when the rules cursor >= 0).
  * Defaults from `FUN_0891A15C`: stage `0xFFFF`, judgement 0, seed word `-1` (= random), `+8 / +0xA / +0xC` `0xFFFF`, `+0xE = 0`, **judge halfwords `+0xC .. +0x13` = `(-1, 0), (-1, 0)`**, i.e. no quest judges.
* **Apply `FUN_0891AC28(builder, seq)`**: `seq[0] = 1` (active), `seq[1] = 1`, per side list count `seq+0x48 + side*0xEA8 = 1`, copies the two member records (0x2E8 bytes) to `seq+0x68 + side*0xEA8`, and the round record (0x168 bytes) to **`seq + 0x1D98`** (round block 0 of the sequencer, stride 0x168). [C]

### 5.3 What the sequencer does with it (`FUN_0891CFC4`, sequence.md) [C]
For side 1 type 5 (only when side index != 0 and the normal path, `local_60 == 0`) it calls
`FUN_088FA2AC(side, char = member+0x10, tier = +0x14, level = (word+0x90 & 1) ? playerLevel + level : level, type = +0x16, playerLevel = FUN_088CBAD0(side0 record), ...)` (ai.md 6.1; Auto resolves inside `FUN_088B3B98`).
Side 0 (type 4) goes through `FUN_088FAA4C`. There is **no other builder** for the 1v1 CPU: the "CPU 9960 HP vs 9321" difference mentioned in ai.md is a **different character / level**, not a different code path (ai.md open item, see 8).
The **per-fight rule block** is then assembled from the round block `rb_seq = seq + 0x1D98 + side_index*0x168` (index of the larger "played" counter):
| Round block | -> per-fight block (`local`, 0x168 bytes, stored at `seq + 0x25A8` and later the live block `0x09AFDE48`) |
|---|---|
| `+0` stage (u16); `0xFFFF` -> `FUN_088AD6D8()` (uniform random **open** stage from the unlock mask); a type-1 member with an object-table stage (`FUN_088BBD8C(id)+4`) or a type-5 member whose record `+0x26` is >= 0 **override** it | `+4` (u16), live `0x09AFDE4C` |
| `+2` **judgement** (u16): `(char)value == -1` -> `FUN_088AD8A8()` (uniform random **real** judgement among the unlocked ones, never None; only used by the Party route); else the value | **`+0xA` (byte) = live `0x09AFDE52` = byte 2 of the rule header word `DAT_09AFDE50`** |
| `+4` seed (u32): `< 0` -> `sceKernelGetSystemTimeLow & 0x7FFFFFFF` | `+0` (live `0x09AFDE48`) |
| `+8` (s16): `< 0` -> `FUN_088F47E0(10)` (option id 10 of the Options screen, `optp` / save byte `DAT_089D712C+0x1DE04+10`) | `+9` (byte 1 of the header; read by `FUN_08B0D5B4`, camera / HUD) |
| `+0xA` (u16), `+0xC..+0x12` judge halfwords | `+6`, and the four **judge halfwords `0x09AFDFA8..AE`** (they stay `-1, 0, -1, 0` for Quick Battle) |
| `+0x14` rule slot (0x2A x 8 bytes) | `+0xC .. +0x160` (live `0x09AFDE54`; scalers at slot `+0x1A` = `0x09AFDE6E`) [C: `0x09AFDE54 + 0x1A = 0x09AFDE6E`] |
The header bytes 0 (rule kind) and 3 (module flags) are written afterwards by the mode load step (modes.md section 4). The block is copied between `bs+0x20C8` and the live block by `FUN_088FB1A4` / `FUN_088FB028` (both read in this session). [C for the layout, G for the exact moment of the copy into the live block]

## 6. Party / Tournament route (summary) [G on names]
* Page variant 1: states 16-35, page variant 2 (online only): 36-47. The screen keeps **five round blocks** (`screen + 0x9C4 + 0x16DC*i`) and a **party request block** at `screen+0x82E8` (0x7C8 bytes) that `FUN_08AB24B8` copies into the list builder (vtable `0x08AB2820`).
* `FUN_08AB2500(builder, seq)` (apply) [C]: `seq[0] = 1`, `seq[1] = builder+0xC`, `seq[3] |= 1` if `builder+0x10 != 0`, always `|= 2`; side 0 = up to 5 members from `builder+0x14` (8-byte `{char, form}` pairs) as **type 0** records; side 1 = up to 5 members from `builder+0x3C` (24-byte stride) as **type 5** CPU records with `+0x31/0x35/0x36` bytes (tier, level, type of that member: `FUN_08A0BB34` is the older sibling, ai.md); offline `(param_1+4) == 0`, online uses a stored room record (type 8). The **five round blocks** are copied from `builder + 0xB4 + i*0x160`: `u16 stage` (as stored), `u16 judgement` (**the cursor 0..4 stored raw; 4 = Random; resolved to a real value through `FUN_08929148` in the comm adapter `FUN_0891AD08`**), and the 0x154 rule slot from `builder + 0xC0 + i*0x160`.
* The Party flavour of `FUN_0891AD08` (the comm adapter, vtable `0x089CE640`, wraps a builder pointer in `param_1+4`) shows the same record shape: stage `-1 -> FUN_088AD6D8`, judgement `== 4 -> FUN_08929148()` (random among the real values), then copies the round halfwords `+6..+9` from the member and the slot. [C]
* The 5-round structure is what the majority rule of the sequencer (`+3 & 8`) uses for Party; in Party the **per-round** Stage / Judgment / Rules are set on each round page (`FUN_08AA0D48`, `FUN_08AA06A4`, round index `screen+0x5A4`, `FUN_08AB13A0(.. + index*0x16DC + 0xA58 ..)` seen in `FUN_08AA99EC` / `FUN_08AABFF4`).

## 7. Judgement: where the value goes and what it does (resolves referee.md "round byte +4 / DAT_09AFDFA8..AE") [C unless tagged]

1. Menu: judgement cursor `rb+4` -> value `v` in 0..3 (1v1; resolved in `FUN_08A9A8DC`) -> request `+0x5D6` -> sequencer round block `+2`.
2. `FUN_0891CFC4` stores it as **byte 2 of the per-fight header `DAT_09AFDE50`** (live `0x09AFDE52`). `FUN_088F9xxx` mode steps keep it (only mode 10 writes `byte2 = 0`).
3. The referee constructor `FUN_0888700C` (via `0x08880000.c:4264`) calls **`FUN_088900B0(referee + 0x74, DAT_09AFDE50 byte2, a, b)`**. So the **object at `referee+0x74`, which referee.md called the "time-keeper", is the Judgement manager**. It is run every frame by `FUN_0888FA30(referee+0x74)`.
4. `FUN_088900B0(mgr, v, ...)`: `v == 4` -> `v = (DAT_09AFDE48 * 0x343FD + 0x269EC3 >> 16) & 3` (seed word of the live block: random 0..3 from the match seed; unused by the 1v1 menu). Stores `mgr+0x3C = v`, `mgr+0x24 = 0` (count), then **creates the trigger objects** (each 0x14 or 0x34 bytes, pointers at `mgr+0x10 + 4*n`, per-object flags at `mgr+0x28 + n`):
   | `v` | Triggers installed (vtable) |
   |---|---|
   | 0 None | none |
   | **1** (Cosmos [G]) | `089CA670`, `089CA6A8`, `089CA6E0` (3 objects) |
   | **2** (Chaos [G]) | `FUN_0888EAA8` -> `089CA600`, `FUN_0888ED88` -> `089CA638` (2 objects) |
   | **3** (Double) | all five: `089CA670`, `089CA6A8`, `0888EAA8`, `0888ED88`, `089CA6E0` |
   then calls virtual `+0xC` (init) of each with `(a, b)`; sets `mgr+0xC = 0` (state), `+0x30 = 0`, `+0x38 = 0`, `+0x34 = -1.0f`.
5. `FUN_0888FA30` dispatches on `mgr+0xC` through a 3-entry table: **0** = `0888FAC8` (idle placeholder), **1** = `FUN_08890480` (poll), **2** = `FUN_0888FAD0` (event running). In state 1 `FUN_08890480` first checks that neither fighter's module is in a special state (`FUN_08ADFDDC(module+0x2A8)`, `FUN_08ACAA74 / 9C(+0x784)`); then it calls virtual `+0x14` (**check**) of every trigger; the first trigger that returned 1 is "activated": its virtuals `+0x24 / +0x2C / +0x34` (event, camera and effect objects) are queued into the scene (`FUN_088A...` lists at `+0x30 / +0x34 / +0x38` of the event owner), the HUD flag `*(DAT_08B3D6B8 + 0x8BC) = 0`, BGM / ambience cue `FUN_08A62184/62020(DAT_08A62280, 4)`, state := 2. State 2 (`FUN_0888FAD0`) advances `mgr+0x30` by the frame delta (`*(DAT_089D69E0+0x18)`) until it reaches **120.0** (or the fighters are busy), then `FUN_0888FC34` (clean up) and state := 1. [C mechanism]
6. The trigger checks (all use the per-fighter status block `actor+0x52C` and the foe `vfn +0x134`) [C on conditions, G on meaning]:
   * `089CA670` check `FUN_0888F050`: per side, once (byte `[side*8+5]`/`+4`): the fighter's status flag `+0x28 & 4` is set (and a character-class test `FUN_088BF4CC(.., 0x53/0x56)` passes), and the **foe's remaining-HP percentage reaches a threshold** chosen from the level difference of the two units (`bytes +0 / +1` of the two status blocks) against the parameter table `DAT_08AF2BD4` (`+0x10..+0x18`, battle overlay data).
   * `089CA6A8` check `FUN_0888F3E0`: per side, once: actor flag `+0x384 & 0x800000` and `FUN_08842F1C(...)` plus the battle-overlay helper `FUN_08A22744 / 08A222C8(DAT_08A22AB0, side)`.
   * `089CA6E0`: check `FUN_0888F6D4` (not in the decompile, tiny).
   * `089CA600` (`FUN_0888EAD8` is its own 2-entry state machine; init `FUN_0888EB5C` reads `DAT_08AF2BD4 +4 / +8` into `DAT_08AE7CAC / B0` and posts **result-screen items `0x4B`** to both sides via `FUN_0888ACE4`).
   * `089CA638` check `FUN_0888FE28`: a **timer** per side (`param[3]` = `(table +0xE + table +0xC) * 60` frames, accumulated each frame while the side is not in a protected state: no finishing animation, no foe in the air, etc.); when the timer is reached and the foe is idle the trigger fires, `FUN_0888EE00` plays effect `0x70A` on the fighter and posts **result item `0x4C`**.
7. **Which is Cosmos / which is Chaos** is not decidable from code alone: value 1 = the 3-trigger group (HP-threshold based), value 2 = the 2-trigger group (one passive display group and one timer group), 3 = both. The menu order (None, Cosmos, Chaos, Double) gives 1 = Cosmos, 2 = Chaos [G]. The visible behaviour (cut-in / aid events during the fight) is the **Judgement manager running events**, not a change to the KO judge. The referee's **judge A / B objects (`DAT_09AFDFA8..AE`) are not touched** by this option; they stay `(-1, 0)` in Quick Battle, so the round winner is still the plain KO judge (referee.md "Judge classes").
8. Result-screen interplay: triggers post `FUN_0888ACE4` items (ids `0x4B` / `0x4C`), the Judgement text on the result page. [G on the screen]

## 8. Open
* Names of the five trigger classes and the exact content of the cut-in events (`DAT_08AF2BD4` table, battle-overlay data not in the menu segment).
* Text pak entries (`mess_pk_chara_select_0`) to confirm "Cosmos / Chaos / Double" per table text id 0x1B / 0x1C / 0x1D.
* Physical button mapping of the setup-page masks `4, 8, 0x1000, 0x10000, 0x8000` and what exactly preview A / B show (`FUN_08AF3130 / 08AF2F88`; the second takes the rule slot only).
* (done in sections 9-16) The Party / Tournament pages were read state by state; remaining unknowns are listed in section 17.
* How the per-fight block is moved from `seq+0x25A8` into the live `0x09AFDE48` (one more hop, `FUN_0891C...` / `FUN_088FB028`).
* The meaning of `inner+0x1E54` (the LEVEL cap source) and of the `0x17` character branch (ids `74 / 71` stages, no Judgement row).
