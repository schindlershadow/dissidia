# The judge / referee object `DAT_089D69F8` ("rules" for one fight)

Created by `FUN_0888700C(this, fighterA, fighterB)` (called from the setup after `FUN_0888BA0C`). One per fight; layout seen in the update [C]. **The purpose labels in bold (EX Force, time limit, HP-only...) are guesses [G]; sizes, constructors and flags are read from code.**

| Offset (word index) | Meaning |
|---|---|
| `[0]`, `[1]` | **per-side combat modules** (0x130-byte objects, ctor `FUN_08AFCB68`): the damage / bravery / HP state machine of that side (see damage-model.md); linked as each other's foe with `FUN_08AFCC18(a, actor, other)` |
| `[2]`,`[3]` | optional per-side module `0x10` (ctor `FUN_08AECDC0`) if rule flag `DAT_09AFDE50 byte3 & 2` |
| `[4]`,`[5]` | per-side `0x18` module (ctor `FUN_08AEFB88`: bravery-break / HP bookkeeping) |
| `[6]`,`[7]` | per-side `0x308` module (ctor `FUN_08AE05A4`, the largest: assists / EX state) |
| `[8]`,`[9]` | per-side `0x10` module (`FUN_08AEBEE8`) |
| `[10]`,`[11]` | per-side `0x2C` module (`FUN_08AED2C0`) |
| `[12]`,`[13]` | optional `0xDC` module (`FUN_08ADC348`, rule flag `byte3 & 8`: **EX Force / special rule**) |
| `[14]` | optional (side 0 only) `0x14` module (`FUN_08AEB9D0`, run when the side's rule record `+6 >= 0`: the **time limit / quest condition**) |
| `[16]`,`[17]` | optional `0x18` (`FUN_08ADD7C8`, flag `byte3 & 1`) |
| `[18]`,`[19]` | optional `0x19C` (`FUN_08AEF220`, flag `byte3 & 0x10`: **HP-only / special victory rule**) |
| `[0x14]`,`[0x15]` | the **judge objects** (virtual `+0xC`): return 0 = undecided, 1 = side 0 wins, 2 = side 1 wins (type 1), 3 = side 1 wins (type 2) |
| `+0x58 / +0x59 / +0x16 words` | running flag / ready flag |
| `[0x2D]` (`+0xB4`) | the **winner actor** (0 = none yet) -> `FUN_08886A58`; `FUN_08886A38(side)` = "is side's fighter the winner" |
| `[0x2E]` (`+0xB8`) | **win type**: 0 = normal KO / bravery, 1, 2 = other finishes (2 = the "time over / special" result passed to `FUN_08B09D88` as `type == 2`) |

## Per frame: `FUN_08886C88(referee)` [C]
Runs (when the running byte is set) for both sides: the combat module step (`FUN_08AFCC80`, `FUN_08AFCDAC(dt, side)`: **damage step with the frame time**), the per-side modules in a fixed order, then the **time-keeper** (`FUN_0888FA30(dt, referee+0x74)`), `FUN_0885EB68` (global clock), then asks judge `[0x14]` and, if it returns 0, judge `[0x15]`: a non-zero result stores the winner (`+0xB4`) and win type (`+0xB8`). On "decided" with the replay rule flag it records the result (`FUN_08887CBC`, `FUN_0888ACE4`).

`FUN_0888696C` = **"fight decided and settled"**: running, ready, a winner set, and neither fighter still locked in a finishing state (`actor +0x5B2 & 0x10` or `FUN_08ACAA74(+0x784)`) unless it is the winner. Only then does `FUN_0888C048` (scene.md) run.
`FUN_08886934` stops the judge (clears running / ready, stops the modules). `FUN_08886AA8` destroys every module.

## What decides a round (from the code read; the judge classes themselves are runtime-registered)
- Judge 0 is the **standard KO judge** (HP 0 of a fighter -> the other side wins); judge 1 optional (**time limit** or the quest rule). The concrete classes sit behind virtual `+0xC`; read them from the objects created in `FUN_088886F8`/`FUN_088887A4` (the stage / rule record at `bs+0x7C8`). Open.
- Rule flags (battle block `DAT_09AFDE50`): byte3 selects optional modules (section "Rule header and optional modules"); the user-visible Rules menu is the `orru` rule slot (21 scalers + ban table), see "Rules menu -> data" below and modes.md section 5. [C]

## Judge classes (added 9 Dec 2026, from `FUN_08886744` / `FUN_08B18C68` / `FUN_08B18E20`) [C unless tagged]
The judge objects are **not** runtime-registered classes: `FUN_08886744(referee)` builds them from the four halfwords `DAT_09AFDFA8 / AA / AC / AE` (battle block `+0x2228..`; `(kind, value)` pairs; -1 = none):
* `referee+0x50` (`[0x14]`, **judge A**) = `FUN_08B18C68(buf, DAT_09AFDFA8, DAT_09AFDFAA, heap)`
* `referee+0x54` (`[0x15]`, **judge B**) = `FUN_08B18E20(buf, DAT_09AFDFAC, DAT_09AFDFAE, heap)`
The frame step (`FUN_08886C88`) calls virtual `+0xC` (`fn(this, referee)`) of A, then of B if A returned 0. Result: 1 = side 0 wins (win type 0), 2 = side 1 wins (type 1), 3 = side 1 wins (**type 2**, "time over / objective failed"). All non-default judges only ever return 0 or 3, so they are **loss conditions for side 0**; the standard KO test sits underneath.

| Judge | kind | vtable -> `+0xC` | Rule [G on the naming] |
|---|---|---|---|
| A | other / -1 (default) | `08B18FE0` -> `08B18838` | **standard KO judge**: for both sides `FUN_08842E20(actor+0x52C)` = `obj+0xC <= obj+8` (HP gone). Only side 0 down -> 2, only side 1 down -> 1, both down -> tie-break by `obj+8 - obj+0xC` then `obj+2` (short), default 1 |
| A | 0 | `08B18FF0` -> `08B189A4` | **time limit**, `value` minutes: if `value < ceil(clock_ms/1000/60)` (clock = `referee+0x5C`) return 3, else the KO judge. `FUN_08886824` also arms the countdown `FUN_0888A224(value*60000)` for kind 0 |
| A | 1 | `08B19000` -> `08B18A2C` | KO judge; if it says side 0 wins but the winner's actor has no finishing flag (`+0x5B2 & 0x10`, `FUN_08ACAA74(+0x784) != 1`) and module byte `[0x31]` != 1 -> 3 (win must be a clean finish) |
| A | 4 | `08B19010` -> `08B18AC4` | KO judge, but if side 0's module `+0x18` or `+0x7C` is > 0 and the KO judge did not say side 0 wins -> 3 (used by rule kind 4 = mode 8) |
| A | 9 | `08B19020` -> `08B18B14` | KO judge says side 0 wins but module byte `+0xC5` is 0 -> 3 |
| B | 5 | `08B19030` -> `08B18B5C` | side 0 module stats block (`module+8`) word `+0x5C` != 0 -> 3 |
| B | 6 | `08B19040` -> `08B18B7C` | same, word `+0x4C` |
| B | 7 | `08B19050` -> `08B18B9C` | **side 1** module, word `+0x38` != 0 -> 3 |
| B | 10 | `08B19060` -> `08B18BD4` (value = bit mask) | bit 1 -> side 0 stats word `+0x50`, bit 2 -> `+0x54`, bit 4 -> `+0x58`; any set word -> 3 (mode 10 objective flags) |
| B | 11 | `08B19070` -> `08B18C3C` | **side 1** module words `+0x68` or `+0x74` != 0 -> 3 |
| B | other | (none) | no second judge |
The stats words live in the 0xC0-byte block at `module+8` of the 0x130 combat module (zeroed by `FUN_08AFCB68`). What they count [C for the mechanism, G for the event names]: the module keeps an event-flag word at `module+0xC8` (`param_1[0x32]`); `FUN_08AFD424` (per frame) and `FUN_08AFD170` (event hook, called with an event id) only ever OR bits into it. `FUN_08AFCC88` (per frame) then does, for bit i = 0..31, `word[i] += (flags >> i) & 1` where `word[i]` is at `module + 8 + 4*i`. So **stats word at block offset `4*i` = number of frames since event bit i was first raised** (the flag is a latch; judges only test `!= 0`). If the `+0x38`.. offsets above are block-relative (the reading used here, [G] on the base) the judge words map to these event bits:

| Judge B | Word | Event bit (flag value) | Raised by (FUN_08AFD424 / 08AFD170) [G on meaning] |
|---|---|---|---|
| 7 (side 1) | `+0x38` (bit 14) | `0x4000` | actor byte `+0x5B2 & 4` (a state flag of the fighter) |
| 6 | `+0x4C` (bit 19) | `0x80000` | actor flag `+0x380 & 0x10000` (event 10) or `+0x380 & 0x40000` (event 0xB) |
| 10 bit 1 | `+0x50` (bit 20) | `0x100000` | actor word `+0x384 & 0x800000` (event 0xF) |
| 10 bit 2 | `+0x54` (bit 21) | `0x200000` | event 0x24 |
| 10 bit 4 | `+0x58` (bit 22) | `0x400000` | event 0x22 |
| 5 | `+0x5C` (bit 23) | `0x800000` | actor byte `+0x5B3 & 8` |
| 11 (side 1) | `+0x68` (bit 26) | `0x4000000` | the fighter's KO event with `+0x542 != 0` (event 0 handler) |
| 11 (side 1) | `+0x74` (bit 29) | `0x20000000` | same for the second actor (event 1) with `+0x542 != 0` |

Other bits raised by `FUN_08AFD424` [C that they are set there, G on meaning]: bit 1 `0x2` / bit 26 `0x4000000` = owner KO'd (split by owner byte `+0x542` 0 / 1), bit 4 `0x10` / bit 29 `0x20000000` = the second actor KO'd (same split), bit 5 `0x20` = round ended without a KO (fighter flag masks `+0x388 / +0x38C`), bit 7 `0x80` = round ended with the unit table (`+0x534`) credited (its `+0x30` values summed into words `0x29 / 0x2A`), bits 8 / 9 / 10 / 13 / 15 / 17 / 18 = assorted fighter state edges (`+0x5B1 & 8`, `+0x384 & 0x40000`, `+0x3A4` object flag, `FUN_08838178`, a timer reading with the best clear time kept in word `0x2D`, `+0x384 & 0x1000000`), bits 2 / 27 / 6 / 21 / 22 / 31 = set directly by event ids 0x10 (damage tally; words `0x8C / 0x90 / 0xAC` accumulate total / max / side damage), 0x11, 0x24, 0x22, 0x23 in `FUN_08AFD170`. The finer meaning of the bits is not decoded.

`FUN_08AFCC88` additionally overwrites word 0 with the owner's halfword `+0x106E`, word 3 with `+0x1070` (and words 0x19 / 0x1C with the second actor's), and adds one to word 0x18 on frames where owner byte `+0x5B6 & 3` is set.

## Rule header and optional modules
`DAT_09AFDE50` (rule header; set per mode, modes.md section 4): byte0 = rule kind (0..8), byte2 = rule sub-kind (`FUN_088900B0`), byte3 = module flags. `FUN_0888700C` creates, per flag, one module per side (all hook into the combat module's event list `module+0xD0/+0xD4` and receive every `FUN_08AFD170(event, payload)` call through virtual `+0xC`). Sizes, constructors and flag bits are [C]; the purposes below were re-read from the code on 9 Dec 2026:

| Flag | Constructor (size) | What it does |
|---|---|---|
| `0x01` | `FUN_08ADD7C8` (0x18, vtable `08ADDCA0`, init `FUN_08ADD8D0`, event `FUN_08ADDAD8`, notify `FUN_08ADD828`) | **Bonus-objective watcher** [C mechanism, G name]. At init it draws `rand%3` (global LCG `DAT_09AF84D0`), sets row `5 + n` and a threshold `max(fighter stat +0x16 * {150,200,300}%)` rounded up to 100, cap 9999. On event 0x26 (a hit / result tick on this fighter) it tests the condition of its row (0 = fire once; 4 = the foe's stat `+0x30` must be above the threshold; 5..7 = the threshold is reached) and when met sets `+0x14 = 1` and posts a result-screen item (`FUN_0888ACE4` type 3, text id = `halfword [DAT_089D77D8 + row*8 + 6]`, the `brwd` bonus table of system.bin, loader `FUN_088CAE64`). `FUN_08ADD7EC` reports halfword `[row*8 + 2]` (a reward id) once achieved. This is the "bonus condition" shown on the result screen. |
| `0x02` | `FUN_08AECDC0` (0x10, vtable `08AED2A0`) | **No-op placeholder** [C]: `FUN_08AECE08` only stores the owner; no event handler body. |
| `0x08` | `FUN_08ADC348` (0xDC, `FUN_08ADC378`) | **Scored candidate picker** [G]: gathers up to 32 candidates from the fighter's table, sorts them with the score `FUN_088B24B8`, and keeps the best. Role (item / drop / reward pick) not proven. |
| `0x10` | `FUN_08AEF220` (0x19C, ctor `FUN_08AEF284`, event handler near `08ae0000.c:8128..8435`) | **Per-fight statistics / play-style tracker** [C mechanism, G purpose]: four timers plus both sides' HP-lost percentage `(max-cur)*100/max`, accumulating counters from the event stream into a record kept for after the fight (statistics / play-style data); no judge reads it [C]; the read-after-fight consumer is not traced [G]. |

Quick Battle (mode 4) has byte3 = 0xFF so all four exist; Group Battle with the flag has 0; mode 10 has 0xF9 (0x01, 0x08, 0x10 on, 0x02 off). Module `[14]` (`FUN_08AEB9D0`) is made for side 0 when the side record's halfword (`DAT_09AFE05C + 6`) is >= 0 (the time-limit / quest condition value).
Rule kind 1 (mode 7) additionally runs `FUN_08887CBC` when the fight is decided (objective evaluation), rule kind 5 with `DAT_09AFE024 & 1` arms a countdown from `DAT_09AFE028`.

## Global rule scalers (s16, 21 values `0x09AFDE6E .. 0x09AFDE96`, default 100 unless noted) [C layout and names, C/G consumers as tagged]
These are the 21 parameters of the `orru` rule record (modes.md section 5: `+0x1A` of the rule slot, copied to `0x09AFDE6E + 2*i`). The names are the Rules-menu labels (`mess_pk_multi_lobby_0` entry 3, text index = record text id minus 12 for ids 12..23, record text id minus 3 for 32..34, id minus 5 for 41..46). The `Consumer` column is from the code read earlier; where it disagrees with the menu name, the menu name wins as the intent and the consumer is flagged.
| i | Addr | Menu name | Default (min..max, step) | Consumer |
|---|---|---|---|---|
| 0 | 0x09AFDE6E | Initial Stage Bravery | 100 (0..1000, 10) | `08af0000.c:8700` area function (multiplies a float by value/100) |
| 1 | 0x09AFDE70 | Stage Bravery Recovery Time | 100 (100..10000, 100) | `FUN_08AE3D28` (`spec 0x08B4AF14 * v / 100` -> `FUN_08AFE134`) |
| 2 | 0x09AFDE72 | Banish Trap Damage | 100 (0..1000, 100) | `FUN_08AE2DA8` (scales spec floats at `+0x14`) |
| 3 | 0x09AFDE74 | Warp Damage | 100 (0..500, 10) | `FUN_08AE2DA8` (spec float `+0x1C`) |
| 4 | 0x09AFDE76 | Critical Hit Rate | 100 (0..1000, 10) | `Dmg_rollCrit` |
| 5 | 0x09AFDE78 | Critical Damage | 100 (10..1000, 10) | `Dmg_resolveBrvHit` |
| 6 | 0x09AFDE7A | EX Core Appearance Rate | **2** (0..4, 1; "four settings, 0 = none") | not located (the earlier "7C = 2" runtime dump is this word) |
| 7 | 0x09AFDE7C | EX Core Absorption | 100 (0..700, 10) | `FUN_08AEC338` (`Ex_gainFromPoints`) |
| 8 | 0x09AFDE7E | EX Force Absorption | 100 (0..10000, 100) | `FUN_08AEC338` |
| 9 | 0x09AFDE80 | EX Mode Duration (seconds) | **20** (1..120, 1) | `FUN_08AEC000` (`Ex_drain`) |
| 10 | 0x09AFDE82 | Wall Rush Damage | **25** (0..200, 1; "additional damage %") | `FUN_08AE1C68`, `FUN_08AF061C` |
| 11 | 0x09AFDE84 | Bravery Bonus | **10** (-100..100, 1) | `FUN_08AE3C80`, `FUN_08AF8F58` |
| 12 | 0x09AFDE86 | Stage Bravery (gain on break; 0 or 100) | 100 (0..100, 100) | `Dmg_tryBreak` percent roll |
| 13 | 0x09AFDE88 | Assist Break Rate (0 or 100) | 100 (0..100, 100) | `FUN_08AE259C` (`rand%100 < v`) |
| 14 | 0x09AFDE8A | EX Break Rate (0 or 100) | 100 (0..100, 100) | `FUN_08AE2898` (`rand%100 < v`, plus the AI-brain check) |
| 15 | 0x09AFDE8C | Assist Gauge Charge (Attack) | 100 (0..1000, 10) | `FUN_08AEE124` |
| 16 | 0x09AFDE8E | Assist Gauge Charge (Hit) | 100 (0..2000, 10) | `FUN_08AEE82C` |
| 17 | 0x09AFDE90 | Assist Lock Duration | 100 (0..1000, 10) | `AssistGauge_updateLock` / `FUN_08AEE82C` |
| 18 | 0x09AFDE92 | Assist Gauge Depletion Rate | 100 (0..10000, 100) | `FUN_08AED470` |
| 19 | 0x09AFDE94 | EX Damage from Assist Attack | 100 (0..10000, 100) | `FUN_08AEC7D8` (`* v * 0.01`) |
| 20 | 0x09AFDE96 | EX Revenge Duration (seconds) | **5** (1..10, 1) | no reader found yet in the battle overlay / EBOOT export; the dump value 5 is its default [G on the consumer] |

The earlier consumer guesses "BRV regen tick amounts" for DE72 / 74 and "dodge / counter style rolls" for DE88 / 8A are superseded by the menu names (Banish Trap / Warp damage, Assist / EX break rates); the code still shows what they do mechanically (spec-float scaling and `rand%100 < v`). Unit "kind" field of the record: 1 for rows 6, 9, 20 (counts / seconds instead of percent). Record flag 1 on rows 0, 5, 11 = "does not apply to Story Mode" (the help text says so). Retail leaves the scalers at the Official defaults for every non-Quick-Battle mode; only the Rules menu's slots (below) change them [G for non-menu modes: not checked beyond the dumps].

## Rules menu -> data (summary; details and the byte layout in modes.md section 5)
Correction (9 Dec 2026): the rule table at `0x09AFDE98` and the 21 scalers are **not** filled from the `optp` records read by `FUN_088C50D4` / `FUN_088F4454 / 4518 / 4900` (those are the Options screen). They come from the system.bin `orru` tag (loader `FUN_088C55AC`, rule slots `FUN_08929AFC / 08929CCC`): 5 built-in slots (Official, Official (Skill) = Off. (Skill), EX-Centric, AST-Centric, BRV-Centric) plus 5 user custom slots. The Quick Battle RULES list has **None + the 5 built-ins + the active custom slots** (1/8 in the screenshot = None + 5 + 2 customs). A table bit set = **banned** (`FUN_088FB5D0` strips an entry when the "allowed" test `FUN_088C53FC / 54BC / 5534` returns 0). The Rules choice does not touch `DAT_09AFDE50` byte3.
Judgement (None / Cosmos / Chaos / Double / Random, 1/5 in the screenshot) is the round record byte `+4`; where it is turned into Cosmos / Chaos behaviour is **not located** [G]. The four judge words `DAT_09AFDFA8..AE` (`(kind, value)` pairs, referee section "Judge classes") look to be written from the quest / party template, not from the Judgement menu (all kinds seen there are quest conditions: time limit, clean finish, mode-8 loss check, objective flags), so Judgement probably resolves in the result code (`FUN_08B09D88` win type 2) rather than as a judge object [G].

**Resolved (9 Dec 2026, menu-quickbattle.md section 7):** the Judgement choice is the per-fight header byte `DAT_09AFDE50` byte 2 (live `0x09AFDE52`), consumed by `FUN_0888700C -> FUN_088900B0(referee+0x74, byte2)`: the object at `referee+0x74` (called "time-keeper" above) is the **Judgement manager** (value 1 = 3 trigger objects, 2 = 2 objects, 3 = all 5). It does not touch `DAT_09AFDFA8..AE`, which stay `(-1,0),(-1,0)` in Quick Battle.

## Runtime findings (from tag-team.md)

Retail facts collected from runtime notes. Tags: [L] = from the repo doc named; [C] = checked in the Ghidra decompile.

- Retail FINISH machine: first state `FUN_08B05F90` loops over BOTH battle slots and ends their sub-objects (`+1760` `FUN_08ACBEC4`, `+1888` `FUN_08ACF964`, `+2048` `FUN_08AC4934`). Later states `FUN_08B0618C` / `FUN_08B06370`; they clear the sound-request enable byte `0x089D6C98` (`FUN_088A24D4` returns 0 without it, so no effect or voice starts; BGM streams on). Nothing sets it again before the results. [L: TODO list 25 Nov]
- Banish-trap module (stage floor "warp_NN"): per side, table `*0x089D69F8 + 24 + 4*side`. Module `+608` state, `+612` timer. State handler `FUN_08AC4960` knows states 0..4 (0 wait for the warp floor, 1 trap entered + `FUN_08AE36D0`, 2/3 effects, 4 warped, back to 0); state 5 is written by `FUN_08AC4934` (the machine's end) and ignored by the handler. `FUN_08AE2DA8` = per-frame drain, `FUN_08AE36D0` = enter (via `FUN_08AE3AA4(side)`); drains BRV into the stage BRV. Stage BRV object at `*0x08AE7CA0`, word `+8`. [L: TODO list]
- `FUN_08A23DA8` (battle overlay) is the per-side summon manager step (`this` = `0x09AEE40C`, ex-assist.md); an older runtime note called it the rules step that "picks the loser", which the decompile does not support [C: gh.py]. Its predicates `FUN_08A23488`, `08A23AEC`, `08A23BB8` read per-slot rule records (`obj+240`, stride 40, rule types 4 and 2; not decoded). Finish state machine `FUN_08A0AAD4` -> `FUN_08A0ABE0` -> `FUN_08B33914` (summon use: `+0x10CE` -1, use-event word `+0x10D0` = 1 [C]; older notes called it "stock--, revive"). Condition objects `FUN_08A040BC`. The rules engine keeps per-slot records around `bs+0x7A4` (`FUN_08A07DFC(obj, slot, ...)`, 40 bytes per slot, `FUN_088912D0`, `FUN_08891684`, `FUN_088916A4`). `bs+72` is a per-frame flow phase, not the result; end handlers `FUN_0888A434..0888ACA0`. KO chain: `FUN_08891894 -> FUN_08891CA4 -> FUN_088C6D0C -> FUN_088C6F44 -> FUN_08B33914(actor)`. [L: 'KO rules', 'Round guard']
- Group-battle result block G = `*(0x089D8508)+10208` (= `0x08B82274`): `+4` format (0 = Tournament). Booking record struct at `0x08B82204` written by `FUN_0891A1A0` (per team 13 bytes from `+0x295`: +0 members lost, ...). Tally screen = menu overlay `FUN_08B543D0 -> FUN_08B5764C` (`menu_pk_party_battle_result`). [L: 'Round 7']
- Party list copies: battle-side party list (WR WR BM WM SM jobs...), menu overlay team struct at `0x09AFDFD5` / `0x09AFE00D` (same layout, plus round-result bytes), word-per-entry copy `0x09B6F2B4` (flags + jobs). [L: 'KO rules']
- Round setup interpreter `FUN_0891CFC4(base, ...)` (jump table `0x089CE668`) runs a node's commands; type-5 CPU-side handling is described in sequence.md. Round 1 record `0x08C64F58` (the round dialog's): word 0 = `0x04<<24 | stage`, word 1 = `0x6523<<16 | rules<<8 | judgement`. [L: tag-team.md 'Tally, job powers and the pause']
- Job power booking: `FUN_0891ED04(P, out, won, base[1])` (won = 1: member P[10] hands the party his job's power); `FUN_0891EBA0` / `FUN_0891EC10` check the combination table `*(0x089D7718)` / `*(0x089D771C)` for advanced jobs. Result-list add-row `FUN_088D72E8(list, text index, action id)` ("Proceed to next battle" / "Return to Battle Setup"; calls `a1=0x2B a2=0x0A`, `a1=9 a2=2`). [L: 'Tally, job powers']
- Mid-battle KO finish machine states: 0 `FUN_08B05F90` (silences: `FUN_08895FE4(SE list)` stops every SE, `FUN_0889F264(sound mgr, 30)` fades the BGM out and releases it, `FUN_088A1E44(player, 0.0)` stops all players; phase change `0888B21C`); 1 `08B060D0` waits; 2 `FUN_08B0618C` = slow motion channel 0 = 0.02 + camera director program 0x898 on the loser (`08B082B4`, `0880FE58 / FEA0 / FD34`) + UI calls; `FUN_08896558` starts a 5.9 s stereo sting; "THE FINAL BLOW!" + white speed lines = `FUN_08B17014(machine+96)` started when the timer reaches 20 (`FUN_08B06370`); 3 `FUN_08B06648` = 0.20 + camera again; state-3 update `FUN_08B06734` programs the screen fader (`FUN_08873CE0 / 08873DEC / 08873C20`). `FUN_08B06370` also plays the loser's KO line `FUN_08B33F8C(loser, +0x7C line)` with its subtitle. `FUN_08B0998C` (per frame, from `08B097C0`) fades the battle BGM (`0889F280`) and starts the defeat BGM `0889F3E4(obj, 0x40/0x41)`. [L: 'Mid-battle KO, audio + banner']

## Runtime findings (from runtime/tagteam.cpp comments) [L]
Retail facts the tag-team hooks documented. Tags: [L: tagteam.cpp] unless noted. Our hooks are named only as "(runtime: ...)".

### Round guard / loser decision
| Address | Fact |
|---|---|
| `FUN_08A23DA8` | Battle-overlay per-side summon manager step (`this` = `0x09AEE40C`) [C]. Takes the fighter's summon request (bit 0x10 of actor `+0x5B3`) and spends the summon use through `FUN_08B33914` (see ex-assist.md "Summon uses"). The runtime comments' older reading ("rules step, decides the round's loser, starts the finish") is not supported by the decompile. |
| `FUN_08A23488`, `FUN_08A23AEC`, `FUN_08A23BB8` | Its predicates; they read the per-slot rule records at `obj+240`. Cause not decoded: in tag battles it was seen to pick a LIVING, idle slot fighter (the CPU slot, all at full HP; 3 of ~15 party runs). |
| `FUN_08A22C78` | Slot actor getter used by that step ("no fighter" skips the slot). |
| `FUN_08B33914(actor)` | Summon use [C]: `if (+0x10CE > 0) { +0x10CE--; +0x10D0 = 1; }`. Called from `FUN_08A23DA8` at `0x08A24018`. Older notes called it "take one stock, ask for a revive". |
| `FUN_08A040BC(record, slot)` | Rules engine: asks up to 20 condition objects (`record+8+8*i`: `+4` = object, virtual `+144` = check(slot)); the ones that say yes decide. |
| `FUN_08A07504`, `FUN_08889B10`, `FUN_08ADFE20`, `FUN_088912D0`, `FUN_08A235C0`, `FUN_08A23454` | The summon manager's gates (together with `FUN_08A23DA8`). `FUN_088912D0` / `FUN_0889120C` ask `FUN_08B3390C(actor)` = the fighter's summon uses (`+0x10CE`). |

### Finish machine (bs+72 == 4)
Retail's finish phase is the end-of-match presentation. Its state machine object is `0x09AEA320`. Machine = `*0x08B0CF20`; camera = machine `+0x28`; `*0x08B3D738 + 1872` is stored there once a finish starts (`FUN_08B09D88`).
| Address | Fact |
|---|---|
| `FUN_0888B21C` | Phase change; its call of `FUN_08895FE4` has return address `0x0888B2F8` (before the finish start). |
| `FUN_08B05F90` | Finish machine state 0. Stops the SE list (`FUN_08895FE4`, ra `0x08B06050`), fades the BGM out over 30 frames (`FUN_0889F264(sound manager, 30)` -> `FUN_0889FF8C`, ra `0x08B06060`), stops every playing player (`FUN_088A1E44(player, 0.0)`, ra `0x08B060A0`). It also tears down the sub-objects of BOTH slot fighters: `FUN_08ACBEC4(actor+1760)` (ra `0x08B05FE0`), `FUN_08ACF964(actor+1888)` (ra `0x08B05FF0`), `FUN_08AC4934(actor+2048)` (ra `0x08B05FFC`). |
| `FUN_08AC4934` | Ends the stage-trap action's state machine ("warp_NN" ground material: script 101 / 102, trap module, BRV drain, pull back to the platform) with state 5 = "ended". `FUN_08AC4960` handles states 0..4 only, so state 5 is never left. Live read of a fighter that kept it: `+0x800 = {1, 5}`. |
| `FUN_08B0618C` | Finish state 2 start: slow motion channel 0 = 0.02, the camera, and the look-at target `FUN_0883820C` (loser's position). Camera director program `0x898`: `FUN_08B082B4(machine, cam, loser, 0x898, 0)`, then `FUN_0880FE58` / `FEA0` / `FD34(cam, 0x898, 0)`. Clears the sound-request enable byte `0x089D6C98` (`FUN_088A24D4` returns 0 without it: no SE or voice starts); nothing sets it again until the next phase. |
| `FUN_08B06370` | Finish state 2 update. Plays the loser's KO line with subtitle (`FUN_08B33F8C`, ra `0x08B064D4`). At timer 20 (ra `0x08B063E8`) starts the "THE FINAL BLOW!" banner: `FUN_08B17014(machine+96, byte machine+14)` plays its two animations. Clears `0x089D6C98`. |
| `FUN_08896558(sound list)` | Starts the finish sting (5.9 s stereo ATRAC jingle, 48844 bytes) on the SE list; ra `0x08B06280` (state 2). |
| `FUN_08B0998C` | Finish BGM step: BGM id `0x40` (defeat jingle) via `FUN_0889F280` / `FUN_0889F3E4`. |
| `FUN_089922FC(player)` | Releases a sound player's ATRAC id (`player+4`); also reached from a second finish path (streamed battle music). |
| `FUN_08873C20(fader, key, ..)`, `FUN_08873DEC` | States 2 / 3 / 4 program screen fader index 2: the flash and the fade to black at the end. Fader code lives in `0x08B06000..0x08B07000`; state 3 update is `0x08B06734`; state-2 keys are at `0x08B062xx`. |
| `FUN_08873CE0(0, 1, 0)` / fader #0 `0x09B47B50` | The fader EX Bursts program (event `0x051B`: fade to white / black). `FUN_088741C0(fader, key)` draws a fader's full-screen colour (called from draw methods `0x08874118` / `0x0887414C` / `0x08874180`). |
| `FUN_08A3E268` | EX Burst controller's draw task; with controller `+0x280` set it draws a solid white full-screen sprite (event `0x012B`) and clears the flag. |

Quirk [L: tagteam.cpp 6 Dec]: some builds saw return address 0 inside battle-overlay hooks; others saw `0x08B10414` / `0x08B063E8`. The finish machine's calls cannot always be told by `ra`.
