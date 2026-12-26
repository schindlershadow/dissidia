# NT Models: Finish the Cast Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (native; no subagents on this project unless the user asks). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** every NT fighter model (21 in RECIPES) looks like the NT reference shots on both GL and Vulkan, with lit weapons held in the hand, plus one before/after upper-body sheet of the whole cast.

**Architecture:** the NT models are built by `games/dissidia/tools/ntmod` (`build.py`, `cast.py`, `weapons.py`) and lit at run time by `fx_shaders/lit/character.frag` through the FX shader system (`runtime/src/psp_fx_*.cpp`). Shots come from the desktop rig `~/nt-data/allnt.sh` (VKRT=1 for Vulkan + RT) and debug variants in `~/nt-data/vkdbg*.sh`.

**Tech Stack:** Python 3 (numpy, PIL), C++ runtime (GL / vkgl), GLSL.

**Spec:** this conversation's requests (no separate spec): "I want all fighters models", "fix lightning and cloud", "squall's weapon doesnt look good. maybe the weapons need the same kind of work", "strange blur on the edge of hair", "fix weapons like we did for lightning ... the fighters arent holding it", "deliver one screenshot with all fighters upper body shots before and after".

## Global Constraints

- Worktree `~/code/dissidia-ntinstall/psprecomp`, branch `nt-installer`; commit and push each commit, no PRs.
- NT assets are personal use only: never commit them (no PNG, model or shot from NT in git).
- No decimated or simplified HD models.
- Desktop (192.168.2.131): claim in `~/dissidia/tt/headless/claims.md` (local) first, FREE after; one game at a time; `nice -n 19`, `SDL_AUDIODRIVER=dummy`; kill only own PIDs (`reap`), no `pkill -f`.
- Desktop tools run from `~/dissidia/ntl_src/psprecomp` (not git): scp changed files; rebuild only the `psprecomp_runtime` target in `~/dissidia/work_ntl/build` (GL) and `~/dissidia/build_ntlvk` (Vulkan).
- Vulkan needs SDL's Wayland driver (`VKRT=1` in allnt.sh); Vulkan without RT does not shoot (X auth), so Vulkan runs keep `PSPRECOMP_VK_RT=1`.
- Gotify on any job over a minute (priority 1-3 done, 7-9 failed).
- Kuja and Emperor stay out (model memory); eht110 is not Laguna.

## Review Focus

- A fighter seen on Vulkan and on GL: same skin and hair colour (within the stage's own tint). Checked in Task 1 by shooting one fighter on both.
- The stage's coloured diffuse lights on a lit body: none (ambient only, as on retail). Task 1, vertex-colour debug shot.
- A weapon whose NT package has no normal map: still lit (no material map, flat), no crash. Task 2, a fighter with such a weapon in the full rebuild (log line "weapons lit live").
- Lighting off in a recipe: no weapon draws are written (weapon_fx returns when there is no manifest). Task 2, a build with `lighting` removed.
- A weapon texture shared with the body: not given a second draw (weapon_hd skips body textures). Task 2, check the manifest for duplicate hashes.

---

### Task 1: DONE (eee17df6): Vulkan cold skin and cyan hair fringe

Not the models: the 3D lock-on ring at the fighter's feet (untextured, vertex type 0x98) was taken for an effect light (docs/VULKAN_PORT.md "Effect lights") and lit the fighter cyan until the 10 s steady rule caught it; every early-battle shot was affected, retail too. The game module now lists the ring's draws (`ge_draw_set_fx_light_skip_draws`). Verified: Lightning on Vulkan with effect lights on has pink hair, warm skin, no fringe.

### Task 2: DONE (c30ff59c, Squall verified): Weapons get the body's treatment (occlusion bake, normals, material map, lit draw)

In the working tree: `ntmod/build.py` `weapon_pictures(nt, path, recipe) -> (g1m.Model, rgba, mat|None)` (bake_maps on the weapon picture; material map at half size when `lighting`), used by `build_weapons` and `weapon_hd` (now returns `{tid: mat}`); `weapon_fx(inst, name, recipe, mats)` writes draws `lit/<folder>/w<k>` and `<tid>_mat.png` into the package's fx_shaders; `charmod_light.light_model` adds normals to `wep*` parts; `fx_draws(..., tag='')`.

**Files:**
- Modify: `games/dissidia/tools/ntmod/build.py`, `games/dissidia/tools/charmod_light.py`
- Modify: `games/dissidia/docs/character-lighting.md` ("Weapons" paragraph; drop weapons from "Not done yet")

- [ ] **Step 1:** In the Task 1 run's build log (`~/dissidia/rtl_out/all_squall/build.log`): "weapons lit live: N textures" with N ≥ 1, and the installed `mods/fx_shaders/manifest.json` has a `lit/squall-nt/w0` draw whose hash is a weapon texture, not in the body draws.
- [ ] **Step 2:** Squall's gunblade in the upper/face shots reads as dark glossy metal (compare NT shot of Squall), not pale flat grey.
- [ ] **Step 3:** Lighting-off check: build squall with `lighting` popped from the recipe (one-off python) and confirm no `/w` draws are written.
- [ ] **Step 4:** Commit Tasks 1+2: "Lit weapons; GE lights skip the normals added for the lit shader (Vulkan teal bodies)", push.

### Task 3: Weapons sit in the hand like retail ("they aren't holding it")

The fit (`weapons.Slots.fit`: PCA + chamfer to the retail weapon, then `match_length`) matches shape, not the grip. Lightning was fixed with an explicit fold (`'gun'` params). Make the grip match for every fighter.

**Files:**
- Modify: `games/dissidia/tools/ntmod/weapons.py` (`Slots.fit`, new grip alignment), `ntmod/cast.py` / `build.py` recipes (per-weapon overrides only where the automatic grip is wrong)

**Interfaces:**
- Produces: `Slots.grip_align(s: str, log=print) -> float` (moves slot s so the NT weapon's grip point lands on the retail weapon's grip point in the hand bone's space; returns the shift in model units); recipe key `weapons['grip'] = {slot: [dx, dy, dz]}` for a manual nudge after it.

- [ ] **Step 1:** Measure: for every fighter, the distance in hand-bone space between the retail weapon's grip (its vertices nearest the hand bone origin: mean of the 5% closest) and the fitted NT weapon's grip. Print a table; flag > 2% of weapon length.
- [ ] **Step 2:** Implement `grip_align` (translate only, along the fitted axis and across it) and call it after `match_length` for `fit`/`best`/`double` steps; keep Lightning's gun fold as is.
- [ ] **Step 3:** Re-run Step 1's table: every weapon under the threshold. Shoot `body` views for flagged fighters and check the hand closes on the handle.
- [ ] **Step 4:** Commit "Weapons: grip aligned to the retail weapon's", push.

### Task 4: Rebuild and review the whole cast

- [ ] **Step 1:** Claim desktop; `VKRT=1 allnt.sh` for all 21 (18 CAST + lightning cloud squall), background, Gotify on finish; FREE claim.
- [ ] **Step 2:** For each sheet in `~/nt-data/allshots/`, compare with its NT shot in `~/Documents/dissidia NT model screenshots/` (right half; Lightning is file 75 sorted, Cloud 41, Kain 22/23): skin/hair colour, metal, weapon, hair edges. List per-fighter fixes (known: Kefka's white makeup, Zidane's brown lattice, Lightning's hair pink: tint G≈B).
- [ ] **Step 3:** Fix each in its recipe (cast.py / build.py), rebuild only those, re-check; commit per fix batch, push.
- [ ] **Step 4:** Spot-check two fighters on GL to confirm GL still matches.

### Task 5: Deliverable: before/after sheet

- [ ] **Step 1:** For all 21 fighters, take the `upper` view: retail (`rtl_out/all_<n>/ret/upper.png`) and NT (`nt/upper.png`) from the final Task 4 run.
- [ ] **Step 2:** Compose one image (pairs side by side, name under each, ~7 columns), save to the scratchpad and send it to the user (SendUserFile, render).
