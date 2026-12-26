# VRR, dynamic resolution, path tracing, splash, RetroAchievements: findings

**Request (23 Dec 2026):** investigate VRR support, dynamic resolution scaling, path tracing, a very polished animated splash
screen, and RetroAchievements (https://retroachievements.org/game/3515). Base: `main` at `b0871725` (PR #254 merged).

| Order | Feature | Today | Verdict | Plan |
|---|---|---|---|---|
| 1 | VRR | Mostly there: Vertical Sync On + Unlocked follows a VRR display | Do it, small: close two gaps | `plans/2026-12-23-vrr.md` |
| 2 | RetroAchievements | Nothing | Do it, casual mode only (their rule) | `plans/2026-12-23-retroachievements.md` |
| 3 | Splash | Still picture + breathing brightness | Do it | `plans/2026-12-23-splash.md` |
| 4 | Dynamic resolution | Nothing; live scale switch reallocates and parks the game | Do it, hitch-free: targets for each step made while the battle loads, swapped between frames | `plans/2026-12-23-dynamic-resolution.md` |
| 5 | Path tracing | RT shadows + reflections (ray query) | Full path tracing: no. One-bounce light as a trial, done last | `plans/2026-12-23-path-traced-light-trial.md` |

## VRR
- `psp_present_sync.*`: On = Vulkan FIFO / GL interval -1 or 1. The default is Unlocked + Vertical Sync On, so a VRR display already follows.
- Gap 1: Unlocked has a 1000 fps floor only (`psp_hle_display.cpp`), so a fast GPU sits at the display's maximum. There VRR stops
  working and frames queue behind vsync, which adds delay. A cap just under the refresh rate avoids it.
- Gap 2: Vulkan has no late-frame mode; GL does (interval -1). `VK_PRESENT_MODE_FIFO_RELAXED_KHR` is the same thing.
- We found no portable way to ask "is VRR on?", so it is a user choice, not detection.

## Dynamic resolution (numbers: `games/dissidia/docs/settings-costs.md`)
- RX 7900 GRE: 1x 0.54 ms, 2x 0.66, 4x 0.79, 8x 1.43. Resolution is not a limit there.
- RP6: 1x 6.13 ms, 2x 6.35, 3x 6.95, 4x 7.87. Going 4x to 2x saves 1.5 ms; 2x to 1x saves 0.2 ms.
- `VULKAN_PORT.md` shows the RP6 limited by the render thread (CPU) at high rates. Lower resolution cannot help that.
- It can help at 3x and up, or with screen-space reflections (+1.8 ms on the RP6). Not measured on the Steam Deck.
- `ge_draw_set_render_scale` works live but reallocates every target with the game thread parked. The hitch is unmeasured.
- Phones lower GPU clocks at light load, so GPU time alone reads "busy" when it is not. The controller also needs missed frames.

## Path tracing
- The ray-traced scene holds positions and **one flat colour per triangle**: no texture coordinates, normals or emissive materials.
- The game's light is painted into stage textures and vertex colours. A full path tracer would light it twice, and hits would be flat
  blocks. Doing it properly means bindless textures plus separating paint from light for every stage: a new renderer.
- There is no temporal accumulation, no motion vectors, and the Vulkan layer allows 4 samplers per shader (`kMaxSamplerBindings`).
- What fits: one-bounce diffuse light over the existing picture, using the existing acceleration structure. Known costs on the desktop:
  building it ~0.5 ms, each added ray effect ~0.1 ms. The cost of this pass with its denoiser is unknown.

## Splash
- Three stages: Android launch theme / desktop window surface (still), then `present_startup_splash` until the game's first picture.
- Desktop logs show it for about 0.7 s after the renderer is up; the RP6 boot was about 11 s. It must look right at both lengths.
- Nothing presents on a timer during boot, so an animation needs its own ~60 Hz present while the splash is up.
- It must not lengthen the start.
- It stays too long: the fade starts only after the publisher (SQUARE ENIX) logo is already drawn (4 of 64x36 samples brighter than 40)
  and then lies over the logo for 450 ms. It must be gone as the logo appears, or just before.

## RetroAchievements
- **Game 3515 is this game.** MD5(PARAM.SFO + encrypted EBOOT.BIN) of the US install = `12c89cbee6684728e3a15bb4988b5f5a`; their server
  answers GameID 3515. The decrypted EBOOT answers 0, so `<workdir>/EBOOT.enc.bin` (setup keeps it) must be used. EU disc: not checked.
- **Rules** (https://docs.retroachievements.org/general/recomps-and-decomps.html): recompilations may use existing sets in casual mode
  with no approval. Hardcore is not available. Must have: hardcore off right after creation, a unique User-Agent, only the login token
  stored, no achievement logic of our own. An unregistered User-Agent shows an "Unknown Emulator" warning; the RAdmin account registers it.
- **Library:** rcheevos `v12.5.0`, C, MIT. PSP addresses 0..0x03FFFFFF map to 0x08000000..0x0BFFFFFF; our RAM is 64 MB, so all is readable.
- **Frame count:** achievements count 60 Hz frames. Our gameplay runs at 30 Hz with drawn-only frames between, so calls must follow game time.
- Search results say the set has 195 achievements; the site refuses automated reads, so this is unconfirmed.

- **Login:** needed. Every server call for the set, the unlocks and an award carries user name + token, and rcheevos refuses to load a game
  without a login (`RC_LOGIN_REQUIRED`, `src/rc_client.c`). A set shipped with the game or a shared account breaks their rules. So: optional,
  one login, then the saved token. The game itself never asks for it.

## Work elsewhere (checked 23 Dec)
- **Open PRs:** only #256 (installer redesign, installer 1.1.0). It shares `release/components.json`, `release/third_party_notices.py`,
  `README.md` and `ARCHITECTURE.md` with the RetroAchievements work.
- **`rollback-solid`** (not merged; edits most runtime files we touch, so our edits there stay small):
  - `23a593be`: the splash's window surface can recreate the window without its Vulkan flag; the Deck then runs on OpenGL. `main` still has
    this bug. The same lines are taken into the splash work, so both sides merge cleanly.
  - `d5bb2672`: debug flags are read through `ENV_HOT`. Not on `main`; our flags use `getenv` once and are converted at that merge.
  - `f9dbde4f`, `5669de97`: cheaper ray tracing. The path-traced trial starts after they are in.
  - `04706b29`: small Vulkan textures share memory blocks. Screen-size targets are unchanged by it.
  - Nothing there covers VRR, dynamic resolution, achievements or the splash animation.
- **NT models:** the runtime part (`base-game-nt-runtime`) is in `main`; the models are on `nt-installer`. Their GPU cost was not measured.

## Decisions by the user (23 Dec)
1. Achievements pause in tag team / FFA / Training, online rollback fights, after a cheat, and with code mods. Visual mods are allowed.
2. The path-traced trial comes last.
3. Dynamic resolution is wanted, for the NT models and for a render scale set too high. It must not hitch: this is a fighting game.
4. The plans are executed natively, with one independent review at the end.
