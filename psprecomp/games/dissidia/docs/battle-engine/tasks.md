# Battle task table (named tasks, with priorities)

Source: every call of the task-creation thunk `FUN_08865088(list, flags, priority, fn, "name")` (-> `FUN_088823c4` -> `FUN_088822bc`) in the Ghidra export. [C] The engine runs each frame by walking the task list in priority order (`FUN_0888245C`, see flow.md). Lower priority runs first; Update tasks sit around 1000-60000, Draw tasks around 55000-110000. The names are the game's own debug strings, so they are the best vocabulary for the engine.

## Registered by the battle loader (`FUN_0888C4C8`) and the scene

| Priority | Function | Task name | Note |
|---|---|---|---|
| 100 | `FUN_088892c8` | ExecPadInitByChangeTask | |
| 300 | `FUN_0888948c` | FIELD__ReplayRecordAndPlayTask | |
| 1000 | `FUN_0888b89c` | FIELD_RETRY__MainTask | |
| 1000 | `FUN_088890f8` | FIELD__MainTask | |
| 1000 | `FUN_08a229c8` | PTCOMMAND_MANAGER__Draw | |
| 1000 | `FUN_08adfa74` | BRAVE_BREAK_EFFECT__Draw | |
| 1500 | `FUN_08a22978` | PTCOMMAND_MANAGER__Update | |
| 29998 | `FUN_08a22a18` | PTCOMMAND_MANAGER__SetFlagToPlay | |
| 29999 | `FUN_08b01bc4` | ASSIST_MANAGER__SetFlagToPlayer | |
| 30100 | `FUN_0888b98c` | MAP_UNIQUE_MANAGER__Update | |
| 31550 | `FUN_08acf064` | obj__HIT_STOP__Update | |
| 31600 | `FUN_08b01b74` | ASSIST_MANAGER__Update | |
| 31700 | `FUN_08ac949c` | obj__EX_REVENGE_MANAGER__Update | |
| 50000 | `FUN_088881dc` | UPHEAVE_MANAGER__Update | |
| 53650 | `FUN_08ab3e80` | BRIGHTNESS_MANAGER__Update | |
| 53700 | `FUN_088880f8` | SCRAPE_MANAGER__Update | |
| 53750 | `FUN_0888817c` | PROG_EFFECT_MANAGER__Update | |
| 53800 | `FUN_0888813c` | GLASS_CRACK__Update | |
| 53890 | `FUN_08abaef4` | CRYSTAL_MANAGER__UpdateFirst | |
| 53900 | `FUN_08abaf14` | CRYSTAL_MANAGER__Update | |
| 53910 | `FUN_08abaf34` | CRYSTAL_MANAGER__UpdateLast | |
| 56500 | `FUN_08873e48` | SCREEN_FADE__UpdateAfterMenu | |
| 56500 | `FUN_08888078` | SCREEN_FADE__UpdateBeforeMenu | |
| 59550 | `FUN_0888b9ac` | MAP_UNIQUE_MANAGER__FirstDraw | |
| 60500 | `FUN_0888b9cc` | MAP_UNIQUE_MANAGER__SecondDraw | |
| 61000 | `FUN_088880b8` | SCRAPE_MANAGER__Draw | |
| 69655 | `FUN_0888b1a0` | SepiaDraw | |
| 69700 | `FUN_08888118` | GLASS_CRACK_CAPTURE__Update | |
| 77000 | `FUN_08abaf54` | CRYSTAL_MANAGER__Draw | |
| 78200 | `FUN_088880d8` | SCRAPE_MANAGER__DrawAlpha | |
| 79000 | `FUN_0888815c` | GLASS_CRACK__Draw | |
| 79500 | `FUN_088881bc` | SUPER_SKILL__DrawFlash | |
| 83000 | `FUN_0888819c` | PROG_EFFECT_MANAGER__Draw | |
| 85000 | `FUN_0888b9ec` | MAP_UNIQUE_MANAGER__Draw | |
| 85500 | `FUN_08abaf74` | CRYSTAL_MANAGER__DrawEffect | |
| 87000 | `FUN_0888b1dc` | SepiaAfterDraw | |
| 100200 | `FUN_08888098` | SCREEN_FADE__DrawBeforeMenu | |

## Managers created through their own constructors (name seen in strings)
`OBJ_MANAGER__ExecAllTask / ExecTask / DrawTask / DrawShadowTask / DrawAfterShadowTask / DrawAlphaScreenTask / DestroyTask` (every actor is ticked and drawn by the object manager, `FUN_08841798` is its task function; `*(0x089D4958)`),
`PAD_MANAGER__ReadTask` (pad polling; see the pad link in multiplayer.md), `NETWORK_MANAGER__Update` (`FUN_0890E794`), `EFFECT_MANAGER__MainTask / ExecBefore / ExecAfter / DrawFirst / DrawSecond / DrawBefore / DrawAfter`,
`OBJ_CAMERA_MANAGER__DrawTask`, `ACHASE_MODE_MANAGER__Update` (the chase camera mode, "A chase"), `MAP__CullingTask / DrawTask / DrawAfterChrTask` (culling = `FUN_088935CC`, camera-hud.md 2.1), `MAP_DISTORTION_MANAGER__Draw`, `DEPTH_BLUR__Draw`, `SEPIA__Draw`,
`SOUND_MANAGER__ExecTask`, `I_SCREEN_SHAKE__ExecTask`, `VOLATILE_MEMORY_LOADER__Update`, `GRAPHICS__DlStartTask / DlSendTask / DlFinishTask`, `pBVSYNC__VsyncTask`, `BFRAMETIME__ExecTask`, `GAME_MODE__ExecTask`, `OVERLAY_MODE__MainTask` (`FUN_08933F50`, the overlay switcher: title / menu / battle), `MENU_MANAGER__ExecuteUpdate / Draw / DrawAfter`, `COMMON_MENU__Update`, `SYSTEM_FONT__Update / Draw`.

## Reading the battle ones
- `FIELD__MainTask` (1000, `FUN_088890F8` -> `FUN_088886F8(bs)`): the battle scene's main per-frame step (judge, round flow). `FIELD_RETRY__MainTask` (`FUN_0888B89C` -> `FUN_0888B804`): re-enters the battle after Retry (re-calls `bs_set_mode` with the same mode / human slot / sub-mode).
- `FIELD__ReplayRecordAndPlayTask` (300, `FUN_0888948C`): the replay recorder / player and the per-side pad-source switcher (`FUN_088CA680` / `FUN_088CA9A8`).
- `ExecPadInitByChangeTask` (100, `FUN_088892C8` -> `FUN_088892E8`): when a side's controller kind changes (human <-> CPU, `+0x7C0/+0x7C2` flags) it re-initialises that side's pad object (`FUN_08871BC4/D0`). Skipped in mode 9.
- `ASSIST_MANAGER__SetFlagToPlayer` (29999) / `__Update` (31600), `obj__EX_REVENGE_MANAGER__Update` (31700), `obj__HIT_STOP__Update` (31550, the freeze on hit), `PTCOMMAND_MANAGER__Update` (1500) / `SetFlagToPlay` (29998) / `Draw`: the combat-support managers. Order inside a frame: pad -> replay -> field main -> PTCOMMAND update -> PTCOMMAND flags -> assist flags -> map unique -> hit stop -> assist -> EX revenge -> upheave / brightness / scrape / progress effect / glass crack / crystal -> fade -> draw tasks.
- `BRAVE_BREAK_EFFECT__Draw` (1000), `SUPER_SKILL__DrawFlash`, `UPHEAVE_MANAGER` (ground upheaval), `SCRAPE_MANAGER`, `GLASS_CRACK`, `CRYSTAL_MANAGER`, `PROG_EFFECT_MANAGER`, `BRIGHTNESS_MANAGER`, `MAP_UNIQUE_MANAGER` (per-stage gimmicks): the stage and effect layer.

## Rollback view of the root list (10 Dec)

The rollback engine (`runtime/rb_journal.cpp`, docs/multiplayer.md "write journal") runs the task lists through a native copy of `FUN_0888245C` and
attributes every guest store to the running task. Root tasks of a gameplay pass: 08865E98, 08865ED0, 0890E794 (network manager), 08889138, 08872F08 (pad),
08875364, 08874DFC, 0887E4F4, 088D1598 (UI), 08865278 (battle scene, ~2.5 ms), 08873E6C, 088751B8, 088D15BC, 08889118, 0887E514, 0885C348, 08873F54,
088D15E0, 08873E90, 088CE0C0, 08865FD8, 08844F84, 088A1AE4 (sound), 088838F8, 08864DD8 (global step), 08883EE8 (frame end -> `FUN_08883F9C`: GU finish,
buffer swap, vblank wait), 08875540.
- **2D layer draw** [C, traced 24 Dec]: root task `FUN_088D15BC` -> `FUN_088CED50(UI manager *0x089D7830, list)` sets the 2D GU state and calls `FUN_088D16F4`,
  which draws the UI manager's nodes, the battle HUD's callback `FUN_089DD80C` among them (camera-hud.md 3.1). It runs after the battle scene task 08865278. At its entry
  the GU context `*0x09AF6830` holds the display list's write pointer at `+8`: where the scene ends and the 2D layer begins in the list.
- **Display list by root task** (1v1 and 2 v 2 tag, one list per frame): `08865ED0` (list start), then `08865278` (the whole battle scene, its sub-tasks
  inside it), then `088D15BC` (2D layer), `0887E514`, `0885C348`, `088D15E0`, `08865FD8` (small ranges). Frame generation splits the picture at `088D15BC`
  (framerate.cpp `hud_2d_hook`, psp_ge_draw.cpp `ge_draw_hud_split`): the lock-on ring, gauges, BRV / HP numbers, banners, "HIT!" totals, fades and the
  pause menu are all after it.
- **2D drawn before that mark: floating texts and damage numbers.** Effect manager `*0x089D4DC8`, root sub-task `FUN_0888819C` -> `FUN_0885A41C` ->
  `FUN_08859194(manager + 0x500)` ("CRITICAL" etc.; `+0x2A4` entries, `+0x2A8` on) and then `FUN_0885883C(manager + 0x190)` (digits; `+0x334` entries,
  `+0x338` on): through-mode sprites (vertex type 0x80011E). Frames that have some are split at that function's entry (framerate.cpp `texts_hook`,
  `popup_hook`). No other callee of `FUN_0885A41C` draws 2D (1v1 with an EX Burst).
- **What draws after the numbers, before `088D15BC`** [measured 24 Dec, 1v1 / 2 v 2 with assist, summon, EX Burst]: 2D sprites only, no 3D, no called
  lists, no non-additive blends; in a busy 2 v 2, 8 of 1188 frames with numbers (0.7 %) had any, one untextured 2-vertex sprite. So the early split
  freezes no 3D. It is not why split frames are unusable under rollback: with the early marks off, blends the layer cannot hold still appear.
- **Cut-ins:** the assist banner, the EX Burst prompts / banners and the whole summon cut-in (creature art, flashes, the darkening) are after the marks,
  so in the HUD layer. The big BRV / HP digits are drawn under stencil masks and the UI clears depth / stencil between draws; a changing
  digit and the cut-in flashes add colour until it saturates and then draw blended sprites over that. A premultiplied layer alone cannot
  hold that order (digits up to 78 / 255 too bright), so the HUD is also drawn over white and a composed pixel is the darker of the two.
  Lightning's Gestalt Drive dial (bottom left, in her EX Burst) is transformed geometry drawn in the scene task, so it stays in the scene layer.
- **Reaching them in a test:** `PSPRECOMP_TEST_ASSIST_SET=0=<charId>`, then `tap L+CIRCLE`; summon: `PSPRECOMP_TAGTEAM_TESTSTONE=18,18`,
  `PSPRECOMP_TAGTEAM_TESTSTONE_SLOT0=18`, `PSPRECOMP_TAGTEAM_FORCESUMMON_SLOT=0:<battle s>` (2 v 2); EX Burst: script `exburst player`.
- **Live tasks** (never re-run by a re-simulation, their lines never undone): `FUN_088A1AE4` sound, `FUN_08883EE8` frame end, `FUN_0890E794` network manager
  (re-run, it moved the remote stream: VERIFY mismatches).
- **Presentation tasks**: the battle scene list's tasks with flags & 4 (they run while paused, i.e. on 30 Hz logic's drawn-only frames) except the 11 in
  framerate.cpp `l30_skip_list` (they change gameplay). A resync never patches what they write.
