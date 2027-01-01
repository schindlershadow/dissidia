# Making the next NT fighter: the guide

What to do, in which order, what 012 takes from the fighter he is `like`, and what went wrong with Noctis. The facts behind each step are in [nt-moves.md](nt-moves.md) (moves, effects, sounds, EX),
[nt-models.md](nt-models.md) (bodies), [ex-burst-design.md](ex-burst-design.md) (bursts) and [roster.md](roster.md) (added characters, all roster.txt tokens).

## The order
1. **Look at the source first.** A recorded match of the NT fighter, and his own game for everything NT lacks (EX Mode, EX Burst, EX attack). Cut it into sheets of two pictures a second with the time on them, then the frames of each move one by one.
   What was made up instead of looked up had to be done again every time: the burst, Royal Arms, the button display, the trails.
2. **Body**: `python3 -m ntmod.survey CODE` drafts a recipe, `ntmod/fighters.py` holds it. Then close-ups of face, hair and hands at a high resolution (nt-models.md), then outfits 2 and 3.
3. **Pick `like`** by rig and by stance, not by story. His rig, common motions, sounds of steps, tables and every file the disc has no version of come from there ("What is the like's").
4. **Commands** in `moves` (NT attack -> 012 command). Keep the ability numbers of `like` for attacks of the same kind (ground / air, bravery / HP): equipment sets and mastery are then right by themselves.
   An attack beyond those is a `copy` with a number of its own. `learn` gives its level.
5. `--moves-only` (1 minute) until every attack runs, then `tools/sweep_strings.py`: does every hit of a string connect, near, far, in the air, against a wall?
6. **Side by side films** with NT, one file a move. Clip, way, weapon in hand, speed, where he ends.
7. **Sounds and voices**: every line with all its recordings (`says=`), both languages, jump / dodge / hurt / EX lines one by one (the like's slot numbers do not say what NT's line is).
8. **Effects** for every attack (`LOOKS` in `move_lights.py`); the build names what it does not know. Trails, arrival and going of weapons, hits on the foe, wind, dust.
9. **EX Mode**: what is different in it, its look, its attack (`own`). NT has none of it.
10. **EX Burst** last: it needs the finished body, weapons, effects and lines, and it is the longest piece of work.
11. **Equipment** (`gear`), the name box of HP attacks (`box`), menu pictures, victory scene with its weapons, simple model.
12. **The table below**, line by line, then online, replay, assist, computer.

## What is the like's, and whether that is right
| data | where it comes from | verdict |
|---|---|---|
| HP, bravery, attack by level (`chrp`), CP (`grwp`) | copy / the like's row | fine: 012 balances by these; a number of its own only if the user asks |
| level, experience, sets, equipment until the game first saves him | follows the like's record (`derive_saverec`) | fine, and wanted: a new fighter is as far as the one he is like. From the first change on he has a record of his own |
| attacks by level (`chrl`) | the like's row, `learn` moves and adds | **must be looked at**: three entries of one level are a fault (the game's computer side takes one entry a level; three ids fit in one). With `learns=level` he learns them as he levels; without it he knows all from the start |
| supports by level, shared abilities | the like's row | fine: the same for all 31 fighters |
| follow-ups by mastery (`amas`) | the like's row; `after: None` in `moves` takes one out | look at it: Bartz's 06 -> 07 had to go |
| AP and CP of an attack (`ablt`) | the copied record | fine when the kind is the same |
| start kit (`eqpm`, found by a table of 35 charIds) | none for an added number | fine: his kit is what his `chrl` row does not list |
| what he can wear (`item`) | a bit for each of 32 charIds: number 35 would be Firion | `gear=` |
| battle statistics in the save | 35 places by charId: number 35 and up would write behind them | handled for every added fighter: booked on number 0 (`stats_add_hook`) |
| play style of the ghost, computer's tables (`seco`), growth, assist row | 31 / 32 rows by charId | handled: the like's rows |
| computer's choice of move (`brat`) | the like's weights by command | `weights` for every command that is of another kind than the like's |
| chase attacks, dodges, guard, run, jumps, hurt | the like's motions or events | clips of his own in `chase`; dodges keep 012's ways and safe ticks, only the look changes |
| sound and voice banks | copies with his own numbers (`own_banks`) | needed, or he and the like cannot be in one fight |
| names of files inside his models and pictures (`p_fiv100..`) | the like's | harmless: labels, nothing looks them up (motions and effects are found by other names) |
| text of the EX Burst, EX Mode, name box, wall at the burst's start | the like's until replaced | all four must be his own; a wall of the like's is the first thing a player sees |
| face patterns (eyes, mouth) | the like's rig | `faces`, `patterns`: see what each number is used for before giving it another picture |
| story and talk pictures, arcade's last picture | made by `portraits` | his own |

`python3 -I` over his package for the like's code (`fiv100`, `fiv200`) finds what is left; a hit outside a model's or picture's own label needs a reason.

## Limits
- 127 of 128 bones used with the ring of arms; 128 effects a pack; one block of effects of 8,120,192 bytes for everything of the fighter; 32 numbers of trails in record 9999; 62 numbers for games.
- 012 tests hits every 2 ticks, never for fewer than 4. Effects step 30 times a second, bodies are drawn in between.
- A motion name may be in a model once. A timeline that is not in `timelines/index.json` is left out without a word.

## How to check a build
- Every film from the real game at full speed, with the log beside it: `FXPOOL .. FAILED` (effects gone), `LOOKUP_MISS`, `unknown button` (a script that did something else than it says).
- Buttons of a test script are `R`, `R+SQUARE`, `L+R`. EX Mode: `gauge` 10000, then `R+SQUARE`. What is only there in EX Mode cannot be judged in a film without it.
- Look at a film in three ways: whole, at full size in the moments of contact, and as the path of one bone in numbers (a hand that does not move for a second is a fighter who floats).
- A quick build that gives only outfit 1 its motions cannot show outfits 2 and 3.
- Test him against someone who dodges, in the air, at a wall, at 1, 3, 5 and 7 m. Near and standing always works.
- For every fault a player finds: a check that fails on the old package and passes on the new one.

## The EX Mode attack
NT has none, so it is designed: take it from his own game. What was wrong with Noctis' first ones: a warp onto the foe with a hit at once (nobody could avoid it), him standing still, all arms at the same time. Strong means hard to land:
a call one can see, half a second between his arrival and the first hit, hits that stay in one place, a long time open afterwards. What the weapons do has to be what the hits do: weapons that follow a foe who got away look like a miss that is a fault.

## What players noticed first with Noctis
The order of their complaints is a good list for the next one: face, one voice line repeated, hits that do not connect, weapons that appear without sparkle or trail, teleports with nothing to see, a T pose after a clip, a move that
misses in range, an attack that cannot be avoided, standing still inside a long scene, things that are still visibly the like's (burst, menu, equipment), no cloth movement.
