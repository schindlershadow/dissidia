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
