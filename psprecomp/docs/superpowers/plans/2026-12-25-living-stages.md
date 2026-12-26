# Living stages: plan

**Goal:** six picture-only additions after Raised Surfaces and Grass (`docs/GRAPHICS.md`). The trials are done and approved (see "Real versions"); costs are unknown until measured.

## Rules for all six

- Picture only: nothing is written to game memory, no collision, no hitbox. A fight with it on in one copy only must stay in sync (`rollback` netsync run, 0 mismatched frames).
- Rollback replays frames: effects are started from the picture's own state, never from a replayed game frame, so one hit gives one effect.
- Off / Low / Medium / High where the cost differs; the default comes from a measurement on the phone, the Deck and a desktop card.
- It must also look right with Ambient Occlusion, ray tracing, the free camera and OpenGL.
- No game assets in the repository. Game addresses and stage rules stay in `games/dissidia/runtime`, drawing in `runtime/src`.
- **Proof of concept first (user, 25 Dec).** Each one is first a rough trial on one stage, on the branch `features-poc`, never merged. The user sees
  pictures or a short clip with a first cost. Only what the user approves is built for real on `features-plan`, with tests, settings, all stages and the
  checks above. All six trials are made; none waits for the answer to another.

## Order (of the trials)

- [x] **0. Grass default on phones:** Low stays (numbers: `docs/GRAPHICS.md` "Grass").
- [ ] **1. Grass that reacts.** Blades bend away from fighters, flatten under dashes, landings and heavy hits, and stand up again in about a second.
  The blade shader takes a short list of pushes (place, radius, strength) made from the fighters' positions on screen. Check: blades outside every radius are where they were, to the pixel.
- [ ] **2. Real trees and vines.** Crystal Tower first: leaf cards on the tree and hedge textures, moved by the grass wind. First step: list every stage texture that shows leaves. Check: the silhouette keeps its size, no leaf in front of the fight camera.
- [ ] **3. Marks from the fight.** Cracks and dust where a fighter is slammed into a wall or floor, gone after a few seconds, a fixed number at most.
  First step: find a signal for a wall or floor hit that is safe to read. Check: a rolled-back hit leaves no mark.
- [ ] **4. Living water.** Rings and small splashes where fighters run or land. First step: list the stages with water and how the game draws it (Order's Sanctuary first). It feeds the ripples the reflections already use.
- [ ] **5. Things in the air.** Embers, dust, petals or low fog, one fitting choice per stage. Check: the fight stays readable; the number of specks has a limit.
- [ ] **6. Crystals to see into.** Depth and bent light inside, for Crystal World and Lunar Subterrane's walls. The crystals stay sharp. Check: a fighter behind a crystal is as visible as before.

Marks (3) come before water because every stage gets them. Rounder fighters were left out by the user.

## Real versions (user, 25 Dec: all six approved)

Branches `features-real-a` (R1, R2, R6) and `features-real-b` (R3, R4, R5) from `features-plan`, merged after review. Trial code is a sketch: rewritten,
not merged. Every effect has its own row under Effects > Advanced (Off / Low / Medium / High): Grass (R1), Trees, Hit Marks,
Water, Air, Crystals. They follow the Quality preset (user: "disable in advanced settings and automatic quality picking", "quality presets in general", "consider cpu and memory").

- [x] **R1. Grass** as strong as in the clip, **and it visibly sways in the wind** (user). Today's sway is there but too small to see. Gusts travel
  over the meadow as slow waves, calm between them, blades out of step with each other. A pushed blade still sways less than a free one.
- [x] **R2. Trees**, **without the jitter** the user saw. Find its cause first. Thin twigs stay, no edge-on spikes, no floating sprigs, crown and
  colour close to the original, fade in front of the camera, fewer on Low.
  **Trees sway in the same wind as the grass** (user): one gust function, clock and direction, evaluated at the world position; branches stiffer, trunk still.
- [x] **R3. Marks**: the game's own cracks stay longer, plus dust. Our own crack drawing goes. Check: a rolled-back hit leaves nothing.
- [x] **R4. Water**: wakes, rings and splashes on every stage whose water fighters can reach: only Order's Sanctuary.
- [x] **R5. Air**: the effect fits the stage (table). Specks keep away from the camera and never hide a fighter. Limited number.
- [x] **R6. Crystals**: pink fully, blue subtle, amber untouched, Lunar Subterrane's walls subtle.

| Stage (index) | In the air | Taken from |
|---|---|---|
| Old Chaos Shrine (1) | grey dust off the ruins, a few violet wisps | ruin under a violet rift sky |
| Pandaemonium (2) | slow red sparks, small crystal glints | the castle risen from Hell, crystalline inside |
| World of Darkness (3) | dark violet threads that rise and fade | paths of dark energy in a black void |
| Lunar Subterrane (4) | pale moon dust that rises and sinks very slowly | the Moon, low gravity |
| The Rift (5) | grass seeds and a few leaves on the wind | open lawn under a blue sky |
| Kefka's Tower (6) | thin soot, short sparks, green motes at the glass tubes | scrap, running machines, broken esper capsules |
| Planet's Core (7) | green-white motes and short strands that rise | the Lifestream |
| Ultimecia's Castle (8) | dust that hangs still, drifts on, stops again | gears turn while the clock stands still: time compression |
| Crystal World (9) | warm glints of tiny shards | the crystal at the origin |
| Dream's End (10) | pyreflies: soft lights with a short tail, in slow curves | pyreflies |
| Order's Sanctuary (11) | fine spray and pale motes that rise from the water | Cosmos and her shallow water |
| Sky Fortress Bahamut (13) | thin cloud wisps and sparks, fast, one direction | a fortress in flight during an air battle |
| Orphan's Cradle (14) | small crystal-like particles, magenta and white | the particles that float near its boss, data made solid |
| Pandaemonium - Top Floor (15) | cold glitter that sinks | ice-blue crystal under the stars |
| Crystal Tower (16) | petals and leaves with real shapes | meadow and trees |
| Phantom Train (17) | a few pale wisps that pass through the carriage | the train that carries souls |
| M.S. Prima Vista (18) | paper confetti, light | the theatre ship's play |
| Edge of Madness (31) | embers (as in the trial) | Chaos and fire |

The pictures of the stages as they are decide the colours. The game already draws lights of its own on some stages: ours must add to them, not double them.

## Leads

- [x] RP6, Order's Sanctuary on Low was 1 ms cheaper with air on: one more pass changed the driver's guess between tiles and direct drawing. Direct is now asked for (`docs/VULKAN_PORT.md`).
- [x] Processor time of the stage effects in the render list (3v3 on the Deck is limited by it, `docs/GRAPHICS.md` "Quality presets"): the shapes' triangle numbers now stay on the card (PC: about 6.9 -> 5.8 ms, 5.4 with all effects off).
- [x] Repeat the 3v3 table on the Deck with that change: Medium 68 -> 76 fps on average, Low the same (84). Low stays the Deck's default (Phantom Train 55 on Medium).
- [x] Phantom Train slow on the Deck: the processor kept a low clock because the render thread slept between jobs. It stays awake in slow fights now. Stage pieces outside the picture are skipped (without ray tracing).
- [x] Medium with ray tracing on Low is the Deck's default (the user's rule: 1v1 must run well, 3v3 is the worst case): 82 fps on average in 1v1, Phantom Train 61 to 68.
- [x] Phantom Train's 4,000 small pieces: they already went to the card in about 800 batches, so joining them would not have helped. What cost was the work per piece: blending every piece's matrices for the frames between, although 4 of 5 stand still and share one camera. Now a run of such pieces is worked out once. Deck, 3v3 on Medium: 66 -> 76 fps, with ray tracing 46 -> 52; on top of #262, which blends more cheaply itself: 68 -> 73 and 51 -> 53. Which pieces are drawn is still the game's choice, so smashed seats are as before.
- [x] Height maps of raised surfaces stayed in graphics memory until the game ended (up to about 460 MB after every stage). Now at most 64 of earlier stages stay (about 90 MB); a dropped one is made again when its texture is drawn. Checked by dropping all of them every 600 frames in a 3v3: surfaces raised again, same speed.
- [ ] About 20 of the test scripts in `games/dissidia/tests` and `runtime/tests` no longer link or start (missing stand-ins such as `dissidia_ovl_menu_lookup`, `psp_wmap`, `psp_texpack_read_replacement_now`): the pose, move and hook tests, `run_savedata_theme_test.sh`, `run_package_mods_test.sh`, `run_savedata_dialog.sh`. Not one fails a check. One shared file of stand-ins would bring them back.
- [ ] NT mods and the stage effects are on two branches. Merging `nt-installer-all` here meets 34 conflicts (solved once on the local branch `features-rp6`; git keeps the solutions, `rerere`).
