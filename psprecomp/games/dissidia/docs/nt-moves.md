# NT's own moves in 012

Can a fighter 012 lacks fight with NT's moves? **Yes: attacks, projectiles, warps, a second set of attacks, a dash skill with uses, sounds, voices and light effects. Noctis is the first; his whole move list plays.**
Reader and converter: `tools/ntmod/moves.py` (`python3 -m ntmod.moves NT_FOLDER fit100` lists a fighter's attacks), test `tools/test_nt_moves.py`.

To make another fighter, follow [nt-fighter-guide.md](nt-fighter-guide.md); this file has the facts behind its steps.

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
  One to the foe himself (value 3, distance, is 0) gets a distance just inside its arrive radius (`_short`): 012 moves every 2 ticks (up to 2.3 m) and looks only then whether he is there, so he
  stood in the foe and the game pushed the two apart to the wrong sides. It looked like a teleport.
- **Wind of a dash**: ours. NT has its `e_cmn000_wind_step_trail` on dodges only, and an attack's dash without it looks like a teleport. `step` in `move_lights.py` makes streaks and dust, bound at every `k0B06`.
- **Name box** of HP attacks: section `wind` of the moveset, a 32x32 picture: 16 columns for each end, the middle column stretched, rows 2-28. Byte 9 of the character's record (`chrp`) is the number of the
  game he is from, and all fighters of a game share the first picture loaded. 012 has 1-13; an added game takes a number from 14 to 62 (list at `box` in `fighters.py`), whose picture `box_number` in `roster.cpp`
  keeps in scratch RAM, so any number of new games can meet in a fight. They are drawn in the general layout (7, 8, 9, 11 have their own).
- **EX Mode attack** (commands 0xA8 floor, 0xAF air; type 0x44): NT has none, so it is a move of our own, written in NT's events (`own` in `fighters.py`) and converted like the others. Noctis': `royal_arms`.
  After FFXV's Armiger: he calls, warps to 1.8 m from the foe and lands, then cuts three times with the sword and once with the greatsword while the arms of his ring go through them one after another, each twice with a high circle between
  (`ringstrike=` in [roster.md](roster.md), `arm_strike` in roster.cpp), with a ribbon behind each (`armtrail=`, record 9998 of his effects, `ARM_TRAIL` in move_lights.py).
  `scene_ring` (`ringscene=`) has the ring out in his victory as NT does (`phantom_01_loop`, then `phantom_02_out` at frame 129): it breaks up with `NCT_RING_GOES` (move_lights.py).
- **Banters, victory, defeat** (scripts 1100, 1110, 1200, 1210, `SCENES` in nt_fighter.py): the effects and sounds of the like's timelines are taken out at the build, his steps and dust stay. The sounds of effects
  count too: Bartz's weapon copying (effects 51, 55, 60) asked for 3600136 while NT's scene was on, though the timeline's own sounds were silent. With NT's scenes off or online those four poses have steps only.
- **Noctis' long banter** (`scene_warp` in `fighters.py`, `BANTER` in move_lights.py), after NT's events 10000 and 30000: the sword flies in alone, he comes to it as glass, a trace of him stays behind; sword gone in blue sparks; it
  comes back into his hand out of a white flash and crystals. All but the light of the sword itself is one effect, `NCT_BANTER`, whose pieces start late: a pack holds 128 effects. 012 hides what he holds together with him
  (0x0340), so the sword that flies in is a piece of the effect with the bone's way as keys. An effect bound to a bone stays where it began, and the bone of a weapon that is not there lies under the floor: take the place from the
  first frame it is back.
  012 plays the first action of that kind in the table, whatever the command names (`FUN_08849700`), so the build drops the one of `like`. Its warp needs no marker: value 3 of
  0x0840 (0 in NT) above 0 = with no marker of his out, go to the foe with 012's own homing and stop that many metres off, value 4 = the longest way he goes.
  Its clip is spliced from NT's (`splice` = pieces [(clip, from, to)], `moves.Spliced`): on the spot, each piece blending in from the one before, with the sounds, lights (not the dust of steps), faces and weapons of the
  pieces; `clip` is the number behind NT's last. Measure for such a move: 012's own EX attack, Goblin Punch, reaches 2 to 5 m, does not home in and lets him dodge again after 110 ticks. An attack that hits
  hard has to be hard to land. Royal Arms: 40 ticks of wind-up, 4 m of warp, 32 more ticks until the first blow; the hits stay where he warped for and are 1.5 m wide, so a step to the side is enough; he is open until
  40 ticks after the last arm, hit or miss. `hits` of such a move are NT's with other values (here: the foe is held where the arms meet), `mute` its clips' sounds the bank has no room for.
- **Dodges** are 012's own motions and events (way, invincible ticks, sounds); an NT fighter who warps can have them look like one. `DODGES` in `move_lights.py`: `0340` hides him in ticks 2-20,
  when nothing can hit him, and ghosts of him stay behind on his way at `TRACES`. One effect for the floor and one for the air: the table is full.
- **Face** `k0231` {expression, ticks it takes to get there}: 0 none, 1 attack (open mouth), 2 damage, 3 guard (teeth set), 4 dead, 5 summon: the clips of `p_<code>_face.gapk` in order. NT blends, 012 switches (`0x0214`), so
  half way. `faces` in `fighters.py` gives the eye and mouth pattern numbers of the 012 rig for each. **The rig is the like's**: its patterns are found by name, and a name that says nothing (`EX000`) gets the
  picture it looks most like. Bartz's hurt face showed shut eyes and set teeth, his shout (7, `LIP_SMILE`) a shut mouth. See which scripts use a number (hurt 500-753, attacks) and say it in the recipe's `patterns`.
- **Travel**: NT moves the hips, 012 `trans_include`. `Walked` splits it off, forwards and for a clip that ends more than 0.5 m behind its start backwards: travel left in the body is lost when the clip ends, he jumps back.
- **Height**: 012 keeps the feet at the origin, NT's clips for the air have the hips there. Unraised, he sinks into the floor. `lift` says how far up (checked on 12 fighters). A clip that still goes under the floor (a lunge, a crouch with a hand down) is built again with its own rise (`raised`, `motion`): only the frames that need it, eased in and out.
  In the game NT's stance is laid on 012's motion at the same height, and never on top of a converted clip: both at once lowered the hips twice and the feet sank at the end of a landing (`nt_draw` in `camera.cpp`, `NtPoses::lowest`; `PSPRECOMP_NT_SCENES_LOG` logs a low limb as `[NTLOW]`).
- `k020F` fires a projectile (its first value is a `magc` row): 012's `k0204`.
- `k0A09` jumps to the fighter's own marker projectile. 012 has nothing like it: written as `k0840`, run by `runtime/nt_engine.cpp`. Under 4 ticks 012 never sees it. 012 moves him through the stage like a step, so a low edge would hold him: `way_over` takes him over what is 2.5 m high or lower, a higher wall stops him. Where there is no room in front of the foe he comes out beside or behind them.
- `k022A` takes a weapon in the hand, `k012B` puts it away: `timeline(weapons=)` shows 012's weapon bone in between (`011B`). 
- `033D` / `033E` are the opacity of body / weapon. 012 can only hide: `033D` at 0 becomes `0340`, `033E` is left out.
- **Aimed with the stick** (Warp, Warp Assault): NT's data does not mark them. `aimed=` in `timeline` and `projectiles` writes `k0241` {projectile, its copy that flies where he faces}; with the stick away from the target `nt_engine.cpp` turns him and fires the copy. Not for a command that is itself given with the stick away (Dagger Toss): it would always throw away from the foe.
- **Floor moves that end in a fall in NT** (Plunge): `floor` in `fighters.py` keeps them on the floor to the end and lets a landing follow. 012's fall never ends for one who stands on the floor already.
- `1007` (air) / `0C08` (floor) turn the clip's own travel to the foe and end it short of him: {longest, .., stop, ..}. `steer()` writes a `warp=` token: there when the blow falls, not at the clip's end (`warpreach=` has the whole way), and no farther than the clip goes by itself. The clip's way after the blow only follows a foe thrown back: it never takes him through them. In the air it ends beside the foe (LIFT -2).
  Not converted: `0B2D`, the limits of how steeply he may aim.
- **Steered with the stick** (Plunge): NT's `0409` {turn, speed, from his facing, body turns} is 012's `0518`, value for value. In ticks 0-11 the stick turns him, and the jump of his clip goes there; without the stick it goes to the foe. He then turns to the foe for the hit.
- `0507` is 012's lunge `0548`, value for value: -90 is a plunge. Without it he hangs in the air.
- **The phase byte does three jobs in NT**: two scripts on one clip, charge levels on one clip (phases 1-3), and 0x10 = switched off. `timeline(phase=, sets=)` picks which.

## Hits (`hit()`)
`atkp` (235 bytes a row). u8 at 21 is NT's reaction: 0 none, 23 flinch, 24 blow-away, 26 blow-away of an HP hit, 30 / 43 / 51 / 52 / 54 held in front of him; 18, 28, 29, 36, 48 and 53 (16 rows of all fighters) are not known and go by their values.
f32 at 101 is a height and at 109 a speed, as in 012's launch (`archive/hit-reaction/README.md`), with NT's speeds 4 times 012's. A height below 0 slams the foe down: 012's reaction 7, straight down (NT's also moves sideways).
52 (111 rows, long carries of 24-42 ticks) becomes the same stagger as 30.
u8 at 2: the blow lands again every so many ticks while its window is open (012's `rehit`), 0 once. The lance charge has 4 in a window of 10 ticks: three hits; so has Heavy Hand on its way down.
u16 at 168 is the damage of a wall: 30 bravery or 100 HP, 0 for none.
- **Wall rush** (`walled`): 012 has it for straight flights only (reactions 5-8, 20). A blow-away with a wall value becomes reaction 8, 15 m far (bravery) or 20 m (HP), speed 1, with the wall shakes of 012's own. The foe's script goes from 700 / 750 to 704 / 754 when he meets the wall.
- **Chase** (`chased`, `chase`): NT has none. Bravery blow-aways that go 7 m up or more (`CHASE_HEIGHT`) keep the launch, reaction 4, and get 012's chase window (0x0120 {hit}) from 18 ticks after the blow for 40 ticks. He is in script 800 / 801 when it is taken.
- **Which attacks have them** is set for balance, not by NT alone: `flight` in `fighters.py` {NT's hit: None, a plain launch; or the hit whose launch and chase it gets}, `moves.retuned`.
- **Armiger's arms and the wall rush**: a foe pinned to a wall (704 / 754) is invincible in 012, and the arms come down 22 ticks and more after the blow, when he is there already. Hits that move nobody (NT's reaction 0) get a flag of our own, `moves.PINNED`, and `hit_test_hook` (`nt_engine.cpp`) lets those, and only those, strike a pinned foe. The same goes for a foe on the floor (702 / 752: the hook takes every script from 700 to 798), who is invincible until he stands. He stays pinned or down, so there is as much time for an assist as without Armiger. 012's own flag 0x20 would do it in data but also goes through dodges and wake-ups. Check: `tools/test_nt_pinned.py`, with `--floor` for the floor.
- **Armiger's arms and the chase**: 012 opens the chase only while the LAST hit the foe took is the blow that launched him, and ends a running chase at any hit. An arm must count for neither (`nt_engine.cpp`): `taken_hook` keeps the foe's last hit that is no arm's
  (combat module +0x304, free in retail), `rwalk_hook` shows that one to the chase window, `chase_hit_hook` keeps arms' hits from the chase controller. A **break** by an arm would hold the fight for a second and swallow every press in it, so while a chase can start or runs an arm takes his Bravery
  to 0 and no further (`dissidia_nt_arm_spares`), and the next blow breaks him. Only hits with `moves.PINNED` are concerned. Check: `tools/test_nt_arms_chase.py`.
- `extra()` turns both into the last line of the help text ("Additional Effect: wall rush"), so the text cannot say anything else than the hits do.

## Strings that connect
NT's own numbers do not make a string in 012: second and third hits passed a foe who was too far off, too low, or already free. What was wrong, and what the converter does about it:

| NT | in 012 | so |
|---|---|---|
| carries the held foe 4 to 7 m off, and goes after him | 012 lets go of him there, he falls, the next blow misses | a held foe is 2 m in front, level with the attacker, and goes along with him (`HELD_AT`, `follow` = `stun`), as in 012's own strings (1.3 to 2.5 m) |
| holds him 4 to 24 ticks | an early press skips to the next step before the second blow of this one | at least 40 ticks (`HELD_TICKS`) |
| the follow-up strikes up to 60 ticks after the blow before | 012's hold and the stun end after 50 at most | `holdfoe=MOTION,UNTIL`: while that follow-up plays, up to its last blow, a foe he already holds stays held; once a `warp=` homes in on him he no longer goes along (he would stay 2 m ahead of it) |
| takes the next press until 11 to 17 ticks after the blow | 012's own fighters until 30 after it: a press in their rhythm comes too late, the string ends after one blow | the chain window (`0101`) ends 30 ticks after the last blow (`CHAIN_AFTER`) |
| a dash turned to the foe (`1007`, `0C08`) | arrived at the end of the clip, after the blow | `warp=` is paced to the first blow |
| ends short of the foe, in the air | 1.5 m away in any direction: above a foe who is lower | LIFT -2: at his height, that far away on the level |
| a dive that takes the foe down | raising him to 2 m in front lets him out of it | such a blow (far below him) keeps NT's place and ticks |
| weapons thrown straight ahead | pass over a lower foe | weapons thrown from the hand aim at the foe |
| homing the data does not show (a charge, Plunge, a drop on the foe) | goes straight past him | by hand: `homing` in `fighters.py`, NT clip -> `warp=` or `vtrack=` token |
| a warp of a fixed length (Plunge, 5.5 m) | ends on top of a foe who stands just there: the game pushes him 1.2 m aside after his turn has ended, and his dash goes past | `aim` in `fighters.py`: he turns until the dash sets off |

What to look for when a string breaks: `PSPRECOMP_NT_LOG=1` ([NTHOLD]: how long the foe is held and by whom), `PSPRECOMP_WARP_LOG=1` ([WARP], [VTRACK]). Reactions: [archive/hit-reaction](archive/hit-reaction/README.md);
the *Dummy* of [Move Studio](move-studio.md) shows the same reactions on a timeline (it does not know `holdfoe=` nor LIFT -2).

`python3 tools/sweep_strings.py --work W --mods M --char 35 --source SRC/moveset/p_nct200 --air 0xA9,.. --hp 0xA6,..` tries each command at several distances with early and late presses: `*` a bravery hit, `H` an HP hit, a step without either has missed.
The foe reacts but does not think. To try one of the other air strings with real presses, give its command to the ability in the neutral slot in a copy of the mod (`ablt` lines of `install/abilities.add`, the 16-bit command at byte 12): `action` starts it without a press.
A match that ends in the middle is no fault of the string: the foe's equipment is random, and with one set (9609 HP, 1130 BRV) any HP hit took 90 % of its HP on top (four moves; not checked with a retail attacker).
What made it lie at first: a frozen foe is moved by no hit; the middle of stage 12 has an edge that stops a runner; a foe still lying from the trial before cannot be hit for 100 ticks.

## Projectiles (`projectiles()`)
`magc` (912 bytes a row) becomes `magi`; `MAGC` in `moves.py` is the column map. A row is thrown out with an error, not guessed, when it uses something unknown.
A value column that holds only zeros or numbers like 2e-41 over all fighters is a few bytes off.
Whole tables convert for Noctis, Locke, Vayne, dlc100, Ramza and Snow. Still refused:
- a child at birth together with one at the end (012 has one slot for both): dlc130 15102, Kam'lanaut 11226, Rinoa 8407, 8409, 8420, 8422, 8470, 8481, Y'shtola 14117
- motion 6: Ace's sixteen cards (16148-16163), which live for ever and gather speed towards target 11

Traps:
- 012 fires an on-hit child at every update of a piercing shot: such a shot stops at its first hit here.
- A hit child equal to the end child fires twice in 012: only the end one is kept.

## NT systems in the engine (roster.txt tokens, any added fighter)
| token | does |
|---|---|
| `ntmoves=PERCENT` | the `k0840` warp, homing dashes, and the second set of attacks (events with mode byte 2) while HP is at or under PERCENT, as well as in EX Mode. NT's Armiger comes at 22 %; Noctis has 0: in EX Mode only, where 012's Regen heals him |
| `holdfoe=MOTION,UNTIL` | while he plays that motion, up to tick UNTIL, a foe he already holds stays held and stunned. Repeatable, one for each follow-up |
| `says=SLOT[/SLOT..],FIRST,N` | a line the game itself calls is one of N recordings, at random. Repeatable |
| `hitact=MAGI,ACTION` | when that projectile appears (an on-hit child), its owner goes on with ACTION. Repeatable |
| `dashskill=GROUND,AIR,USES,SECONDS[,FIRST[,FASTER[,BACK]]]` | L + R starts an action wherever R + Triangle, which stays the normal dash, could start a dash. It is 012's own button for a change of form (Cecil, Lightning), so no other move is on it; L + Triangle picks from the enemy list. It counts as one press only: both down within 6 ticks of each other and no face button in the 4 after (`ds_chord_step`), so R + Triangle with L still down from a lock change is the dash, and a tap on L while R guards is the lock. The computer has no such press: its dash is the action while uses are left. Uses: one comes back every SECONDS (FASTER times as fast in EX Mode; Noctis: 4), FIRST of them (default: all) are there at the start; none left: L + R does nothing. Locked on to nobody he goes where the stick points, straight ahead without it; the computer then dashes as usual. A dot for each use stands by the big panel (`uses_dots`), an arc fills while one comes back. Training draws them on its own layer: two layers that take turns flicker (`[LAYERFLIP]` with `PSPRECOMP_TAGTEAM_LOG=1`) |
| `learns=level` | his own attacks come with his levels, as his `chrl` row says (`learn` in `moves`); what the row does not list is his from the start. Nothing already known is taken away. Without the token an added fighter knows all of them at level 1 |
| `gear=KIND[,KIND..]` | what an added character can wear, by kind of item (names: `GEAR` in `ntmod/fighters.py`). 012 keeps a bit for each charId in every item (`system.bin` `item` +24, bit charId - 1) and has 32 of them: without the token charId 35 wears what 3 (Firion) can. Those nearly everyone can wear (mask 0xFFBFFFFF) fit always, another fighter's own never. A made item's parts count for him as for his like, abilities that let a fighter wear a kind work. Noctis: FFXV's swords, daggers, greatswords, polearms, firearms and shields; bangles, hats, headbands, clothing, light armour, chest plates. The computer picks by the same rule. `tests/run_gear_test.sh` |
| `charge=MOTION,MIN,T2,T3,MAX,ACT1,ACT2,ACT3,1` | Not asked at tick 0: on the tick of the press the game's own test (`FUN_08B30B54`) says "not held" and forgets the press. the last `1`: held with L + R (the computer: its dash) instead of the HP button, so a dash skill can have hold levels. `charges()` reads NT's own steps from `chargeparam` |

`PSPRECOMP_NT_LOG=1` and `PSPRECOMP_WARPDASH_LOG=1` say what they do. All of it is saved with a rollback; no online fight has been run with it yet.
Uses and times: `exskillparam` (135 bytes a row: u16 its number, u16 at 2 the next stage, byte 17 it stacks, byte 19 one use at the start, f32 at 24 how long it lasts, f32 at 28 seconds to charge). Noctis's Warp, 1037-1039: 3 uses, 27.5 s, one at the start.
**Critical Warp**: `014A` {15001} from tick 6 of his arrival sets row 15001 of `cc_effect_param`, kind 51 (the skill comes back faster; value 6.6, other fighters' 0.5 to 2.5). On NT's display the ring fills to 60 % with the thrown sword's hit, 80 % with the first cuts and is full at the last blow, so a whole string right after a warp gives it back.
Here (`BACK`, `ds_on_hit`): each of his own blows within 150 ticks of the press takes 6.6 s off the wait, one use in all for a warp.
Shown with Noctis's Warp (clips 850A-C): tap, 24 ticks and 40 ticks start levels 1, 2 and 3, he lands behind the foe, and the fourth press is a normal dash.

## Sounds, voices and effects
All in the keyed events, and the same for all 38 fighters (checked: every number fits its bank; 3176 of 3182 "end" events name an effect that the clip they point to starts).

| event | values |
|---|---|
| `082F` sound | bank, 1 = a footstep on the floor he is on, `volume % << 16 \| number`, 0, kind, bone (7 and 8: the feet), unknown, pitch in octaves |
| `102C` effect | bone (22: the weapon), three unknown, kind, x y z in mm, size x y z in %, turn as a quaternion (10000 = 1), two unknown, 0, copy, effect number |
| `032E` ends an effect | the motion that started it, 0, effect number. (Not a voice, though its numbers look like one) |

- **Banks**: 31 is `act_cmn01`, 35 `act_hit`. Each fighter has a pair of ids of his own: n is `p_<code>.sed`, n + 1 his voices `p_<code>_voice.sed` (`_e`: English).
- **A sound's record** (`sound.py`): layers, random choices, a stereo pair, loops; plain 16-bit samples or Microsoft ADPCM.
- **Steps**: the last digit is the kind (0 soft, 2 run, 3 landing), the tens the footwear. They become 012's own step event, which picks the sound by the floor.
- **Effect names**: behind the last timeline in the objx, numbered from 1 (`Moves.effects`, `moves.shown`). A `magc` row names its own: u32 at 3 (launch) and 7 (in flight), from the
  start of the table's texts, -1 for none. The pictures and shapes are in `effect/e_<code>.gepk` (docs/nt-models.md).

`move_sounds.Sounds` takes them out of the timelines and fills 012's banks. 012's events have no volume or pitch, its bank slots do, so one clip can sit in several slots.
A bank can have more than 100 slots: a number is only 100 x bank + slot, so slot 130 of bank 36100 is 3610130. The ids after a bank must be free then. Loops play once.
- **A line with several recordings** (`bank[at] & 0x20`, how many in `bank[at + 3]`): NT picks one at random. All of them are in the voice bank, one after the other, and the event is `0243` {number of the first, how many}: `nt_engine.cpp` takes one,
  none of the last four he said (`g_said` in `roster.cpp`, saved with a rollback), by the places of the two fighters, so a replay and both sides of an online match hear the same. Sounds with a random choice still use the first.
  `mix` in `fighters.py` lets a line with only three recordings take others that say much the same (all of his Armiger's have three).
- **The lines the game itself calls** (EX Mode, hurts, dashes, defeat) have one number each. `Sounds.says` gives each all recordings of its NT line and writes the token `says=SLOT[/SLOT..],FIRST,N`; `voice_hook`
  (`nt_engine.cpp`, on `FUN_0884EA08`) picks one. `calls` in `fighters.py` names a better line for a slot. Four of these numbers (defeat, EX Mode, comeback, call as an assist) are in the character's own record
  (`chrp` in `install/abilities.add`, 0x7C), not in the moveset: `own_banks` renames them too, or he says them with the voice of the fighter he is like, or not at all.
  The call as an assist (Bartz: slot 69) is in the assist's bank only, the fighter's is empty there. `nt_fighter.as_assist`, which makes his assist's bank out of his own, keeps it: without that he came in silent.
  Which NT line a slot gets: `voices.common`, for an added fighter. Only the game's own actions count (his attacks and Burst are his own), a slot that picks one of several at random counts for those,
  and jump and dodges say line 5 as NT's scripts do. The defeat's slot is that of the fighter he is `like` (`KO`).
  Japanese lines: `voice_jp` beside `install`, of any mod folder.
- **What hits sound and look like**: the hit table `atkp`, +64 four cues (bank * 128 + number): the first two and the last play together, the third (+72) instead of them when the hit is guarded, +26 the effect (`Moves.hits`, `sounds`, `look`). Each pair of the two that his
  hits have becomes a contact effect of 012 (`Maker.contact`, numbers from 32; a hit names it in `hit_effect_bit`): `move_lights.brave_hit`, `move_effects.hp_burst`.
  012's own effects keep their sounds: the ones whose slots his attacks take move behind the bank (`Sounds.contacts`).
- **What thrown things sound like**: `magc` +713 (a burst, a mark) and +719 (one that flies), a cue from their first tick. A throw's own play in the timeline of the throw
  (`moves.thrown_sounds`); those of a projectile another one leaves (the phantoms at low HP) come with its picture.
- **Pitch**: NT plays nearly all of a fighter's own sounds at one pitch, 012 changes it each time unless the slot says no (docs/audio.md, +19).
- **Checked against a recorded match** by waveform (each clip of the banks looked for in the sound of the video): NT's ticks are 1/60 s and its timelines fit to 0.2 of one, voices are the
  English bank, a sound is as loud as its record says. `test_nt_sounds_ref.py` holds what was found. Not in that match: lance, greatsword and dagger HP attacks.

## An added fighter: `tools/nt_fighter.py`
`python3 tools/nt_fighter.py noctis --nt .. --disc .. --out OUT [--source FOLDER] [--moves-only]` makes a fighter with a roster slot of his own from NT's files and
`ntmod/fighters.py` (body recipe, which NT command is on which 012 command, names, warp, weapon parts). The 012 fighter he is `like` lends rig, common moves and every file the disc
has no version of (`charmod.Disc.like`). What follows what comes from NT's own tables:
- `combo`: first the number, 2 the command of the second set, 3 on the actions. An action without a script (65535) is held to charge: its `chargeparam` names the pose and the levels.
- `playerattack` (212 bytes a row): u16 2 script, u16 4 charge, u8 46 floor 2 / air 1, u8 48 HP, u8 50 a later step, f32 71 / 75 / 79 / 83 nearest, farthest, lowest, highest target,
  u16 111 the script after it, u16 113 the one at touchdown.
- A step after a thrown weapon starts when the projectile that marks its place appears (`hitact=`), so each command has its own copies of the projectiles.
- New timelines must be in `timelines/index.json`: one that is not is left out without a word, and the clip plays with no events.
- Names and logo are drawn in the retail lettering (`gim_encode.render_name`, `NAME_LOOKS`), at the game's size and four times as large for `install/textures`.
- Arcade's last picture and the two talk pictures: `portraits.last` / `portraits.talk`, from NT's menu pictures (added fighters only; for the others they are the like's).
- As an assist he has his whole moveset and all motions (`assist`, the last step): an assist attacks with 012's commands (0xA2, 0xA7, 0xAA, 0xAD for Bartz's row), which are his own moves,
  and the tokens' numbers must be the same. The `_a` files differ in ids only: sound bank and voice bank + 500, effect package + 2048. The build's last step (`own_banks`) gives him sound banks of his own (36000, voice 36100), so he and the 012 fighter he is like can be in one fight: it renames the banks and every number that names them (moveset, effect sounds; an assist's effect sounds name the assist's bank). NT's poses and cloth are not drawn on assists.
- His far stand-in (`.lod`) is not made from the disc's model, which would be the other fighter, but from one of his own (below). No portraits, glow or effect pictures of `nt_mod.py` either: they paint over the other fighter's.

- **Order of the last steps**: the EX ring (`armring`) adds 14 bones, and `.poses`, `.cloth` and `.strands` hold the number of bones they were made for: the game takes none of them for a model with another
  number. So they are written after the ring; `check_bones` fails the build if they do not match, `build.check_faces` if a model was rewritten after its `.face`.
- **A coat with no bones for it** (`coat.py`, recipe `coat`): ten weapon bones he does not use hang from the hips instead, five chains of two, and NT's skirt gets its weights from a sheet laid round it. The cloth
  (`nt_cloth.cpp`) moves them in a fight and in NT's scenes; in menus and on an assist the skirt stands still on the hips. `.cloth` version 2 says that no scene has keys for these bones.
- **Colours** (LOOK in the character selection): `colours.write` puts his list `nt_colours.txt` and the pictures into the package itself, with his code in the first column, as his number is given at run time. Noctis' black suit (`4p`, NT's downloadable look `ex3p1c`) has none: NT has that one in a single colour, so LOOK shows no colours there.

## What is by hand, per fighter
- The body recipe (a new fighter has no 012 body to fit on) with weapon bones, and retargeting on it.
- 012's command list: which NT attack is on which button, ground/air, brave/HP, names and AP.
- Hitstop and shake (NT's columns not found).
- How each light effect goes (`LOOKS` in `move_lights.py`) and which weapon mesh flies (`FLIGHTS`).
- `homing`: moves whose way to the foe the data does not show.
- What NT has not: 012's EX mode and burst (below), and the chase attacks: `chase` names for each of 012's chase scripts (810 straight, 811 up, 812 down, 813 HP) an NT clip and the tick
  its blow lands at. `moves.Timed` stretches the clip so that the blow lands on 012's tick; the events, the step and the length stay 012's.
- `weights`: for each command that is new or of another kind than 012's was, the command whose computer weights (`brat`) it gets. The distances are NT's (`playerattack`).

## Light effects
`ntmod/move_lights.py` writes them into the effect section of the fighter's moveset, with NT's meshes, pictures and colours, on NT's frames, bones and places.
- What an NT effect file says about its course in time is not read. `LOOKS` gives each effect a kind (slash, thrust, burst, flash, charge, appear ...) and the kind says how it grows and fades.
- **Flames, smoke, sparks** (`flames`, `gepk.sprites`): NT's sprites with its pictures, colours and sizes, along the way of the blade or out of the middle. Four pictures of NT's film, each flame has one of them.
- Made here, after films of NT: the star with a streak that marks an HP attack (`star`), the lightning of a warp (`bolt`), splinters, blade bands.
- **The lightning of a warp**: the warp event itself draws it (0x0940 = 0x0840 with an effect record as ninth value, `way_light` in `runtime/nt_engine.cpp`): an effect tied to nobody, 1 m long, put at the end of the way, turned back to its start and scaled to the length. The game keeps place, turn and scale in its own memory, so a rollback has them. A band tied to the fighter does not show: the game starts it anew when he jumps. Plunge has no warp event: his clip carries him in one jump on tick 20, where he faces. 0x0242 {effect record, metres} on that tick draws the light from where he stands on along his facing (the event runs before the game moves him).
- **His own hits on the foe** (kind `hit`): NT has a hit effect of its own for Warp-strike (one for each of its two hits), the greatsword and the daggers, `*_hit` in `e_fit100.gepk`. No timeline names them: the hit table does (+26, above). With `star` they are the contact effect of the hit, so a miss shows none. Shooting Star has the one all NT fighters share, with `column` while he falls and `smoke` where he lands; `swirl` turns round him while he holds the greatsword back.
- **A weapon comes and goes** (`comes`, `leaving`): copies of it in white glass stay behind along its way; when its part is no longer shown, a white flash along the blade, a last copy, chips and sparks. Not for a thrown one.
- **A weapon thrown by the clip** (`thrown`, `hand_to`): in Plunge no event fires the dagger. NT's weapon bone (22) flies 4 m out of his hand while `033D` makes his body unseen; `033E` is the weapon's own opacity and is not set there. 012's 0x0340 hides both, so the dagger on its way is an effect.
  To find such places: the distance of bones 21 and 22 from the hands, beside `033D`, `033E`, the weapon's events (`022A`, `012B`) and the shots (`020F`). A weapon away from the hand needs to be shown, or to be a shot by then. Plunge is the only one of Noctis' 44 clips.
- **Blade bands** (`band`): two trails a weapon with one streaked picture, a wide blue one (alpha) and a bright edge (added), by `bone_effect` as long as the weapon is shown. In a clip with a warp they start after he is there (`ARRIVES`).
- **Ghosts of a warp** (`Doubles`, `left`, `arrived`), after FFXV: his body with next to nothing but threads of light (`veins`), white at the head. One stays where he was, in the pose he left in; three hang behind him in the poses of his arrival and go along with him.
- **Wind and dust** (`gust`, `dust`): NT plays two effects of `e_cmn000.gepk`, which all its fighters share, with nearly every blow: `wind_weapon`, rings of torn cloud that turn round him, and `dust_grass_s`, `_m`, `_l` at his feet. Of NT's dust the pale brown clouds and the chips are there, its blades of grass are not: 012's floors are stone, water and crystal. The rings are drawn at .6 of NT's size.
- **A weapon that is charged for a warp** (`aura`): a glow at the lance's point (Shooting Star) and on the dagger (Plunge), until the move ends or the weapon goes.
- The flash where he comes out of a warp is part of the effect of his ghosts (`arrived`), a place less for each colour: a pack holds 128 effects and his burst needs 14.
- An effect NT shows, or a hit effect of his own, that is neither in `LOOKS` nor in `ELSEWHERE` is named in a warning of the build. Look there first with a new fighter.
- Left out: pictures that bend what is behind them (`bends`), closed spheres, which NT fades by the angle of view (`ball`), the corner points that tell a mesh's extent (`clean`).
- NT's bone 1 is the hips without their turn, 0 the floor, 21 and 22 the weapons with the blade along x.
- **Crystal body** (`crystal.py`): in HP attacks and warps a white outline goes round him. It is his body once more, 12 mm larger and turned inside out, on a draw bone he has no other use for; the timelines show it with 0x011B.
- Films: `PSPRECOMP_MAGI_LOG=1` lists the projectiles as they appear.

## EX Burst
NT has none; `ntmod/burst.py` builds one from NT clips, weapons and pictures. What a good one needs: [ex-burst-design.md](ex-burst-design.md). Noctis': the thirteen royal arms ring the foe, four rounds on a wheel of weapons.
- Scripts: 8000 lead-in, 8101 the arms, round k 8102 + 2k prompt and 8103 + 2k strike, 8500 finisher after a perfect run, 8501 after any other, 8600 back in the arena.
- **The black wall** the lead-in opens on is his own: section type 9 (`hibg`, [battle-engine/ex-assist.md](battle-engine/ex-assist.md)), made by `glass.py` from cuts (`slit`), splinters and the ticks they go. He stands left, the foe right, as in every burst of 012. His three blows are real hits and each leaves a crack, then the wall flies apart round him. The wall hangs 15 m before the camera of the first picture and must be larger than the view for as long as a piece of it is there: no turn of the camera until then. At most 290 pieces and 113,664 bytes of vertices (`wall` refuses more).
- He is never still for long. A prompt (37 frames, the press between ticks FIRST and LAST): he warps once about the foe in 9 frames, four stops and then his place in the ring (850C; `ring`, `ends`), and leaves a ghost and a streak at each stop (one thinned mesh of him for all four: `ghost(mesh=)`), the round's arm comes to his hand in the blow before the round's own (`FIRST_CUT`: 600A, 610A, 620A, 751A; until then it waits in his hand at a thousandth of its size, from where hidden weapons are it would fly through the picture), then he winds up. In the finisher he stands still for the one scene where he does in FFXV, then cuts past the foe with each of the five arms that go through him (630A). `Beat.blend` goes over from one clip to the next.
- **Pace.** The game shows the help for the presses from about 125 ticks before the lead-in (8000) ends until it ends. So he points and the arms cross over inside the lead-in, 8101 is only the last 7 frames of it (`bands` needs 7), and the first weapon lights up as the help goes. The wall's pieces are gone by then too. The finisher lasts 7 s, the whole burst about 16 s; those of 012 take 8 to 13 s.
- Back in the arena (8600, motion `LEAVE`) NT's victory clip runs from `POSE` to `REST` in `HOLD` frames, 40 (1.3 s) as in the 8600 of all of 012's fighters, and he cannot be hit. A burst leaves him 1 m over where he stood and a landing would end the script: `keep_motion_when_falling` for `DOWN` ticks, then `air_motion`, so he stands 7 cm over the ground. After a KO the pose stays until the victory scene.
- **A strike** is seen twice: he goes off in the wide picture, then from frame 5 a near camera on the foe's side shows his face (`face` of a round: out, aside, height, field of view). Each has a shout, from his move's timeline or `SHOUT`. Few and heavy hits: a round's power is 13 to 20, two blows at most; the other lights of a flurry have no hit (an empty name).
- **The finisher** (`legacy`) follows FFXV's "Armiger Unleashed". `power`: white with light, his arms low (460A), he says his line while the camera draws back from his face and the thirteen come together, level, in the air round him. `dive`: they go through the foe. `light` (8500 only): they hang round the foe, point at it and go through it one after the other as he throws his arm out (893A), then he warps to it. `raise`: he comes out over the foe and holds the great sword straight up (751A), seen from above over his shoulder; they join it in rings, it beats quicker and quicker and grows to a pillar of light, the camera draws back and the foe lies far below. `fall`: the picture cuts to the side, it comes down through the foe and out behind him (720C). `rest`: cut to him, large, past the foe (630A), the light and the foe behind him, then the arena. 8501 leaves out `light`. Bravery hits: 12 of power in 8500; those of 8501 have power 0, for the foe's reaction only. Both end in the HP hit.
- The cut to the last blow comes `LAG` + 1 ticks before its hit: the hit holds motion and camera, and the white of `Lights.blind` must stand before the new camera.
- **Dark background**: `dim_stage` {brightness} over the whole script, as in bursts of 012 (Firion .4 and 0, Sephiroth 0). `NIGHT` is .22, with large faint blue lights behind it all and gold dust (`Lights.sparks`).
- **His mouth** in a burst is `face_texture` part 2 (0 and 1 are the eyes): `Beat.line(.., lips=ticks)` opens and shuts it while a line lasts. How long a line is: `tools/voice_bank.py dump` of both languages.
- An arm flies a curve of its own (`flight`), its point ahead (`steered`), through the foe and out behind him, and goes out only there. Its trail (`ribbon`) is one still mesh along the way, turned to the camera, with the picture of a streak running along it.
- The trails of the blades in his hands are the game's own: `bands` reuses the slots and record bits `move_lights.py` made for his moves. Off in the first 3 and last 7 frames of a script (what is left of a band hangs in the next picture), begun anew after a warp or a cut. A band follows its bone while it fades: it ends 2 frames before the blade leaves his hand, and a blade that is put away soon after has none for that stretch (`Beat.plain`, also for the great sword under its pillar), or the band is drawn out into a sheet.
- `ghost`: one double of him where he leaves, at most two on the way; one thinned mesh for each pose.
- Lights that must meet a hit after an earlier one come from a second effect started by the motion (`Beat.later`): hits hold the motion, not the lights. A body is seen 3 ticks after lights of the same tick (`LAG`). Effects are stepped 30 times a second, bodies are drawn between the steps: a light that follows a fast blade is half a step late, and an effect on the bone itself runs a whole step ahead. A key's rate goes on until the game takes the next key, in some runs a step late: what turns fast is a row of still pieces, one a step, not one piece with keys. In the blow with the pillar he therefore holds the light alone, without the blade. No key lies half way between the poses of two sides of a cut.
- His lines are asked for by NT's number (`Beat.line`), their slots come from `nt_contacts.json`: never by a fixed slot, those change with `voices.py`.
- A motion's name may be in a model once only, or the game starts none of the effects bound to it: `with_burst` replaces an earlier build's `_nb*` and refuses doubles.
- NT's idle (`.poses`) is not drawn in scripts 8000 to 8699: it sets him on the fighter's own place, far from where he stands in a burst.
- **All effects of a fighter load as one block** into 012's effect pool (8,120,320 bytes); for a bigger one the runtime adds a part (`fx_pool_grow`, hooks_models.cpp; `[FXPOOL] .. B more at .. for a pack of ..`). Without room none of them shows (`alloc(..) FAILED`). Keep it small: one mesh for all copies of an arm, splinters by the handful (`shards`), few keys. A pack holds 128 effects; the burst takes 14.
- Damage numbers stay on the screen where they came up, whatever the camera does: a picture after a blow keeps him out of the middle (the first of `legacy`), and clear of the HUD at the bottom.
- The zoom blur of a blow is 012's own effect `*_HP_BLUR_LEAF_0`, bound at its tick.
- The burst has no wind, dust or hit lights of its own: it starts those of his moves by number (`Beat.air`, `nt_lights.json`), and its hits take the contact effect of an NT hit with the same weapon (`burst.LOOKS`). That costs no place.
- Roster token `ringburst=rounds,first,last`: the judge of `runtime/nt_burst.cpp`. The weapons stand on the D-pad as on FFXV's: up sword, right lance, down great sword, left daggers. Each round lights one, each weapon once, in an order the game's own dice give (guest state: the same online and in replays); its direction between the ticks `first` and `last` wins its strike: the sound and the mark come at once, the strike when his motion has ended. Another direction, or none, leaves out that strike, and the motion is played out too. Both are judged on the game's ticks, so the time is the same at every frame rate. The computer uses the dice the game throws for its bursts; when one is lost it presses the next direction.
- `runtime/command_wheel.cpp` draws it with the fight HUD, over his panel: the lit weapon and its name, a rim that runs out with the time (red at the end), the Armiger gauge that fills by a quarter a strike. For 0.7 s after a right press the rim, the weapon's circle and its name are green, and the circle stays green. A wrong press turns three things red: the rim, the circle that was asked for and the one that was pressed (`CommandWheel::wrong`). Too late: the rim and the asked circle; the rim is clear again within 0.2 s, for the next prompt. Test: `tests/run_nt_burst_test.sh`. The game's own box of buttons stays hidden. The pictures and names of the four weapons are Noctis'. The dots of a skill with uses (his warp) are hidden while any burst runs.
- `PSPRECOMP_NT_LOG=1` prints `[NTBURST] round N: press now (WAY)` and what became of it.
- The game holds the foe in place during a burst, so a hit's `kb_*` do nothing until `exburst_free_victim`; then `fade_foe_out`, and `fade_foe_in` in 8600.
- The game puts the fighter back to where he stood before a leap once he lands: a finisher's last clip must end where it began.
- Frames of a timeline are ticks (60 a second), motions have 30 frames a second.
- A hit holds motion and camera for some ticks, effects go on: a white card before the camera needs one for each side of a cut (`Lights.blind`).
- 012 drops a triangle that reaches behind the camera or far out of the picture: long lights in short pieces and away from the eye, cards no larger than needed.
- `kb_forward` of the hit that frees the foe is large: .4 sends him slowly into the distance, 12 out of sight at once.
- `burst.write` runs before the assist and `own_banks` and refuses a moveset that has a burst: start again from the state before it.
- Hits, texts, the black wall and the effects go into the fighter's own moveset; motions into every outfit's model.
- A button in a fight text is the bytes `1E 00 01 xx`: 28..2B directions, 2C / 2D L and R, 2E triangle, 2F circle.

## EX Mode look
`ntmod/armring.py`: Noctis' thirteen royal arms turn round him in EX Mode, and while his second set of moves is on (`ntmoves=`), as NT's Armiger.
- As a blow of Armiger's begins, the arms it will call down fly up out of the ring, one after another and with a trail, and are gone 7 m up; the others keep turning round him, and those that left fade in again at their places (`armsup=`, [roster.md](roster.md);
  written by `move_lights.called` from the events of the second set: a blow's projectile or a thrown one, and all that it leaves when it flies, ends or hits; Dagger Toss calls them where a dagger has hit). Without arms in NT's data: the middle blows of Triple Slice and Aerial Assault
  (85, 93), Heavy Hand's dive (its shock wave calls them) and all HP attacks. The chase bravery attacks, which NT has not, call as many as his finisher does (`moves.with_arms`: 4), the chase HP attack none. NT sends the whole ring up, which leaves him without arms for most of a fight here. NT's own extra hits do the rest: a blow's event `r0823` names a
  projectile that stays 4 m over the foe and leaves 2 arms after the opening part, 4 after the finisher, 5 ticks apart (`emit_count`, `emit_interval`); each waits 15 or 10 ticks, then dives at the foe ("Arms that rain down").
- **What the arms are worth**: an arm hits twice for 1 power each, so the six of a whole string add 12 to the 31 of Noctis' own three blows, two fifths more, and only in EX Mode (measured in a fight: 204 on top of 529).
- A part on the draw bone 012 shows in EX Mode only (Bartz's `wep17`), one bone an arm and a pivot; `armiger=` and `exarms=` move them ([roster.md](roster.md)). 127 of the 128 bones a model can have are used.
- A new bone needs its scale (chunk 0x804D) written: without it, or at 0, the arms' places cannot be read and nothing shows.
- Chunk 0x8085 of a material is light of its own; the arms have a pale blue one. A model's part cannot add its light to what is behind it, only an effect can.
- Hidden during an EX Burst with `ringburst=`, whose arms are effects.
- Text 10 of his moveset is the line EX Mode starts with.

## Arms that rain down
NT's projectile 15019 / 15023 (`phantom_03_bullet`) is a royal arm that dives steeply, then stays in the foe as an icy weapon for about half a second; NT takes one of thirteen at random. In 012 (`move_lights.py`):
- `FLIGHTS['phantom_03_bullet']` holds the meshes of six that are told apart at a glance: a tuple means "one of these", and each costs an effect. They are made first and get numbers one after the other, and the build adds `arsenal=FIRST,N` to the roster line:
  the runtime gives the projectile the next one each time ([roster.md](roster.md)). Six more follow them, the same arms as they stick in the foe (`stuck`), a set that turns by itself: `arsenal=FIRST,N,2`. Numbers that do not follow each other stop the build.
- **Staying in the foe**: the last blow of the dive is a projectile of its own at the foe (`link_emit` of one with `DEATH_EMIT`). Its effect shows the arm for `STUCK` ticks, then it goes as the weapons of his attacks do (`leaving`: flash, glass, chips, `GOES` ticks); it hits for 2 ticks only, and stands `STEEP` degrees down with a random turn. An effect tied to the hit itself (`GIVE_EFFECT`) is gone after 6 to 8 ticks.
- It is drawn solid and twice NT's size, with little halo; its glow is gone after 10 to 20 ticks, so that what stands in the foe is a weapon and not a light. An arm of light alone is not seen on a bright floor.
- The values of a projectile in `projectiles.json` that come in threes are places in a pool several rows share: change them with `magi.set_param`, never in place.

## The simple model
`ntmod/simple.py` makes a second model of each outfit out of the finished one, as Square would have built him for the PSP: about 1800 triangles of body and hair, 130 a weapon, 70 an arm of the ring,
CLUT8 pictures of 256 x 256 or less (280 KB), no more than 4 bones a vertex. Retail bodies have 1430-1800 triangles, 130-260 KB of pictures and up to 8 bones. Skeleton (127 bones) and motions are the full
model's, so his tokens, `.poses` and `.cloth` fit both.
- The build works side by side (`ntmod/side.py`; `NTMOD_JOBS`, from nt_mod.py: up to `OUTFITS` = 5 processes, 3 GB of free memory each, one core stays free). One pool does what nothing waits for: the menu pictures and sound banks beside the body, the sharp pictures beside the colours, and the shapes of the simple models (`simple.begin`, after the outline) beside the lights and the burst, which add only motions. Steps done once for each outfit have a pool of their own. What runs there must be a function at the top of a module, and sees nothing `main` set (`NT_CODE`). About 250 s on a 12-thread desktop. The package must stay the same to the last byte whatever the number of processes: a match compares hashes. `thin.best` counts many edges in one call; another order of its sums gives other models.
- `nt_fighter.py` ends with the rest of it (`simple.stand_ins`): the `.lod` files, for far fighters and ray-traced shadows and reflections as in nt-models.md. It must come after every step that changes the model: the stand-in finds the full model's draws by their vertices. Alone: `python3 -m ntmod.simple PACKAGE DISC`.
- `python3 -m ntmod.simple PACKAGE DISC --out FOLDER` builds the package for a player without the NT mod: his package with the simple models as `_1p`-`_3p`, `_a` and `_w`, without `scenes/`, `fx_shaders/`, `.face`, `.lod`,
  NT's other colours and the sharp pictures of the full model. Good for looking at him as another player gets him.
- `simple.stand_ins` also writes `PACKAGE/share/` (`netpack.share`): what an online match sends to a player without him, for that match only (multiplayer.md "Added fighters"). All four outfits have a simple model of their own.
- How: points all over the full model, a distance field round them on a 7.5 mm grid, only what is seen from outside, fewer triangles (`thin.thinned`; `worth` keeps more of them in the face), flat pieces laid out on the pictures and
  painted from the points with the folds' shade in. The legs are kept apart below the hips, or wide trousers become a skirt.
- The hair is a tight shell with pointed locks along NT's strands that stand out most (`locks`); the skin of the strands themselves looks like a helmet. The ring's arms are their outlines with a raised middle (`blade`).
- The face front is one flat picture with 012's own eye and mouth cells (`TexAnm`), so he blinks and speaks as retail fighters do.
- The ring's part is stored smaller than it is and its bone's blend matrix (0x8045) takes that back: `finished` puts the matrix in again, or the arms are twice too big.
- A companion (Angelo, `w_rin201.gmo`): `creature`, the same way in one go: one body of 880 triangles on one picture of 256 x 256, all 79 bones and 34 motions of the full model. `write` makes one for every `w_*.gmo` of the package, so she has a
  `.lod` and goes into `share/` as he does. `netpack.share` stops with an error at a model without a simple one: NT's own would be sent.
- "HD models for the player only" does not change him: it shows the disc's model, and an added fighter has none.
- To see it: `PSPRECOMP_MODEL_LOD_SIZE=99` (always the stand-in) and `PSPRECOMP_MODEL_LOD=0` (never). Test: `tools/test_nt_simple.py` (needs no NT files).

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

Rinoa, Ace and Y'shtola live from projectiles: a few of their rows are still refused (see Projectiles).
Volumes still refused: boxes (shape 2: Kam'lanaut, Rinoa and others) and those on NT bones 8, 9, 10, 12, 18, 57-59. Every volume Noctis's attacks use converts.
Rinoa also has a second form (scripts 20000 and up).

**Names of the HP attacks.** The banner over the fight does not read the ability list: byte 0x21 of the action is a record of the moveset's own text section (`sections/12_text_1.bin`: `mlng`, one mess table for each of six languages). The disc's records there begin with U+001C and then hold glyph numbers as 7-bit varints (a capital is its ASCII code + 31, a small letter + 25, a digit + 38, `-` 0x159, `'` 0x131), so they do not read as text. A record in plain UTF-16 is shown too, but not in the game's own letters; `nt_fighter.glyphs` writes the disc's form. Bravery attacks have 0xFF.

## Outfits
`cast.COSTUMES[code]` / `cast.OUTFIT` give an added fighter NT's other outfits, as for 012's own fighters (nt-models.md); `ntmod.survey <nt code>_2p` drafts the recipe.
All are on 012's 1P rig with his motions, each in a model file of its own (`nt_fighter.write_models`); the ring, the effects and the burst go on all three.
`coat` is for a skirt that is open at the front: the sheet's two edges swing apart. A buttoned jacket (Noctis' suit, 4P) has none: the fit's own weights on hip and thighs carry it with the trousers under it.
`portraits.FACE` needs the place of the face for every outfit. To film one: `PSPRECOMP_TEST_FB_LOOK=<charId of the 012 fighter he is like>:<1..3>` (his record follows that one's).

## Checking a fighter online and in a replay
- Online: `tools/mp_fast.py --mode plain` with his package in `PSPRECOMP_MODS` (a folder of its own for each copy) and `PSPRECOMP_ROLLBACK_FORCE=7`, then `PSPRECOMP_NET_SIMLAG=100,20,2`. Pick him in Player Select: `PSPRECOMP_TEST_CHAR_SWAP` changes only who he is, he keeps the other fighter's attacks. `PSPRECOMP_NETLINK_TEST_EXFULL=0:300-99999` brings his burst. Pass: `checks agreed`, no `check at frame .. differs`, no `VERIFY: frame`.
- Replay: play a fight with presses only (`place`, `action` and `gauge` of the test scripts are not in a replay) and `BT_NO_FREEZE=1`, else the computer stands still in the fight and not in the replay.
