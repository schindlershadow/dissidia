# Softer Move Starts Trial Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Find out whether a very short visual blend into attacks looks better than the game's hard cut, without changing the fight.

**Architecture:** The game starts an attack's motion with blend time 0, so the body jumps from one pose to the next. The renderer already keeps the last two gameplay frames' bone matrices of every draw; the trial mixes the old pose out over the first frames of a jump. Only drawn matrices change.

**Tech Stack:** C++17, the frame interpolation in `runtime/src/psp_ge_draw.cpp` (`ip_apply`).

**Spec:** `../specs/2026-12-23-touch-dlc-graphics-findings.md` (Animation)

## Global Constraints
- Paths are relative to `psprecomp/`. Trial only: `PSPRECOMP_POSE_BLEND=<ms>`, 0 = off (default), at most 100.
- Never write guest memory: hits, movement, online play and rollback stay exactly the same.
- The game's own blends (`next_motion_blend` 16) are left alone.

## Review Focus
- Attacks that hit within 2 or 3 frames: the drawn weapon must not lag visibly behind the hit.
- Teleports, form changes, EX Mode: no smear between two bodies.
- Camera cuts and hit-stop: no blend across the cut, no slow drift while frozen.
- Rollback corrections: no blend from a pose that never happened.
- Weapons and capes drawn by separate draws: they stay attached to the body.

### Task 1: Measure the jumps

- [ ] **Step 1:** Hook `FUN_0882FA10` and log script, blend (its first argument) and caller with `PSPRECOMP_POSE_LOG=1`. In a 2-minute CPU fight count the starts with blend 0 and the largest bone jump in the first gameplay frame. Expected: attack starts from `FUN_08B382B8` have blend 0. If they do not, stop: the idea is wrong.
- [ ] **Step 2:** Write the finding into `games/dissidia/docs/moves-and-events.md`. Commit: `Docs: how attacks start their motion`

### Task 2: The blend

**Files:** Create: `runtime/include/psp_pose_blend.h`, `runtime/tests/test_pose_blend.cpp`. Modify: `runtime/src/psp_ge_draw.cpp`, `runtime/include/psp_ge_draw.h`, `games/dissidia/runtime/framerate.cpp`

**Interfaces:**
- Produces: `void ge_pose_cut(uint32_t bones_lo, uint32_t bones_hi);` (game thread: the fighter whose bone matrices lie in this guest range starts a motion without a blend)
- Produces: `float pose_blend_weight(float ms_since_cut, float blend_ms);` (share of the old pose)

- [ ] **Step 1:** Test: weight 1 at 0 ms, 0 at and after blend_ms, falling all the way, 0 for blend_ms 0. Implement as `1 - smoothstep(0, blend_ms, t)`.
- [ ] **Step 2:** In `ip_apply`, for draws whose bone matrices come from a cut range: mix each bone's rotation (quaternion) and position relative to the fighter's root, not in world space. Drop the blend on a camera cut, a move over 3 m or a rollback correction.
- [ ] **Step 3:** Same input script with 0 and 66 ms: identical fighter state hashes. Commit: `Trial: short visual blend into attacks (PSPRECOMP_POSE_BLEND)`

### Task 3: Judge it

- [ ] Record the same fight at 0, 33 and 66 ms (Cloud, Tidus, Lightning, Kefka; 60 fps and slowed to a quarter). Measure the frame cost. The user decides: a setting, or remove it.
