# NT Fighters: Noctis Implementation Plan

**Status: waiting for the user's yes to the list of systems. Nothing here is built yet, except the three ground hits proven on `nt-x-moves`.**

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

## Order (each step ends with a film of a real fight)
- [ ] 1. Body, sword and the other four weapons; idle and run from NT.
- [ ] 2. One projectile: the dagger throw (750, row 15000).
- [ ] 3. All bravery moves with their weapons (A1-A5, A8).
- [ ] 4. Warp-strike with B1, then the other HP moves (B2, A6).
- [ ] 5. EX skill Warp (B3), Armiger and EX Mode (B4).
- [ ] 6. Effects, sounds, voice (A7).
- [ ] 7. Part D, then replay and online checks.
- [ ] 8. Last (user, 30 Dec): a simplified model of him in 012's style (012's triangle and texture sizes, PSP-safe), used as his far-away stand-in (`.lod`; until then he has none, because
  the retail fighter he is made from would show) and as the body sent with the mod transfer to players without the NT mod. Before that is switched on: list what the transfer would
  send besides the body (motions, sounds and voices are converted NT data too) and have the user decide.

## Constraints
- NT files, converted files and NT text stay on the user's computers: nothing of them in git.
- Retail fighters keep moves, hitboxes and timing; matches without an NT fighter behave online as before.
- Branch `nt-fighters`, pushed at every commit; no pull request, no merge into main.
- Hidden runs only; no install on a device without the user's yes.
