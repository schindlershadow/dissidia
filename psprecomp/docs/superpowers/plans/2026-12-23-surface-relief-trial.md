# Stage Surface Relief Trial Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Find out whether stage walls and floors look better with relief made from their own textures, and what it costs, before making it a setting.

**Architecture:** In the shared fragment shader, only for baked stage draws, texture brightness is read as height; the surface is tilted by its slope and the painted colour is made slightly lighter or darker. No new texture, geometry or pass.

**Tech Stack:** GLSL (OpenGL and Vulkan share `runtime/include/psp_ge_shader_src.h`).

**Spec:** `../specs/2026-12-23-touch-dlc-graphics-findings.md` (Surface relief)

## Global Constraints
- Paths are relative to `psprecomp/`. Trial only: `PSPRECOMP_RELIEF=<0..100>`, off by default, no settings row.
- With it off, the picture is identical and the shader does no extra texture reads.
- Fighters, effects, 2D and alpha-blended draws are never changed.

## Review Focus
- Textures with writing, painted shadows or lamps: dark paint must not look like a hole.
- Far and slanted surfaces: no shimmer when the camera moves.
- Mirrored and repeated textures: the light side does not flip.
- HD texture packs and retail textures give a similar strength.
- Ray-traced shadows on: relief and real shadows do not fight each other.

### Task 1: The effect

**Files:** Modify: `runtime/include/psp_ge_shader_src.h`, `runtime/src/psp_ge_draw.cpp` (and the Vulkan uniform block)

- [ ] **Step 1:** Add uniform `vec4 u_relief` (xyz = direction to the light in world space, w = strength; 0 = off), set only for vertex type `0x11A` draws with depth test on and blending off. The light is the stage's main light where the stage looks have one, else (0.4, 0.8, 0.45) normalised.
- [ ] **Step 2:** After the texture function, when w > 0:
```glsl
float h = dot(tex.rgb, vec3(0.299, 0.587, 0.114));
vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = normalize(cross(px, py));
if (dot(n, cross(px, py)) != 0.0) {
    vec3 r1 = cross(py, n), r2 = cross(n, px); float det = dot(px, r1);
    vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
    vec3 m = normalize(abs(det) * n - 0.02 * u_relief.w * g);
    color.rgb *= clamp(1.0 + u_relief.w * (dot(m, u_relief.xyz) - dot(n, u_relief.xyz)), 0.75, 1.25);
}
```
  Flip `n` towards the camera first. Fade the strength to 0 where one pixel covers more than 4 texels.
- [ ] **Step 3:** Off: screenshots of three stages are byte-identical to the build before. On: no Vulkan validation errors. Commit: `Trial: surface relief from stage textures (PSPRECOMP_RELIEF)`

### Task 2: Judge it

- [ ] **Step 1:** Screenshot pairs (0 and 50) and a slow camera pan on Order's Sanctuary, Old Chaos Shrine, Crystal World and Pandaemonium, with retail and HD textures.
- [ ] **Step 2:** GPU time per frame on and off: desktop at 4x, the RP6 at its normal scale.
- [ ] **Step 3:** Show the user the pairs and the numbers. They decide: a setting, stage-by-stage strengths, or remove it. No further work before that.
