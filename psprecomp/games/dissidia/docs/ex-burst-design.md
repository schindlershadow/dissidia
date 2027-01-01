# What an EX Burst should be

For anyone who makes a burst for an added fighter. The rules come from 12 of 012's own bursts filmed under the same conditions next to Noctis' first one, and from the user's notes on his.
How one is built (scripts, lights, limits): [nt-moves.md](nt-moves.md) "EX Burst".

**A burst is about the fighter, not about his weapons or lights.**

## Measures of 012's bursts

| | 012 | Noctis now |
|---|---|---|
| Whole, until back in the arena | 8 to 13 s | 16 s |
| After the last press | 4 to 8 s | 7 s |
| After the last blow | 1 to 2 s | 1.5 s |
| Victory pose back in the arena (script 8600) | 40 frames | 40 frames |
| Hit power, all hits together | 50 to 105 | 105 |
| Voice | a line or a shout in nearly every part | the same |

## What has to be in it

1. **A transition of his own.** Every fighter breaks the black wall in another way. He stands left, the foe right. The wall's edges never show.
2. **The presses at once.** The first prompt comes as the help text goes, no wait between. How the presses look and work comes from his own game (Noctis: the weapon wheel of FFXV). What shows them goes away soon after the last one and the verdict ("Perfect!").
3. **His face.** At least one near picture with the face whole, clear of the damage numbers and the HUD, and his mouth moves with the line.
4. **A moment where he powers up** before the finisher.
5. **A change of colour or place** for the finisher (`dim_stage`, a sky), so that his lights stand out.
6. **Few and heavy hits.** Many hits of the least damage look weak.
7. **One build-up, one climax.** Nothing circles and strikes twice.
8. **He is in his own last blow:** large in front, the light and the foe behind him. The foe is thrown off by that blow, at that moment, in an explosion.
9. **Then it ends.** Cut to the arena while the light is still there: no second flash, no pose on an empty background.

## What spoils it

- He stands or floats there with nothing to do (a few frames of a clip stretched over a second count as nothing), or appears only to play an animation. Out of use he is out of the picture.
- The foe just sits there, or flies off with no blow.
- A weapon stops at the foe, or goes out there: it goes **through** him and on, and so does a cut. The picture cuts after the swing has run out, not when the blade reaches him.
- Weapons fly in straight lines; lights are shown where the weapons themselves should be.
- A blade and the light on it do not lie on one line. Look at every picture of a fast swing, not at one in ten.
- Weapons that only circle the foe: they look as if they missed. They aim, wait, and go through it.
- He comes out of a warp right at the foe: there is no way left for the blow. He starts well away, with the foe in the same picture.
- A charge that is only a flash, or so bright that he cannot be seen in it. Keep him a dark shape before the light, and keep the white for the last frames.
- A sound for each of thirteen weapons. The same few started again and again sound like a stuck loop: one for the start, one for the way, one for the hit (`test_nt_burst.py` checks it).
- HUD of another mechanic stays on (his warp dots).
- Cloth that jumps at a cut.

## Work from the source

Do not invent a pose or a scene. Take the scene from his own game picture by picture (place of the camera, where his arms are, what glows, what comes when), then look for the NT clip with that pose: `Stage.nt` has all of them, and a search over the bones ("right hand over the head, blade upright") finds it faster than names do.

Noctis' finisher after FFXV's Legacy of the Lucii:

| FFXV | Here |
|---|---|
| He faces the camera white with light, crystal flies off him, his arms low and a little open. The camera draws back from his face | `power`: 460A from frame 32 on: he comes down, lands and stands up, then 950A takes the light to his chest |
| The thirteen arms lie level in the air round him, a star of light at his right hand by the hip | the same |
| From behind him: they go at the foe in streaks; he only stands there | `dive`; here his arm sweeps out and sends them (950A): a still pose of 1 s looked like no animation at all |
| The arms hang round the foe, all points at it; he winds up, throws out his arm, and they go in from all sides and through it | `light`: 892A, frames 4 to 29 (893A is the same in the air), five goes |
| He turns to light and shoots to the foe | the end of `light` (after a missed press the end of `dive`), the first 6 frames of `raise` |
| High over the foe, knees drawn up, the sword straight up in one hand, rings of light run up it, seen from above, he in the left third | `raise`: 751A, frames 1.7 to 2.2; the charge takes 1.3 s: the arms go into the sword, it beats four times, then it grows all at once |
| The picture cuts, he comes down from afar with a long band of light | `fall`: 720C, frames 14 to 20 |

## How to check

Film a perfect run, one with a press missed, one that ends in a KO, and every outfit. For the outfits use a full build: `burst.write(fast=True)` gives only outfit 1 its motions, the others show an empty picture.
