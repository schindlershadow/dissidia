# Fighter per-frame update

Confidence: **C** confirmed from generated code, **G** guess.

## Base update `FUN_0883C2E8` (all kinds)

1. Kind 0: `FUN_08AC4960` on +0x800. If +0x380 bit 0x80000 is set, only clear per-frame flag bits and return. (C)
2. vtable +0x10 pre-update (`FUN_08B372D8`): clears +0x2FC/+0x300/+0x308/+0x304 when owners are invalid; recomputes +0x5C0 bits 0x80/0x200/0x400. (C)
3. vtable +0x18 (`FUN_08B37604`, below), then model/animation (`FUN_0886E5D0`, `FUN_0886AB1C`), then action player (`FUN_0882F784` / `F774` on +0x130).
4. vtable +0x28; for kinds 5/6 skeleton/matrix steps are skipped; `FUN_0883AF80`, vtable +0xE8, +0x30, `FUN_0886AC98` (bone matrices), `FUN_08831994` (collision sets), vtable +0x38 (kinds 0/3/4/8), +0xB0, +0x40 (tint), `FUN_08831DBC`, clock (+0x318, +0x31C), status-mask test leading to vtable +0x160. (C order, G purposes)

## Fighter step `FUN_08B37604` (order)

1. Input/dash latch `FUN_088303E4`, `FUN_08830430` on +0x130.
2. Drop lock target (+0x2FC) if invalid (`FUN_08B306D8`).
3. `FUN_08ACC874` (+0x6E0).
4. AI tick `FUN_08A64400` if +0x5C4 != 0.
5. `FUN_08B36D2C`, movement delta `FUN_08835034`.
6. Lock block `FUN_08B3B550`.
7. Fighter controller `FUN_08B3526C` (6848 B): pad commands -> actions; sets summon request bit (+0x5B3 0x10).
8. Effect 0x15A checks (`FUN_08B34E38`, `08B39024`, `08B39630`).
9. Chain manager `FUN_08AB84D0`, `FUN_08B2DD60`, `FUN_08835C7C` (apply position), vtable +0x88, `FUN_08B2DC38`, `FUN_08831360`, `FUN_08830CC0`, `FUN_08A6307C` (+0x1120), `FUN_08847964` (conditional passives; +0x5C0 bits 1/2/8 from effects 0x63/0x64/0x67), `FUN_0884E9B0`.
10. Timed-buff timer +0x1274 counts down by dt; at 0 the buff bytes +0x1288..0x128D are cleared. HP-% bookkeeping at +0x1078.

## State machine

States switch with `FUN_08834C10(actor, stateId, arg)`: if +0x384 bit 0x400000 is set it does nothing; otherwise it calls the current state's exit (state object at +0x3A4, vtable slot +0x18), then `FUN_08834BB8` to enter the new state. (C) The state table is a runtime array at `*(0x089D85F0)+0x18C+4*id` (getter `FUN_08A5D2B8`, builder `FUN_08A5D2D0`, 2640 B). Builder not fully decoded: contents/vtables per id are OPEN.

Known ids (from archive docs): 0 stand, 1 slide, 2 hang, 3 flight, 4 launch (reaction states), 0xF homing dash (vtable entries near 0x08A611A8..0x08A61200), 0x12 air action, 0x13/0x19 attack/rush related (G), 0x17 dragged, 0x18 attack. The action id is the script id (+0x180 in the action player, mirrored at +0x540); start with `FUN_0882FA10(+0x130, scriptId, flag)`.

## Hit reception

Hit records (64 B, pool 0x089D47B0) and reaction table: see docs/archive/hit-reaction and hit-contact. Take-hit vcall +0x70 `FUN_08B2DE00`. Damage resolution then runs on the event bus (damage-model.md).

## AI

Brain at +0x5C4 (0x1430 B, ctor `FUN_08A637B8`, tick `FUN_08A64400`); attack choice `FUN_08A7C1DC`; controller type at `0x09AFB8A0+side*0x1060+0xF34`; level +0xF36, strength +0xF38 in the brain/side record (G). Details: docs/archive/open-questions/cpu-ai.md. AI writes the same pad word (+0x5C0) the human path does. The AI call bits live at +0x5B6 (0x10 call assist, 0x20, 0x80 chasing; G).

## Assist and summon

Kind 1 actors have master at +0x1108. Call needs +0x12AC and assist gauge >= 5000 (`FUN_08B3418C`), manager gate `FUN_08B02784`; `FUN_08AEDA5C` returns 0 with no assist actor. Kind 3 summons use master +0x5D4 and the "summon request" bit +0x5B3 & 0x10; uses counted at +0x10CE.

## EX Mode

Controller +0x784 states: 1 entering, 3 EX Mode, 5 EX chance, 7 burst. `+0x5B2` bit 2 = in EX Mode, bit 0x10 = burst chance. Form change `FUN_08B33DDC`; form at +0xD60.

## Open

State table contents; `FUN_08B3526C` command mapping; AI difficulty knobs; vtable +0x88/+0x90 exact roles.
