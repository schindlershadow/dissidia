# CPU brain (fighter AI)

Static study of the battle overlay (AI code lives in `0x08A62000..0x08AB4000`, ~330 KB, plus the fighter-side pad readers
`0x08B30000..0x08B33300`). Source: Ghidra decompile + overlay data read with `ov.py`. Earlier notes:
`docs/archive/open-questions/cpu-ai.md`, `noctis-cpu-audit.md` (still valid, merged below). Tags: **[C]** confirmed from the C,
**[G]** guess, **[L]** from an earlier doc/log. Names are proposals (see `symbols-ai.tsv`).

**Correction to earlier notes:** the AI does **not** write the pad word `actor+0x5C0`. That word is a set of derived status
bits (0x80 / 0x200 / 0x400 come from predicates `FUN_08B2F95C` / `FUN_08B33580` / `FUN_08B3362C` in the pre-update
`FUN_08B372D8`; 1/2/8 from effects) [C]. The AI output is a **31-bit command set** in the brain (`brain+0x530+0xC`) plus an
**analog-stick vector**; the fighter controller ORs them with the real pad (section 3).

## 1. Overview

```
fighter step FUN_08B37604 --> AI_tick FUN_08A64400 (if actor+0x5C4)
   brain+0x20  AiCtx   : cfg (mode/level/strength/target), situation flags, style (seco), attack request
   brain+0x530 AiPad   : command bitset + stick vector + lock-on control      (output)
   brain+0x5B0 AiMove  : "walk to point" sub-controllers (16 small movers)
   brain+0xC10 Scripted: scripted/event walk (mode 1)
   brain+0xC80 ...     : small timer module (FUN_08AA53B0)
   brain+0xC9C Program : 100-entry op queue {type,arg}
   brain+0xFD0 Planner : builds / executes Programs (81 op handlers)
   brain+0x11C0 Tactics: 22 {condition, handler} tactics (the decision layer)
   brain+0x1330/135C/138C/13A0 : wait-state, training/demo (modes 3,4,5) modules
Tactic handler -> Program ops -> command bits / stick -> actor controller FUN_08B3526C -> actions
```

Everything is data driven by one global blob, the **seco** table set (section 6): per-character x level style selection,
personality records (probabilities, thresholds), and weight codes. The blob is loaded from a file at runtime
(string `brain/brain_second_table_debug_data.bin` at `0x089CD780`, no code xref [L]); it is **not** in the EBOOT/overlay, so
numeric values are not dumpable statically.

## 2. Brain layout (0x1430 bytes, ctor `FUN_08A637B8`, init `FUN_08A63A2C`)

Init order and error codes (`FUN_08A63A2C`, returns 0 on success, sets `+0 = 1`, `+4 = actor`) [C]: AiCtx `+0x20`
(`FUN_08AB3074`), AiPad `+0x530` (`FUN_08A964CC`), AiMove `+0x5B0` (only for kind 0 fighters, `FUN_08A873E0`), Scripted `+0xC10`
(`FUN_08A808A0`), `+0xC80` (`FUN_08AA4D80`), Program `+0xC9C` (`FUN_08A65794`), Planner `+0xFD0` (`FUN_08A65FB0`), Tactics `+0x11C0`
(`FUN_08A9ADD8`), `+0x1330` (`FUN_08A9A61C`), `+0x135C` (`FUN_08AA1FBC`), `+0x138C` (`FUN_08A9A278`), `+0x13A0` (`FUN_08AA2AE8`).

| Offset | Size | Field | Conf |
|---|---|---|---|
| +0x00 | b | enabled (tick returns if 0) | C |
| +0x04 | ptr | owner actor | C |
| +0x08 | w | hazard-dodge count (tick only dodges while `< 3`; incremented when cmd 0x10 is pressed) | C |
| +0x0C | b | pause flag (tick returns if 1) | C |
| +0x10 | f | Feral Chaos (char 0x20) level re-roll countdown (`FUN_08A63F74`) | C |
| +0x20 | 0x510 | **AiCtx** (below) | C |
| +0x530 | 0x78 | **AiPad** (command output) | C |
| +0x5B0 | 0x660 | **AiMove**, 16 sub-movers (ctor `FUN_08A870F0`: +0x2C, +0x40, +0x130, +0x230, +0x450 .. +0x648) | C |
| +0xC10 | 0x70 | Scripted walk (mode 1); +0x10 busy byte, +0x11 active, +0x14 kind (1 point, 2 target, 3 actor pos, 4 mid-point), +0x18 vec | C |
| +0xC80 | 0x1C | timer/rhythm module (`FUN_08AA53B0`, rate from `FUN_08AB2088`/`FUN_08AB1078`) | G |
| +0xC9C | 0x334 | **Program** queue: +4 entries `{u32 type, u32 arg}` x100, +0x324 count, +0x328 cursor | C |
| +0xFD0 | 0x1E4 | **Planner**: +0x64 AiCtx, +0x68 AiPad, +0x6C AiMove, +0x70 Program; +0x4C/4D/4E/4F flags | C |
| +0x11C0 | 0x180 | **Tactics**: +4 current tactic id (-1 none), +8 last committed id, +0xCC/+0xD8 range state, +0x14 counter, +0x148 timer set, +0x158 Program, +0x15C Planner, +0x160 AiCtx, +0x164 AiPad, +0x168 AiMove | C |
| +0x1330 | 0x2C | state-clear helper (`FUN_08A9A6E0` on EX chance) | G |
| +0x135C | 0x30 | "wait for animation to finish" state (`FUN_08AA20B8`) | G |
| +0x138C | 0x14 | mode 3 module (practice dummy) | G |
| +0x13A0 | 0x80 | mode 4/5 module (scripted demo AI, event data from `0x089D4788`) | G |
| +0x1420 | ptr | vtable `0x08A64E48` | C |

### AiCtx (`brain+0x20`, ctor `FUN_08AB2EF0`)

| Offset | Sub-object | Accessor | Role |
|---|---|---|---|
| +0x004 | **AiCfg** (below) | `FUN_08AB3264` | mode, level, strength, target override |
| +0x198 | **Situation** (0x22 flags) | `FUN_08AB3274` | per-frame battle situation, section 4 |
| +0x34C | **Style** (seco selector) | `FUN_08AB327C` | maps level/strength to a personality record |
| +0x360 | small block | `FUN_08AB3284` | slot helper (`FUN_08A64EA8`; passed to `FUN_08A6BA80`) |
| +0x36C | **AttackReq** | `FUN_08AB328C` | state for the attack chooser (`FUN_08A7B1D0`, update `FUN_08A7B33C`: EX gauge watcher) |
| +0x390 | state tracker | `FUN_08AB3294` | `FUN_08A7ED68` returns an enum used for mode-2 button mapping |
| +0x440 | `FUN_08A86C90` | `FUN_08AB329C` | foe-position memory (`FUN_08A86FDC`) |
| +0x500 | vtable `0x08AB32A8` | | |

### AiCfg (`brain+0x24`, ctor `FUN_08A97118`/`FUN_08A971A8`, size 0x190) [C]

| Offset | Field | Set by |
|---|---|---|
| +0x00 / +0x04 | enabled / actor | `FUN_08A9727C` |
| +0x08 | target override actor (0 = ask vtable +0x130 "get enemy") | `FUN_08A97378`, read `FUN_08A973A8` |
| +0x0C | **level** (CPU level, s16 from setup block `+0xF36`) | `FUN_08A640CC` -> `FUN_08A97404` |
| +0x10 | **strength** (s16 from `+0xF38`; for type 2 = `FUN_088C0640(FUN_088CBB58(setup))`) | `FUN_08A64100` -> `FUN_08A97448` |
| +0x14 / +0x18 | counters (`FUN_08A974D4`, `FUN_08A97500`) | |
| +0x1C | random-derived int (`FUN_08AA57D0`), re-rolled on init / target change | `FUN_08A9752C` |
| +0x28 | word set by `FUN_08A975E0`, read via `FUN_08A97604` (0 for play-style mode) | G |
| +0x2C | counter (`FUN_08A97698`) | |
| +0x30 | **mode** (< 6; init -1) | `FUN_08A976E4` <- `FUN_08A64078` <- `FUN_08B2F2E4(actor, mode)` |
| +0x34 | play-style flag (b) | `FUN_08A979D0` |
| +0x38 | 0x118 B play-style block (copy of the player's recorded style, 35 doublewords) | `FUN_08A979D0` via `FUN_08B2F274` |
| +0x14C..+0x158 | play-style: +0x14C count, +0x150 strength, +0x154 combo count, +0x158 ptr to `{comboId, nPresses, weight f32}` x n (12 B) | `FUN_08A979D0` |
| +0x15C | 10-word block set by `FUN_08A97878` (`FUN_08A64168`) | G |
| +0x184 | dummy program id (`FUN_08A978F4`, `FUN_08A6419C`; read `FUN_08A97900`) | C |
| +0x188 / +0x18C | byte / word pair (`FUN_08A97910`, last special-action marker, written by tactic 17) | G |

**Modes** (`AiCfg+0x30`, tick dispatch `FUN_08A64400` via `FUN_08A640AC`) [C] unless noted:

| Mode | Set by | Tick does | Meaning |
|---|---|---|---|
| -1 | ctor | return | no AI (human, no helper) |
| 0 | `FUN_08B2F2E4(a,0)` at battle start (setup `+0xF34` 1 or 2), also `FUN_08B0DF38` | full CPU path | CPU fighter |
| 1 | `FUN_08B0E04C` (`FUN_08B2F2E4(a,1)`) | AiPad step, Scripted `+0xC10` only | scripted walk (event) |
| 2 | `FUN_0888BA0C` for human sides without setup flag 0x40 (`FUN_08A64078(brain,2)`, strength 0xF) | main path minus decision, plus auto-button map | human with auto-helper (lock-on housekeeping, auto presses in mini-game states) [G] |
| 3 | `0x08888354` (practice dummy start, strength 0) | module `+0x138C` | practice dummy [G] |
| 4 | `FUN_08B2F2E4(a,4)` from `0x08B43374/0x08B43424` (level 7, strength 10) | module `+0x13A0` | scripted enemy [G] |
| 5 | `0x08919500` (level 7, dummy id from setup +0x24) | module `+0x13A0` | scripted enemy variant [G] |

Setup block `0x09AFB8A0 + side*0x1060`: `+0xF34` controller type (0 human, 1 CPU, 2 CPU with play style [L]), `+0xF36` level
(s16), `+0xF38` strength (s16), `+0xF40` play-style block (0x118 B). Battle mode 6 (CPU vs CPU) makes both sides CPU [L].
Type 1: `FUN_08B2F2E4(actor,0); FUN_08A640CC(brain,+0xF36); FUN_08A64100(brain,+0xF38)`. Type 2: `FUN_08B2F274(actor, block, strength)`
copies the play style (`FUN_08A64134`) and sets strength (`FUN_08A64100`) [C]. Level/strength ranges and what they select: section 6.


(Sections 3 to 5 are referenced above but not written yet.)

## 6. The `seco` table (CPU style / personality data) [C unless tagged]

Source file: `battle_non_residing.bin` (ARC, 23 entries) has two members tagged `brai`. The 52944-byte one starts with the magic `seco` (then u32 `0x408B851F`); the 28568-byte one is a different file (`atta`). Loader: `FUN_0881391C / FUN_08813C78` (`FUN_0885CA98(arc, 1, 'brai')`) -> `FUN_08A801B4` -> `FUN_08AABD38` -> `FUN_08AAD8F8`, target object `DAT_08A80218` = `0x09AE9988` (size 0x2CC). The file is a sequence of arrays `{u32 count, count x elemsize}`; the parse ends exactly at 0xCED0 = file size.

**Arrays** (object offset: count x element size). Most are small lookup tables whose meaning is not decoded [G]:

| Obj offset | Count x size | Notes |
|---|---|---|
| 0x18 | 128 x 16 | groups (+0xC s16 offset, +0xE s16 count) |
| 0x24 | 896 x 8 | entries; u8 key at +0, **byte +5 = `steps`** (strength walk, below) |
| 0x30 | 11 x 0x28 | |
| 0x3C..0xA8 | 33x4, 33x4, 99x4, 33x4, 110x4, 330x4, 110x4, 33x4, 33x4, 99x4 | |
| 0xB4..0x144 | 15x0x14, 8x0x18, 11x0x14, 9x0xC, 96x0x24, 125x8, 875x4, 42x8, 152x4, 208x8, 42x8, 83x4, 124x8 | |
| **0x150** | **16 x 0x188** | **personality records** (strength, below) |
| 0x15C..0x180 | 14x8, 44x0xC, 7x4, 308x4 | |
| +0x18C (ptr) | raw 0x74-byte block | floats 24.0, 0.4, 0.2, 120.0, 90.0 ... [G] |
| 0x190, 0x19C | 6 x 8, 2 x 0x10 | |
| **0x1A8** | 32 x s16 | character ids |
| **0x1B4** | 40 x s16 | level ids |
| **0x1C0** | 1280 x s16 (32 x 40) | style table: `style[charIndex][levelIndex]` |
| 0x1CC..0x2BC | 8x0x1C, 3x0x10 (mapped to three values by `FUN_08AACDB4`), 3x8, 21x0x28, 48x8, 453x0xC, 653x8, 48x8, 62x0xC, 151x8, 6x8, 6x0xC, 22x8, 3x0x10, 3x4, 10x4, 30x4, 4x0xC, 11x4, 39x4, 1x4 | |

**Level (`AiCfg+0xC`, setup `+0xF36`)** [C]: the 40 level ids accepted by the table at 0x1B4 are `0..28` and `109, 111, 112, 113, 156, 122, 123, 124, 125, 126, 128`. `FUN_08AACC28(seco, charId, level)` maps (character, level) to a **style id** through the 32 x 40 table and falls back to the raw level when the pair is not found. Character order of the table: 1, 3, 5, 7, 9, 13, 14, 15, 17, 19, 4, 24, 26, 28, 29, 30, 31, 25, 32, 22, 2, 20, 8, 18, 21, 27, 11, 6, 10, 12, 16, 23. A row begins `29..36, 61..63, 70..72, 76..78, 82..84, 88..90, 94..99, 110, 114, 115, 117, 157, 129..134` (repeated per character with per-character offsets). So level selects a *style id* (which play pattern / move set the brain uses); it is not a difficulty number by itself [C for the mapping, G for the style semantics]. Brain consumers: `FUN_08AAE300` (style key from level), `FUN_08AAE84C` (situation key from 10 boolean flags via `FUN_08AAD5A4`), `FUN_08AAE57C`.

**Strength (`AiCfg+0x10`, setup `+0xF38`)** [C]: a personality record id **0..15** (16 records x 0x188 at 0x150). `FUN_08AAE41C` starts at that record and follows the "next" link (record `+4`) `steps` times (`steps` = seco entry byte `+5` from `FUN_08AAC3EC`). The record reached gives the float parameters of the decision modules (for example 4.0, 0.125, 1.0 in words 2/3) [G on meaning]. Record `+0x118` is the **CPU skill tier 0..5** (`FUN_08AB0EC4`, read by `FUN_08A642D8`, `FUN_08A40730`), which indexes the press-rate tables of the EX Burst mini-games (ex-assist.md 3.4).

| Record id | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| next (+4) | 0 | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 11 | 12 | 12 | 13 | 14 |
| tier (+0x118) | 0 | 0 | 0 | 1 | 2 | 3 | 4 | 5 | 5 | 5 | 5 | 3 | 0 | 0 | 0 | 0 |

Values used by the game code: human with the auto helper gets strength `0xF`; mode 4 scripted enemy gets level 7, strength 10; assists and the dummy get strength 0 (see the Modes table).

**Still open** [G]: how the menu fills `+0xF36 / +0xF38` for Quick Battle CPUs (defaults are `0xFFFF` in `088F0000.c:6324`; mode 6 copies them through `FUN_08A640CC / FUN_08A64100`; the 0x2E8-stride party record uses `+0xF36` when its `+0xF10 == 5`); the semantics of every seco array other than 0x24, 0x150, 0x1A8, 0x1B4, 0x1C0.
