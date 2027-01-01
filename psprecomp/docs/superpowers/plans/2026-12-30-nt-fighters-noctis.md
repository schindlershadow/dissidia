# NT Fighters: Noctis Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Status (31 Dec 2026):** list of systems approved 30 Dec. Systems A1-A8 and B1, B3, B4 run in the game, with sounds, voices, light effects, arms ring and an EX Burst of his own. What is left is under "Tasks".

**Goal:** Noctis (NT code `fit100`) as an added character in 012 with his own NT moves, and the engine parts he needs built so that later NT fighters use them too.

**Architecture:** The converter (`games/dissidia/tools/ntmod/`) turns NT's data into an ordinary character folder (012 timelines, hits, projectiles, commands). Only what 012 has no counterpart for goes into the runtime, in a file of its own, and it runs only for a fighter whose mod asks for it.

**Spec:** `~/dissidia/ntmod/NT_FIGHTERS_PROMPT.md` (the user's words, 30 Dec 2026), `games/dissidia/docs/nt-moves.md`.

## Sources
- No NT decompile was found (web and GitHub search, 30 Dec 2026). `gametoolbox/dissidia-tools` (GPL-3.0) reads models only; `buu420/braverys-vision` (GPL-3.0), `lkobus/dffnt` (no licence) and `neptuwunium/NTWidescreen` (EUPL-1.2) patch the running program (speech, HUD and lobby, widescreen). None describes moves. No code taken.
- `dffnt.exe` has a `.bind` section (Steam's protection). It is not unpacked or analysed. Everything below comes from the data files, so a meaning is a reading until a test in a fight shows it.

## Checked in the data (30 Dec 2026)
- **Projectiles:** `magc` holds 012's `magi` parameters as plain floats, three each (lowest, highest, step). Byte 109 lifetime, 121 hit delay, 133 hit time, 165 forward distance, 189 / 201 / 213 offset x / y / z, 397 speed, 409 top speed, 545 / 557 / 569 size; links to child shots at 45-64. Lengths are metres. Matched by the values of 2102 NT rows and 827 of 012's; not yet fired.
- **On-hit shot:** ranged `0823` {hit, volume group, projectile} = 012's `hit_window_fire` 0x0743. Its third value is a projectile row in 58 of 58 uses.
- **Armiger:** most of his bravery hits exist twice, condition 1 (plain `0221`) and condition 2 (`0823` with projectile 15018, or 15021 on a last hit: `phantom_03_bullet`). So the condition is Armiger off / on. A few use none / 16 instead: open.
- **Weapons:** keyed `022A` {weapon, bone}: 0 sword, 1 greatsword, 2 lance on the right hand (22), 3 and 4 daggers right and left (21). `012B` {0-4} at the start of a move puts them away.
- **Warps:** HP moves 700, 710 and 720 throw a projectile, then hide him for 4 ticks and move him (`0A09`, 40 a tick for 2 ticks). 720 has three charge steps, whose shots live 9, 10 and 11 ticks. 850 / 851 (ground / air) is the EX skill Warp, also with three.

## His moves
| Clips | Weapon | Move |
|---|---|---|
| 600, 630 | sword | three-hit combo, ground and air |
| 610, 640 | lance | charge, then a second thrust, ground and air |
| 620 | greatsword | two heavy blows, ground |
| 650 | greatsword | dive with a shock wave on landing |
| 750 | daggers | throw |
| 751 | daggers | flurry |
| 700 / 701 | sword | HP Warp-strike: throw, warp, blow |
| 710 / 711 | lance | HP Rising Phantom: throw up, warp, plunge |
| 720 / 721 | greatsword | HP Royal Retribution: chargeable throw, warp, blow |
| 730 / 731 | daggers | HP Phantasmal Spirit: warp in the stick's direction, then charge |
| 850 / 851 | - | EX skill Warp: aim, hold to charge, three uses |

(HP names are matched to clips by weapon and NT's descriptions.)

## The systems
### A. 012 has it: convert
| # | NT | 012 | Left to do |
|---|---|---|---|
| A1 | melee hits, combos, chains | same | 1-3 tick hits widened to 4 (done); lance and dagger volumes; the long shape 1 as a row of spheres |
| A2 | projectiles, child shots | `magi` | converter `magc` -> `magi`; at most 128 different numbers per fighter |
| A3 | shot on contact | `hit_window_fire` | one table line |
| A4 | dashes and lunges, ground and air | `ground_homing_dash`, `homing_dash`, `lunge` | value order of `1305`, `1007`, `0C08` |
| A5 | five weapons in and out of the hands | weapon parts, `show_part` / `hide_part` | five weapons in one model; NT's crystal flash as an effect |
| A6 | charge levels of an HP move | charged moves of 012's cast | choose the retail move to copy |
| A7 | effects, trails, sounds, voice | `bone_effect`, `effect`, `sound`, `voice` | by hand per move, on the port's effect pictures and voices; biggest share of the 1758 open events |
| A8 | knock-back, hitstop, shake | hit record | blow-away heights as they are, speeds a quarter (done); hitstop and shake from 012, NT's columns are not found |

### B. 012 lacks it: add to the runtime
| # | System | Plan |
|---|---|---|
| B1 | **Warp to a thrown weapon** | an event that moves him to his own live projectile (or its last place), stopped by walls and floor as a dash is; used by three HP moves |
| B2 | **Warp in the stick's direction** | the same move from the stick; used by Phantasmal Spirit and B3 |
| B3 | **EX skill Warp**: three stocks, refill, longer when held | a counter per fighter, shown on the HUD. Button: R + triangle, 012's free dash; with no stock left it stays the normal dash |
| B4 | **Armiger** | a state that switches condition 1 / 2. On when his HP is low as in NT, and always in EX Mode, which 012 needs and NT has not |

B1-B4 belong to the match state: kept in save states, replay and rollback, and only for fighters that ask for them.

### C. Left out
| System | Why |
|---|---|
| NT's dash gauge | 012 has its own dash; it would change every fight |
| shared EX skills, stagger classes, Critical Warp | built for NT's 3-on-3 balance |
| summon gauge and cores | 012 has its own summons |

### D. 012 needs it, NT has nothing
EX Burst, assist, chase, the computer's use of the moves, ability list with AP, menu pictures. First version: chase and assist from the retail fighter he is made from, the computer from 012's normal rules with the converted ranges, EX Burst built from his HP moves.

## Done
- [x] Body, five weapons, idle and run; an added fighter with his own slot (`tools/nt_fighter.py`)
- [x] Projectiles, all bravery and HP moves, homing dashes, warp to the target (B1)
- [x] Dash skill Warp with uses, refill and hold levels (B3), Armiger's second set at low HP and in EX Mode (B4), its ring of arms
- [x] Sounds and voices on NT's frames; light effects, thrown weapons, crystal body, lightning
- [x] EX Burst (`ntmod/burst.py`, `runtime/nt_burst.cpp`); more work on it is paused by the user

## Review Focus
1. He is hit out of an HP attack: the white outline and every light must stop with the move, not stay on him (task 1).
2. A warp over 2 m or 20 m: the lightning reaches from where he left to where he lands, not past it (task 2).
3. Two Noctis in one fight, in two outfits: lights, ring and outline each stay on their own fighter (task 4).
4. A replay or an online fight with him gives the same fight on both sides (task 7).
5. A player without the NT mod meets him online: something sensible shows, and no NT data is sent without the user's yes (task 8).

## Tasks
Films: `~/dissidia/ntbuild/noctis/mlt.sh OUT` (lights on a copy of the last build) and `mf.sh NAME MODS SCRIPT SECONDS`; full build `full.sh`, then every `tools/test_nt_*.py` with `NT_FIGHTER_OBJX`.
The user's reference video of NT decides how a move should look. 012's own functions are in the decompile (`~/dissidia/ghidra_out/*.c`) and `docs/battle-engine`.

### Task 1: The last lights of his HP attacks
**Files:** `tools/ntmod/move_lights.py`, `tools/test_nt_move_lights.py`
**Produces:** entries in `STARS`, new functions `column(L, k)` and `swirl(L, k)`, each -> `[Piece]`
- [x] Test: with `NT_FIGHTER_OBJX`, each of his four HP attacks has a bound light on the motion of its HP hit; the package still has at most 128 effects
- [x] HP hit in the attack's colour: a star of 2 m, splinters and a streak where the blade lands (Warp-strike red, Steel Pirouette amber, Plunge purple, Shooting Star white)
- [x] Shooting Star: `column`, eight upright white lines round the target while he is above it; on landing a white starburst 3 m high and grey smoke for 40 ticks
- [x] Steel Pirouette's charge: `swirl`, golden petals that turn round him and draw in
- [x] Film: he is hit out of each of the four attacks; outline and lights are gone within 30 ticks
- [ ] Side by side with the video

- [x] Found on the way: the greatsword could not be charged (the hold test fails on the tick of the press); fixed, test in `test_roster_hooks.cpp`

### Task 2: Lightning as long as the warp
**Files:** `runtime/nt_engine.cpp`, `tools/ntmod/move_lights.py` (`BOLT`)
- [x] In the decompile, find where a started effect keeps its size and turn (start: FUN_08AD32A8, FUN_088AB140) and note it in `docs/effects.md`
- [x] The warp (`k0840`) keeps where he left; when the lightning starts, its z size becomes the way's length / `BOLT` and its turn the way back. The value is part of what a rollback saves
- [x] Film warps from 3, 8 and 18 m: both ends within half a metre. If the effect cannot be reached safely, keep the fixed length and say so in the docs
- [x] Commit

### Task 3: Plunge in the stick's direction (B2), aim limits, lance and hold levels
**Files:** `tools/ntmod/moves.py`, `runtime/nt_engine.cpp`, `tools/test_nt_moves.py`
- [x] Read NT's `0409` / `0010` (730A, frames 12-20) and `0B2D`; test the converted events by value (`0B2D`, how steeply he may aim, is left out: 012's homing aims)
- [x] Plunge warps where the stick points, and as now without the stick; film four directions
- [x] Commit

### Task 4: Second and third outfit
**Files:** `tools/ntmod/fighters.py`, `tools/nt_fighter.py`
- [x] NT's outfits 2 and 3 as `2p` and `3p`, each with ring, outline and renamed motions (`test_nt_armring.py` checks all three)
- [x] Films of both, one of two Noctis against each other, one of the burst in each; commit

### Task 5: What NT does not have
**Files:** `tools/nt_fighter.py`, `tools/ntmod/fighters.py`
- [x] Assist and chase with his own clips
- [x] The computer uses his moves at the ranges in NT's `playerattack` (added characters as the computer: docs/roster.md); AP of every move and ability (012's: 30 CP, 90 AP brave, 130 AP HP, no equip bonus)
- [ ] Arcade's last picture and the talk pictures
- [x] Film: computer against computer for a whole fight, every move seen at least once (over several fights: each computer equips a random selection); commit

### Task 6: Sounds
**Files:** `tools/ntmod/move_sounds.py`, `tools/ntmod/voices.py`, `tools/test_nt_sounds_ref.py`; the reference is the sound track of the user's moveset video (never committed)
- [x] Checked 31 Dec: the moveset video has the game's own sound only in its first 8 s and after 672 s. In between it is one song, repeated after 420.02 s; taken away from itself it leaves none of his 364 NT sounds (the search finds 12 of 12 sounds mixed in on purpose). So the steps below need another video of NT with game sound; until then NT's timelines (0x082F) decide
- [x] List for every move what we play now: tick, NT bank and number, or voice line (from the built package)
- [x] Cut the video's sound per move, lined up on the frame where the move starts; note where music or the foe's voice covers it
- [x] Match by measurement: for each onset in the cut, compare its spectrum with every sound of his two NT banks, `act_cmn01` and `act_hit`; keep the best three with their scores. Check the method first on sounds mixed into the video's music at a known place: it must find them
- [x] Fix what differs: wrong sound, missing sound, wrong tick (more than 2 ticks off), volume against the other sounds of the move; same for which voice line goes with which move. Where the match is unclear, NT's own timeline decides, and the move goes on the list for the user's ears
- [x] Test: the sounds confirmed from the video are in the built package at their ticks
- [x] Found with a recorded match with game sound (31 Dec): hits played unrelated sounds, thrown weapons none, pitch wandered; all three now as in NT. Left as is: his effects are about 4 dB louder against his voice than there, both banks are at the level of 012's own
- [ ] Film each move twice, the video's sound and ours, one after the other, for the user to listen to
- [x] Banks 36000/36100 and 36500/36600 (assist) instead of Bartz's, so both can be in one fight; a fight with both
- [ ] The user listens to one film with sound; commit

### Task 7: Replay, online, rollback
- [x] A replay of a fight with warp and HP attacks plays every action at the same place to the last frame; two copies online (rollback every 7 frames; a 100 ms link) with warp, Armiger, ring and burst agree on every check; a replay without an NT fighter gives the same log with and without his package, and on the program from before
- [x] Each fault found gets a check of its own; commit (none of ours; the breaking glass of an EX Burst is noise on the defender's copy under rollback, 012's fighters too: rollback work)

### Task 8 (last, user 30 Dec): a simplified model in 012's style
- [x] 012's triangle and texture sizes, PSP-safe; used as his far-away stand-in (`.lod`; until then he has none, because the fighter he is made from would show)
- [x] The same body for players without the NT mod (`ntmod/simple.py --out`; nothing sends it yet). Before the transfer is switched on: list what it would send besides the body (motions, sounds and voices are converted NT data too) and have the user decide

## Open for the user (as built now unless they say otherwise)
| | NT's data files | The video | Built |
|---|---|---|---|
| Armiger | 22 % HP | from 1500 HP, stays until KO even when healed | goes away when healed above 22 % |
| Warp use comes back | 27.5 s | 35 s | 27.5 s |

## Constraints
- NT files, converted files and NT text stay on the user's computers: nothing of them in git.
- Retail fighters keep moves, hitboxes and timing; matches without an NT fighter behave online as before.
- Branch `nt-fighters`, pushed at every commit; no pull request, no merge into main.
- Hidden runs only; no install on a device without the user's yes.
