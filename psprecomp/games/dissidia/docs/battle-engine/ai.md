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


## 3. AI output: command set, stick vector, lock-on (AiPad `brain+0x530`) [C unless tagged]

AiPad (0x78 B, ctor `FUN_08A96398`, init `FUN_08A964CC(actor, brain-owner)`): `+0` enabled, `+4` actor, `+8` owner brain (AiCtx
reached through it), `+0xC` **command bitset** (below), `+0x20/+0x21` stick-active byte now / previous frame, `+0x30` stick
vector (vec4), `+0x40` second vector (accessor `FUN_08A969B4`), `+0x50/+0x51/+0x52` lock-on request bytes (+0x50 request pending,
+0x51 previous, +0x52 = the requested kind), `+0x60` vector (foe-relative point, from `FUN_08A966AC`), `+0x70` private LCG state
(`x*0x343FD+0x269EC3`, seeded from the global LCG `DAT_09AF84D0`).

**Command bitset** (`+0xC`, 4 words: `+0` enabled, `+4` bits now, `+8` bits for the next frame, `+0xC` bits of the previous frame,
31 bits, id < 0x1F). Accessors: `FUN_08AB387C` set (`+4`), `FUN_08AB38C4` set sticky (`+8`), `FUN_08AB390C` clear, `FUN_08AB3958` **held** =
`+4` bit, `FUN_08AB399C` **pressed** = `+4 & ~(+0xC)`, `FUN_08AB39EC` was-held = `+0xC` bit. Per-frame step `FUN_08AB3848` (via AiPad
`FUN_08A9657C`, first thing each tick): `+0xC = +4; +4 = +8; +8 = 0`, plus `+0x21 = +0x20; +0x20 = 0; +0x51 = +0x50; +0x50 = 0`.
So a command set during the tick lasts exactly one frame unless it is re-set (or set sticky for one more). The brain's wrappers
are `FUN_08A6427C(brain, cmd)` set, `FUN_08A64244` held, `FUN_08A64260` pressed. The fighter controller `FUN_08B3526C` reads them
OR'd with the real pad (ex-assist.md 4.1); the AI never writes `actor+0x5C0` (see the correction at the top).

| Cmd | Meaning (reader) |
|---|---|
| 0 / 1 / 2 / 3 | CROSS / CIRCLE / TRIANGLE / SQUARE as burst mini-game buttons (also confirm 1 / cancel 0) |
| 4 / 5 / 6 / 7 | D-pad DOWN / LEFT / RIGHT / UP in the mini-games |
| 9 | R in the mini-games |
| 0x0A | CIRCLE: **Brave attack** (`FUN_08B30E10` press, `FUN_08B30F9C` hold) |
| 0x0B | SQUARE: **HP attack** |
| 0x0C | **EX button** (`FUN_08B31108`/`FUN_08B31244`) |
| 0x0D | CROSS: jump / special (`FUN_08B31B48`, `FUN_08B31CFC`, `FUN_08B31640`) |
| 0x0E | TRIANGLE held (`FUN_08B318BC`, `FUN_08B31964`) |
| 0x0F | L: lock-on switch / target toggle (`FUN_08B31DA4`) |
| 0x10 | dodge press, ground and air (`FUN_08B313BC`, `FUN_08B31B48`); the hazard dodge sets it |
| 0x11 | R held: guard (`FUN_08B316E8`) |
| 0x12 | R + SQUARE: EX press (`FUN_08B31F54`); also the tactic "EX when gauge ready" (`FUN_08A9B0AC` sets it) |
| 0x13 / 0x14 | accept / decline EX Burst (`FUN_08B31FFC` / `FUN_08B3214C`) |
| 0x15 | dash held (`FUN_08B30D68`, `FUN_08B30CC0`, `FUN_08B31A0C`): the Program ops 32, 57, 61, 66..69, 74, 80 set it |
| 0x16 | R + CIRCLE: summon request / EX-chance answer |
| 0x17 / 0x18 / 0x19 / 0x1A | stick UP / DOWN / RIGHT / LEFT (`FUN_08B32AC4..CBC`; analog versions `FUN_08B32EBC..B4`: 0x17 up, 0x18 down, 0x1A left, 0x19 right) |
| 0x1B / 0x1C | L + CIRCLE / L + SQUARE: call assist kind 1 / 2 |
| 0x1D | L + R: form change (`FUN_08B3315C`) |
| 0x1E | CROSS press, chase gate (`FUN_08B31C2C`) |

In mode 2 (human with helper) the tick sets 0x16, 0x12, 0x1B, 0x1C, 0x1D, 0x13, 0x0D, 0x1E by the state-tracker enum (`FUN_08A7ED68`:
4 -> 0x16, 5/6 -> 0x12, 9/0xB -> 0x1B, 10/0xC -> 0x1C, 0xD -> 0x1D, 0xE -> 0x0D (0x1E if `FUN_08B3362C`), 0x12 -> 0x13), and 0x14 when the
actor's controller object `+0x5A0` answers a query (decline). So the helper presses the "answer the prompt" buttons for the human.

**Stick vector.** `FUN_08A966AC(pad, vec)` stores a vector into `+0x30`; `FUN_08A96868` zeroes it and writes it to the actor
(`FUN_08835C08(actor, vec)`, the same sink the analogue pad uses) and clears `+0x20`; `FUN_08A96900` writes the stored vector if non-zero.
`FUN_08A965E0` (end of every tick): when the actor state `+0x180 == 0x1B8` (blocked-stick state) and neither bit 10 nor 11 is
held it re-applies `+0x60`; when `+0x50 == 0 && +0x51 == 1 && +0x52 == 1` (a lock-on request ended) and `FUN_08A83FDC` (state 0x11 query) it
calls `FUN_08A969BC(pad, 1)`.

**Directional step** `FUN_08A96BAC(pad, dir)`, dir 0..5: dir 0 = random pick of {2, 1, 3, 4} (private LCG). It builds the unit vector
from the actor toward the target (`+0x80` positions, `FUN_089A3BC8` normalize), then sets command 0x18 (dir 1, rotation 4), 0x17
(dir 2, rotation 0), 0x1A (dir 3, rotation 2), 0x19 (dir 4, rotation 6) and rotates the vector by `FUN_08A803AC(rot, v)` (rot in 45 degree
steps); dir 5 uses the actor's own facing (`+0x90`). So dirs 1..4 are the four foe-relative step directions (back / forward / left /
right orbit) [G for the names]. Program ops 34..38 and 55/56 call it.

**Lock-on request** `FUN_08A96EB8(pad, kind)` (kind < 4) cycles the camera lock (`actor+0x5AC` camera controller, `FUN_08B3B280` current
lock target, `FUN_08B3AFD4` next, up to 4 steps) until the wanted target is locked: kind 0 = no target (cycle until target null),
1 = the AI's foe, 2 = the AI's target-of-record (`other+0x1108`) or null if the foe has effect 0x2F, 3 = until `FUN_08B3B1D4` says a
valid target. The tick asks for 3 when tactic selection says "special target" (`FUN_08A9B3D4`), 2 when the AiCfg target override equals
the foe's partner, else 1, and 1 again after a long wait.

### 3.1 The tick (`FUN_08A64400`, mode 0 / 2) in order [C]

1. Return if `+0 == 0` or paused (`+0xC == 1`). `FUN_08A63C8C` picks the target (foe vs foe's assist), `FUN_08A63F74` re-rolls the
   Feral Chaos (char 0x20) level.
2. Mode dispatch (`FUN_08A640AC`): -1 return; 1 = AiPad step + Scripted walk only (`FUN_08A810A0` busy? then `FUN_08AB31F0` situation
   refresh, `FUN_08A874B0` movers, `FUN_08A80920`); 3 / 4 / 5 run their module after the same prologue; 0 / 2 continue.
3. Prologue: `FUN_08848078(plya)` and `FUN_08AB7F40(ctx, comb, setup record +0x30C, form)` rebuild the equipped-attack mask; return if
   no target (`FUN_08AB32B8`) or actor `+0x380 & 2` (pre-fight).
4. Per-frame updates in order: situation `FUN_08AB31F0` (section 4), AiPad step `FUN_08A9657C`, movers `FUN_08A874B0`, timer
   `FUN_08AA53B0`, `FUN_08A9A69C` (clear-state helper), wait-state `FUN_08AA2054`, **Tactics update `FUN_08A9AEC4`** (section 5).
5. If the scripted walk is busy (`FUN_08A810A0 == 1`) it runs and the rest is skipped.
6. **Decision gate**: skipped while the global pause `*(DAT_08A405E0+0x278)` or `actor+0x5B5 & 1`. Otherwise: if the actor is in a
   cancelable state (`FUN_088378E8` / `FUN_088378F8`: EX / burst phase) and EX controller `+0x784` is idle -> lock request 1, clear state,
   skip the decision. Else if situation flag 2, 0xE or 0xD is up, or the actor state is 0x384/0x385/0x38E/0x38F (`FUN_08A84174`), **and** the
   wait module `+0x135C` is not already waiting, **and** (flag 0xE is off or neither `+0x193 & 1` nor `+0x194 & 4` is set): the brain only requests
   lock 1 and starts waiting (`FUN_08AA20B8`): the CPU waits for the running action to reach a decision point (events 0x041E / 0x0028). Otherwise
   `FUN_08A9FF80` (tactic select + execute) runs, and lock request 3 / 2 / 1 is issued (see above).
7. Mode 2 only: the enum mapping above.
8. `FUN_08A965E0`; mover kick `FUN_08A876A4(0,0,movers,actor,7,0)` when `FUN_08A840A8` (state 5 phase bits) and no mover active.
9. Chase / throw tail: if the actor script state `**(+0x3A4) == 0x13` and `FUN_08A85150` (chrp ability 0x11B), and the foe is linked
   (`+0x484`) via `FUN_0883E9E4`: press 0x15 and, if 0x0D is not held, directional step 0 (the CPU keeps dashing at the foe in a chase).
10. **Hazard dodge** (not mode 2, and `FUN_08935B50(DAT_08A64E58,3) == 0`): scan hazard objects 3..0x1F (`FUN_08897A68/F1C`, bounding test
    `FUN_0885BEB8` against a point at the actor with radius `FUN_08837014`); if one overlaps and `brain+8 < 3`: airborne (`FUN_088374B0`) ->
    directional step 0; grounded with dash available (`FUN_08A83DE0`, `FUN_08AB344C`) -> press 0x10 (count `+8`), then if the actor speed is 0 and
    the foe exists push the stick away from the foe (`FUN_08A966AC` with the normalized foe-to-actor vector). So the CPU dodges at most 3 hazards per brain life [C for the cap; whether anything resets `+8` was not searched, G].

## 4. Situation flags (AiCtx+0x198, ctor `FUN_08AB2EF0`; builder `FUN_08A82558` -> `FUN_08A83590`) [C for sources, G for names]

The situation object is `0x1B0+` bytes: `+0` enabled, `+4` AiCtx back pointer, `+0x10 + 12*i` the **34 (0x22) flags**: byte `+0` now, `+1`
previous frame (`FUN_08A82558` shifts them, then rebuilds); `+0x4D`, `+0x1A8`, `+0x1AC` housekeeping (cached attack-record id, a
random byte). Readers: `FUN_08A82638(sit, i)` flag now, `FUN_08A82684` rising edge (now and not previous), `FUN_08A826F4` falling edge,
`FUN_08A82764` a float companion value (`FUN_08A82764(sit,4)` etc.). `self` = brain actor, `foe` = `FUN_08A973A8(AiCfg)`; `FUN_08838300` etc. are only
used on the vector parts. Sources (word offsets in the builder; one `S` per flag):

| i | Source (builder) | Reading |
|---|---|---|
| 0 | `FUN_08A83F80(self)` = `FUN_08838074` | self is in an attack-class action [G] |
| 1 | same on foe | foe attacking [G] |
| 2 | flag 0 and not `self+0x193 & 1` | attacking and not yet at its decision window |
| 3 | `FUN_08B33580(self)` | chase-window gate (fighter pre-update bit 0x200) |
| 4 | `FUN_08B3362C(self)` | chase-from-air gate (bit 0x400) |
| 5 | `FUN_08A827AC` != 0 | the foe has a live attack record (incoming attack) |
| 6 | foe `+0x380 & 8` or (`+0x542 == 1` and not `+0x5B7 & 0x20`) | foe knocked / blown [G] |
| 7 | `FUN_08A8310C` out 0 | threat / hit-range test [G] |
| 8 | `foe+0x193 & 4` (`FUN_08837A24`) | foe in the "punish window" event 0x22 |
| 9 | flag 8 and vtbl `+0x154` | foe punishable and grounded [G] |
| 0xA | `FUN_08AB78E8(manager)` | global battle-active [G] |
| 0xB / 0xC | `FUN_08ACAA9C(+0x784)` self / foe | in EX Burst (ExCtl state 7) |
| 0xD | `FUN_08B2F95C(self)` | pre-update bit 0x80 (state fact) |
| 0xE | `self state == 0x18 and not +0x193 & 1` | in a ground attack, decision window closed |
| 0xF / 0x10 | `FUN_08A840A8` self / foe | EX / burst phase bits (`+0x5B3 & 7`, state 5) |
| 0x11 | `self+0xD44 != 0` | has a form record [G] |
| 0x12 | `FUN_08A82FB0` | the CPU's own action is mid-sequence [G] |
| 0x13 | `FUN_08A83024` | |
| 0x14 | `FUN_08837310(foe)` | foe blocking |
| 0x15 / 0x16 | `FUN_08B33508` / `FUN_08B334D0` | Brave / HP attack allowed (`+0x194 & 0x80`, `+0x195 & 1`) |
| 0x17 | `FUN_08A828FC(sit, foe)` | |
| 0x18 | a foe-owned object of type 1 is alive (loop `FUN_0880844C`) | foe projectile / summon out |
| 0x19 | neither dash (`FUN_08AB344C`) nor guard (`FUN_08AB3540`) available | "cannot dash or guard" |
| 0x1A | `FUN_08A8310C` out 1 | |
| 0x1B | self: `+0x193 & 4`, blocking, `FUN_08837458` or `FUN_08A84174` | self busy / hit-stunned |
| 0x1C / 0x1D | `self+0x384 & 0x40000`; `self+0x5B1 & 8` | |
| 0x1E | foe state 0x13 or 0x19 | foe dashing |
| 0x1F | `FUN_08837458(foe)` | foe hit-stunned |
| 0x20 | foe `+0x380 & 0x28000` | foe down / launched [G] |
| 0x21 | `self+0x197 & 0x40` | self special-ready [G] |

The decision gate (3.1 step 6) uses flags 2, 0xE, 0xD and 5 (via `FUN_08A82638`), and the tactics (section 5) test flags 3, 4, 7, 0x12, 0x17,
0x19, 0x21 and edges of 3, 0x10, 5, 2 and 0xE.

## 5. Decision and behaviour: Tactics, Programs, movers

### 5.1 Tactic layer (`brain+0x11C0`, update `FUN_08A9AEC4`, select `FUN_08A9FF80`) [C]

A tactic is a pair **{condition, starter}** of member functions; the table is at `0x08AA1C00` (22 x 16 B, `FUN_08A9B5B0` copies it to the
stack and walks 0..21 in order). `+4` = current tactic id (-1 none), `+8` = last committed id (kept for 0x14 / 0x0F), `+0xB4/+0xB8` plan length / cursor
(the plan steps are 8-byte `{waitFlag, stepKind}` at `+0x34 + 8*i`), `+0xC0/+0xC4` plan memory, `+0x1C` float timer, `+0x148` timer set
(`FUN_08A7E7FC`: bit set of "recently used" cooldown flags, bit 0 = reset latch, 7/8/0xA/0xF/0x10 ...).

Per tick `FUN_08A9AEC4`: decay timers (`FUN_08A7E82C`), run the Planner update (`FUN_08A66094`), clear `+0x14` unless the foe's script state flag `+4 & 8`
(hit) sets it; refresh the state tracker (`FUN_08A7ED68`: enum 1/2/8 stored to `+0x18`); on situation flag 5 rising set cooldown bit 0x20; then
`FUN_08AA0F04`, `FUN_08A9C780`, `FUN_08AA141C`, `FUN_08A9C820` (per-frame sub-handlers of the active tactic).

Selection (`FUN_08A9FF80`) when the Program queue is empty (`FUN_08A65904`) or at a plan boundary: `FUN_08A9B4CC` (reset when cooldown bit 0 is clear), `FUN_08A9C5B0`,
`FUN_08A9B0AC` (**EX request**: if the foe is not blocked/hit and the actor can EX (`FUN_08B337A0`, not revenge) and the seco style `FUN_08AAF6A0` says yes, press 0x12),
`FUN_08A9C670`, `FUN_08A9C96C`; then **`FUN_08A9B5B0`** picks the first tactic whose condition returns 1 and whose starter returns 0 and leaves the out byte
unset; the starter queues Program ops and a plan. In mode 2 (helper) the choice is instead made from the state-tracker enum (a fixed switch: 0 attack chain,
1/2 left/right press, ...). If no tactic accepts (id stays -1) and the queue is empty, the executor `FUN_08AA0AF0` runs plan steps.

| Id | Condition (flags; helper) | Starter queues | Reading |
|---|---|---|---|
| 0 | EX controller idle-ish (`FUN_08ACAA74`) and not mode 2 and timer `+0x1C <= 0` | `FUN_08A67AC0`, `FUN_08A67B08`, press 0x12, `FUN_08AAF8A8` | EX Mode / Burst decision [G] |
| 1 | not mode 2; `FUN_08B2FAEC(self)`; the foe's EX meter below limit; `FUN_08A5018C` (EX button window) | `FUN_08A67AC0`, press 0x12 | ask for EX Burst answer [G] |
| 2 | flag 3 rising, not 0x12, no Program op 5 queued; style `FUN_08AB1638 >= counter`; `FUN_08AAF92C`; combo continuity vs last move | `FUN_08A6948C`, attack chooser `FUN_08A9B95C` | continue a combo / chain [G] |
| 3 | flag 4 and its float >= seco threshold (`seco+0x60`); not 0x12; no op 5; cooldown bit 0xF free; `FUN_08AAF92C` | `FUN_08A67B78` | counter-attack the foe's attack (flag 4 = foe event 0x22 window) [G] |
| 4 | Program timer ordering; flag 0x21; not 0x12; no op 5; cooldown 0x10 free; `FUN_08AAFD1C` | `FUN_08A67BBC` | special move when flag 0x21 [G] |
| 5 | flag 0x17; style threshold `FUN_08AB13FC <= +0xC8`; no op 0xC / 5; self not blocked; foe `+0x31C <= 0` | `FUN_08A9B8A8` + op | pressure / approach [G] |
| 6 | always 0 (stub) | | unused |
| 7 | flag 7, no op 5 / 9, not 0x12, flag 0x19, no op 4; float of flag 6 | `FUN_08A9C05C`, `FUN_08A9C444` | **chase / dash** attack [G] |
| 8 | flag 5, no op 5 / 10, not 0x12, flag 0x19, flag 0x11 | `FUN_08A9C05C` | approach with Brave [G] |
| 9 | no op 5, not 0x12, flag 0x1E, no op 4, flag 0x11, float of flag 6 | `FUN_08A9C444` | answer a dashing foe [G] |
| 10 | flag 0xF edge, no op 5 | | state recovery |
| 11 | falling edge of flag 5, flag 8, flag 1, not 0x12, no op 0x12 / 5 | `FUN_08AB0860` | punish after foe attack [G] |
| 12 | `FUN_08AA1844` (shared with 11) | | |
| 13 | `FUN_08AB2108` (seco owner row exists) and `FUN_08B2FAEC` | | character-specific [G] |
| 14 | flag 0x10 rising, not 0x12, no op 5 | `FUN_08AB0F30` | guard release / get-up |
| 15 | not 0x12, no op 5, edges of flags 2 and 0xE | `FUN_08AB0658` | after an action ends |
| 16 | `FUN_08A84024`, self not in a fall | | recovery |
| 17 | chrp ability 0x12E held? (`FUN_088BF4CC(.., 0x12E)`), no op 5 | | ability-gated |
| 18 | `FUN_08AC92AC` | | |
| 19 | not 0x12, op 0x11 / 5, flag 0x19, `FUN_08838074(foe)` | | dash-cancel [G] |
| 20 / 21 | stubs calling into later handlers | | |

(The condition column is read from the code [C]; the "reading" is a guess [G]. Tactics 0x14 (20) and 0x0F (15) are special-cased in the selector: they keep
their id as `+8` and advance the plan cursor `+0xB8` instead of ending.)

### 5.2 Planner and Program ops (`brain+0xFD0`, `brain+0xC9C`) [C]

The **Program** (`+0xC9C`) is a queue of `{type, arg}` entries (100 max; `FUN_08A65904` empty, `FUN_08A6587C(prog, type)` contains-type, `FUN_08A65984` iterator,
`FUN_08A657C4` pop front, `FUN_08A65A84` clear). `FUN_08A66234` (Planner run, each frame): repeat { for every entry run `FUN_08A6E19C`, which
validates the entry (`entry[0] == 1`, `type <= 0x50`) and calls its handler through the 81-entry table at **`0x08A7AD18`** (8 B per entry: s16 this-adjust,
s16 vtable index, function); the handler returns "finished" through byte 1 and "blocked" through byte 2; a finished entry is popped and the next
one runs in the same frame; the loop ends when an entry stays } (so several short ops can execute in one tick). Op type 0x0C is the one the tick test `FUN_08A6587C(prog, 0xC)` reads
(an op that must not be interrupted), 5 = an attack in progress, 9/10/4/0x11/0x12/0x13/0x14/0x0F/0x0E = approach, retreat, guard, jump variants (reading [G]).

Handlers (type: address; roles from what each calls, [G] names):

| Types | Handlers | Role |
|---|---|---|
| 0, 1 | `08A6E290`, `08A6E464` | begin / dispatch sub-ops 3..0xE (`08A67D80, 67E80, 67F8C, 6808C, 6818C, 683CC, 68950, 68A68, 68B0C, 68BB0, 68C54`): the "attack / approach" family |
| 2, 3, 9 | `6E6A0`, `6E7B4`, `6ECCC` | timers / wait (call `FUN_08838300`, a frame counter) |
| 4, 5, 6 | `6E8C8`, `6E958`, `6E9E8` | airborne checks / pure waits |
| 7 | `6EA38` | wait until the foe comes into seco range (`FUN_08AACB10`) |
| 8, 53, 65 | `6EC20`, `70DF8`, `719EC` | `FUN_08A75A14` (distance-to-foe movers) |
| 10, 11, 13, 14, 15 | `77DD8` (6 KB), `6EE18`, `7860C`, `6EED8`, `6EF64` | **walk / strafe / jump-in** with `FUN_08A6B904, 6B9D8, 6CCB4, 6C68C` |
| 12 | `78320` | approach with air/dash handling |
| 16, 20 | `6F010`, `6F688` (3 KB) | **attack execution** (`FUN_08A64FB0` slot kind, `FUN_08A672F4`, `FUN_08A7B468/4F0/568` attack-request state) |
| 17, 21 | `6F2E4`, `6F96C` | wait for seco range |
| 18 | `6F39C` | step along a vector toward the foe (`FUN_089A3B..` vec math, state 0xC check) |
| 22, 23 | `78948` (4 KB), `6FA18` | attack chain / combo continuation (`FUN_08A7C1DC` attack chooser) |
| 24 | `6FBFC` | EX / assist related (`FUN_08A87AF8`, `FUN_08AAF3DC`) |
| 25 | `78DBC` (11 KB) | **Chaos-only script** (hard-coded char 0x17, `FUN_08A6A2F4`) |
| 27, 28 | `79550` (7 KB), `6FDF4` | EX Mode use: press 0x0C, 0x0D, 0x1D (form change) |
| 32 | `79B94` | dash / evade: press 0x15, `FUN_08A52FE4` |
| 34..38, 55, 56 | `702F8..705A0`, `71064`, `711D8` | **orbit steps** via `FUN_08A96BAC` dir 1..4 (+ `FUN_08AB344C` dash available) |
| 57, 61, 66..69 | `712E0`, `71564`, `71A98`, `71B64`, `71C44`, `71C98` | hold dash (0x15) toward / away from the foe |
| 58, 62 | `79E84`, `7A858` (5 KB) | long walk-to-point with vector math |
| 74 | `71FFC` | press a stick direction 0x17..0x1A (random via LCG) and 0x15 |
| 75, 79 | `7217C`, `72840` | script-timeline waits (`FUN_08834D60`, `FUN_088B39C0`) |
| 76..78 | `723E8`, `72590`, `72754` | situation-timed waits (flags via `FUN_08A82638/764`) and the AiCfg marker `FUN_08A97910` |
| 80 | `72A28` | defence reaction: press 0x0D (jump), 0x10 (air dash), 0x11 (guard) |
| rest | | small waits / flag tests |

### 5.3 Attack choice (`FUN_08A7C1DC(attackReq, request)`) [C, carried from the archived audit]

Called from tactic starters and plan steps with a request record (situation id < 6, window mode 1..6, attack class < 5, plus filter flags). Steps: needs
brat (`objdata+0xA0`, id == objentry `+2`), comb (`+0x8C`), plya (`+0x88`), the setup record's 12 set slots (`FUN_08A652F4`), seco owner row; for every
form and every comb entry it requires: the command equipped (mask bit) or plya `+0x0F & 4`, a stage-0 plya, air/ground match, class match (plya `+0x0E`), the
distance / height window of plya (`+0x24..+0x30`, widened by an offset, tests per window mode), the flags of the request, a brat row, and a **weight**
(`FUN_08A7BDF4`: seco pair `(offset, n)` of the situation, index `offset + min(level, n-1)`, code looked up by `FUN_08AACA88` in `seco+0x15C/+0x160`);
weight 0 removes the entry. The pick is a weighted random draw (`FUN_08AA578C`, rand * 2^-16 * sum). Play-style mode (`AiCfg+0x34`) replaces the weight by
`FUN_08A977D4` (the recorded combo weights `AiCfg+0x158`). The chosen attack index goes to `AiCtx+0x20` and into the Program via `FUN_08A73864` (attack
launcher); a request that returns -1 makes the executor fall back to a plain approach (`FUN_08A66CA8`).

### 5.4 Movers (`brain+0x5B0`, 16 sub-movers, update `FUN_08A874B0`, start `FUN_08A876A4(a, b, movers, target, kind, c)`) [C/G]

A mover walks the actor toward a point: kinds seen are 7 (approach the foe), others for assist / scripted positions. `FUN_08A87AD8` = any active,
`FUN_08A87AF8/B18` accessors, `FUN_08A8707C(mem, 0)` foe-position memory test (used to reject a stale target when building an attack request, request byte `+0x29 = 1`).
The tick restarts kind 7 whenever the actor is in the state-5 phase (`FUN_08A840A8`) and no mover is active, so after any forced state the CPU resumes
closing the distance on its own [C].

### 5.5 What this means for behaviour [G]

* No per-frame "difficulty" number exists: **strength** picks a seco personality record (16 records, tier 0..5 feeds EX Burst press-rate tables) and **level**
  picks a style id (which attack weights apply); both are tables, not scalars (section 6).
* The CPU only decides at action boundaries (flag 0xE / events 0x041E, 0x0028), so reaction time is the length of the current motion; the hazard dodge is the
  only interrupt and is capped at 3.
* Measured (9 Dec, strength 9, Lightning, Training CPULOG): a maximum-strength CPU acts on the first tick a hit reaction hands control back and never
  earlier: an air stagger 560 went straight into an air attack (script 10049) on the tick its 50-tick motion ended; a launch 550 -> fall 101 -> air dodge
  440 one logic tick later. The reaction lengths were the same as for a CPU that does nothing (fighter-update.md, control timing).
  Blow-away into a wall / floor rush (Kain's Circle, 700 -> 704 / 750 -> 754, 7 samples, brain on only from the hit: Training `PSPRECOMP_TRAINING_AIREACT=<ticks>`
  with CPU ACTION Stand): strength 9 left the rush at 124-132 (1/60 s from the hit) into the fall 101 and dodged (sideways 460) 62-72 later or attacked;
  it did not use the rush's own act-now (`+0x193 & 1`, about 70 into 704), which a CPU that dodges on the first allowed tick takes at 100-104.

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

### 6.1 Where level and strength come from (menu -> setup block) [C unless tagged]

**Setup block fields.** `0x09AFB8A0 + side*0x1060`: `+0xF34` controller type (s16), `+0xF36` **level / style key** (s16), `+0xF38` **strength / personality key** (s16),
`+0xF3A`, `+0xF3E` two more s16 (`FUN_088FB934(charId, arg, 0/1)` lookups into a table, -1 when missing; set only by the type-5 builder), `+0xF40` play-style block.
`FUN_088F8D34` clears the block (type 0, `+0xF36..+0xF3E = 0xFFFF`, `088F0000.c:6323`). Brain consumers: `FUN_08A640CC(brain, +0xF36)` -> `AiCfg+0xC`, `FUN_08A64100(brain, +0xF38)` -> `AiCfg+0x10`.

**The only writer of the two values for a built CPU is `FUN_088FA2AC(side, char, row, level, typeArg, playerLevel, set0, set1, items, form)`**
(EBOOT, called from the round interpreter `FUN_0891CFC4` for a request record of **type 5**; the record is `0x2E8` bytes, type s16 at `+0x68`, args at `+0x78..`):

| Request-record byte | Meaning | Goes to |
|---|---|---|
| `+0x78` | character id | `FUN_088B3B98` p4 |
| `+0x7C` | **strength tier** `row` (screen value - 1, 0..8) | row index into the 0x14-byte table (below) |
| `+0x7D` | **level** field: 0 = Auto, else 1..100 (bit 0 of word `+0x90` = relative to the player's level) | record level, clamped 1..100 |
| `+0x7E` | **type** (-1 = Random, else 0..7) | `+0xF36` |
| `+0x7A / +0x7B / +0x79 / ptr +0x80` | item / ability overrides (-1 = none) | record `+200 / +0xC9`, loadout |

`FUN_088B3B98(out, rec, char, row, level, typeArg, ..., playerLevel, ...)` does: seed the LCG from `sceKernelGetSystemTimeLow` (`FUN_089C5FB8`); `rowp = table + row*0x14`;
`strengthKey = rand() % (rowp[1] - rowp[0] + 1) + rowp[0]` (a **random draw in the tier's [min, max] range**, ints at row `+0`, `+4`); level = given, or
`playerLevel + (s16)rowp[+10]` when 0 / unset, clamped 1..100 (the **Auto level**: the human member's level plus the tier's offset); `typeArg == -1` -> `rand() & 7`.
Outputs: `+0xF36 = typeArg` (0..7), `+0xF38 = strengthKey`. The row table is the first of the five tables handed to `FUN_088B66AC` (`DAT_089D7304 = file + 0x10`,
count at `file+8`, 4cc string at `0x089CB928` = `acco` [C for the string, G for what it is]); it is read from the disc at runtime, so ranges are not dumpable statically.
Observed draws [L: tag-team.md "Enemy members get their matchup's CPU settings"]: tier 4 (strength 5) -> key 7; tier 1 -> 9; tier 8 (strength 9) -> 0 (these are single random
draws; the tier -> key relation is **not monotonic** in the three samples, G: keys index personality records whose `next` chain, not the id, orders strength).
Type values 0..7 are all valid level ids of the style table (`0..28` are accepted), so **TYPE selects one of eight styles 0..7**, Random picks one of them at battle start.

**Menu choices (Quick Battle, user screenshot + [L] tag-team.md / testing.md)**: STRENGTH (CPU) 1..9 (default 5 "Average") -> `+0x7C = strength - 1` (tier 0..8);
LEVEL (CPU) "Auto" + 1..100 (the list shows 1/101: Auto then 100 levels; `+0x7D` = 0 for Auto, else the level); TYPE (CPU) 1/9: entry 1 = Random (`+0x7E = -1`), entries 2..9 = types 0..7
(measured: entry 3 gave `+0x7E = 1`); STAGE 1/20 (Random first), RULES 1/8, JUDGMENT 1/5 (None, Cosmos, Chaos, Double, Random) go to other words of the same per-round block (menu
screen block `screen + 0xA58 + 0x16DC*i`: `+0` stage list index, `+3` strength tier, `+4` judgement, `+5` rules) and are not part of the brain setup. The Party / Tournament route stores the same
three values in the group struct node `base + 104 + 744*i` (type-5 command, bytes B4 strength tier, B5 level, B6 type); `*0x089D8508 = base`. The menu overlay copies those nodes into the
request records in `FUN_08A0BB34` (menu overlay; vtable slot at `0x08A0BECC`, sibling `FUN_08AB2500` at `0x08AB282C`): per 40-byte member element, if word `+0` bit 0 is set the record becomes type 5 with
element `+8 -> +0x78`, `+12 -> +0x79`, `+24 -> +0x7C` (tier), `+16 -> +0x7D` (level), `+20 -> +0x7E` (type), `+28/+32 -> +0x7A/+0x7B`, `+4 -> +0x90` [C, read from the generated code];
otherwise it is a type-0 / 1 record (a human's own save character, setters `FUN_08B42EDC..` / `FUN_08B42F90`).
The play-style (`+0xF40`, controller type 2) is **not** chosen by these menu options: it is copied from the player's recorded style by `FUN_08B2F274`, only for
type-0 records of a CPU-flagged own character found by `FUN_088C04B4` (list `{1..22, 24..32}` at `0x089CBA68`). The Quick Battle TYPE option therefore maps to `+0xF36`, not to the play style [C].
I did not locate the menu code that moves the cursor between the 9 / 101 / 9 entries (no immediate-constant hit for the field offsets in the menu overlay); the value ranges above come from the
tag-team notes and the screenshot [L]. Runtime check if wanted: read halfwords `0x09AFC7D6 + side*0x1060` (level / type) and `0x09AFC7D8` (strength key) after the VS page.

**Still open** [G]: the 'acco' row contents (min, max, level offset per tier); how 1v1 "CPU Select" (as opposed to the Party / Tournament screen) fills the same fields (its CPU is 9960 HP versus 9321 for the tier-5 screen, so it uses another builder: request types 1..4 `FUN_088FA058 / FUN_088FA11C / FUN_088FA9A8` write `+0xF34..` directly); the semantics of every seco array other than 0x24, 0x150, 0x1A8, 0x1B4, 0x1C0.

**Update (9 Dec 2026):** the menu side of 6.1 (cursor storage, Auto level, Random type, the 1v1 CPU being a plain type-5 member record built by `FUN_0891A9B4`, no separate "CPU Select" builder) is documented in menu-quickbattle.md sections 3-5.
