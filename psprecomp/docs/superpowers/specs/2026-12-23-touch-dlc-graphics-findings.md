# Touch layout, DLC skins, graphics, animation, surface relief: findings

**Request and decisions, 23 Dec 2026.** The table says what became of each.

| Feature | Decision | Plan |
|---|---|---|
| Touch move buttons, floating stick | Built | [touch-move-buttons](../plans/2026-12-23-touch-move-buttons.md) |
| DLC mods as added skins, shared for the match | In work: looks only, no approval list, 8 on per fighter, switched on and off by the player | [dlc-skins](../plans/2026-12-23-dlc-skins.md) |
| Surface relief instead of tessellation | Built as the Raised Surfaces setting | [surface-relief-trial](../plans/2026-12-23-surface-relief-trial.md) |
| Animation | Softer move starts tried and dropped: no visible difference; no added physics | [move-blend-trial](../plans/2026-12-23-move-blend-trial.md) |
| Graphics | Ideas (below), on hold | none yet |

## Touch
- Five default buttons round the face buttons: Dodge, Dash, Brave assist, HP assist, EX. Each is shown only while it can be used, and all are hidden outside a fight.
  Dodge and Dash fade out only when blocked for more than a quarter of a second. A button never goes away under a finger.
- In EX Mode the EX button becomes the EX move, for fighters that have one.
- The left stick floats by default. An edited layout keeps its stick mode and gets the new buttons. The folding layout gets the same buttons in its bottom row.
- The editor can move, resize, fade and hide them. The game's own checks for each move: `ex-assist.md` 4.3.

## DLC mods
- The three example packs are collections: 172, 236 and 236 fighter costumes. Two of them fill nearly every free costume number, and they share most numbers, so they
  replace each other today. The game has 9 DLC costume numbers per fighter and 255 rows.
- Decision for the plan: every skin of every pack is installed, and up to 8 per fighter are switched on in Settings > Mods. More at once would need a new costume menu.
- **They do more than change looks**: about 40 % of 216 sampled skins move the fighter differently from retail, because the motions are inside the model. The plan puts
  the retail travel back at install and checks it again on receipt. Whether bones used for hits also differ is measured in Task 1.
- A skin is about 2.1 MB, 1.1 MB packed. Without an approval list a stranger's file reaches the game's own model loader, so it is checked strictly first.
- **Some skins are broken.** Users report freezes with pack 3 (Yuna 5, Cloud of Darkness 5, Cloud 5 and others), and the packs' page says some need PPSSPP's Fast Memory
  switched off, which points to bad memory reads. The plan tests for this.
- **Credits.** The packs come from [Devari's collection](https://www.youtube.com/watch?v=9gqSorVuxHU) (June 2021): three packs of "170+", "240" and "similar to pack 2" skins,
  which fits the 172, 236 and 236 counted here. Devari collected and adjusted them and names no modders or licence. Packs 2 and 3 build on a
  [Reddit compilation](https://www.reddit.com/r/dissidia/comments/hm237u/dissidia_duodecim_mods_compilation/) that could not be read from here; it may name the modders.
- 119 to 191 files in each pack are Square Enix's own DLC, and many skins are other companies' characters, so a yes from Devari would not cover shipping them. Players
  should import the packs themselves; a link and a credit to the collection is the thing to ask for.

## Animation
- Bodies are already drawn at the full frame rate, and the game blends between many motions. Attacks appear to start with no blend (`FUN_08B382B8` passes 0): the trial
  softens that on screen only.
- Cloth and hair physics: not worth doing. Vaan has no hair or cloth bones, and Feral Chaos's tail, wings and cloth are already animated by hand.

## Surface relief
- Stage models have no height data and no tessellation stage exists here, so more triangles would stay flat. The trial takes height from the texture's brightness and
  shades the surface. The risk is that painted shadows look like dents.

## Graphics
**Effects lighting the scene: already there.** With Ray-Traced Shadows on, up to 8 bright effects light the stage and the fighters. The idea was the same thing; the only
difference would be machines without ray tracing. The HD bodies' key light is the same on every stage and could follow each stage's light.

Ideas not in the code today, in the order I would try them. Cost and look are not measured.
1. **Soft effects**: smoke, auras and magic fade where they meet the floor or a body, where today they end in a hard line. Works without ray tracing.
2. **Light for machines without ray tracing**: the effect lights above, in the ordinary renderer (Steam Deck and phones).
3. **Stage-matched light on HD bodies**: warm, cold or dark to fit the stage.
4. **Light shafts** on stages with a visible sun, moon or crystal.
5. **Background blur in EX Bursts and victory poses only**, never during play.
6. **Smooth gradients**: removes colour bands in skies and dark fades. Small and cheap.
7. **Heat shimmer** around fire and big explosions.
8. **Motion blur on fast attacks**: possible, but it hides moves; off by default if ever done.
