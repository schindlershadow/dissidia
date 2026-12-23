# Dynamic Resolution Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An optional setting that lowers the battle's render scale when the GPU misses the chosen frame rate, and raises it again.

**Architecture:** A small controller reads GPU time and frame time twice a second and picks a prepared scale. Task 1 makes the switch itself free of allocation and of any pause of the game thread.

**Tech Stack:** C++17, Vulkan timestamp queries.

**Spec:** `../specs/2026-12-23-graphics-and-achievements-findings.md` (Dynamic resolution)

> **As built:** the prepared target sets (`ge_draw_prepare_scales` / `ge_draw_swap_scale`) were replaced by reusing the memory of old targets in vkgl, which allows any 0.1x step. The goal is a steady rate at the player's frame cap.

## Global Constraints
- Paths are relative to `psprecomp/`. Off by default; Vulkan only (OpenGL has no GPU timer here; the row says so).
- The saved Render Scale is the maximum and is never overwritten. The minimum is 1x.
- Battles only, online ones too: a switch must not touch the game thread or any game state.
- No hitch at a switch: at most 2 ms over the normal frame interval.

## Review Focus
- CPU-limited: missed frames with a relaxed GPU must not lower the scale.
- A phone at low GPU clocks: high GPU time with frames on time must not lower it.
- Settings menu open, or the scale changed by hand mid-battle: the new maximum applies and the controller restarts.
- A GPU that swings around a limit: no switching back and forth.
- Rollback re-simulation and a frame captured for a blur or a pause picture across a switch: the picture stays right.
- Leaving the battle: the menu scale is applied as today.

### Task 1: A scale switch without a hitch

**Files:** Modify: `runtime/src/psp_ge_draw.cpp`, `runtime/include/psp_ge_draw.h`, `runtime/src/psp_settings.cpp`, `games/dissidia/docs/settings-costs.md`

**Interfaces:**
- Produces: `void ge_draw_prepare_scales(const float* steps, int n)` (GL thread; makes the targets and scratch copies for each step, frees others; n = 0 frees all); `bool ge_draw_swap_scale(float n)` (GL thread, between display lists; false when n was not prepared)

- [ ] **Step 1:** Add `PSPRECOMP_TEST_RS_CYCLE=<seconds>`: in a battle, alternate between the chosen scale and one step lower.
- [ ] **Step 2:** Record today's worst frame interval at a switch with `PSPRECOMP_PRESENT_STATS=1` (60 s battle, cycle 3, 4x).
- [ ] **Step 3:** Implement both functions: a swap changes each scaled target's attachments and copies its picture; it allocates nothing and does not park the game thread. Prepare while the battle loads: the chosen scale and up to three steps below it. If a target cannot be allocated, use the steps that fit.
- [ ] **Step 4:** Same run. Expected: at a switch, no frame interval more than 2 ms over the run's normal one, on every device tried; no wrong frame in screenshots around a switch; no Vulkan validation errors. If it fails, find the cause; the feature does not ship with a hitch.
- [ ] **Step 5:** Write both numbers and the memory used at 4x into `settings-costs.md`. Commit: `Render scale: prepared steps switch between frames without a hitch`

### Task 2: Controller and setting

**Files:**
- Create: `runtime/include/psp_dynres.h` (header only)
- Modify: `runtime/src/vk/vkgl.h`, `vkgl_internal.h`, `vkgl_core.cpp`, `vkgl_api.cpp`, `runtime/src/psp_settings.cpp`, `runtime/CMakeLists.txt`, `games/dissidia/docs/settings-menu.md`
- Test: `runtime/tests/test_dynres.cpp`

**Interfaces:**
- Produces: `struct DynRes { int step, over = 0, under = 0; double last = -10; };` and `int psp_dynres_update(DynRes&, const float* steps, int max_step, float gpu_ms, float frame_ms, float budget_ms, double now_s)` returning the step to use; `double vkgl::take_gpu_ms()`, the average since its last call or -1, with sums separate from the overlay's

- [ ] **Step 1: Failing test**, ctest `dynres`. Steps {1, 1.5, 2, 3, 4}, max 4, budget 16.7, one call each 0.5 s:

```cpp
// gpu 16, frame 20: down one step on the 2nd call, no more for 2 s
// gpu 6,  frame 20: CPU-limited, never moves
// gpu 16, frame 16.7: on time, never moves
// at step 2, gpu 4, frame 16.7: up one step after 6 calls (4 * (3/2)^2 = 9 < 0.75 * 16.7)
// at step 2, gpu 7: stays (15.75 > 12.5)
// gpu -1: never moves; the result is always within 0..max_step
```

- [ ] **Step 2:** Run it. Expected: fails, header missing.
- [ ] **Step 3:** Implement. Down: `frame_ms > 1.05 * budget && gpu_ms > 0.8 * budget` on 2 calls in a row. Up: `gpu_ms * (next / cur)^2 < 0.75 * budget` and on time for 6 in a row. Two seconds between changes.
- [ ] **Step 4:** Call it every 0.5 s from `psp_settings_tick` in a battle; apply a change with `ge_draw_swap_scale`. Budget: `1000 / chosen fps`; for Unlocked, the display's refresh rate; Unlocked with Vertical Sync off: inactive.
- [ ] **Step 5:** Row `Dynamic Resolution` Off / On under Render Scale, saved as `dynamic_res`, `PSPRECOMP_DYNAMIC_RES`. The performance overlay already shows the live scale.
- [ ] **Step 6:** `ctest --test-dir runtime/build -R "dynres|settings_ui"`. Expected: pass. Then a 3 minute battle on the RP6 at 4x with SSR on, setting off and on: report average fps, 1 % low and number of switches.
- [ ] **Step 7:** Commit: `Dynamic resolution: lower the battle's render scale when the GPU misses the frame rate`
