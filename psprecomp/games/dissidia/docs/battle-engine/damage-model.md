# Damage model (BRV, HP, break, EX)

Confidence tags: **C** confirmed from code, **G** guess/inferred. All math is deterministic Q16 on 64-bit values (two words):
`FUN_08AE0274` mul, `08AE01C0` div, `08AE0418` add, `08AE04B4` sub, `08AE0350` MAX, `08AE03B4` MIN, `08998588` / `08998644` 64-bit mul/div. Constants at 0x08AE7B70: 1.0 = 0x10000, 0, 9999.0, 100, 8.0.
RNG: LCG, seed at 0x09B6C270, `seed = seed*0x343FD + 0x269EC3`, value `(seed>>16)&0x7FFF`, used as `rand % N`.

## Architecture

The damage module (overlay 0x08AE0000..0x08AF3000) is an event listener. `FUN_08AFD170(bus, type, data)` walks listeners (head at object+208). Handler `FUN_08AE17FC(listener, code, sender, data)` jumps via the table at 0x08AE7BE0 (46 codes). Code 0 -> `FUN_08AE45B8` (BRV hit), code 1 -> `FUN_08AE5BC8` (HP hit, posts event 0x1D to HP module), others small (2, 6, 7, 8, 19, 20, 24, 26, 27, 28, 31, 33, 41/42, 45). HP module `FUN_08AF02C0` (jump table 0x08AF0978). The battle controller `FUN_08886C88` runs per-side modules each frame: C+8 `FUN_08AECE14`, C+16 `FUN_08AEFBBC`, C+24 damage handler, C+32 EX gauge handler, C+40 assist gauge machine (`FUN_08AED330/083C/EE124`).

## Hit queue

Actor+0x534 -> combat module; u8 count at +0x300, 64-byte entries from +0x180:
+0x20 atkp*, +0x28 target, +0x2C attacker (kind 1 skipped), +0x30 s16 HP-hit damage (attacker BRV snapshot), +0x32 s16 BRV per-hit percent. (C)

## BRV hit (`FUN_08AE45B8`, per entry)

1. `P = atkp+0x10` (s16). If atkp flag 0x01: `P = rand%P + 1`. P==0 skips (C). Negative P branch unverified.
2. `P' = P * EXscale(attacker)` (`FUN_08B34244`): product of per-character EX-mode scalers: Cloud/Tidus mask 0x1 (`FUN_08B345F8`, scales with HP lost x spec byte +9), Tifa mask 0x80000 (`FUN_08B34650`, scales with EX gauge x spec byte +10), Cecil mask 0x400 (`FUN_08B346B0`, constant at 0x08B3AAA8). (C structure, G exact constants)
3. `A = attacker+0x109C`, `D = defender+0x10A0 + defender status[+0x24]`.
   `M = A>=D ? 1 + 0.1*(A-D) : 1/(1 + 0.1*(D-A))`. (C; 0x1999/65536 ~ 0.1)
4. atkp flag 0x40 with equal +0x10B4: x8.0 (G).
5. `Base = M * (P'/100) * (entry+0x32/100)`.
6. `T = Q16(S4) * Base` where S4 = vcall +408 on the target = actor+0x1094; `B = MAX(1.0, T)`. Which actor's S4 is used is inferred (G, probably defender). Sanity: charmod tooltip says power 3-8 normal and 10-16 finisher, i.e. damage ~ P% of S4.
7. Modifiers: `D = B * (crit + s3/100 - s5/100)`, clamp [0, 9999]. 
   - Offence % s3 from attacker effects 0x91, 0x87 (0x88 if atkp flag 0x80), 0x9A, 0x36, 0x37, 0x43 (form-keyed), 0x59, 0x5A, 0x162 plus the timed-buff bytes (+0x1288/+0x128B).
   - Defence % s5 from defender effects 0x9C, 0x89 (0x8A), 0x13A/0x138 (consumed), 0x43.
   - Proc effects: 0xFC (consumed, roll, result flag |= 1), 0x58 (consumed, flag |= 0x80).
8. Overrides (C): defender effect 0x03 (BRV) / 0x04 (HP attack) -> 0; effect 0x0F with chance -> 1.0; defender +0x188 bit 0x20 or +0x197 bit 0x80 (invulnerable/armoured) -> 0.
9. Result `D>>16` goes to `FUN_08AE6D2C(event, msg, dmg, flags)`.

### Critical (`FUN_08AE70E4`, returns 1 on crit)

`chance = specbyte[+1] (base) + atkp+7 + effect params`. Attacker effects 0x140, 0x142, 0x13C/D/E, 0x141, 0x143, 0x6 (atkp flag 0x80 clear) / 0x7 (set), 0x30-0x32, 0x6F, 0x5F, 0x93; defender reductions 0x149, 0x14B, 0x147, 0x146, 0x148, 0x14A, 0x4B-0x4D, 0x8; plus buff bytes +0x1290/+0x1293. Test: `rand % cap < chance` (cap = spec byte +0). Multiplier = `MAX(1.0, clamp(R*int(spec+8), int(spec+12), int(spec+16)) * h/100)` with R = BRV/status+0xC ratio; roles and constants G (spec table pointer `*(0x08B4AF14)+32` is runtime data, not read). On crit: flash effect, `FUN_088593B4` event 1, result flag |= 2.

## BRV transfer (`FUN_08AE6D2C`)

- Attacker BRV += amount (clamp 0..9999) unless flag 0x04; victim BRV = clamp(BRV - amount, 0, 9999). Events 0x11 (victim) and 0x10 (attacker).
- flags & 0x91 -> amount = victim's whole BRV; flag 0x40 -> amount = 1.
- Victim +0x384 bit 0x80000: amount = amount*100/90 (min 1), sets bit 0x100000 (G).
- Break when victim BRV - amount < 0 (not for event types 3, 4): `FUN_08AE3320(victim module, 1, ...)`. It first consumes break-protection effects (0x100 with 0xFF/0xFE counters), then rolls `rand%100` against a global-parameter chance (halfword at 0x09AFB8A0+9640+12+26+24) and on success starts the break (`FUN_08ADFBFC(module+680, ..)` mode 1/2/3, `FUN_08AE3868`). Popup `FUN_08858CB8`.

## HP hit

- Record damage (`FUN_088131BC` -> record+0x38): for HP attack (atkp flags & 2) = attacker's current BRV (`FUN_08813510`: `h[status+0x14]`; 0 if +0x384 bit 0x800000; kind 3 uses master +0x5D4, kind 1 uses partner +0x1108). Effect 0xFB (>0) adds its BRV and zeroes BRV (consumed). (C)
- `FUN_08AE5BC8` posts event 0x1D {attacker, target, dmg = entry+0x30, flag atkp&0x80}.
- `FUN_08AF03E8` (target HP module): `dmg = base*(100+S%)/100`, clamp 0..999999. S% includes effects 0x9D (defender) + 0x9B (attacker) when state flag (+0x3A4 object +4 & 8) is set, and 0x139/0x13B (flag-dependent, consumed). Stored module+12, amount +16.
- `FUN_08AEFF40` (HP step, hooked in runtime/training.cpp): HP left = status+0xC - status+8. Survival effects 0xF8, 0xF7, 0xA0 (random), 0x100 (counters) prevent KO (HP -> 1). Otherwise status+8 += dmg. The hit sets attacker BRV to 0 via event 0x1C; posts events 4/5.
- Wall rush `FUN_08AF061C` (events 10 / 11: victim `+0x380` bit `0x10000` / `0x40000`) [L]: the HP handler's last HP damage (`+0xC`, armed by `+0x14`) x "Wall Rush Damage" (25 %), effects 0x99 (victim) / 0x97 (attacker); never lethal. One record per side, attacker = the other slot fighter. In tag battles the runtime keeps the record per victim (`wallstep_hook`), extras included, and gives effect 0x42 (HP absorb, `FUN_08AF087C`) to the fighter that hit (`absorb_hook`). `PSPRECOMP_TAGTEAM_WALLHP_OLD=1` = before. The "phantom HP step" the guard `PSPRECOMP_TAGTEAM_HPPHANTOM_OLD` skips was this step.

## EX gauge (status+0x18, float 0..10000)

- `FUN_08AEC1EC(handler, bus, amount)`: effects 0x53/0x56 redirect via effect 0xFA and event 0x13 (amount*param/100); else `gauge = clamp(gauge+amount, 0, 10000.0)`.
- `FUN_08AEC338`: gain from EX core points (+0x10C8, flag +0x12A4, table-driven) and orbs (+0x10CA), scaled by global spec % and effects 0x83 (core) / 0x82 (orb).
- `FUN_08AEC000` drains while in EX Mode. EX Mode flag actor+0x5B2 bit 2; controller +0x784. Needs a full gauge, R+Square. Entry via `FUN_08ACB208` / `FUN_08ACA77C` (form change `FUN_08B33DDC`). Orbs come from atkp+0x0D (`FUN_08ABB60C/690`, `FUN_08808C98`).
- Start gauge: effect 0xE9 (%*10000) in `FUN_08842A5C`.

## Assist gauge (status+0x1C)

Machine `FUN_08AED330/083C/EE124`. `FUN_08AEDA5C` returns 0 if no assist actor (+0x1108); gated by effects 0x54/0x57 and +0x5B6 bit 0x10. A call needs +0x12AC and gauge >= 5000 (`FUN_08B3418C`); manager gate `FUN_08B02784`. Start gauge via effect 0x01.

## Effect set

actor+0x310. `FUN_08835778/98` return it (fallback 0x09AFE820). `FUN_088BF4CC(set, id)` returns entry (s16 params at +4, chain at +12). `FUN_0883F2A0(set, id)` consumes. Ids are system.bin "fnct" ids. Names of most ids are unknown (the id numbers above are what the code tests).

## Open

Which S4 is used; exact crit constants; meaning of S2/S3; atkp flag 0x40/0x200; source of the timed buff bytes; EX orb tables; negative-P branch.


## Corrections from the decompiled C (9 Dec, second pass)

All items below are **[C]** (re-read in `FUN_08AE45B8` / `FUN_08AE70E4` decompile) unless marked.

| Topic | Earlier note | Corrected |
|---|---|---|
| Which S4 | "probably defender (G)" | **Defender**: `local_4c = defender vcall +0x19C` = defender actor+0x1094. `T = Q16(S4_defender) * Base`, `B = MAX(1.0, T)`. A = attacker vcall +0x174 (+0x109C), D = defender vcall +0x17C (+0x10A0) + defender status+0x24. |
| Defence-stat ratio M | 1+0.1(A-D) / inverse | confirmed: `A<D`: `1/(1+0.1(D-A))` via `FUN_08AE01C0`; constant 0.1 = global at 0x08AE7BD0 |
| Final formula | modifiers on B | `D = B*crit + B*off/100 - B*def/100`, then `* (DAT_08AE7CAC/100)` (global BRV damage scale, default 100, read as data at 0x08AE7CAC = 0x64), then clamp `[0, 9999]` |
| Crit multiplier | R = BRV/status+0xC | `R = defenderBRV(+0x14) / attacker status+0xC`; `m = MIN(c30, MAX(c2C, R*c28))`, then `* (DAT_09AFDE78/100)`, then `MAX(1.0, m)`; c28/c2C/c30 are floats at `*(0x08B4AF14)+0x28/+0x2C/+0x30` (runtime spec, NOT readable statically). Result flag |= 2 and flash event |
| Zero overrides | "defender effects 0x03/0x04" | Effects **0x03 (BRV) / 0x04 (HP)** are looked up on the **attacker's** set (`FUN_08835798`, fighters only) -> damage 0. Defender effect 0x0F with `rand%100 < param` -> damage = 1.0; defender invulnerable (+0x197 bit 0x80 or +0x188 bit 0x20) -> 0. Kind-1 attacker (assist) sets result flag 0x20 |
| Flag 0x40 (atkp+8) | "x8.0 G" | `(atkp+8)&0x40` and equal +0x10B4 (equipment class) of both: `Base *= c(0x08AE7BD8)` (64-bit const, G = 8.0) |
| Flag 0x200 (atkp+8) | open | result flag 0x100 (hit-record flag) [C]; meaning of 0x100 downstream unknown |
| Flag 0x01 (atkp+8) | rand | `P = rand%P + 1` confirmed |
| Per-hit % | entry+0x32 | `entry+0x32/100` multiplies Base |
| Timed buff bytes | names G | **Confirmed**: set by `FUN_08B34F40(timer, actor, b0..b5, f0..f2)` (action opcode 0x36). +0x1274 timer, +0x127C/+0x1280/+0x1284/+0x1278 floats (unused in damage), bytes: +0x1288 BRV dealt %, +0x1289 BRV taken %, +0x128A BRV crit chance, +0x128B HP dealt %, +0x128C HP taken %, +0x128D HP crit chance. Cleared when the timer reaches 0 (`FUN_08B37604`). Offence bytes use the attacker's byte, defence the defender's |
| Offence/defence effect ids (BRV) | list | attacker: 0x91 (type 1 result), 0x87 / 0x88 (HP flag), 0x9A (state `FUN_088378E8`), 0x36 (EX Mode), 0x37 (+0x5B6 bit 0x10), 0x43 form-keyed (+0xD60), 0x59/0x5A (status+0x28 bit 4), 0x162 stat-conditional (`FUN_08847B0C`), 0xFC proc (rand%100 < p, consumed, flag |= 1), 0x58 (consumed, flag |= 0x80), 0x6F (type 0: forces `local_1b0` mode). defender: 0x9C, 0x89 / 0x8A (+ consumed 0x13A / 0x138 when status+0x28 bit 4), 0x43, 0x162 |

### Crit chance (`FUN_08AE70E4(mod, event, atkp+7, kind==assist, 0, hpFlag)`) [C]

```
S = *(0x08B4AF14)   // runtime spec, bytes: +0x20 cap, +0x21 base, +0x22 EX Mode, +0x23, +0x24, +0x25, +0x26
c = S[0x21]
 + S[0x22] if attacker +0x5B2&4 (EX Mode)  (+ effect 0x140 if defender lacks 0x149)
 + S[0x23] if (DAT_08A405E0+0x278 != 0 && +0x26C == attacker)   // battle-mode condition, G
 + S[0x24] if module type == 2;  + S[0x25] (+ effect 0x142, consumed bit 8; defender 0x14B blocks) if mod+0x26F==1;  + S[0x26] if mod+0x270==1
 + effects 0x13C/0x13D/0x13E(0x147/0x146/0x148 block), 0x143, 0x144, 0x145, 0x141, 0x6 (BRV) / 0x7 (HP), 0x30, 0x31, 0x32, buff byte +0x128A/+0x128D
 then c = c * (100 + (0x93 - defender 0x08)) / 100 * (effect 0x6F %)/100
if attacker is an assist (kind 1): only effect 0x5F (defender 0x4A blocks)
c = clamp(c + DAT_08AE7CB0(=0), 0, cap)
crit = rand % cap  <  ((atkp+7 + c) * G) / 100          // G = s16 global DAT_09AFDE76
```

### Still needs runtime data (do not guess)
- Spec block at `*(0x08B4AF14)` (crit cap/base, multiplier c28/c2C/c30) and globals DAT_09AFDE76 / DAT_09AFDE78 (percent scalers); DAT_08AE7CAC is 100 in the overlay image.
- Constants 0x08AE7BD0 (0.1 expected), 0x08AE7BD8 (x8 expected) are 64-bit Q16 pairs read as high word: they sit in the overlay image and could be dumped, but the pair layout was not verified.
- Effect id names (system.bin "fnct").
- Meaning of S2/S3 (+0x10A4/+0x10A8): no reader found in the BRV/HP/crit paths read here; unresolved.
- EX orb table contents: see ex-assist.md.

## EX Burst finisher damage path (9 Dec) [C unless marked]
1. The mini-game result (ex-assist.md 3.4) only selects which burster scripts play: round scripts `0x1FA6..` (8102..) and finishers `0x2134..0x2137` (8500..8503; `0x2134` best, `0x21FC` rare variant). Some mini-games also inject hits directly (Laguna `0x933`, Prishe `0xB6D`, Feral `0xCB9`, Kain from a table).
2. Script hits: opcode `0x0108` forced_hit -> `FUN_08808468(attacker, atkpId, target, pos, 1)` pushes into a 32-slot queue at `0x09AF84F0` (0x18 B/slot, id s16 at `+0x14`, -1 free), drained by `FUN_088076D4` -> `FUN_08808AE8` (attack object `FUN_08807A00`/`08807860`, lookup `FUN_08837F14` in the attacker's atkp table, `FUN_08807E6C`, `FUN_08808748`, target vtable `+0x70` receive-hit, `FUN_08813180`). Skipped if target `+0x190 & 0x40`. `hit_window` ops (0x0200) are the volume hits. Retail Bartz 8102..8106: forced_hit LIMIT_ATK02/04/06/08 at f16 + hit_windows (powers 8/6/11/2/10/9/5/7); 8500: forced_hit LIMIT_ATK10 (power 20) at f164 and hit_window LIMIT_ATK11 (HP) at f166..172 [L, d1c_mv hits.json].
3. atkp records (0x44 B): flags 0x02 = HP attack (damage = attacker's BRV, power ignored), 0x01 = random power 1..power, 0x10 sets victim `+0x5B2` bit 0x10 (`FUN_08AE5BC8`). Burst hits are mostly BRV hits (power 2..60); the last record of the finisher is the HP attack (Bartz LIMIT_ATK11 `0x06BC`, Eht LIMIT_ATK06 `0x0302`, Donald ATK06/07).
4. BRV hits use the normal formula; the victim's defence is D' = `+0x10A0` + `*(victim+0x52C)+0x24` (the mash addend). If A < D' the multiplier is `1/(1+0.1*(D'-A))` (`FUN_08AE45B8`). Damage is transferred to the burster's BRV by `FUN_08AE6D2C`.
5. HP hit: damage = attacker's BRV snapshot (record `+0x38` via `FUN_088131BC`/`FUN_08813510`), event `0x1D` to the victim HP module (`FUN_08AF03E8`: x(100+S%)/100, clamp 0..999999), then `FUN_08AEFF40` (survival effects may leave 1 HP).
6. During a burst (`*(0x08A405E0)+0x278 != 0`) the damage module differs: `FUN_08AE5BC8` sets the attacker module to state 5 instead of 1; state 1 (`FUN_08AE16AC`) zeroes the attacker's BRV after an HP hit, state 5 (handler `08AE16A4`, a no-op) does not, so **the burster keeps his BRV** [C]. `FUN_08AE45B8`: no crit white flash and no EX Mode effect `0x36` bonus. `FUN_08AE6678` (periodic effects 0x152/0x153/0x8D) and `FUN_08AE975C` are skipped; `FUN_08AE1238` skips `FUN_08AE1270(.,1)`; `FUN_08AEF4B0` treats it as the HP-bar highlight case; `FUN_08AE0C30` uses column 3 of the spec table at `FUN_08B4ACAC`; `FUN_08AFD170` case 0x10 skips its stat flags. Module states 0..5 via `FUN_08AE1270` (table `0x08AE7CE4`, handlers 08AE1300, 137C, 1428, 1624, 163C, 16A4).
7. EX Mode regen `FUN_08AEFBD8`: every 180.0 ticks (`DAT_08AF0968`) heals `vcall(+0x1A4)/70` x effect 0x95 %, effect 0x159 redirects it; timer resets during a burst.
8. Victim mash `FUN_08A3E4A8` (per frame, burst `+0x250 != 0`, burster not chrp type 0x13): victim CIRCLE press adds power `+0x25C += 1.0` and meter `+0x254 += power`; meter -= 2.0 every frame (not dt-scaled); after the first press power decays 0.2/frame, clamped [5.0, 100]; meter clamped [0,100]. status `+0x24`: 0 for meter < 30, +5 for < 75, +10 for < 90, -5 for >= 90 (zeroed by teardown `FUN_08A3F448`). CPU victim (`FUN_08A3E328`: CPU or effect 0x135) presses via `FUN_08A3E688` when meter <= random threshold from 7-level table `08A405E4` (78/78, 80/75, 75/70, 77/65, 80/60, 83/40, 85/30), repeat delay from `08A4061C`; level index from `FUN_08A3E390`.

## Runtime findings (from runtime/tagteam.cpp, spectate.cpp comments) [L]
* **Slot fighters' damage handlers**: vtable `0x08AE7B50`, owner `+16` = the fighter, state `+8`. States: 3 = the break reaction (BRV zeroed), 4 = the refill ("BREAK" word up), 0 again when BRV is back to base [L: spectate.cpp]. State machine `FUN_08AE1270(obj, state)`; per-frame update `FUN_08AE0D70` (timer `obj+568` counted down by the global step, byte `+665`; sets owner `+0x5B3` bit 0x20 every frame).
* The battle controller `FUN_08886C88` also runs per slot `FUN_08AE090C(handler, module)` and `FUN_08AE09C4(handler, module)`: the BRV state machine (break state, its timer, the refill to base after a break, regeneration). Without them a broken fighter stays at 0 and every later hit breaks again. `handler+28` = last reported BRV (read by `FUN_08AE090C`).
* **Break word (HUD)**: the damage handler's break sub-object (`handler+680`) holds the side panel's "BREAK" UI element at `+72` (elements `+72..+84`). `FUN_08ADFC84(sub)` plays its show animation on entering break state 4 (`FUN_08AE163C`); `FUN_08ADFCC4(sub)` puts it back when the break ends (`FUN_08AE10B0` / `08AE1300` / `08AE16AC` / `08AE3E34` / `08AE4310`) and stops the effect at `sub+88`.
* Break animation state table (overlay data `0x08ADF60C`, `0x08ADF614`, `0x08ADFE7C`, `0x08ADF81C`; a0 = state record, a1 = sub): updates play the "BREAK" burst and shards through `FUN_088D9F5C(element, anim, 1)`. `FUN_08ADFE7C` also calls `FUN_08889F28(side, 0)` (HUD) and spawns the burst's 2D shards at the panel (`FUN_08AEB044(fx manager 0x09B6B830, n, x, y, z)`). The states time the break (skipping them keeps the machine in state 3 for seconds).
* **Steady BREAK**: `FUN_08889FB8(side, kind, on)` -> `FUN_089DE660(hud, side, kind, on)` -> `FUN_089DFD68(group hud+36+84*side, kind, on)`; kind 0 = the steady "BREAK" that replaces the BRV number while broken. Set at a break by `FUN_08AE1040` (on 1), cleared when BRV is back by `FUN_08AE10B0` / `08AE1300` / `08AE16AC` / `08AE3E34` (on 0), side = owner `actor+4300`. `FUN_08889F70(side, kind)` -> `FUN_089DE568` -> `FUN_089DFB68(group, kind)` clears the group's flag byte `+28+kind` (kind 0 called by the same break start / early end).
* **Break animation start**: `FUN_089DE6EC(hud, type, node, group, 1)` starts a panel animation; `FUN_089DEDB0` calls it for the report mask bits. Types 2 / 3 = the break animation ("BREAK" over the number, node `hud+204`) for group 120 / 36 (the source group is the opponent's).
* **HP-damage ghost**: `FUN_089E358C(hud+24, side, amount, ..)` pulses the HP damage (purple, three times) over the side's BRV number. Only caller: the HP damage step `FUN_08AEFF40` (ra `0x08AEFFC8`).
* **Break bonus of a reaction**: `FUN_08AE4310` books the bonus as pending BRV (applied by `FUN_08AE3008`) on the reacting handler's `+20` = its retail opponent handler.
* **Stage BRV** (the centre-bottom number, bonus a break pays): battle-overlay slot `0x08AE7CA0` points at a 3-word record; word `+8` is the current pool, `+0` / `+4` keep the opening value [L: spectate.cpp, found by poking].
* **Hit test**: `FUN_08808EE4(ctx, victim, ..)` is the per-victim hit test of the collision step. `FUN_08838734(attacker, hit info, ..)`: hit info `+28` = the fighter actually hit; the damage chain damages the attacker's foe (`+0x300`). `FUN_0883A150` is the take-hit routine (attack id, reaction, flags, HP damage) [L: framerate.cpp]. `FUN_089DEDB0(world)`: per-frame hit processing of the collision groups (`+36`, `+120`, `+204`).

## Running totals of a fight [C]
Battle module (one per slot; `*module` = its fighter; the fight's controller, argument of `FUN_08886C88`, has both at `+0` and `+4`). `FUN_08AFD170(module, event, data)` adds up: event 0x10 = Bravery damage dealt, `+0x8C` total, `+0x90` largest hit, `+0xAC` a part of it; event 0x11 = Bravery damage taken, `+0x9C` total, `+0xA0` largest hit. These totals are no source for damage numbers: a tag team swaps the fighter behind a module, and every loss raises them. The numbers have their own request, `FUN_08858CB8` (camera-hud.md, "Floating Bravery numbers").
