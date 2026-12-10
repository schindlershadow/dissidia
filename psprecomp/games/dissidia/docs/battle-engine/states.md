# Fighter state table (33 states, ids 0..0x20)

Source: Ghidra decompile + a small MIPS disassembler for the leaf stubs Ghidra did not turn into functions.
Tags: **[C]** read in code, **[G]** guess. Names are proposed.

## Mechanism [C]

- Builder `FUN_08A5D2D0` (2640 B) fills a runtime object at `*(0x089D85F0)`: 33 entries of 12 bytes `{u32 id, u32 flags, vtable*}` at +0, +12, ... and, at +0x18C, a 33-pointer array (entry addresses). Getter `FUN_08A5D2B8(id)` returns `*(0x089D85F0 + 0x18C + 4*id)`, i.e. the entry; actor+0x3A4 points at that entry (first word = id), so every actor of every kind shares one state object per id. State-local data lives in the per-actor block actor+0x3A8 (0x60 B, `FUN_08935828` = memset).
- `FUN_08834C10(actor, id, arg)`: no-op if actor+0x380 bit 0x400000; else call exit of the current state, then `FUN_08834BB8` = set +0x3A4, call enter (slot 2) with `(this, actor, arg)`.
- Callers of the id are spread: reaction dispatcher `FUN_0882CEC0` (action-script opcodes), attack starter `FUN_08B382B8`, controller `FUN_08B3526C`, jump component `FUN_08ACBD58`, assist manager `FUN_08B02BF8`.

### State vtable slots (8-byte entries `{s16 this-adjust, fn}`; function word at +8k+4) [C]

| Slot | fn offset | Role | Default (id 0 = base class vtable 0x089C69B8) |
|---|---|---|---|
| 1 | +0x0C | enter body `(this, actor)` | `FUN_08804584` (empty) |
| 2 | +0x14 | enter wrapper `(this, actor, arg)`; in 25 of 33 states a 8-instruction stub that tail-calls slot 1 | `FUN_0880444C` (calls slot 1) |
| 3 | +0x1C | exit `(this, actor)` | empty |
| 4 | +0x24 | `FUN_08834894(actor)`: stop/zero carried velocity (G) | `FUN_0880458C` / `FUN_08933F70` |
| 5 | +0x2C | `FUN_088348C8(actor, vec)`: launch with velocity then state 1 (`FUN_08A5BF84`) | `FUN_08933FE0` |
| 6 | +0x34 | `FUN_08834900(actor)`: start free fall from rest (`FUN_08A5BE70(0)` + state 1) | `FUN_0893401C` |
| 7 | +0x3C | `FUN_08834948(actor)`: convert to fall keeping motion (plays script 0x65 unless flag 0x800) | `FUN_08934054` |
| 8 | +0x44 | per-frame update, called by `FUN_08833818` (after clock) | empty (`FUN_08804480`) |
| 9 | +0x4C | post-update / land check, called from `FUN_08934114` (skipped if state flag 0x100) | `FUN_0880461C` |
| 10 | +0x54 | velocity query -> writes vec4 `(this, out, actor)` | `FUN_08804674` |
| 11 | +0x5C | `isFlag80`: returns `flags & 0x80` | stub |
| 12 | +0x64 | secondary per-frame (only some air states; others hold a float constant here) | none |

Note: states that look empty in `update` (slot 8) do their work in slot 9; air-class states share slot 8 = `FUN_08A5B690` (landing dispatch) and slot 9 = `FUN_08A5B534` (if action id is 1..2 go to state 0, else slot 12). Constants after slot 12 are per-state floats (timers, speeds).

### State flag word (entry +4) [C values, G meaning]

| Bit | Evidence for meaning | Conf |
|---|---|---|
| 0x01 | adds floor-height deltas to mv+0x18 (`FUN_088357B8`, `0883B470`), part of `FUN_088373C8` | G: air/gravity-tracked physics state |
| 0x04 | `FUN_08837584` "blown away" = flag 4 or action 700/701/750/751; set on states 2, 3, 0x17 | C |
| 0x08 | damage module `FUN_08AF03E8`/`08AE6160` etc. apply effects 0x9B/0x9D only when set (states 9, A, B) | C use, G name ("committed special action") |
| 0x10 | `FUN_088373C8` (with 1) | G |
| 0x20 | `FUN_08B2DD60`: may be pushed by body push | G |
| 0x40 | `FUN_08B30544`: state allows starting a move | G |
| 0x80 | slot 11 getter | unknown |
| 0x100 | skips slot 9 in `FUN_08934114` | C |

## Table

Flags are the values computed from the builder (order-dependent bit ops resolved). Action ids are script ids (see docs/archive for 1 stand, 0x64 jump start, 0x65 fall, 0x66 land, 0x67 air hop, 500/501 flinch, 550/551 launch, 560/561 stagger, 700/750 blow-away, 701/751 fall, 702/752 down, 704/754 wall rush, 0x1D6/0x1D7 block ...).

| Id | Name (proposed) | Vtable | Flags | Behaviour | Conf |
|---|---|---|---|---|---|
| 0 | Ground / stand (base class) | 0x089C69B8 (EBOOT) | 0x60 | Neutral ground state; velocity = stick vector x speed (`FUN_08804674`); update empty; slot 9 `FUN_0880461C` converts to fall when vertical speed > 0 | C |
| 1 | Free fall | 0x08A5C298 | 0xE1 | Enter `FUN_08A5B40C`: sets +0x384 bits (0x400, clears 0x200), records y0 into mv+0x18; velocity `FUN_08A5B59C`->`FUN_08A5BC58` (horizontal carry x0.975/tick, vertical per fall block); update = landing dispatch `FUN_08A5B690`: land into 702/752 after blow-away, else queued script 102 / stand; exit `FUN_08A5B4E0` clears +0x384 low bits, +0x538 | C |
| 2 | Blow-away launch (knock flight) | 0x08A570C0 | 0x05 | Entered by `FUN_08A56F98(actor, vec, front, flag)` with script 700 (front) / 750 (back, 0x2EE); launches via `FUN_08A5BF84`; exit clears state block; slot 12 `FUN_08A56BEC` on floor contact plays 0x2BD/0x2EF (701/751) and falls | C |
| 3 | Straight flight | 0x08A61710 | 0x05 | Reaction types 3,5-8,20: constant velocity, wall check `FUN_08838300`; enter `FUN_08A6158C` | C |
| 4 | Launch (reaction 1/2/4/19 arc) | 0x08A58A90 | 0x01 | Rise with double-sine then fall; shares air handlers; slot 12 `FUN_08A589C4` ends on floor contact (clears bit 4, converts to fall when +0x188 bit 0 set) | C |
| 5 | Dodge, backward/neutral | 0x08A56AF0 | 0x02 | Script 400, turn to target first (`FUN_08835F60`), waits for script 1 -> state 0; slot 10 slows with ability 0x3B | C |
| 6 | Dodge, forward (hop) | 0x08A61B40 | 0x03 | Script 410; height/speed lerp from target distance (`FUN_08A617BC`); slot 12 lands | C |
| 7 | Dodge, sideways | 0x08A58920 | 0x02 | Script 460 (0x1CC); turn to stick; ends -> state 0 | C |
| 8 | Air dodge | 0x08A54D18 | 0x63 | Script 440 (0x1B8); speed from spec +0x68, scaled by +0x5B0 bits; slot 12 -> state 0x12 when airborne | C |
| 9 | Assist/summon call pose | 0x08A57A00 | 0x08 | Script 800 (0x320) via `FUN_08A57558(actor, flag)` (called from `FUN_08AB6348`); clears 0x200, sets 0x1000; no update | C action, G role |
| 0xA | Chase dash | 0x08A580F8 | 0x48 | Velocity closes gap (distance minus body radii) over 26 ticks (58 for 813); ends -> 0x12 when motion ends (`FUN_08A58064`) | C |
| 0xB | Special glide to point | 0x08A58560 | 0x08 | Script 0x336 (822), target vec at state block; velocity toward it; enter wrapper `FUN_08A58510(actor, vec3)` | C action, G role |
| 0xC | Jump (mode 0) | 0x08A603F0 | 0x40 | Script 0xCA; three phases in the state block (rise, variable-height with effect 0x61 and jump-held `FUN_08B31B48`, switch to script 100 fall); jump component mode 0 `FUN_08A5ED24`; exit restores tint, clears +0x5B1 0x40 | C |
| 0xD | Jump (mode 1, toward target) | 0x08A5AF40 | 0xC0 | Script 0xD1; direction from `FUN_08A599F0`; entry `FUN_08A59CE0`; ends -> 0x12 on air flag +0x380&8 | C |
| 0xE | Jump (mode 2) | 0x08A5D240 | 0xC0 | Script 0xDD landing queue; parameters read from mv+0xD0..0xE0; entry `FUN_08A5CB50` | C data, G role (ledge/wall hop) |
| 0xF | Homing dash | 0x08A611A8 | 0x20 | Moves toward target for N ticks (`FUN_08A60BC8` setup, velocity `FUN_08A60838`, tick `FUN_08A60EAC`); end -> 0x12 (air) / 0 (ground) | C |
| 0x10 | Run (moving) | 0x08A58EA8 | 0xF1 | Script 0x98; speed from spec +0xA0, ability 0x121/0x11A (EX); stops -> 0x11 when speed 0 | C |
| 0x11 | Run idle (stopped) | 0x08A592E0 | 0xB1 | Scripts 0x96/0x97; if stick active -> 0x10; entered from controller when not in move | C |
| 0x12 | Air action | 0x08A54E88 | 0x60 | Base velocity (`FUN_08804674`), no gravity; slot 9 `FUN_08A54E0C`: if not air -> queue 0x65/0x66, convert to fall; slot 8 landing | C |
| 0x13 | Ground dash | 0x08A54888 | 0xC0 | Scripts 0xF0/0xF2/0xF4 (type 0..3 via `FUN_08A53290(actor, kind)`); trail effect; ends when script not 0xF0-F4/0x65 | C |
| 0x14 | Assist entrance | 0x08A55BA0 | 0x40 | Enter `FUN_08A5541C` (called by assist manager `FUN_08B02BF8` for the partner): spawns point, sets +0x188 bit 0x10; ends when script not 800/0xF1/0x65 -> 0 / 0x12 | C call, G name |
| 0x15 | Block | 0x08A5B370 | 0x00 | Scripts 0x1D6 ground / 0x1D7 air via `FUN_08A5B2B4`; sets +0x384 0x20000 (blocking), 0x1000 in air; exit clears 0x20000/0x40000/0x1000 | C |
| 0x16 | Landing / wall-contact hold | 0x08A52A30 | 0x00 | Scripts 0x2BD/0x2EF (701/751) and ground/air returns; fallback handlers | G (partly read) |
| 0x17 | Dragged (hit hold) | 0x08A51930 | 0x04 | Reaction types 11-15 (scripts 610, 700...): lerp to target with ease, follow, drop phase; `FUN_08A51C80` / `FUN_08A52384`; wall rush call | C (archive doc) |
| 0x18 | Ability aerial hop | 0x08A57458 | 0x63 | Script 0x12C (300), launch vector, entered via `FUN_08A573CC` when effect 0x132 present; slot 12 uses effect 0x125 | C trigger, G name |
| 0x19 | Air/evasive dash | 0x08A51490 | 0x40 | Via `FUN_08A50C08(actor, flag)`: scripts 0xF0 (0xF2 with effect 0x3A on ground), increments air-dash counter +0x1076 when airborne; trail effect; ends like 0x13 | C |
| 0x1A | Assist/summon call (command) | 0x08A566F8 | 0x00 | Script 800; controller `FUN_08B3526C` enters it for the call button; notifies partner (+0x5B8 |= 1), lock-block event 0x834; ends when action finishes | G role |
| 0x1B | System move 1 (EX start?) | 0x08A2E338 | 0x41 | Scripts 20000 (ground) / 0x4E23 (air), sets +0x384 0x200000; entered when the selected move has flag 0x400 and id 1 (`FUN_08B382B8`) | C trigger, G role |
| 0x1C | System move 2 | 0x08A2D6C8 | 0x60 | Scripts 0x4E2A -> 0x4E2B loop (spawns 3 effects 0x2F, 0x30, 0x3D) -> 0x4E2C; ends when none of 0x4E2A-0x4E2E play | C action |
| 0x1D | System move 3 | 0x08A2E800 | 0x40 | Script 0x4E34; sets +0x384 0x20000 and 0x200000 | C action |
| 0x1E | System move 4 | 0x08A2F358 | 0x40 | Scripts 0x4E3E/0x4E3F; arg = plya +0x22 | C action |
| 0x1F | System move 5 | 0x08A2C6A8 | 0x40 | Scripts 0x2742-0x2744, 0x272E, 0x2757 (10050-10071); handles by sub-case in state block | C action |
| 0x20 | System move 6 | 0x08A2EE38 | 0x60 | Script 0x4E48 | C action |

States 0x1B..0x20: `FUN_08B382B8(actor, kind, prev)` picks the move entry with `FUN_0884A294`; if entry flags (+0x18) has 0x400 the entry's id (+0x1C) maps 1->0x1B, 2->0x1C, 3->0x1D, 4->0x1E (arg = entry+0x22), 5->0x1F, 6->0x20 [C]. Their exact meaning (EX Mode start, EX Burst, assist, summon, Revenge...) is in ex-assist.md.

Helper predicates: `FUN_08838178` = state in {0xC, 0xD, 0xE, 0x13, 0x19} (jump or dash); `FUN_088381CC` = {0xC, 0xD, 0xE}; `FUN_088374B0` airborne; `FUN_08837584` blown away; `FUN_08837310` blocking (+0x384 0x20000) [C].

## KO / win / lose poses

No dedicated "KO state" exists in the table. Death and result poses are action scripts started by the round-end code (lead's scope: round end / result) while the fighter stays in a normal state (0 or 0x12) with +0x380 bit 0x400000 set so `FUN_08834C10` refuses further transitions [C for the lock, G for the rest].

## Open

States 0x16, 0xB, 0xE, 0x1B-0x20: roles inferred from script ids; flags bit 0x80/0x10/0x20 semantics; the unnamed per-state float constants after slot 12.
