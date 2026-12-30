# NT's own moves in 012

Can a fighter 012 lacks fight with NT's moves? **Melee attacks: yes, shown in a battle. Projectiles, effects and NT's own systems: not yet, or by hand.**
Reader and converter: `tools/ntmod/moves.py` (`python3 -m ntmod.moves NT_FOLDER fit100` lists a fighter's attacks), test `tools/test_nt_moves.py`.

## What was shown
Noctis's ground combo (NT clips 600A, 600B, 600C; hits 15000-15002) on an added character with Cloud's body as a stand-in. All three chain on the button and hit:
8, 11 and 14 bravery from NT's powers 8, 10 and 13, two staggers and a blow-away. Limb directions differ by 11-13 degrees from NT's clip,
by 46-52 from the Cloud attacks they replaced, and by 31 or more from every motion Cloud has. Idle, run and the sword were still Cloud's.

## The files (NT kept 012's engine data)
- `player/obj/p_<code>.objx`: `ARC\x01`, 20 bytes an entry (012: 16). Type 7 script -> motion, 8 timelines, 5 hit volumes.
- Timelines have 012's byte layout: `charmod_objx.ev_decode` reads and rewrites those of all 38 fighters. Look one up by the motion in its header, not by its place.
- Motion k is clip k of `p_<code>_mot_00.gapk`. 60 ticks a second in both games; clips are 60 frames a second, 012's animations 30.
- Volumes: 48 bytes, cm (012: 32, m). Shape 0 is 012's 3. Shape 1 (a long one) has no known counterpart.
- `ecb/<table>_p_<code>.ecb`: packed rows. `atkp` hits, `playerattack` actions, `combo` commands, `magc` projectiles. Columns have no names; `ATKP` lists those found.

## Events
Same meaning, other numbers. `RANGED` and `KEYED` in `moves.py` hold the pairs, found in scripts both games share (100, 101, 300) and in Cloud's attacks.
Everything else is left out and counted. Traps:
- **Hit windows**: 012 looks every 2 ticks and never has a window under 4 (1125 of 1125 in 23 fighters). 48 % of NT's are 1-3 ticks; copied as they are they miss. `_window` widens them.
- **Ground dash** `k0B06`: the first 9 values are 012's 0x0925 in the same order. Value 6 lets it follow a foe who is already reeling; without it the second hit misses.
- **Travel**: NT moves the hips, 012 `trans_include`. `Walked` splits it off.
- `k020F` fires a projectile (its first value is a `magc` row in Cloud, Noctis and Rinoa). Not converted.

## What is by hand, per fighter
- The body recipe (a new fighter has no 012 body to fit on) with weapon bones, and retargeting on it.
- 012's command list: which NT attack is on which button, ground/air, brave/HP, names and AP.
- Blow-away heights (NT's `blow_up` is about 3 times 012's: 1.75 against 0.5 for the same distance), hitstop and shake (NT's columns not found).
- Effects, trails, weapon show/hide, sounds, voice: 1758 of the 1985 events in Noctis's attacks have no counterpart in the tables here, nearly all of this kind.
- What NT has not: 012's EX mode and burst, assist, chase and the computer's use of the moves.

## Size of the work
Attack motions / those with a hit window of their own / those that fire a projectile / rows of the projectile table:

| fighter | code | motions | own hit | projectile | rows |
|---|---|---|---|---|---|
| Noctis | fit100 | 48 | 28 | 12 | 26 |
| Locke | six110 | 81 | 32 | 4 | 20 |
| Vayne | twe200 | 56 | 30 | 20 | 69 |
| Zenos, Ardyn (which is which is unchecked) | dlc100 | 72 | 31 | 20 | 40 |
| | dlc130 | 57 | 25 | 18 | 51 |
| Kam'lanaut | ele200 | 56 | 26 | 11 | 29 |
| Ramza | tac100 | 76 | 26 | 16 | 39 |
| Snow | tht200 | 49 | 23 | 14 | 53 |
| Rinoa | eht110 | 62 | 4 | 40 | 87 |
| Ace | zer100 | 76 | 4 | 36 | 73 |
| Y'shtola | fot100 | 44 | 0 | 27 | 96 |

**Rinoa, Ace and Y'shtola need the projectile table first**: `magc` (912 bytes a row) into 012's `magi` (`charmod_magi.py`). Both hold a hit, child shots and
lowest/highest pairs, so it looks like the same system, but only the hit (byte 21) is found so far and no NT projectile has been fired in 012.
Rinoa also has a second form (scripts 20000 and up).
