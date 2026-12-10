# Start-up: timing, splash, one compile, cloud prompts

Branch `qol-startup` (9 Dec). Notes for the four start-up items of the TODO list.

## 1. Why the Android game takes long to start

**Measuring.** The log had no clock, so a phone's `last_run.log` could not say where the seconds go. Every run now prints
`[STARTUP] <ms since the process started> ms (+<since the last line>) <step>` lines (`runtime/src/psp_startup.cpp`,
`psp_startup_mark()`; `PSPRECOMP_STARTUP_LOG=0` turns them off). The first line (`main() entered`) carries the time the process lived
before `main()` (read from `/proc/self/stat`: zygote fork, Java side, library load). Steps: main entered, settings loaded, memory,
dispatch table, HLE, game hooks, data sections, SDL initialised, window created, (splash drawn), Vulkan device and swapchain up, GL / Vulkan
ready (self-test done), shader warm-up done, pipeline warm-up done, SDL/GL initialised, `module_start` returned, first game frame presented.
Read the next phone log with `grep STARTUP last_run.log`.

**What the existing logs show** (RP6, `~/dissidia/rp6logs`, `~/dissidia/donald/rp6_logs`):

| Step | Cost | Verdict |
|---|---|---|
| Pipeline warm-up (`[VKGL] pipeline warm-up: N of N ... built in X ms`) | 0.74 - 1.4 s on the RP6 (263 - 473 pipelines), 3.2 s on the Deck with 879 | Blocking, every start. The line never says `(background)` in these logs although `pipeline cache: 236689 bytes loaded` is printed every time and the size never changes: the Turnip custom driver refuses the saved cache (`vkCreatePipelineCache` fails with the blob, the code falls back to an empty cache and `cache_loaded` is false), so each start rebuilds every pipeline while the start waits. **Fixed:** a saved cache that exists but is refused no longer holds the start back; the pipelines are built on two background threads like with an accepted cache (`PSPRECOMP_WARMUP_BLOCK_OLD=1` = old rule). Only a very first start (no saved cache file at all) still waits behind the "Preparing pipelines" screen. The log line now also says whether the driver accepted the cache and the VkResult. |
| Shader pack (`176 shaders, 2 to compile`, 83 - 190 ms) | ~0.1-0.2 s | Two shaders of the pack fail to compile (`unexpected RIGHT_BRACE`) on every device; their `.fail` marker should stop the retry. The logs show "2 to compile" at every start of the same install, so the marker is probably not honoured; not changed here (small cost, needs a device run to check). |
| `[CLOUD] Syncing with Google Drive...` at boot | none on the start | Runs on its own thread; only the first save dialog waits for it (up to 20 s). |
| Vulkan device creation, driver load (custom Turnip), self-test | not measurable from the old logs | Now timed (`Vulkan device and swapchain up`, `self-test done`). |
| Everything before `main()` | not measurable | Now in the first `[STARTUP]` line. |

Not changed because it needs the phone: the time before `main()` (Java activity, SDL library load, the custom GPU driver `dlopen`) and the
first-frame time. After the next phone run, compare the `[STARTUP]` lines: whatever step shows the biggest `(+ms)` is the next candidate.

## 2. Splash screen

* **Android:** the activity's launch theme (`android/game_res/`, `@style/GameSplash`, referenced by `android/hello/AndroidManifest.xml`).
  Its window background (dark blue with the game icon in the middle) is on screen from the tap on the launcher icon until SDL's surface
  covers it; Android 12+ also gets the system splash with the same colour and icon (`values-v31`). Resources are compiled into the APK
  skeleton (`make_skeleton.py` adds `game_res` by default); the skeleton is made at release time (`release/build_android_sdk.py`), so the
  splash arrives with the next release's SDK, or with a skeleton made by hand (`make_skeleton.py --sdk ... --sdl-src ... --extra-java android/game_java`).
  Checked with `aapt2 dump` (theme, drawable, v31 style); not seen on a device.
* **Desktop (Linux, Windows, Steam Deck):** `splash_show()` in `runtime/src/psp_event_loop.cpp`. As soon as the window exists (before the
  Vulkan / GL context, the shader warm-up and everything else heavy) the window's own software surface is filled with a dark gradient, the
  game icon and "LOADING..." (a built-in 5x7 font); the surface is then given up (`SDL_DestroyWindowSurface`) and the picture stays until the
  game's first presented frame replaces it (the init's black clear-and-swap is skipped meanwhile). No window surface (SDL's offscreen /
  dummy drivers) = no splash. `PSPRECOMP_SPLASH_OLD=1` = no splash. On Wayland the splash is off unless `PSPRECOMP_SPLASH=1` (drawing a window surface and then making a Vulkan swapchain on the same Wayland surface could not be tested on the dev host: no usable compositor there; X11, XWayland and the Deck game mode (gamescope X11) use it).

## 3. One compile on the PC

`psp_build.py` no longer builds the standard binary and then the v3 one. On a CPU with x86-64-v3 (and a release that ships `sdk_v3`,
no `PSPRECOMP_NO_V3`) it configures `build/` from `sdk_v3` with `-DPSPRECOMP_X86_LEVEL=v3` and compiles once; the binary is `build/psprecomp_runtime`
itself (it identifies as a v3 binary, no `.v3` sibling, no hand-over). If that build fails the standard build from `sdk` runs as the fallback
(`The x86-64-v3 build failed (...); building the standard version instead.`). `build/x86_level.txt` holds `v3` or `baseline`; an old `.v3`
sibling is deleted. A standard binary still hands over to a `.v3` next to it (main.cpp / `psp_x86_level.h`), so older installs keep working.

**An install folder copied to an older PC** is detected three ways: `run.sh` (reads `x86_level.txt`, checks `/proc/cpuinfo` for avx2, fma, bmi1/2, f16c,
movbe, and says to rebuild), the setup program's launcher (`launch_game`: "built for newer processors ... use Rebuild"), and the v3 binary itself
(`psp_v3_cpu_too_old()`: log line, message box, exit code 3) for starts that bypass both. The rebuild is the normal Update / Rebuild (the stamp makes
`psp_build.py` configure for the CPU it finds).

## 4. Cloud prompts

Both are in `runtime/src/psp_settings.cpp` (dialog kinds 5 and 6, standing alone like the crash question) and are opened by the game's save list
(`sceUtilitySavedata`, `psp_hle_utility.cpp`: once when the list opens and again every second while it is open) through
`psp_settings_cloud_prompt_window(load)`; the menu pauses the game, so nothing is asked in the middle of a fight.

* **Offer.** On the first *Load* list of a run, when cloud sync is running in this session but no provider is chosen and `cloud_offer` is not `0` in
  settings.ini: "Sync your saves with the cloud?" with *Sign in with Google Drive* (first; sets the provider, opens Settings > Cloud and starts the
  device sign-in), *WebDAV server*, *A folder another program syncs* (both set the provider and open Settings > Cloud for the details), *Not now*
  and *Do not show me this again* (`cloud_offer=0`). Asked once per run. Not shown in `PSPRECOMP_NO_SAVE` runs (cloud is off there).
* **Conflict popup.** A save changed on two devices (`status().items` with `Action::Conflict`, found by a sync) opens "Save conflict: <slot>" the next
  time a save list is open: the two copies side by side (`runtime/src/hle/psp_conflict_view.cpp`): when saved (newer marked), player, play time (from the
  save's description) and, from the game module's summary, characters, highest level (and whose), all levels added, experience, abilities learned;
  differing rows end with `*`. Buttons: Keep this device's save, Use the cloud save, Keep the newer save of each (several conflicts), Decide later.
  Each answer goes through the same `resolve()` as Settings > Saves; the next conflict follows. A conflict that was deferred is not asked again until the next start.
* **Save summary.** `psp_savemgr::set_summary_hook`; Dissidia's is `games/dissidia/runtime/save_summary.cpp`: it decrypts the GameData save with the key the game
  handed to `sceUtilitySavedata` (remembered in memory only, `psp_sdcrypto::remember_key`, never written or logged by this code) and reads the 31 character
  records (`chars`, `maxlv`, `maxname`, `sumlv`, `exp`, `abil`). It is stored as `summary=` in the cloud `.meta` at upload, so the other device can compare without
  downloading the save. An upload made before the game used its key this run (the start-up sync) or by an older version has no summary; the popup says so and still
  shows dates, player and play time. Story progress is not parsed (the field is not located in the save yet).
* Tests: `test_savemgr` (`test_conflict_view`), `test_cloudsync` (meta round trip with the summary).
