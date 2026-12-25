# Living stages: plan

**Goal:** six picture-only additions after Raised Surfaces and Grass (`docs/GRAPHICS.md`). Nothing here is built yet; costs are unknown until measured.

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

- [ ] **0. Grass default on phones** (running): cost of each level on the Retroid Pocket 6, then set the default.
- [ ] **1. Grass that reacts.** Blades bend away from fighters, flatten under dashes, landings and heavy hits, and stand up again in about a second.
  The blade shader takes a short list of pushes (place, radius, strength) made from the fighters' positions on screen. Check: blades outside every radius are where they were, to the pixel.
- [ ] **2. Real trees and vines.** Crystal Tower first: leaf cards on the tree and hedge textures, moved by the grass wind. First step: list every stage texture that shows leaves. Check: the silhouette keeps its size, no leaf in front of the fight camera.
- [ ] **3. Marks from the fight.** Cracks and dust where a fighter is slammed into a wall or floor, gone after a few seconds, a fixed number at most.
  First step: find a signal for a wall or floor hit that is safe to read. Check: a rolled-back hit leaves no mark.
- [ ] **4. Living water.** Rings and small splashes where fighters run or land. First step: list the stages with water and how the game draws it (Order's Sanctuary first). It feeds the ripples the reflections already use.
- [ ] **5. Things in the air.** Embers, dust, petals or low fog, one fitting choice per stage. Check: the fight stays readable; the number of specks has a limit.
- [ ] **6. Crystals to see into.** Depth and bent light inside, for Crystal World and Lunar Subterrane's walls. The crystals stay sharp. Check: a fighter behind a crystal is as visible as before.

Marks (3) come before water because every stage gets them. Rounder fighters were left out by the user.
