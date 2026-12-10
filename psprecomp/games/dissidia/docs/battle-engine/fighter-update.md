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

States switch with `FUN_08834C10(actor, stateId, arg)`: if +0x384 bit 0x400000 is set it does nothing; otherwise it calls the current state's exit (state object at +0x3A4, vtable slot +0x18), then `FUN_08834BB8` to enter the new state. (C) The state table is a runtime array at `*(0x089D85F0)+0x18C+4*id` (getter `FUN_08A5D2B8`, builder `FUN_08A5D2D0`, 2640 B). Fully decoded in states.md (33 states, ids 0..0x20, vtable slot meanings).

Known ids (from archive docs): 0 stand, 1 slide, 2 hang, 3 flight, 4 launch (reaction states), 0xF homing dash (vtable entries near 0x08A611A8..0x08A61200), 0x12 air action, 0x13/0x19 attack/rush related (G), 0x17 dragged, 0x18 attack. The action id is the script id (+0x180 in the action player, mirrored at +0x540); start with `FUN_0882FA10(+0x130, scriptId, flag)`.

## Hit reception

Hit records (64 B, pool 0x089D47B0) and reaction table: see docs/archive/hit-reaction and hit-contact. Take-hit vcall +0x70 `FUN_08B2DE00`. Damage resolution then runs on the event bus (damage-model.md).

### Control timing in hit reactions (measured 9 Dec in Training, `PSPRECOMP_TRAINING_CPULOG=1`) [C for the reads, measured]

- Stagger 560 / 561: state 0x17 for about 9 ticks (the drag), then the plain fall state 1 with the reaction script still running and no flag
  open (`+0x190..+0x197` all 0) until the motion's end at 50; then the game queues the fall 101 (`+0x190 & 1` can_act, `+0x194 & 8` set on
  its first tick). Between the hits of a multi-hit move the defender is in exactly this state 1 phase, so nothing (not a dodge, not a fall) may end
  it early: a tool that treats "state 1 while airborne" as free breaks real combos.
- Launch 550 / 551: state 4 for 27 ticks, then 101 from the game itself (same flags as above).
- Landing out of a reaction: 102 (`can_act_now` from 14); knock-down 702 / 752: can_act and can_act_now from 70.
- Blow-away 700 / 750: the flight (state 3, ~34) then the fall 701 / 751 (state 1, `+0x194 & 8` landing_allowed, nothing else open) or, hitting a wall /
  floor, the rush 704 / 754 (state 0x12, `+0x190` = 0x22: airborne + invulnerable, no control) with act-now `+0x193 & 1` about 70 in, then 101.
  The flags open nothing before that, **but the fall 701 / 751 can be left with Cross**: the controller `FUN_08B3526C` (Cross, AiPad command 0x0D for a
  CPU) starts the aerial hop `FUN_08A573CC` (state 0x18, script 300, `+0x190` 0x20 = invulnerable, act-now `+0x193 & 1` 46 in, then a dodge etc.),
  states.md: only with effect 0x132 (an equipped ability). Measured (9 Dec): a player mashing Cross left 701 10 ticks in; R does nothing in 701
  (the block only comes on 101); nothing works in the flight 700 / 750 (Kain's Lance Burst kick and Lance Barrage Up follow-up: 72 ticks). So only
  a follow-up that hits during the flight is a true combo; one that lands in the fall can be escaped. (An earlier note here said the whole blow-away
  was a true combo: wrong.)
- `+0x380` bit 0x2000 (meaning not traced, event-ops K.md 0x0070) is seen set about 2 logic ticks before a 560 ends in the air and from the landing on.
- The dodge gate `FUN_08B3A5BC` passes in a reaction only with `+0x193 & 1` (op 0x041E, act now) or `+0x194 & 4` (dodge_cancel); a reaction's
  plain can_act tick (`+0x190 & 1`) is not enough (event-ops B.md). Out of a reaction: in an action `+0x384` 0x40 / 0x80, otherwise can_act.
- The dodge starts can be called directly with the actor: `FUN_08A56A5C` ground back / neutral dodge (turns to the target, state 5, script 400),
  `FUN_08A54CD0` air dodge (state 8, script 440); sideways `FUN_08A588FC` (state 7, script 460); hop 410. The block start `FUN_08A5B2B4`
  (script 470 / 471, state 0x15) likewise. Training uses them for its CPU (games/dissidia/docs/training.md).

## AI

Brain at +0x5C4 (0x1430 B, ctor `FUN_08A637B8`, tick `FUN_08A64400`); attack choice `FUN_08A7C1DC`; controller type at `0x09AFB8A0+side*0x1060+0xF34`; level +0xF36, strength +0xF38 in the brain/side record (G). Details: docs/archive/open-questions/cpu-ai.md. AI writes the same pad word (+0x5C0) the human path does. The AI call bits live at +0x5B6 (0x10 call assist, 0x20, 0x80 chasing; G).

## Assist and summon

Kind 1 actors have master at +0x1108. Call needs +0x12AC and assist gauge >= 5000 (`FUN_08B3418C`), manager gate `FUN_08B02784`; `FUN_08AEDA5C` returns 0 with no assist actor. Kind 3 summons use master +0x5D4 and the "summon request" bit +0x5B3 & 0x10; uses counted at +0x10CE.

## EX Mode

Controller +0x784 states: 1 entering, 3 EX Mode, 5 EX chance, 7 burst. `+0x5B2` bit 2 = in EX Mode, bit 0x10 = burst chance. Form change `FUN_08B33DDC`; form at +0xD60.

## Open

`FUN_08B3526C` command mapping -> ex-assist.md; AI -> ai.md; states -> states.md; camera -> camera-hud.md. Still open: vtable +0x88/+0x90 exact roles.


## Action-script opcode dispatcher `FUN_0882CEC0` [C]

Keyed events of a motion call this switch (`param_1` = event, `+2` opcode byte). Notable opcodes: 0 enter armed state (mv+0xF4 -> 1,6,4,0xC,0xD,0xE,0xF), 3 face target, 4 / 0x29 / 0x2D / 0x33 conditional action start, 6 hit-stop/screen shake (`FUN_088749A0`), 8 spawn projectile at target, 9/0xA/0x1C/0x1F/0x20/0x21 speed/turn changes, 0xF/0x22 footstep-like effects, 0x10/0x25/0x27/0x28 homing dash start (`FUN_08A60BC8`, then state 0xF), 0x1B screen fade, 0x1E EX form change (`FUN_08B33DDC`), 0x23 take off (state 0x12), 0x2B face direction, 0x30 effect on partner, 0x36 timed buff (`FUN_08B34F40`), 0x37 clear partner flag 0x188 bit 0x10.

## Attack start `FUN_08B382B8(actor, kind, prevEntry)` [C]

kind 0/1 = BRV ground/air, 2/3 = HP ground/air (sets +0x380 bit 0x80, +0x5B4 bit 0x10), 4 = special (HP-flag moves with 0x10). Selects entry with `FUN_0884A294`, plays its script (`FUN_0882FA10`), sets +0x540, enters 0x12/0xF when airborne or homing; moves with flag 0x400 go to states 0x1B..0x20; counts combo/hit counters at +0x106C..+0x1070.
