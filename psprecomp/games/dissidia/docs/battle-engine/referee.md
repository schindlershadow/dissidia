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
- Rule flags (battle block `DAT_09AFDE50`): bytes select optional modules (EX Force, HP-only damage, etc.) - the user-visible Rules menu (items, assists, EX Revenge...) lives in these bits; mapping not finished.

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
The stats words live in the 0xC0-byte block at `module+8` of the 0x130 combat module (zeroed by `FUN_08AFCB68`); which in-fight events increment them (hits taken, EX used ...) is **not** decoded [G].

## Rule header and optional modules
`DAT_09AFDE50` (rule header; set per mode, modes.md section 4): byte0 = rule kind (0..8), byte2 = rule sub-kind (`FUN_088900B0`), byte3 = module flags. `FUN_0888700C` creates per flag: `0x01` -> `FUN_08ADD7C8` (0x18, **random bonus**: draws `rand%3`, stores `5+n` and `HP-ish stat(+0x16) * {150,200,300}%` rounded up to 100, cap 9999, per side by `FUN_08ADD8D0`), `0x02` -> `FUN_08AECDC0` (0x10, vtable `08AED2A0`, `FUN_08AECE08` just stores the owner), `0x08` -> `FUN_08ADC348` (0xDC, `FUN_08ADC378`: gathers up to 32 candidates and sorts them by `FUN_088B24B8` score, an item / drop picker), `0x10` -> `FUN_08AEF220` (0x19C, four timers + both sides' HP-lost percentage `(max-cur)*100/max` per side, `FUN_08AEF284`; looks like a comeback / revenge watcher). Names are guesses [G]; sizes, constructors and flag bits are [C]. Quick Battle (mode 4) has byte3 = 0xFF so all four exist; Group Battle with the flag has 0; mode 10 has 0xF9 (0x01, 0x08, 0x10 on). Module `[14]` (`FUN_08AEB9D0`) is made for side 0 when the side record's halfword (`DAT_09AFE05C + 6`) is >= 0 (the time-limit / quest condition value).
Rule kind 1 (mode 7) additionally runs `FUN_08887CBC` when the fight is decided (objective evaluation), rule kind 5 with `DAT_09AFE024 & 1` arms a countdown from `DAT_09AFE028`.

## Global rule scalers (s16, percent unless noted; default 100) [C consumers, G meaning]
| Addr | Consumer | Use |
|---|---|---|
| 0x09AFDE6E | ``08af0000.c:8700` (FUN_08AFDE5C-area function) (`08af0000.c:8700`) | multiplies a float field by value/100 |
| 0x09AFDE70 | `FUN_08AE3D28` | `*(spec 0x08B4AF14) * v / 100` -> `FUN_08AFE134` (crit-block float 180.0) |
| 0x09AFDE72 / 74 | `FUN_08AE2DA8` | scales the two spec floats at `+0x14` / `+0x1C` (damage-block timers: BRV regen tick amounts) |
| 0x09AFDE76 / 78 | `Dmg_rollCrit`, `Dmg_resolveBrvHit` | crit chance and crit multiplier (damage-model.md) |
| 0x09AFDE7C / 7E | `FUN_08AEC338` (`Ex_gainFromPoints`) | EX gain from core points / orbs (ex-assist.md); runtime dump: 7C = 2 |
| 0x09AFDE80 | `FUN_08AEC000` (`Ex_drain`) | EX drain, dump 20 |
| 0x09AFDE82 | `FUN_08AE1C68`, `FUN_08AF061C` | dump 25; HP limit / proc scale |
| 0x09AFDE84 | `FUN_08AE3C80`, `FUN_08AF8F58` | dump 10; clamp-direction helper |
| 0x09AFDE86 | `Dmg_tryBreak` | percent roll on break |
| 0x09AFDE88 / 8A | `FUN_08AE259C`, `FUN_08AE2898` | two `rand%100 < v` rolls (dodge / counter style), the second also needs the AI-brain check `FUN_08A50140 / 154` |
| 0x09AFDE8C / 8E | `FUN_08AEE124`, `FUN_08AEE82C` | assist gauge fill scalers (ex-assist.md) |
| 0x09AFDE90 / 92 | `AssistGauge_updateLock` / `FUN_08AEE82C`, `FUN_08AED470` | assist lock timer / refill |
| 0x09AFDE94 | `FUN_08AEC7D8` | `* v * 0.01` |
| 0x09AFDE96 | (dump value 5) | no reader found in the two overlays |
The scalers sit in the block copied from the menu (`+0x20C8..`, modes.md section 5); retail leaves them at default for every mode read here, so they are the hook for rule variants, not something the Rules menu changes per mode [G].

## Rules menu -> data (summary, details in modes.md section 5)
Rules menu (None / Official / Official (Skill) / EX-Assist-BRV Centric): fills the **rule table** `0x09AFDE98` (ability / accessory / EX-skill allow bitsets, word0 bit0 = active). `FUN_088FB5D0` strips side records with it. It does **not** touch `DAT_09AFDE50` byte3. Judgement (None / Cosmos / Chaos / Double / Random) is the round record byte `+4`; whether it feeds judge A / B kinds or the win-type-2 resolution in `FUN_08B09D88` is [G] (win type 2 from the time judge is what the judgement menu resolves).
