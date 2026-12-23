# Battle actor (0x12D0 bytes)

Reverse-engineered from the recompiled EBOOT (base 0x08804000) and battle overlay (0x089DD4C0).
Offsets are from the actor base. Confidence: **C** = confirmed by constructor/accessor/docs, **G** = guess/inferred.
Names are `FUN_xxxxxxxx` plus a proposed name; see `symbols-fighter.tsv`.

## Kinds (`u8 +0x542`)

| Kind | Meaning | Notes |
|---|---|---|
| 0 | fighter | 0x12D0 B, vtable 0x08B3A9A8 |
| 1 | assist (partner) | master/partner pointer at +0x1108 |
| 3 | summon / thrown object | different, smaller layout; master at +0x5D4 |
| 5 | bullet | skips skeleton/matrix steps in base update |
| 6 | EX core / dash point | same as 5 |

## Construction

1. `FUN_088312D0(actor, size)` allocates sub-components; `FUN_08831320(0x12D0)` allocates the actor (called from `FUN_0888BA0C`, one per side).
2. `FUN_0883975C(this, kind, objentry)` (base ctor): clears 0x00..0x3F and floats 0xB0..0x12F, writes identity matrix (+0x40, `FUN_089A3EBC`), pos w=1, forward (0,0,1,0), up (0,1,0,0), scale 1.0.
3. `FUN_08B39E5C(this, siderec, objentry, side, kind)` (fighter ctor): sets vtable +0x544 = 0x08B3A9A8, +0x5A0 = siderec, +0x10CC = side; looks up chrp (`FUN_088B70C8`, objentry byte +6) -> +0x5A4; if chrp+0x69 bit 0 then +0x384 |= 0x04000000; +0x39C = `FUN_0884E58C` (spec row), +0x5A8 = `FUN_088C09FC(chrp byte +1)` (stat row), +0x5AC = `FUN_08B3BC34` (lock block); allocates +0x314 (0x100 B), +0x3A8 (0x60 B), +0x4AC (4x20 B), the AI brain +0x5C4 (0x1430 B, `FUN_08A639F4` + ctor `FUN_08A637B8`, `FUN_08A64078(brain,1)`); links into fighter list (`*(0x089D4958)+20`); tint 0x80,0x80,0x80,0xFF.
4. vtable +0x100 `FUN_08B2EAC0` (init from setup) -> `FUN_08835468`: copies 0x778-B setup record to +0x30C, builds effect set +0x310 (`FUN_088BF238`), allocates status block +0x52C (`FUN_08842954`, init `FUN_088429A4`, EX/HP/assist start tweaks `FUN_08842A5C`), then stats (`FUN_08847964` -> `FUN_088C5E4C`).

## Vtable 0x08B3A9A8 (8-byte entries `{s16 this-adjust, fn}`)

| Slot | Function | Meaning |
|---|---|---|
| +0x10 | `FUN_08B372D8` | pre-update: clear stale target pointers, recompute +0x5C0 bits |
| +0x18 | `FUN_08B37604` | fighter per-frame step |
| +0x40 | `FUN_08B37BCC` | tint / rim colour |
| +0x70 | `FUN_08B2DE00` | take hit |
| +0x88 | `FUN_08B2DF80` | (C slot, meaning G: per-frame hit-state post) |
| +0x90 | `FUN_08B2E004` | (G) |
| +0x100 | `FUN_08B2EAC0` | init from setup |
| +0x130 | `FUN_08836D9C` | get enemy |
| +0x170..0x1A0 | stubs in 0x08B2F0D8.. | stat getters: +0x170 -> +0x109C, +0x178 -> +0x10A0, +0x180 -> +0x10A4, +0x188 -> +0x10A8, +0x190 -> +0x10AC, +0x198 -> +0x1094, +0x1A0 -> +0x10B0 (C) |
| +0x1B0 | `FUN_08B33938` | attacker on-hit extras |

Base vtable is 0x089C7C78.

## Layout

| Offset | Size | Field | Conf |
|---|---|---|---|
| 0x00..0x3F | | unknown, cleared | C |
| 0x40 | 64 | 4x4 world matrix | C |
| 0x80 | 16 | position (x,y,z,w=1) | C |
| 0x90 | 16 | forward vec | C |
| 0xA0 | 16 | up vec | C |
| 0xB0 | 16 | per-frame displacement (passed to `FUN_08835C7C`) | G |
| 0x100 | 16 | body-sphere centre (kind 1) | G |
| 0x110..0x118 | | body/target point | G |
| 0x130 | ptr | action-player object (`FUN_0882F524`; start action `FUN_0882FA10(obj, id, flag)`) | C |
| 0x2C0..0x2C8 | 3 f | scale (1.0); 0x2E0..0x2E8 vec3 | C/G |
| 0x2F8 | ptr | objentry | C |
| 0x2FC | ptr | lock target | C |
| 0x300 | ptr | enemy | C |
| 0x304 | ptr | last attacker | C |
| 0x308 | ptr | another actor (cleared when dead) | G |
| 0x30C | 0x778 B | setup record copy | C |
| 0x310 | ptr | effect set (equipment/ability effects, see damage-model.md) | C |
| 0x314 | ptr | mv block (0x100 B) | C |
| 0x318 | f | clock (+= dt) | C |
| 0x31C | f | countdown (60.0 set by reaction 18) | C |
| 0x324 | u32 | update counter: `FUN_08833910` adds 1 each fighter update and copies the halfword `+0x524` to `+0x526`; nothing reads it (masked in the netplay check). `FUN_088420C8` only counts list entries (10 Dec, corrects the earlier guess) | C |
| 0x330 | ptr | matrix/bone helper (`FUN_0886EE24`) | C |
| 0x380 / 0x384 | w | flags A / B (0x384: 0x04000000 set by chrp, 0x800000 BRV counts as 0, 0x80000 / 0x100000 damage-taken tweaks, 0x80000 in 0x380 = skip update) | C/G |
| 0x388 / 0x38C | w+w | 64-bit status mask | C |
| 0x390 | ptr | objdata (+0x88 plya, +0x8C comb, +0xA0 brat) | C |
| 0x394 | ptr | model | C |
| 0x398 | ptr | component | C |
| 0x39C | ptr | spec row (`FUN_0884E58C`; bytes +9/+10 = EX multipliers) | C |
| 0x3A4 | ptr | current state object (first word = state id) | C |
| 0x3A8 | ptr | component 0x60 B | C |
| 0x3AC | 8 ptr | hit objects | C |
| 0x3C0 | f | floor height | C |
| 0x3E4 / 0x3E8 | | hit record | C |
| 0x440..0x460 | | hit group masks | C |
| 0x468..0x48C | | collision sets | C |
| 0x4A0 | | world-list link | C |
| 0x4A8 | ptr | push-radius component (chrp+0x66/+0x67 * 0.1) | C |
| 0x4AC | 4x20 | array | C |
| 0x524 / 0x528 | h / ptr | per-bone array | G |
| 0x52C | ptr | status block (0x2C B), below | C |
| 0x534 | ptr | combat module + hit queue (u8 count +0x300, 64-B entries from +0x180) | C |
| 0x53E | h | HP-hit damage | G |
| 0x540 | h | script id mirror | C |
| 0x542 | u8 | kind | C |
| 0x544 | ptr | vtable | C |
| 0x5A0 | ptr | siderec | C |
| 0x5A4 | ptr | chrp | C |
| 0x5A8 | ptr | stat row | C |
| 0x5AC | 0x600 B | lock-on block (`FUN_08B3BC34`, step `FUN_08B3B550`) | C |
| 0x5B2 | u8 | bit 2 EX Mode, bit 0x10 EX-burst chance | C |
| 0x5B3 | u8 | bit 0x10 summon request | C |
| 0x5B4 | u8 | input latch (bit 2 lockout, 0x10 press) | G |
| 0x5B6 | u8 | AI call bits (0x10, 0x20, 0x80 chasing) | G |
| 0x5C0 | w | controller input word (bits 1/2/8 from effects 0x63/0x64/0x67; 0x80/0x200/0x400 set in pre-update) | C/G |
| 0x5C4 | ptr | AI brain (0x1430 B, tick `FUN_08A64400`) | C |
| 0x5C8..0x5CF | | tint timer/state | G |
| 0x5D0 | w | flags | G |
| 0x5D4 | w | kind 0: tint RGBA bytes; kind 3: master pointer | C |
| 0x6E0 | ptr | component (`FUN_08ACC874` each update) | C |
| 0x784 | ptr | EX controller (`FUN_08ACA490`; state at +4: 1 entering, 3 EX Mode, 5 chance, 7 burst) | C |
| 0x800 | ptr | component (`FUN_08AC4828`, per update `FUN_08AC4960`) | C |
| 0x840 | ptr | component (`FUN_0883072C`) | C |
| 0xBA0 | ptr | component (`FUN_08AC55E0`) | C |
| 0xCF0 | ptr | component (`FUN_0884E960`) | C |
| 0xD40 | ptr | component (`FUN_0881173C`) | C |
| 0xD5C / 0xD60 | | form state / current form | C |
| 0xD64 | | `FUN_0884F140` object | G |
| 0xF70 | ptr | chain/follow-up manager (`FUN_08AB8390`, per update `FUN_08AB84D0`) | C |
| 0x101C / 0x1020 | ptr | current plya records | G |
| 0x1028..0x1067 | 8x8 | follow-up list; 0x1068 s16 count | C |
| 0x1078 | | HP-% bookkeeping | G |
| 0x1084..0x1098 | 5 w | raw stats (HP, S0..S4) | C |
| 0x1094 | w | raw S4 (BRV base), used as damage base | C |
| 0x109C | w | S0, "attack" role | C/G |
| 0x10A0 | w | S1, "defense" role | C/G |
| 0x10A4 / 0x10A8 | w | S2 / S3 (role unknown) | C |
| 0x10AC | w | S4 = initial BRV | C |
| 0x10B0 | w | HP max (effects applied, clamp 1..999999) | C |
| 0x10B4 | b | setup byte; 0x10B8..0x10C4 four equipment class ids (`FUN_08847830`) | C |
| 0x10C8 | u16 | EX core points; 0x10CA orb counter | C |
| 0x10CC | h | side | C |
| 0x10CE | h | summon uses | C |
| 0x10D0 | w | use-event / revive flag | G |
| 0x1108 | ptr | partner (kind 0) / master (kind 1); in Assist-Off fights a slot fighter's partner is a full fighter, so a walk to the owner stops at a fighter | C |
| 0x110C | f | scale | G |
| 0x1114 | | fighter-list link | C |
| 0x1120 | ptr | component (`FUN_08A62288` / `FUN_08A6307C`) | C |
| 0x1250..0x1264 | 6 f | speed factors (1.0) | C |
| 0x126B | b | "decided" | G |
| 0x1274 | f | timed-buff timer (counted down in `FUN_08B37604`) | C |
| 0x1288..0x128D | 6 s8 | timed buff percents: [0] BRV dealt, [1] BRV taken, [2] BRV crit chance, [3] HP dealt, [4] HP taken, [5] HP crit chance; source unknown | C (use) / G (names) |
| 0x1294..0x12A0 | 4 f | floats | G |
| 0x12A4 | | EX core flag | G |
| 0x12AC | b | "may call assist now" | C |

## Status block (`+0x52C`, 0x2C B)

| Offset | Field | Conf |
|---|---|---|
| +0 | u8 level (setup+1) | C |
| +1 | u8 effective-level override (accessor `FUN_08847B64`) | C |
| +2/+4 | halfwords | unknown |
| +8 | s32 HP damage taken (init setup+12; likely GB carry-over) | C |
| +0xC | s32 HP cap; HP left = +0xC - +8 | C |
| +0x10 | h (setup+4) | G |
| +0x14 | s16 current BRV 0..9999 | C |
| +0x18 | float EX gauge 0..10000 | C |
| +0x1C | float assist gauge 0..10000 (call needs >= 5000) | C |
| +0x24 | flat defence addend | C |
| +0x28 | flags (bits 4/2/1 tested) | G |

## Stat formula (`FUN_088C5E4C`, out = actor+0x1084)

Stat row = actor+0x5A8; per stat `base + growth*Level/100` (float, truncated, `FUN_088C0920`). Level = status+1 if >0 else status+0. Row s16 pairs: +4/+6 HP, +8/+10 S0, +12/+14 S1, +16/+18 S2, +20/+22 S3 (raw level), +24/+26 S4. Bonuses A/B (from `FUN_08847964`) add to S0 and S1. HP max = raw*(100+effect 0xE4 %)/100 + sum(effect 0x6D params), overridden by effect 0x26, clamped 1..999999.


## Corrections (second pass, 9 Dec)

- **+0x5AC is a camera controller pointer (0x310 B, ctor `FUN_08B3C4C8`), not a 0x600 B lock-on block**; lock-on is camera mode 1; +0x2FC is derived from it (`FUN_08B2F17C`). See camera-hud.md. Rename `LockBlock_*` accordingly.
- **+0x3A4 state object** = `{u32 id, u32 flags, vtable*}` shared per state id (not per actor); per-actor state data is the +0x3A8 block (0x60 B). See states.md.
- **+0x314 mv block** fields now known: +0x00..0x0C launch direction/speed, +0x10 t, +0x14 T, +0x18 y0, +0x1C launch height, +0xF0/+0xF2 queued landing scripts (s16, 0x65/0x66 or -1), +0xF4 armed enter-state code (0 fall,1 dodge(6),2 (4),3 (0xC),4 (0xD),5 (0xE),6 homing (0xF)), +0x80.. drag block.
- +0x1288..+0x128D timed buffs confirmed (damage-model.md); setter `FUN_08B34F40`.
- +0x1094 (S4) is read from the **defender** in the BRV formula.
- +0x188 flags: bit 0 = motion ended, 0x10 = assist-active/pending, 0x20 = invulnerable (BRV zeroed), +0x197 bit 0x80 also invulnerable.
- +0x5B0 bits 0x40/0x80 scale air dodge speed; +0x5B2 bit 0x04 EX Mode, bit 1 = move input enabled.

## Runtime findings (from tag-team.md)

Retail facts collected from runtime notes. Tags: [L] = from the repo doc named; [C] = checked in the Ghidra decompile.

- `+0x2FC`: current target; getter `FUN_08836D8C` (turn_to_target, homing dashes, projectiles read it). [L: tag-team.md 'What the battle looks like today']
- `+0x380` bit `0x200` = "was hit this frame", set on the VICTIM by `FUN_08838734` (called from the battle-overlay hit response `FUN_08B33938`, which `FUN_088132BC` calls). Same function also sets `0x100/0x800`, `0x400/0x1000` in places. `FUN_08AFD424(m)` walks `[m+0 slot actor, its assist]`; for each with `+0x380 & 0x200` it runs `FUN_08AFD170(m, 1=main/0=assist, &actor)` -> handler list at `m+208` -> kind table `0x08AE7BE0` (kind 0 -> `FUN_08AE1830` -> `FUN_08AE45B8` -> `FUN_08AE6D2C` = the damage). [L: 'Extras cannot deal damage']
- Hit connection per attack window = `FUN_088132BC` / `FUN_08B33938` / `FUN_08838734`. Collision code that reads the actor kind: `FUN_08808EE4`, `FUN_08807D4C`, `FUN_08813510`, `FUN_0883A150`. They read `+1346` (kind byte; 3 = assist whose owner is `+1492`, and owner `+4360` must point back) and `+4360`. Global fighter array `0x08B876A0` = slot, slot, assist, assist. [L]
- `+0x5B0` bit 2 = "this actor is the (human/side) fighter" class check `FUN_08B2EF74`; the getter returns the actor at `*(0x089D4958)+20` only if it passes. [L: 'KO rules']
- `+0x5A0` = controller object (overlay array, stride 0x50, at `0x08C15C50`...). The pad is read through it; a clone sharing it mirrors every command when the CPU brain tick is skipped. [L: 'Partner copies the human's commands']
- `+0x10D0` = summon use-event word (set to 1 by `FUN_08B33914`, below; an older note called it a revive word). [C]
- `+0xD60` byte == 1 selects form 1 for the HUD selector node (`FUN_089E4E34`). [L: TODO list]
- `+904` collision flag `0x08000000` = banish-trap floor ("warp_NN"). `FUN_0883B470` (actor step collision response) requests actor events 0x65/0x66 (`FUN_08834934`, script 101/102 = pushed back to the platform). [L: TODO list 7 Dec]
- Destructor `FUN_08B2EDC4(this, flags)` = fighter destructor, vtable slot 3 of `0x08B3A9A8`. It calls `FUN_088310BC -> FUN_0883E0AC -> FUN_0880ABF4` (unlink from the global object list: head `0x089D4770`, tail `0x089D4774` = last created fighter's controller-side object, link at `+120`). [L: 'Slot rebuild']
- Move scripts ask "has the motion ended" through `FUN_0882FCE8 -> FUN_0886B464`; a fighter whose model/animation is missing sees it true at once (script 10000 -> 101 one frame later). `FUN_0886D0D8('P_SIX100_2P')` = constructor's template claim of the model by name; a second fighter with the same character needs another outfit entry, else `+0x394` (graphics object) = 0 and nothing is drawn. [L: TODO list]
- Input path: pad manager `[0x089D6008]` = `0x08C15B90` holds two 96-byte pad slots (player p at `0x08C15B90 + 96p`, SceCtrlData copy at `+64`, `+80 == 1` = lock-step mode; slot 0 is also the local poll object), then two controller objects at `mgr+192` (`0x08C15C50`, stride `0x50`, `+0x40` points at its pad slot). Slot fighter k's `+0x5A0` = controller k. Per frame: `FUN_08871E24(slot)` updates pad slots, `FUN_08872D88 -> FUN_088725A0(ctrl)` fills held/pressed/released into controller `+0..+0x30`. Pad-slot vtable `0x089C96B0` at `+0x34` of a slot block. Local pad read + packing `FUN_0890CE58`; unpack `FUN_0890D090`; send `FUN_0890C930`; lock-step I/O `FUN_0890D214 / 0890D524`. [L: 'Multiplayer: N-player lock-step']
- `+0x12A4` = EX-core flag byte, `+0x10C8` = core points (set by `FUN_08B33384(fighter, points)`); `+0x12AC` read by CPU AI (`FUN_08A6DD08`, `08A6DFD4`, `08A7EF14`, `08AA23F8`) and the assist request. `+0x1C8` = 0 when not owned (see tag-team 'BRV panel'). `+0x5B2` bit 2 = EX Mode flag. `+0x80` position vec3, `+0x90` forward vector (x,y,z; `+0x9C` yaw word derived from it); `FUN_0883D074` rebuilds the matrix every tick from `+0x90`. `+0x2E0/+0x2E4`: `FUN_0883AF80`/`FUN_089A34C0` copy position `+0x80` into `+0x2E0`; `+0x2E4` is NOT a floor height. Collision object at `+1128` (`FUN_0883EA64`). `+900` bit `0x8000` cleared by `FUN_08AB564C`. [L]
- Target fallback `FUN_08B2EB34`: `+0x2FC`, else `+0x300`. [L]
- Per-victim hit test `FUN_08808EE4`: skips a victim whose motion `invincible` flag is set (`+0x190` bit 0x40 / 0x20; `FUN_088377D0` = "invulnerable unless atkp flags & 0x20"). Collision reads the model's nodes (a stand-in position test never hit). `FUN_08837990` = `(+904 & *0x089C7FC0 (0x10000)) | (+908 & *0x089C7FC4)`. [L]
- `FUN_08838734(actor, info, a2, a3)` = on-hit registration; hit record victim at `info+28`. [L: 'What the 0x400 is']
- Brain pad `+0x53C` (via `FUN_08A64260`) vs controller object `+8/+12` (`FUN_0887279C`; always 0 for a CPU controller). [L]
- CPU assist call = condition node `FUN_08A6DD08` (HP / BRV rolls); helper `FUN_08A77934` reads the caller's ASSIST actor (`+0x1108` -> its character's move table); the CPU's virtual pad then presses the call. Brain tick `FUN_08A64400`; AI asks summon through `FUN_08B2FB6C`; player pad-to-action translator `FUN_08A76A88` (reads `FUN_088119B0` button word: R `0x200`, Circle `0x2000`; R branch calls `FUN_08A74FC4`). [L]
- Delete queue: world `+68/+72` is the world's DELETE queue. `FUN_088417F8` (once per frame) runs the deleting destructor (vtable `+1348`, entry `+8`, flags 3) of every queued object: `FUN_088417F8 -> FUN_08A61C98` (ASSIST class deleting dtor) `-> FUN_08B2EDC4` (`FIGHTER_DTOR`); the dtor walks the fighter list. [L: 'Assists' 4110-4114]
- Accessories / abilities: per-fighter tick `FUN_08831360` calls `FUN_0883F050(actor+0x310, actor)`; `FUN_0883F69C` evaluates the 10 conditional-accessory slots against the ability block's id table (block `+812`, stride 68), sets bit i of block `+1512`; block `+1508` = scale (100 base). Record copy `actor+0x30C`; set code reads `*(actor+780) + 16 + 0xC6 * *(+0x773)` (`FUN_08B33B08/6C/D4`). Ability tests `FUN_088BD640` / `FUN_088BF4CC(FUN_08835778(actor), id)`. Readers of the side record literal: `FUN_08B0AD88`, `FUN_08AF1DFC`, `FUN_08AF23B4`, `FUN_08B08C14`. `actor+0x5A4` = character-info object (byte 0 = char id; `FUN_089E4CC0` picks the orb effect when byte == 0x20). Icon map `FUN_088B29D8(id)` -> icon type (byte +19). [L]
- `+0x10CE` (halfword) = summon uses left (1 at start); `+0x10D0` (word) = "use event" flag; `FUN_08B33914(actor)` does `if (h > 0) { h--; *(actor+0x10D0) = 1; }` [L: 'Summon'] (the KO chain section above calls the same function the stock step; both readings are from tag-team.md).
- Pad stick: pad slot bytes `+72/+73` converted to floats by `FUN_08871E24` via `FUN_089A383C`; auto-repeat timer float at `+0x30`, counted down once per update. Costume pick: `FUN_088FB934(char, costume, 1)` -> `FUN_088470DC` picks the object entry with byte 6 = char, byte 7 = costume; costume 0 = `P_<code>_ZAKO_A` (manikin look). [L]
- `FUN_08B33914(actor)` [C: decompile]: `if (*(s16*)(actor+0x10CE) > 0) { *(s16*)(actor+0x10CE)--; *(u32*)(actor+0x10D0) = 1; }`. So `+0x10CE` = summon uses left and `+0x10D0` = use-event word, as in the table above (actor.md marks `+0x10D0` [G]). tag-team.md first called this the round stock / revive step, then corrected itself to summon uses [L]; the decompile agrees with the correction. The KO flow reaches it only through the summon/rules step `FUN_08A23DA8` (see flow.md).
- Fighter set-up in the battle setup (per slot): `FUN_08B01090(buf, side)` per-fighter init, then the actor's init through the vtable slot at `*(actor+1348)+256` with `(actor+off, G + 0x1060*side, buf)`, `G = 0x09AFB8A0` (per-side records); two flag bits (`actor+1456` bytes 7 / 8); lock block init `FUN_08B3B1B8(actor+0x5AC block, 3 words)`. Without it the actor ticks but never gets a script. `FUN_08B38A0C` = the 8-way walk step of the controller (online pads are injected with `+0x50 == 1`; the lock-step exchanges only the 8-way input word). Per-side handler lists (`+0x20` EX, `+0x28` assist, `+0x30` `FUN_08ADC5C0`, `+0x38` `FUN_08AEBA2C`, `+0x48` `FUN_08AEF4B0`) hold no summon-like gauge. [L: tag-team.md 'Spike results', TODO list, 'Summons']
