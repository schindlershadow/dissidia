# Ray-Traced Stage Lights Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The light sources found for HDR light the stage and the fighters with ray-traced shadows, and the stages whose hand-placed lights look wrong are retuned.

**Architecture:** Data first: everything is tried in a test `stage_lights.txt`, which the running game re-reads within a second, so before and after come from one run and one camera. Pieces that can break stay `glow` lines. Fixed lamps, floors and lasers become placed `light` lines at the measured positions. Approved values move into the built-in tables. Renderer code changes only if a measurement shows it is needed, and only after approval.

**Tech Stack:** C++17 runtime (Vulkan ray query), Python test tools (`battle_test.py`), Pillow.

**Spec:** the user's request of 23 Dec 2026, its last line included ("there are hand-placed light already but a lot of stages dont look good"), and `games/dissidia/docs/stage-light-sources.md` on branch `hdr-fixes` (read it in `~/code/dissidia-hdrfix`; not on main).

Paths are relative to `~/code/dissidia-rtlights/psprecomp` (branch `rt-stage-lights`, from `rollback-solid` 93f5cc77, at the user's request).

## What the code says (read, not yet measured)

| Fact | Consequence |
|---|---|
| This host's GTX 1660 has no ray query | Pictures and frame rates come from the desktop (.131, RX 7900 GRE) and the Windows laptop (.34, ray tracing per the user, GPU not checked yet), each with a claim |
| 8 of the 18 known stages have placed lights (48). 32 of the 48 use the same warm white (1.00 0.90 0.80), and all but 7 use intensity 1.5 | Likely one reason stages look wrong: the colour does not come from the stage. To be checked in Task 2 |
| 10 stages have none: 0, 3, 4, 5, 12, 16, 17, 19, 20, 21 | The list only offers sources for 3, 4, 16, 17 and 21. The other five need a placed light or stay as they are |
| `glow_draw` runs only for pieces drawn this frame, and the game culls pieces off screen | A crystal behind the camera may stop lighting. This would affect today's crystals too |
| It takes the first 12 parts in draw order | Bahamut's 16 lamps do not fit, and the choice ignores distance |
| Blended pieces can be missed twice: no depth write, or a mostly transparent texture (average alpha < 200), which `rt_capture` drops | Both reasons must be logged |
| A `light` line has no shadow clearance. `glow` uses the part's own size | A placed light inside a solid mesh is blocked by it: put it in front of the surface |
| At most 8 effect lights a frame, 24 lights in all | Placed + glowing must stay at 16 or fewer |

## Proposed approach per stage

| Stage | Proposal |
|---|---|
| 9 Crystal World | `glow` for 1bca4469 and 72707798. Keep the 61edd277 line in the file: `glow` lines replace the stage's built-in ones |
| 16 Bahamut | Lamps (7469c119): `light` lines, for those that reach the arena. Red floor panels: 3 to 5 `light` lines just above the surface |
| 21 Top Floor | `glow` for c86e487f and 35b8281c. If they never break and exceed 12 parts, `light` lines for the largest groups |
| 10 Dream's End | Replace the low light (radius 400) by 3 to 5 lava-coloured ones along the lava. No `glow` on top |
| 3 World of Darkness | 2 to 4 pink `light` lines along the lasers |
| 17 Orphan's Cradle | Only if Task 2 shows the streaks are steady; flashes are left out |
| 1, 18 | Placed lights stay the only source. Retune colour, reach and brightness only |
| 6, 7, 8, 15 | Retune if the user marks them in Task 2 |
| 4 Earth, 21 galaxies | No point light |
| 0, 5, 12, 19, 20 | Nothing unless the user marks them in Task 2 |

Placed lines are the smallest fix for large surfaces: no renderer code, no per-frame mesh work, and no loss when the piece is off screen.

## Global Constraints

- Never edit or build in `~/code/dissidia-hdrfix`. No push, no PR.
- Only what the user approves goes into the built-in tables.
- At most 24 lights in all, at most 12 from glowing pieces, placed + glowing at most 16.
- With ray tracing off, nothing may change.
- Desktop: check and append to `~/dissidia/tt/headless/claims.md`; own folder `~/dissidia/work_rtlights` only; `PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1 SDL_AUDIODRIVER=dummy nice -n 19` and `XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0 SDL_VIDEODRIVER=wayland`. A picture counts only if its log names that machine's GPU with `[ray query]`.
- Laptop: same claims file, own folder `rtlights` only, rumble and sound off, never the user's test build. Before and after of one stage always come from the same machine.
- No long sleeps: background runs and Monitor. Gotify only for a milestone or when the user is needed.

## Review Focus

- The camera turns away from a glowing piece: its light must stay (Task 3).
- A fight near more glowing parts than fit: lights must not switch visibly (Task 3).
- Eight attack lights on a fully lit stage: none may be dropped (Task 5).
- A player's own `stage_lights.txt`: it still replaces the built-in lights of that stage (Task 6).
- Leaving a stage and loading another: no light from the old one remains (Task 5).

---

### Task 1: Build, piece log and before / after tool

**Files:**
- Modify: `runtime/src/psp_ge_draw.cpp` (`glow_draw`, `fx_track`)
- Create: `games/dissidia/tools/stage_lights_ab.py`

**Interfaces:**
- Produces: log lines `[GLOW] stage <id> <hash>/<vt> part <n> at <x> <y> <z> size <ext> tris <n>` (once per part), `[GLOW] stage <id> <hash>/<vt> skipped: <no-depth-write|transparent-texture>` (once per piece) and `[GLOW] lights <n>` (when the number changes), all only with `PSPRECOMP_GLOW_LOG=1`.
- Produces: `stage_lights_ab.py --work W --out O --stages 9,16 [--lights FILE] [--views FILE] [--fps]`, which writes `O/stage<id>.png` (before left, after right, one row per view) and prints per view the mean brightness and, with `--fps`, frames per second and GPU ms before / after.

The log is the one exception to "no code changes" in step 1 of the request: nothing on main reports where a piece's light sits or why it is missing. Without the variable it does nothing.

- [ ] **Step 1:** Prepare `~/dissidia/work_rtlights` on this host the way `~/dissidia/work_ntv9` is laid out (links to `~/dissidia/work/*`; own `output`, `overlays`, `build`, `ms0`). Run `pipeline.sh ~/dissidia/work_rtlights --skip-analyze` in the background. Expected: `build/psprecomp_runtime` exists.
- [ ] **Step 2:** Run `ctest` in that build before changing anything. Expected: all pass; note any failure as the baseline.
- [ ] **Step 3:** Add the log. The skip reason is logged where the marked texture is bound but `glow_draw` is not reached. Parts are numbered per piece, before the limit of 12, so all of them are listed.
- [ ] **Step 4:** Write the tool on `battle_test.Game` with fast start: CPU AI off, `home 3.0`, then `DCAM 1` and `DCAM LOOK` per view (the game stands still). For each view: shot with the "before" file, swap the file, wait until the log or picture shows the new lights, shot again. Default views: the start view and four at 90 degree steps from the arena centre. Every file it writes contains `# Controls`, otherwise the game rewrites the file.
- [ ] **Step 5:** Cross-build with `bundle/linux-x86_64/toolchain.cmake`, claim the desktop, copy to `~/dissidia/work_rtlights` there, and run stage 9 with the same file as before and after. Expected: `[ray query]` in the log and a difference of 0 between left and right. A difference above 0 means the views are not comparable; fix that first.
- [ ] **Step 6:** Build the Windows exe with a private copy of `~/dissidia/winv3log/build.sh` (own `SRC`, `B`, `WS`), claim the laptop, and repeat the zero-difference run there. Expected: `[ray query]` in the log and a difference of 0. If it works, split the stages over both machines; if not, everything runs on the desktop.
- [ ] **Step 7:** Commit the log and the tool.

### Task 2: Survey (no light values decided yet)

**Files:**
- Create: `~/dissidia/rtlights/survey_lights.txt`, `~/dissidia/rtlights/survey.md`, `~/dissidia/rtlights/baseline.png`

**Interfaces:**
- Consumes: the tool and log of Task 1.
- Produces: `survey.md`, per piece: seen or skipped and why, number of parts, positions, sizes, colour on screen, whether it breaks.

- [ ] **Step 1:** Run all 18 stages with today's lights, ray tracing off against on. Combine them into `baseline.png`.
- [ ] **Step 2:** Mark every listed piece of 3, 9, 10, 16, 17 and 21 as `glow` in `survey_lights.txt` (listed colour, radius 10, intensity 1.5) and run those stages. The Earth and the galaxies stay out.
- [ ] **Step 3:** Read each piece's colour from the picture with stage lights off, or with the editor's T key. Fill in `survey.md`.
- [ ] **Step 4:** Show the user `baseline.png` and the table. **Stop: the user marks which stages look wrong today.** Those join Task 4.

### Task 3: Do glowing pieces need a code fix?

**Files:**
- Modify only after approval: `runtime/src/psp_ge_draw.cpp` (`glow_draw`, `rt_persist_merge`)

**Interfaces:**
- Consumes: `[GLOW] lights <n>`.

- [ ] **Step 1:** Stage 9 with today's lights: fix the camera on a floor spot lit by a crystal, then turn until the crystal is out of view with the floor still in it. Compare the floor brightness and the light count.
- [ ] **Step 2:** On 9 and 21, move the camera across the arena. Note whether more than 12 parts compete and whether lights switch.
- [ ] **Step 3:** If neither happens, close this task without code. Otherwise show the numbers and propose the matching fix. **Stop for approval before building.**
  - Lights vanish off screen: keep a part's light while its box is outside the view, and drop it once it is in view and not drawn. This is the rule `rt_persist_merge` already uses for shadows on stage 3.
  - More than 12 parts: collect all parts, then keep the 12 nearest to the player (`psp_player_pos`), and replace one only when another is clearly nearer (20 %).
- [ ] **Step 4:** If built: repeat Steps 1 and 2. Expected: floor brightness within 2 % when the crystal leaves the view, no switching while the player stands still. Commit.

### Task 4: Light the stages, one at a time

**Files:**
- Create: `~/dissidia/rtlights/stage<id>.txt` and `stage<id>.png` per stage

**Interfaces:**
- Consumes: positions, sizes and colours from `survey.md`.
- Produces: the approved `light` / `glow` lines, per stage.

Order: 9, 16, 21, then 10 and 3, then 17 if it qualifies, then the stages the user marked.

For each stage:

- [ ] **Step 1:** Write the lines from the approach table. Colour from the screen, radius about the distance to the nearest walkable floor times 2, intensity 1.5 as the start. Lights on solid surfaces sit in front of them.
- [ ] **Step 2:** Run the tool and adjust. Accept when the light visibly comes from its source, fighters are lit from the right side, no floor area is blown out (no more than 1 % extra pixels at 255) and no shadow crosses the scene from inside a mesh.
- [ ] **Step 3:** Run with `--fps` on the heaviest view, ray tracing on, vertical sync off, three alternating before / after pairs. Report the median, for the desktop and the laptop separately.
- [ ] **Step 4:** Show the sheet, the number of lights and the frame rate. **Stop: the user approves, asks for a change or rejects.**

### Task 5: Fight checks on every approved stage

**Files:**
- Create: `~/dissidia/rtlights/checks.md`

- [ ] **Step 1:** Attack light: Terra's Meltdown (`action 1496 player`) with `PSPRECOMP_FX_LIGHT_LOG=1`, compared with `fxlights 0`. Expected: the attack lights floor and fighters, and no effect light is dropped.
- [ ] **Step 2:** Stages 9 and 15: fight next to a breakable crystal until it breaks. Expected: `[GLOW] lights` goes down and the floor there gets darker.
- [ ] **Step 3:** Ray tracing off, same view, old build against new build. Expected: 0 different pixels.
- [ ] **Step 4:** Load stage 9, leave, load stage 16. Expected: only Bahamut's lights are active.

### Task 6: Built-in tables and docs

**Files:**
- Modify: `runtime/src/psp_screenfx.cpp` (`k_builtin_stage*`, `builtin_lights`, `builtin_glows`)
- Modify: `docs/VULKAN_PORT.md` ("Stage looks and stage lights", "Glowing stage pieces"), `games/dissidia/docs/README.md` or `testing.md` for the new tool

- [ ] **Step 1:** Copy only the approved lines into the tables, with one comment per stage naming the source piece.
- [ ] **Step 2:** Run each changed stage with no `stage_lights.txt`. Expected: the picture matches the approved "after".
- [ ] **Step 3:** Run one changed stage with a file holding a single green light. Expected: only the green light, so a player's file still wins.
- [ ] **Step 4:** Correct the docs (Pandaemonium has 8 lights, not 7), describe `PSPRECOMP_GLOW_LOG` and the tool, run `ctest`, commit. Append RELEASED to the claims file. No push.
