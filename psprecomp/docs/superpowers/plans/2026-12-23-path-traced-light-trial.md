# Path-Traced Light Trial Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** Find out whether one bounce of ray-traced indirect light improves this game's picture, and at what cost, before building a feature.

**Architecture:** A half-resolution pass traces one diffuse ray per pixel through the existing scene structure, averages it over frames with the camera's matrices, blurs it, and gently scales the finished 3D picture. Hidden behind an environment variable.

**Tech Stack:** C++17, GLSL ray queries through the Vulkan layer.

**Spec:** `../specs/2026-12-23-graphics-and-achievements-findings.md` (Path tracing)

## Global Constraints
- Paths are relative to `psprecomp/`. `PSPRECOMP_RT_GI=1` only, no settings row. With it unset, no extra pass, target or shader is created.
- At most 4 samplers per shader (`kMaxSamplerBindings`).
- The stage light is already in the textures, so the pass scales the picture within 0.6x to 1.6x; it does not add light on top.
- This is not full path tracing, and nothing shown to players may call it that.

## Changes made while building
- Ray length 150 instead of 40: in a large hall a miss at 40 counted as blue sky.
- The reference is the picture's average light instead of `PSPRECOMP_RT_GI_REF`: a fixed one darkened every indoor stage.

## Review Focus
- Camera cut or stage change: history is dropped, no ghost of the old view.
- Fast fighters: no trails behind them.
- Sky pixels and dome hits: unchanged / treated as sky.
- See-through cards (hair, fins): no dark card-shaped patches (as fixed in PR #254).
- Ray-traced shadows and reflections both off: the scene is still captured for this pass.

### Task 1: The raw bounce

**Files:** Modify: `runtime/include/psp_rt.h` (`psp_rt_gi_enabled()`, included in `psp_rt_scene_wanted()`), `runtime/src/psp_screenfx.cpp`; Test: `runtime/tests/test_vk_glsl.cpp`

**Interfaces:** Produces: `k_fs_gi` writing RGBA16F at half resolution: rgb = incoming light, a = view distance

- [x] **Step 1:** Add the shader to `test_vk_glsl` so it must compile; run it. Expected: fails until the shader exists.
- [x] **Step 2:** Per pixel: position and normal from depth (as pass 1 does), one cosine-weighted ray, mask 0x1, length 40. Hit: `rt_tri_col` x (0.3 + 0.7 x sun visibility by one shadow ray); use the on-screen colour where the hit is visible, as `k_rt_refl` does. Miss, or a hit past `u_rt_sky_dist`: the sky map. A fighter's own triangles nearer than `u_rt_self_len` are skipped.
- [x] **Step 3:** `PSPRECOMP_RT_GI_SHOW=1` shows the raw buffer. Take pictures on Order's Sanctuary, a dark stage and an indoor stage. Expected: coloured light near coloured surfaces, no black cards.
- [x] **Step 4:** Commit: `Path-traced light trial: one raw bounce`

### Task 2: Stable picture

**Files:** Modify: `runtime/src/psp_screenfx.cpp`

**Interfaces:** Consumes: `k_fs_gi`. Produces: history targets, `k_fs_gi_temporal`, `k_fs_gi_apply`

- [x] **Step 1:** Temporal pass: reproject with last frame's view and projection; keep 90 % history. Drop it when the stored distance differs by over 5 %, the point was off screen, or the eye moved over 3 m. Free and reset it wherever `free_targets()` and the sky map reset run.
- [x] **Step 2:** Two depth-aware 5-tap blur passes, then scale the picture by `clamp(1 + amt * (gi - ref), 0.6, 1.6)`, applied before reflections; `PSPRECOMP_RT_GI_AMT` (0.5) and `PSPRECOMP_RT_GI_REF` (0.5).
- [x] **Step 3:** `PSPRECOMP_RT_GI_SPLIT=1`: left half without, right half with.
- [x] **Step 4:** Check with `PSPRECOMP_VK_VALIDATION=1` over a 30 s fight. Expected: no messages, `[VKMEM]` steady.
- [x] **Step 5:** Commit: `Path-traced light trial: averaging, blur and split view`

### Task 3: Decide

**Files:** Modify: `docs/VULKAN_PORT.md`

- [x] **Step 1:** GPU ms with and without, using the method in `settings-costs.md`, at 2x on the desktop.
- [x] **Step 2:** Give the user split pictures of the three stages plus a moving clip.
- [x] **Step 3:** Decided: no player setting, kept as a debug option (the difference is hard to see). The rule was: Go needs both: the user prefers it on at least two stages, and it costs 1.5 ms or less on the RX 7900 GRE. Go: plan the settings row and quality levels. No-go: remove the code, and keep the numbers and reasons in `VULKAN_PORT.md`.
