# Settings cost badges: measurements (2 Dec 2026)

The None / Low / Medium / High / Very high badge on a Settings row (`cost_of` in `runtime/src/psp_settings.cpp`) comes from the numbers below.
Badge = extra GPU time per frame over the setting off (render scale: over 1x), the larger of the desktop and the RP6:
**None < 0.03 ms, Low < 0.15, Medium < 0.4, High < 0.8, Very high above.**

## Method (what counts as a measurement)
- A real 1v1 fight: Squall vs a dummy Lightning, Vulkan, 1080p window, widescreen on, render scale 2, VSync off, frame rate 240, an empty settings.ini
  (so a saved value cannot override the test), a still fighter (no moves: no particle / spell noise), 18 s of game time (RP6: 40 s).
- **Only frames with the fight HUD visible count.** After `[TEST] battle started` the screen still shows the banters and the "VS Lightning" card for
  about 6 s (desktop) / 8-10 s (RP6); the harness's `[TEST] battle started` and the log's `banter done` (voice loading only) are NOT the start of the fight.
  Each run takes a screenshot every 2 s (RP6: every 4 s) and `tools/hud_check.py` looks for the purple gauge bars at both screen edges; a run is used only if
  the HUD is up in every screenshot from 6 s (desktop) / 10 s (RP6) on, the log ends with `[TEST] quit at gt=`, and the GPU samples used are the
  `[VKGL] ... GPU x ms/frame` lines (600-frame averages, Vulkan GPU timestamps) logged after game time 7 s (RP6: 10 s; 14 s for 4x). Banters only happen before the battle.
- Run-to-run spread: <= 0.03 ms on the desktop (a still scene is very repeatable), about 0.3 ms on the RP6 (phone clocks drift).
- Devices: desktop RX 7900 GRE (default 0.665 ms/frame), Retroid Pocket 6 (default 6.35 ms/frame). Not measured: Steam Deck, Windows laptop, Pixel Fold.
  The RP6's own driver has no ray query, so the RT rows are desktop only. A setting that is only costly in busy scenes (many spells: effect reflections,
  SSR with many glows) is understated by this still scene.
- Re-run: `tools/cost_sweep.py OUTDIR [name filter]` (desktop, needs a game work folder; see the header), `tools/cost_sweep_android.sh` (RP6), analysis as above.

## Desktop (GPU ms per frame, default = 0.665)
| Setting | Value | ms | vs default |
|---|---|---|---|
| Render scale | 1x / 2x / 3x / 4x / 6x / 8x | 0.540 / 0.660 / 0.710 / 0.790 / 1.040 / 1.430 | -0.125 / 0 / +0.045 / +0.125 / +0.375 / +0.765 |
| Widescreen off, FPS counter, perf overlay | | 0.670 / 0.680 / 0.690 | 0 / +0.015 / +0.025 |
| Anti-aliasing | 1 / 2 | 0.700 / 0.790 | +0.035 / +0.125 |
| Sharpen (CAS, bilinear upscale) | 1 / 2 / 3 / 4 | 0.690 / 0.670 / 0.690 / 0.690 | +0.02 (all levels the same) |
| Upscale | sharp / bicubic / FSR | 0.670 / 0.700 / 0.760 | 0 / +0.035 / +0.095 |
| FSR + sharpness (RCAS) | 1 / 2 / 3 / 4 | 0.800 / 0.795 / 0.800 / 0.790 | +0.035 over FSR alone, all levels the same |
| Brightness / contrast / saturation 120 | | 0.720 / 0.700 / 0.690 | +0.055 / +0.035 / +0.025 (one shared pass) |
| HDR (highlights off) | on | 0.660 | 0 |
| SSAO | 1 / 2 / 3 | 0.770 / 0.780 / 0.780 | +0.105 / +0.115 / +0.115 |
| Contact shadows | 1 / 2 / 3 | 0.800 / 0.810 / 0.820 | +0.135 / +0.145 / +0.155 |
| SSR | 1 / 2 / 3 | 1.410 / 1.440 / 1.370 | +0.745 / +0.775 / +0.705 |
| RT shadows | 1 / 2 / 3 | 1.155 / 1.220 / 1.490 | +0.49 / +0.555 / +0.825 |
| RT reflections | 1 / 2 / 3 | 1.050 / 1.230 / 1.450 | +0.385 / +0.565 / +0.785 |
| RT reflections, effect reflections off | 1 / 2 / 3 | 1.060 / 1.050 / 1.290 | effect reflections add 0 / +0.18 / +0.16 with one effect on screen |
| Anisotropic filtering | 2 / 4 / 8 / 16 | 0.670 / 0.670 / 0.670 / 0.680 | 0 |

## Retroid Pocket 6 (GPU ms per frame, default = 6.35 (two runs: 6.35 / 6.35), spread ~0.3)
| Setting | Value | ms | vs default |
|---|---|---|---|
| Render scale | 1x / 3x / 4x | 6.13 / 6.95 / 7.87 | -0.22 / +0.60 / +1.52 |
| Anti-aliasing | 2 | 6.61 | +0.26 |
| Upscale | bicubic / FSR | 6.75 / 6.89 | +0.40 / +0.54 |
| FSR + sharpness (RCAS) | 1 / 4 | 6.72 / 7.06 | within noise of FSR alone (6.89) |
| SSAO | 2 | 6.45 | +0.10 |
| Contact shadows | 2 | 6.40 | +0.05 |
| SSR | 2 | 8.14 | +1.79 |
| Anisotropic filtering | 4 | 6.33 | 0 |
| HDR, highlights on (any level) | on | | about +1.6 GPU ms in a fight with effects (109 to 100 fps); Steam Deck +1.1 |

## Frame generation

The Frame Generation row has no badge: the generator runs as its own program beside the game, and what it costs depends on the engine,
the picture size and the number of generated frames. Its measured GPU times are in [frame-rate.md](frame-rate.md#measured). The
game's own side, on a GTX 1660 SUPER with MAKO FG, resolution not recorded (`[VKGL]` GPU ms per frame): about 0.45 to 0.5 with Off,
0.7 to 0.9 with 2x.

**Frame Gen Mode**, GPU ms per generated frame on an RX 7900 GRE at 1080p / 1440p ([the full table](frame-rate.md#frame-gen-mode)):

| Engine | Quality | Balanced | Performance |
|---|---|---|---|
| LSFG | 3.07 / 4.04 | 2.43 / 2.82 | 2.11 / 2.23 |
| MAKO FG, Linux | 0.70 / 0.92 | 0.56 / 0.73 | 0.56 / 0.75 (no gain) |
| MAKO FG, Windows model (timed on Linux) | as Balanced | 0.61 / 0.86 | 0.50 / 0.65 |

## How the rows use it
- Dynamic Resolution shows None: it only lowers the render scale. Its memory reuse at 4x was not measured. Reverb, Speakers and Vertical Sync have no badge.
- Render scale is judged against 1x (the lowest): 2x Medium, 3x and up Very high (the phone pays +0.8 ms at 3x, the desktop +0.17).
- FSR: the cost is the upscale pass (Upscale row = High). The FSR sharpness row (it replaces the normal Sharpness slider while FSR is on) carries only the
  sharpening pass: Low while FSR is on and sharpening is not off, None otherwise. The normal Sharpness row shows its (CAS) cost only while FSR is off.
- Frame rate: not a GPU-ms row (CPU and GPU in proportion to the rate); unchanged from the earlier estimate. RT shadow softness: not measured, kept Low.
