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

## Quest 3 test app (standalone)

A first native build, made only to choose between the two views. It is its own app (`org.psprecomp.vr`, "Dissidia 012 VR"), so the normal Android game stays as it is.

Install, with the headset in developer mode and connected by USB (`<work folder>` holds `disc0/` and `ms0/`):

```
python3 games/dissidia/tools/android_install.py <work folder> --apk dissidia-vr-quest3.apk --package org.psprecomp.vr --only disc0,ms0
```

It starts from the headset's app list, under Unknown Sources.

| Controller | Does |
|---|---|
| **Click the right stick** | Switches the view: 1 game camera, 2 arena |
| Left stick | Moves in a fight, D-pad in menus, the pause menu and our settings. In a fight with the left grip held: D-pad |
| Right stick | Moves in a fight too. With the right grip held: the camera (view 1: the game's own; view 2: left / right turns around the fight in 30 degree steps, up / down goes nearer / further) |
| A, B, X, Y | Cross, Circle, Square, Triangle |
| Left / right trigger | L / R |
| Menu button, click the left stick | Start, Select |
| Both grips | Our settings menu (render scale, performance overlay) |

Holding the Meta button recentres. Flags go in `Android/data/org.psprecomp.vr/files/game/env.txt`; the log is `last_run.log` there, with one `[XR]` line every 5 seconds (frames per second and time per frame).

**Two layers.** The headset gets two pictures. *Scene*: the fight, both eyes side by side, at the In Game render scale. *Panel*: a flat 1440x816 picture that stands in the room 4 m ahead; menus and videos fill it, and in a fight it is see-through and holds the game's HUD, the pause menu and our own menus and messages. While our settings or a save dialog is open the game stands still, so the scene is not shown at all: a frozen world comes apart when the player looks around. For the rest of the runtime the panel is "the window", so overlays need no VR code. The game's 2D is told apart per draw (`vr_kind`) and drawn into its own picture with coverage in alpha (`vr_hud_issue`, `psp_ge_draw.cpp`).

**The fight HUD.** While only the normal HUD is up (`hud_split`, set by the game module: not in the pause menu, an EX Burst or an intro) the panel's picture is shown in three parts that float around the player and follow slowly when they turn: the two fighters' bars low in front, the command list and attack names above. 2D next to a fighter (lock-on ring, damage numbers; `Kind::Tag`) is drawn into the scene at that fighter, facing the viewer. Lens flares are left out.

**Culling.** Each world draw is tested against what both eyes see (`vr_culled`); a mesh's box is measured once. In the test fight about 2,100-2,600 of 3,560 draws are left out. The game's own stage culling stays off (`PSPRECOMP_VR_NOCULL`), since it knows only the game's camera.

**Sharpness.** An eye's picture has twice the rows of the game's shape (`kTallness`): 960x1088 per eye at 2x.

**How it works.** `runtime/src/vk/psp_xr.cpp` makes the Vulkan device through OpenXR, waits in `xrWaitFrame` where the window would wait for vertical sync, and gives `psp_vr` each eye's pose and field of view. Every render target remembers the pose it was drawn with, and the picture is submitted with that one, so the headset can correct a late frame. Touch controllers act as a virtual SDL gamepad. Both views keep the horizon level: the game camera gives place and heading, the head gives the rest. In view 2 the left stick is turned to match where the viewer stands.

**Build.** `-DPSPRECOMP_OPENXR_INCLUDE=<folder with openxr/openxr.h>`; empty (default) leaves all of it out. The app also needs `android/vr/AndroidManifest.xml` (`make_skeleton.py --manifest`) and `lib/arm64-v8a/libopenxr_loader.so`; both header and loader are in Khronos' `openxr_loader_for_android` package (used: 1.1.65). The loader is opened at run time.

**Measured on a Quest 3** (72 Hz, so 13.9 ms per frame; one repeatable CPU fight, about 3,900 draws; GPU times include the headset's own compositor):

| Build | Frames/s | GPU ms |
|---|---|---|
| First version, each eye drawn on its own | 41-46 | 21.7 |
| Both eyes in one instanced draw | 51-53 | 17.8 |
| ... and two layers instead of one 3360x1760 picture | 60-68 | 13.8-15.2 |
| the same at render scale 1.5 | 65-67 | 14.0 |
| the same at render scale 3 | 50-55 | 17.5 |
| ... with twice the rows, no culling | 55 | 17.1 |
| ... and culling (now) | 60-68 | 13.8-15.2 |
| the same at render scale 1.5 | 69 | 12.9 |

The rows below "two layers" and above "twice the rows" are from before the taller pictures.

The render thread needs about 10 ms for turning the game's display list into draws. Culling happens late in that work, so it saves graphics time but hardly any of this; that is the next thing to make faster. The highest performance level (`PSPRECOMP_XR_BOOST`), the game's own stage culling, Soft Focus off and less texture filtering made no difference beyond the run-to-run noise (about 4 frames/s). Defaults: 2x in fights, 3x in menus.

**Checked** in Monado's simulated headset: boot, menus, settings, fights in both views. On the Quest: start, title screen, both views in a CPU fight.

**Known limits.** The HUD and the panel are always in front, also when a fighter comes nearer than they are.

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
Quest standalone, Windows and Linux; not the OpenGL path. Dependency: the OpenXR loader (Apache-2.0), behind the CMake option `PSPRECOMP_OPENXR_INCLUDE`, default empty: no loader, no code, no manifest change. The queue must not be used by another thread during begin / end frame and swapchain acquire / release.

## Hard, uncertain, or needs the headset

- **Hard:** Quest standalone speed. It must be measured on Adreno 740 hardware early (the RP6 has the same GPU family), not last. Real use needs multiview (one draw for both eyes); the Vulkan layer has no layered images yet.
- **Hard:** HUD parts that follow a fighter (lock-on ring, damage numbers) need a real 3D position.
- **May not work:** view 1 may make people sick however it is tuned. Effects drawn as flat cards facing the game's camera may look thin from view 2.
- **Known faults of the prototype:** distant ground shadows still speckle a little when the view is turned; menu parts parked off-screen show beside the panel; the panel is not clipped.
- **Only your headset can tell:** comfort, which view is better, text size, panel distance, world scale (the game's units are metres, so 1:1 is the start), latency, controller feel.
