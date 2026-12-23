# VR support (issue #132): design notes and prototype

Status: research and a side-by-side prototype, no headset code yet. Target: Quest 3-class headsets standalone, and PC VR. Which view to build
first is **open**; both are in the prototype so they can be compared. Plan: [superpowers/plans/2026-12-22-vr.md](superpowers/plans/2026-12-22-vr.md).

## Try it

```
PSPRECOMP_VR_SBS=1 games/dissidia/tools/run.sh <workdir> --window 1920x544    # view 1: the game's camera, in stereo
PSPRECOMP_VR_SBS=2 games/dissidia/tools/run.sh <workdir> --window 1920x544    # view 2: the arena in front of you
```
Left half = left eye. Other flags: [ENV_FLAGS.md](ENV_FLAGS.md) "Stereo prototype". Without the flag nothing changes: with a virtual clock and every picture dumped from boot into the fight
(`PSPRECOMP_VCLOCK=1 PSPRECOMP_L30_PACE=frames PSPRECOMP_FRAME_DUMP=<dir>,1500,1`), 402 of 412 distinct pictures were bit for bit those of a base build. The other 10 are in the
intro shots, where two runs of the base build differ from each other too. Compare against several base runs: the game does not repeat itself exactly.

## The two views

| | 1. Game camera in stereo | 2. Arena in front of you |
|---|---|---|
| Fighting | As the game frames it: fighter near, foe ahead | Both fighters always in sight, smaller; keeps its direction |
| EX Burst, summons, intros | Work as made, dramatic close-ups | Framing is lost: small fighters in a tunnel |
| Comfort (expected, not tested) | The view moves without you: chases, shake, cuts, lock-on turns | Only slow drift after the fight |
| Lock-on ring, damage numbers | About right | Wrong place: placed with the game's camera |
| Hidden stage objects | Only when you turn your head | All the time, needs the culling hook |
| Work | Less | More |

A likely end state is a mix: view 2 for fighting, and cinematics on a large flat screen or in view 1. A headset has to decide it.

## Answers

**1. Stereo.** Yes. The list is walked once and every *batch* is drawn twice, into the left and right half of a double-width target. Walking the list twice is unsafe: its FINISH / SIGNAL callbacks run game code.
One matrix per eye corrects the clip position, so GPU- and CPU-transformed draws need no special case. `vr_kind()` in `psp_ge_draw.cpp` sorts the draws:

| Draw | Placement |
|---|---|
| Not into a displayed buffer (glow / blur chain), or 2D that samples a render target or covers the whole picture (fades, dims) | Unchanged in each eye |
| Full-viewport perspective 3D while the game reports a fight (`ge_draw_note_scene_view`) | World, per eye |
| Everything else: HUD, menus, videos, model previews | Flat panel, 4 m away |

In a fight frame at depth (960 px per eye) the measured offset is sky 6 px, altar 4, fighter 0, HUD -3: the right order.

**2. Head tracking.** Yes, at draw time only. The pose enters `psp_vr::eye_matrix`, which reads the game's matrices and writes only shader uniforms; nothing goes back into game memory. Not checked by a two-copy online fight yet (plan, task 3).
The game camera pitches down, so a head turn must be applied about the world's up axis: the prototype turns about the camera's, and the horizon tilts.

**3. Frame rate.** Measured in a still 1v1 fight, Vulkan, Radeon RX 7900 GRE (the monitor held it at 60 fps, so these are costs per frame, not a run at 90 Hz):

| Per eye | GPU, one view | GPU, both eyes | CPU for the list, one view / both |
|---|---|---|---|
| 1920x1088 | 0.63 ms | 1.29 ms | 1.84 / 2.05 ms |
| 2880x1632 | 0.86 ms | 1.76 ms | 1.95 / 1.82 ms |

3,609 draws become 7,039. The budget is 13.9 ms at 72 Hz and 11.1 ms at 90 Hz, so PC VR has plenty of room.
Standalone is an **estimate**: the RP6 needs about 6.4-7 ms of GPU time per frame today (VULKAN_PORT.md), so two eyes would take about 13-14 ms. That is the whole 72 Hz budget and over it at 90, before the headset's own work. It needs a lower resolution, multiview or foveation.

Gameplay stays at 30 Hz: drawn-only frames in between are already interpolated (`games/dissidia/docs/frame-rate.md`), and the pose is read at the start of every list, so it can be new in each of them. The frame-rate setting steps by 30, so 72 Hz needs the unlocked mode paced by `xrWaitFrame`.

**4. Culling.** Yes, the game hides what its own camera does not see: 25-45 of the test stage's 77 objects were shown in a fight. Turn the head, or use view 2, and whole pillars are missing. `PSPRECOMP_VR_NOCULL=1` hooks the stage's test and brings them back (seen in one run with a still camera).
Effects are riskier: out of view some are *paused*, which changes how long they live. Offline VR should report "in view" like online battles already do. Functions: `games/dissidia/docs/battle-engine/camera-hud.md` 2.1.

**5. Screen effects** (from the code, not run in stereo).

| Effect | In stereo |
|---|---|
| SSAO, contact shadows, screen-space reflections | Wrong: `psp_screenfx_run` takes one projection for the whole target. Must run per eye |
| Ray-traced shadows / reflections | Same, and one ray pass per eye. Off by default in VR |
| The game's own glow / blur | Works: each half samples its own half |
| Our effect shaders and effects layer | Switched off in the prototype: they lack the eye matrix |
| Motion blur | Off in VR: uncomfortable |

**6. Comfort.** Cameras that move by themselves: lock-on turns, chase, hit shake, hit close-ups, EX Burst, summons, intro and victory scenes, kill cam. `camera.cpp` already knows most of them: battle phase (`*0x089D6A10 + 72`: 0 intro, 3 fight, 4 finish), `dissidia_tagteam_exb_running()`, the shake added in the second SetEye.
Proposal: no shake in VR, a short fade at cuts, and cinematics on a big flat screen by default with "immersive" as an option.

**7. OpenXR.** Through `XR_KHR_vulkan_enable2` on the Vulkan renderer only: the runtime creates our instance and device (`vk/psp_vk_context.cpp`), gives us swapchain images, and paces frames (`xrWaitFrame`, `xrBeginFrame`, `xrEndFrame`).
Quest standalone, Windows and Linux; not the OpenGL path. Dependency: the OpenXR loader (Apache-2.0), behind the CMake option `PSPRECOMP_OPENXR`, default OFF: no loader, no code, no manifest change. The queue must not be used by another thread during begin / end frame and swapchain acquire / release.

## Hard, uncertain, or needs the headset

- **Hard:** Quest standalone speed. It must be measured on Adreno 740 hardware early (the RP6 has the same GPU family), not last. Real use needs multiview (one draw for both eyes); the Vulkan layer has no layered images yet.
- **Hard:** HUD parts that follow a fighter (lock-on ring, damage numbers) need a real 3D position.
- **May not work:** view 1 may make people sick however it is tuned. Effects drawn as flat cards facing the game's camera may look thin from view 2.
- **Known faults of the prototype:** distant ground shadows still speckle a little when the view is turned; menu parts parked off-screen show beside the panel; the panel is not clipped.
- **Only your headset can tell:** comfort, which view is better, text size, panel distance, world scale (the game's units are metres, so 1:1 is the start), latency, controller feel.
