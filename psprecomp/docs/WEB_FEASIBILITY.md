# Web version of the recomp: feasibility (3 Dec 2026)

Question: can Dissidia Recomp run as a web app; if not, can a lighter read-only web app show live games (models and
animations need not be exact)? Investigation only, no code changed. Numbers were measured on `~/dissidia/work_tsgen4/output`
(generated 20 Nov) and the `main` tree at d04ecb20; things not measured are marked *estimate*.

## Verdicts

| Option | Verdict | Effort |
|---|---|---|
| A. Full game in the browser (Emscripten/WASM) | Technically conceivable, **not worth it**, and not distributable (see Legal) | 3-5 months for one dev, then a permanent second port; no way to show other people's games |
| B. Live spectator web app fed by a read-only state stream | **Feasible, recommended** | stream + gateway ~1-2 weeks; viewer with stand-in models ~2-3 weeks |
| C1. Models/animations extracted in the browser from the viewer's own ISO | **Feasible now, mostly written** (Move Studio) | ~1-2 weeks to turn the Studio's loader into a viewer |
| C2. Freely licensed generic rigged humanoids | Feasible as the default for viewers without an ISO | ~1 week + picking assets |
| C3. 2D / icon viewer (dots on a stage map, HP bars) | Trivial, fallback and first milestone | ~3-4 days |
| Ripped models from The Models Resource etc. | **No.** Copyrighted Square Enix assets, must not be bundled or hosted by the project | - |

Recommended path: B + C3 first (a working live viewer in about a week, zero copyright exposure), then C2 stand-ins as
the default look, then C1 as the "real look" for visitors who load their own ISO. Do not do A.

## A. Full game in the browser

### Size
- 8,811 recompiled functions (`recompile_report.json`), 1,989 mid-function entries, 296 imports.
- `generated/batch_*.cpp`: **177 files, 29 MB, 993,291 lines** (largest 621 KB, one function body can be huge). `dispatch.cpp` 0.46 MB,
  `mid_entries.cpp` 0.34 MB, and `data_sections.cpp` is **99.7 MB of source** (a C array of the guest's .data/.rodata/.bss, roughly 20 MB
  of binary, *estimate* from 5 chars per byte).
- Native: `libeboot.dec_recomp.a` is 37 MB; the stripped-less runtime has 75 MB text + 0.4 MB data + 23 MB bss.
  Estimate for wasm: 25-45 MB of code with `-Oz`/`-O2` (wasm is usually the same order as x86-64 for this kind of straight-line
  C++), plus ~20 MB of data segments, plus the runtime/SDL/ffmpeg ~10 MB. A 60-80 MB module: instantiation compiles it (Liftoff
  then TurboFan in the background): tens of seconds on a desktop, longer on phones; V8 caches compiled code only per origin.
- The code is dense with `RECOMP_LOOKUP` indirect calls and goto-heavy bodies; wasm has no goto, so Emscripten/clang has to relooper
  these (it does, but giant functions compile slowly and can hit engine limits). 55 of 177 batches use VFPU helpers
  (`vfpu_lv_q` 2,157 call sites, `vfpu_sv_q` 1,317, `vfpu_vscl` 451 ...), which go into the vendored PPSSPP VFPU interpreter
  (`runtime/src/vfpu_ppsspp`); wasm SIMD128 can replace the hot ones (the x86 build already has `psp_vfpu_fast.h`/`psp_simd.cpp`).
  Expect wasm to be roughly 1.5-3x slower than native (*estimate*). The game is already at the edge on a Steam Deck and Android
  (docs: steam-deck-perf, Deck render thread limits), so a phone/laptop browser would not hold 30 Hz logic + interpolation reliably.

### Memory
- 128 MB guest `rdram` (`psp_memory.cpp`) is fine for wasm32 (4 GB ceiling; Chrome and Firefox allow it), as are host heaps
  (textures, GL, texture packs: HD packs are far larger than the PSP's own). Mobile browsers are tighter (iOS Safari kills tabs
  around 1-1.5 GB, *estimate*); memory64 (wasm64) is only needed if heaps exceed ~3 GB.
- The ISO is 1.7 GB: it cannot be in the wasm heap. Use a lazy `Blob.slice` read (Emscripten WORKERFS mounts a `File` without
  loading it); `File System Access API` (`showOpenFilePicker`, Chrome/Edge only) or `<input type=file>` both give such a File.
  OPFS can hold a copy of save data and caches (texture packs, shader cache); the game's file layer (`hle/psp_hle_io`) would need an
  async-free path (reads happen on game threads, so a worker + `FileReaderSync` works; the main thread must not block).

### Threads
- Each guest thread is a real `std::thread` (`docs/SCHEDULER-DESIGN.md` 1.1; up to 64 slots), plus the render queue
  (GL only on the main thread: `psp_render_queue.cpp`). That maps to Emscripten pthreads (Web Workers) which require
  **SharedArrayBuffer, hence cross-origin isolation (COOP/COEP headers)**; fine if we host the page, awkward on GitHub Pages
  (needs a service-worker shim). GL on the main thread via the existing render queue matches Emscripten's usual model
  (`PROXY_TO_PTHREAD`, or OffscreenCanvas on a worker). The guest call stack lives on native stacks (the savestates doc's problem),
  so each pthread needs a large stack (deep recursion in translated code); worker startup is a pre-allocated pool, not on demand.
  Blocking waits (`cv.wait_for`) are legal in workers but not on the browser main thread: the main loop must never block.

### Rendering (GL on Vulkan layer vs WebGL2)
- Default path is desktop GL 3.3 core (glad); Android already uses **OpenGL ES 3.x** (`runtime/include/psp_gl.h`, `PSP_GLES`,
  ES precision lines in `psp_ge_shader.cpp`). WebGL2 is essentially ES 3.0, so the GLES path is the right starting point.
- Features used (grep of `runtime/src`): VAOs, instancing (`glDrawElementsInstanced`, `glDrawArraysInstanced`), MRT (`glDrawBuffers`),
  `glBlitFramebuffer` (13 sites), occlusion queries, fences, UBOs (`glBindBufferBase`), `glBlendFuncSeparate`/`EquationSeparate`,
  3D textures, RGBA16F render targets (post, screenfx, HDR scene). **No compute, no geometry shaders, no depth clamp, no
  multisample textures.** `glTexBuffer` and `glDrawElementsBaseVertex` appear only in the stats table (unused). Gaps to fill for
  WebGL2: `glMapBufferRange` (3 sites in `psp_ge_draw.cpp`; WebGL2 has no mapping, use `bufferSubData`), `glPrimitiveRestartIndex`
  (WebGL2 has fixed-index restart), `glLogicOp`/`glPolygonMode` (already desktop-only), float-render-target needs
  `EXT_color_buffer_float`/half-float extensions (broadly available). The Vulkan backend (`runtime/src/vk`, ray-query shadows)
  and the RT/SMAA/FSR extras do not carry over; WebGPU would be a new backend (the `vkgl` GL-to-Vulkan shim is not reusable: it
  targets Vulkan GLSL + SPIR-V; WebGPU wants WGSL). Verdict: rendering is the **easy** part (a few weeks).

### Audio and video
- Atrac3/3+ and MPEG go through libavcodec (`hle/psp_hle_atrac.cpp`, `psp_hle_mpeg.cpp`). ffmpeg builds under Emscripten and the
  toolchain bundle already cross-builds a static libavcodec, so it is feasible (size +3-5 MB). SDL2 audio works through
  AudioWorklet; autoplay requires a user gesture (the "load ISO" click is one). Latency and glitch risk is higher than native.

### Networking
- Ad-hoc multiplayer is raw UDP (`psp_hle_adhoc.cpp`, relay at `party.schindlershadow.com:27500`, `tools/adhoc_relay`, v2 with
  INTRO/PEER hole punching). Browsers cannot send UDP. Options: WebSocket to the relay (TCP head-of-line blocking hurts the
  lock-step netcode that wants unreliable low latency), or WebRTC data channels (unreliable/unordered mode, closest to UDP, needs a
  signalling + TURN/relay component). Either needs a new relay front end (~2-3 weeks); a browser client could not play against
  native clients without it.

### Legal and distribution
- The generated C++ and the 20 MB data blob are a translation of the user's disc: publicly hosting a build is distributing the game.
  The project's model is "build it from your own ISO" (installer wizard, Android on-phone build). The browser cannot do that
  build: the pipeline is Ghidra headless (Java) -> Rust recompiler -> a 29 MB / ~1M-line C++ compile (minutes on 12 cores).
  Rust-to-wasm for the recompiler is plausible, Ghidra is not, and compiling 1M lines of C++ with a wasm clang in a tab is
  unrealistic (memory, time). The only lawful variant is a wasm build the user compiled locally and serves from their own machine,
  which is the existing native app with a slower engine and no extra reach. **Nothing here lets us host a public "play now" page.**

### A summary
Doable in principle, ordered by cost: threads+COOP/COEP (hard), VFPU/perf (hard, unknown), file access (medium), networking (medium,
new relay), rendering (easy-medium), audio (medium). Result: a slow, local-only, single-browser-family port that cannot be hosted.

## B. Live spectator web app

### What the runtime already has (all read-only hooks exist)
- `games/dissidia/runtime/netplay.cpp` `collect()` (called once per delivered lock-step frame, line ~667) already reads, per fighter:
  `pos.x/y/z` (+0x80..), `body.x/y/z` (+0x110..), `script` (+0x540), `motion_time` (+0x1A8), HP/BRV block (+0x10A8..0x10B8),
  assist gauge, plus the tag team's extras (up to 4: pos, script, motion_time, hp) and battle clock. It feeds the NETSYNC desync
  check (`psp_netplay_submit_state`). Same source as the `[FHASH]` lines in `framerate.cpp` (position hashes).
- Providers already registered: stage id (`psp_set_stage_id_provider`, `dissidia_stage_id`), player position
  (`dissidia_player_pos`), camera object (`camera.cpp`, view matrix via debug socket `V`), roster/char ids (`roster.cpp`).
- `comm_battle.cpp` already has the spectator concept for the game's own Group Battle: the leader keeps the last 1800 frames of
  both pads and `STREAM`s them (36 frames/packet) to watchers, which then run the fight themselves. That is a **replay** spectator
  (needs a running game on the watcher's side) and cannot feed a browser; the browser needs **state**, not inputs.
- Debug socket (TCP 9999, `psp_debug_socket.cpp`; memory read, runtime-info JSON `I`) is a dev tool, loopback in release builds; not the
  path to use, but proves reading fighter memory from outside the sim is safe.
- Relay: UDP only, rooms up to 32, no auth/encryption, v2 INTRO/PEER; it has no spectator role and no WebSocket.

### Design
```
fighter A game --UDP "SPEC" datagrams--> spectate gateway (new, ~300 lines, same box as relay)
                                              |  fan out
                                  WebSocket (wss) --> browser viewers (three.js)
```
- **Publisher** (one per match, the leader / player 0; opt-in setting "Let others watch my matches", off by default; room name
  as the watch key): after each delivered lock-step frame the game thread copies ~100 bytes into a lock-free ring; a separate
  sender thread sends UDP. Nothing is written to guest memory or the network objects of the match, no packet from the lock-step
  channel is changed, a full ring just drops frames, so lock-step safety and determinism are unaffected (the netsync code
  already does the same reads). Frame numbering comes from the lock-step frame.
- **Gateway**: small WebSocket server (Node, Python asyncio or C++); accepts a publisher by (room, secret token minted on first
  contact), keeps the last keyframe per match, lists live matches (`GET /live`), forwards frames to subscribers. Browser
  clients only receive. Unauthenticated read, authenticated write (the relay has neither, so do not add it to the relay).
- **Frame format** (little-endian, 30 Hz game logic; 15 Hz is plenty with client-side interpolation):
  header `u8 ver, u8 kind(0 key/1 delta), u32 frame, u16 timer` +
  match info on keyframes only (stage id u16, mode u8, per fighter: team u8, char id u8, costume u8, name <=16 B) +
  per fighter: `i16 x,y,z` fixed point (cm, relative to stage centre), `u16 yaw`, `u16 script id`, `u16 motion_time` (1/16 frame), `u16 hp`,
  `u16 brv`, `u8 assist gauge`, `u8 flags` (airborne, down, EX mode, tagged-out, lock target index) = **~20 B/fighter**.
  Two fighters: ~50 B/tick = 1.5 KB/s at 30 Hz; 4-5 fighters (tag/FFA) ~100 B = 3 KB/s; delta coding + keyframe every 2 s cuts
  that by about half. Even 5 viewers x 10 matches is negligible next to the relay's 32 kbit/s per-client limit style.
- **Latency** budget: fighter -> gateway -> viewer ~ 50-150 ms; viewer keeps a 200 ms jitter buffer and interpolates. Spectators
  see the match slightly behind real time; that is fine for a read-only view.
- **Effects of note** (phase 2, optional): derive from state changes in the viewer (HP drop = hit flash, script id class = attack, KO) rather
  than streaming effect objects; the effect list of the engine is not decoded to a stable id stream, so streaming it is a risk.
  A broadcast camera is possible later (camera object is known; stream its eye/target).
- **Unknowns to resolve before building**: (1) the 0x540 script id -> animation clip mapping: retail resolves it through the
  character's moveset (`motion_map`, decoded by the Studio's `moves.js`) so the viewer needs per-char tables from the ISO, or
  the game side must read the actual current motion index (field not yet identified in the fighter struct); (2) fighter struct
  offsets are only verified for the existing fields; HP/BRV scale and the 0x10A8..0x10B8 words need labelling; (3) tag team
  / 5v5 extras: slots vs extras ownership (`tagteam.cpp`) when mapping to a stable per-fighter id.

## C. Models and animations

| # | Source | Legal | Quality | Effort | Notes |
|---|---|---|---|---|---|
| 1 | Client-side from the viewer's own ISO | Clean (nothing hosted; bytes stay in the viewer's browser) | Exact | 1-2 wk | **Already exists**: `studio/gmo.js` parses GMO (bones 0x8041/48/4B/4D, blend offsets, parts, textures, materials, motions with bone binds), `actor.js`/`app.js` render skinned characters with animations and face textures in three.js, `Set game ISO` reads the disc in place with the File System Access API. Gaps: ISO picker works in Chrome/Edge only (add `<input type=file>` + `Blob.slice` fallback for Firefox/Safari); needs a loader from char id + costume to rig path (the Studio's `charpick.js`), and weapon parts. The server never sees the data. |
| 2 | Generic stand-ins (CC0 / CC-BY rigged humanoids) | Clean if CC0 (Quaternius, Kenney, KayKit packs are CC0), CC-BY needs attribution (Sketchfab items vary: check each). **Mixamo is NOT recommended**: free, but needs an Adobe login and its terms allow use in your own products, not redistributing the raw characters/animations as a pack in an open repo (verify the current terms before use; assume bundling is not allowed) | Generic, off-model | ~1 wk | One or two bodies tinted per character, generic idle/run/attack/hit clips; match by script class. Good default for viewers without an ISO. |
| 3 | 2D / icon viewer | Clean (own art, or coloured discs + text) | Minimal | 3-4 days | Top-down stage map, fighters as discs with the char's initial and facing, HP/BRV bars, timer, KO feed. Character portraits would come from the ISO (menu GIM, `gim_decode`), not the repo. |
| - | Ripped models from The Models Resource etc. | **Not allowed**: copyrighted Square Enix assets; do not commit, bundle, link as a download from the app, or host | - | - | The project's rule is the user's own disc only. |

Related existing tooling (all local, none shipped as assets): Blender add-on and `charmod_gmo.py` (GMO read/write), NT model port,
RT capture of skinned meshes (a GL-side capture, desktop only, not needed because the Studio already decodes GMO from the file).

## Risks
- Fighter struct fields beyond those in `netplay.cpp` are unlabelled; script id -> animation is the main uncertainty for B.
- Publishing is a new network feature: needs opt-in, a privacy note (room names and nicks become public), rate limits and a
  token so nobody injects fake frames; the UDP relay has no auth so keep spectating on a separate gateway.
- Spectator and 30 Hz logic: stream the logic frame, not the drawn frame; the viewer interpolates (as the game does).
- Hosting: a public viewer page is just our own code, with no game data; make sure no default asset in it is a ripped one
  and that viewers load the ISO locally (the Studio's model).
- Maintenance: A would double the platform matrix (Windows, Linux, macOS?, Android, now wasm) for a title already near its
  performance limits; B is one extra thread plus a small service.

## Next steps (if approved)
1. Add the stream (publisher thread, `kind` frames) behind a setting, plus a log-only mode; check cost in a 2-player and a 5-player tag match.
2. Gateway + 2D viewer (C3). Label HP/BRV and find the current-motion field while doing it.
3. three.js viewer with stand-in rigs (C2), then ISO-based rigs and animations (C1) reusing `studio/gmo.js`.
