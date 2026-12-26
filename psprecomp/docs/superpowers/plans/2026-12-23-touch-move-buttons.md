# Touch Move Buttons Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dodge, Dash, Brave assist, HP assist and EX buttons on the default touch layouts, each shown only while its move can be used, and a floating left stick by default.

**Architecture:** The game module works out each frame which moves the player's fighter can use and hands a small mask to the touch code. The touch code turns it into fades with a pure, tested helper. The buttons are built-in controls, so the existing editor and layout file handle them.

**Tech Stack:** C++17, SDL2 events, the recompiled game's own check functions.

**Spec:** `../specs/2026-12-23-touch-dlc-graphics-findings.md` (Touch)

## Global Constraints
- Paths are relative to `psprecomp/`. No game address or rule in `runtime/src`; it goes in `games/dissidia/runtime/`.
- Buttons: Dodge R+Cross, Dash R+Triangle, Assist BRV L+Circle, Assist HP L+Square, EX R+Square.
- Dodge and Dash fade out only when blocked for more than 0.25 s. No button goes away while a finger is on it.
- All five are hidden outside a fight, in cutscenes and during an EX Burst.
- A layout already edited gets the new buttons, visible, and keeps its own stick mode. A new layout and Reset use the floating stick.
- The game state is only read: online play and rollback must give the same results with the buttons on or off.

## Review Focus
- A finger held on Dodge when the move becomes blocked: the button stays and its release still reaches the game.
- A touch where a hidden button would be: it turns the camera, as an empty spot does.
- The folding phone is opened or closed mid-fight: the other layout loads and no button stays pressed.
- A layout file from an older version, and one from this version read by an older version: both load.
- Watching an online match, or a battle whose fighter is not ready yet: no buttons, no crash.

### Task 1: Fade rules and default positions

**Files:** Create: `runtime/include/psp_touch_moves.h`, `runtime/tests/test_touch_moves.cpp`. Modify: `runtime/src/psp_touch.cpp`, `runtime/include/psp_touch.h`, `runtime/CMakeLists.txt`

**Interfaces:**
- Produces, in `psp_touch.h`: `enum PspTouchMove { PSP_TOUCH_DODGE, PSP_TOUCH_DASH, PSP_TOUCH_ASSIST_BRV, PSP_TOUCH_ASSIST_HP, PSP_TOUCH_EX, PSP_TOUCH_MOVES };` and `void psp_touch_set_moves(bool fight, uint32_t usable, bool ex_move);` (any thread; bit n = move n; ex_move = the EX button is now the EX move)
- Produces, in `psp_touch_moves.h`: `struct MoveFade { float blocked = 0, alpha = 0; bool live = false; };` and `void move_fade_step(MoveFade&, bool fight, bool usable, bool held, float grace, float dt);` (live = takes new touches; alpha moves 0..1 over 0.12 s)

- [ ] **Step 1:** Write the failing test `touch_moves`:
```cpp
MoveFade f; auto run = [&](bool fight, bool ok, bool held, float grace, float s) { for (float t = 0; t < s - 1e-4f; t += 0.01f) move_fade_step(f, fight, ok, held, grace, 0.01f); };
run(true, true, false, .25f, .2f);   CHECK(f.live && f.alpha == 1.f);
run(true, false, false, .25f, .2f);  CHECK(f.live && f.alpha == 1.f);     // blocked 0.2 s: still there
run(true, false, false, .25f, .2f);  CHECK(!f.live && f.alpha == 0.f);    // blocked 0.4 s: gone
run(true, true, false, .25f, .01f);  CHECK(f.live);                       // usable again: at once
run(true, false, true, .25f, 1.f);   CHECK(f.live && f.alpha > 0.f);      // a finger is on it
run(false, true, true, .25f, 1.f);   CHECK(f.live);                       // fight over, finger still down
run(false, true, false, .25f, .2f);  CHECK(!f.live && f.alpha == 0.f);
f = {}; run(true, true, false, 0, .2f); run(true, false, false, 0, .02f); CHECK(!f.live);   // no grace: assists
```
- [ ] **Step 2:** Run it; expected: does not compile. Implement `move_fade_step`; expected: PASS.
- [ ] **Step 3:** Add `T_MOVE` controls (ids `dodge dash abrv ahp ex`, `int move`) as built-in round controls, radius 0.055 u, labels DODGE, DASH, BRV, HP, EX (EX ATK when `ex_move`). Wide: 0.30 u from the face-button centre at 195, 165, 75, 105 and 135 degrees (0 = right, 90 = up), in that id order. Tall: x = face centre - 0.28 u for dash, ex, dodge at y -0.14, 0, +0.14 u; x = face centre - 0.42 u for ahp, abrv at y -0.14, 0 u.
- [ ] **Step 4:** Grace 0.25 s for dodge, dash and the EX move; 0 for assists and EX Mode. Use `live` in every hit test of a `T_MOVE` (touch down, `recompute`, the camera-stick test) and `alpha` when drawing. The editor shows all five fully. Step the fades in the draw with real time, under `g_lock`; when `live` changes, a finger that is down keeps its button.
- [ ] **Step 5:** Floating stick: `g_float = true` in `load_layout` when there is no file, and in `A_RESET`. A file without an `option stick` line stays fixed.
- [ ] **Step 6:** Check with `PSPRECOMP_TOUCH=on` and a test override `PSPRECOMP_TOUCH_MOVES=<mask>`: screenshots at 16:9, 20:9, 4:3 and 1:1.1; no overlap with other controls or the HUD. Load an edited file from today's build: five new buttons, the rest unmoved, stick mode unchanged.
- [ ] **Step 7:** Commit: `Touch: move buttons that fade in when usable, floating stick by default`

### Task 2: Which moves can be used

**Files:** Create: `games/dissidia/runtime/touch_moves.cpp`. Modify: `games/dissidia/runtime/framerate.cpp` (call it beside `dissidia_rumble_frame`), the module's source list, `games/dissidia/docs/battle-engine/ex-assist.md`

**Interfaces:**
- Consumes: `psp_touch_set_moves`; `dissidia_player_actor()`; the guest-call pattern of `tagteam_net.cpp guest_call`
- Produces: `void dissidia_touch_moves_frame(uint8_t* rdram, recomp_context* ctx, bool running);`

Rules, for the player's actor `a` with status `s = *(a+0x52C)`:

| Move | Usable when |
|---|---|
| Dodge | `FUN_08AB344C(a)` |
| Dash | `FUN_08B2FBCC(a, 0)` and not `FUN_08B34E38(a)` and `FUN_08A52FE4(a) != -1` |
| Assist BRV / HP | an assist exists (`a+0x1108`), `a+0x12AC` set, `FUN_08B3418C(a)` / `FUN_08B341E8(a)` (gauge `s+0x1C` >= 5000 / 10000) |
| EX Mode | `FUN_08B337A0(a)` |
| EX move | in EX Mode (`a+0x5B2 & 4`): `!(a+0x5B7 & 2)` and `FUN_08B33544(a)` |

- [ ] **Step 1:** Implement it. Return at once when touch controls are not shown, the fighter is not ready, or this copy is a watcher (`fight = false`). `fight` is false while `*(DAT_08A405E0)+0x278 != 0` (EX Burst), while `a+0x5B1 & 0x80` (cinematic lock) and while paused.
- [ ] **Step 2:** Add `PSPRECOMP_TOUCH_MOVES_LOG=1`: a line for each change of the mask. In a scripted 1v1, press each move on the first frame it is offered and 0.5 s after it is gone. Expected: it starts in the first case and not in the second, for all five moves, on the ground and in the air.
- [ ] **Step 3:** EX move: try Cloud, Cecil, Terra and one fighter without one. Expected: the button is never offered to a fighter for whom R+Square does nothing. If `FUN_08B33544` is not enough, add the missing condition from `FUN_08B3526C` step 9e and write it into ex-assist.md.
- [ ] **Step 4:** Same input script with the checks on and off, 3 minutes, fighter state hashes compared each frame. Expected: identical. Then one online rollback match with touch on at one side: no `[NETSYNC]` mismatch.
- [ ] **Step 5:** Try it on the RP6 (claims.md first): a full fight by touch. Measure the frame cost of the checks. Commit: `Touch: offer dodge, dash, assists and EX only when the fighter can use them`

### Task 3: Docs

- [ ] Update the touch section of `games/dissidia/docs/settings-menu.md` and `docs/ENV_FLAGS.md`; run the whole ctest suite; commit: `Docs: touch move buttons`
