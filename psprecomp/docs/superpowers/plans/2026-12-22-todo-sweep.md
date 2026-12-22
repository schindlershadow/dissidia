# TODO Sweep Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the open TODO items the user listed on 22 Dec 2026, easy ones first, starting from `rollback-solid`.

**Architecture:** Small independent fixes in the game module, each with its own check. The eyes bug has no known trigger, so it gets an always-on detector and a sweep before any fix. The offline players screen is its own plan (Task 9).

**Tech Stack:** C++17 game module `psprecomp/games/dissidia/runtime/`, C++17 runtime `psprecomp/runtime/src/`, CMake, Python harness `psprecomp/games/dissidia/tools/tagteam_test.py`.

**Spec:** the user's messages of 22 Dec 2026, verbatim: "Start from rollback-solid and work on these starting with easy ones. Skip tag matches ones for now unless they are menu related. Single-player FFA: remove these and replace it with the plan we made already for using the online menu offline. Eyes stuck closed on the RP6 - it's not only rp6, it's any device, something triggers it but I don't know what. Remove: "Keep fighting" during EX Bursts." and "There is decompile docs if needed". Item texts: `games/dissidia/docs/tag-team.md` "TODO".

## Global Constraints

- Branch `todo-sweep`, worktree `~/code/dissidia-todo-sweep`, from `rollback-solid` 630bef8f. Never edit `~/code/dissidia-rbsolid` or `work_rbsolid*`: another session works there.
- Build: `cd ~/dissidia/work_todosweep && nice cmake --build build -j12 --target psprecomp_runtime`. Never rebuild a folder a test runs from.
- Every behaviour change has a `PSPRECOMP_..._OLD=1` opt-out and a check that fails with it (add `--env X_OLD=1`).
- No game code in `runtime/src`. Never edit `output/generated`.
- Checks: `cd psprecomp/games/dissidia/tools && PSPRECOMP_CLOUD=0 PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1 nice python3 tagteam_test.py --work ~/dissidia/work_todosweep --out ~/dissidia/todosweep/<name> --only <check>`. Below, "run `<check>`" means this.
- Decompiled code: `tools/gh.py <ADDR>` / `gh.py -g REGEX` (EBOOT and battle; menu overlay: `DISSIDIA_GHIDRA_OUT=~/dissidia/ghidra_out_menu`); notes in `docs/battle-engine/`, `docs/archive/`.
- A fixed item is deleted from `tag-team.md`; each new check gets a row in `docs/testing.md`.
- Commits end with `Co-Authored-By: Claude Code <noreply@anthropic.com>`. No model names in commits. No push, PR or issue comment unless the user asks.

## Review Focus

1. A fight that is loading also has a battle object without fighters: the world map cap must not hold a fight at 30 fps. (Task 1)
2. Overhead bars turned off, then the player hosts a 3 vs 3 himself: they stay off there too, not only for members. (Task 1)
3. Plain retail Group Battle, entered after a tag team session: its titles must still read "Group Battle". (Task 2)
4. Circle on the leave dialog, or a member dropping while it is open: the player stays on a usable screen. (Task 3)
5. A move or KO that closes a fighter's eyes on purpose must not count as "stuck". (Task 5)

---

### Task 1: The four small fixes

Code is already in the worktree (uncommitted); the checks are not.

**Files:**
- Modify: `games/dissidia/runtime/framerate.cpp` (`on_world_map()`), `games/dissidia/runtime/tagteam.cpp` (`overhead_choose(int)`, `g_overhead_chosen`), `runtime/cmake/psp_gen_fp.cmake`, `runtime/sdk/CMakeLists.txt`
- Test: `games/dissidia/tools/field_cam_test.py`, `games/dissidia/tools/tagteam_test.py`

- [ ] **Step 1: World map check.** `field_cam_test.py` gets `--fps N` (default 30, passed to `bt.Game`). New `sp_field_fps` runs it with `--fps 120` and asserts: the log has `[FPS] world map: held at 30 fps`; the last `[FPS] game logic now` line on the map says 30 Hz; the walker's distance over a 5 s straight walk is within 10 % of the same walk at `--fps 30`. With `PSPRECOMP_FIELD_FPS_OLD=1`: FAIL.
- [ ] **Step 2: A fight is not capped** (Review Focus 1). In the same check, a plain 120 fps `fast_start` fight has no `[FPS] world map` line and reaches 120 Hz.
- [ ] **Step 3: Overhead check** `sp_overhead_choice`: env `PSPRECOMP_TEST_OVERHEAD_CHOICE=0` (test aid: calls `overhead_choose(0)` at install), a 3 vs 3 through `fast_run`. Assert no `[OVERHEAD] ... bar(s)` line. The same run without the aid has one; with `PSPRECOMP_TAGTEAM_OHCHOICE_OLD=1` the check fails. Members use the same flag at the `[OVERHEAD] host's rules` line.
- [ ] **Step 4: Fingerprint.** Extend `check_build_gen_fp`: symlink the overlay folders under two parents whose path order is the reverse of their name order, and require the same `GEN_FP`; after configuring the SDK build, `touch` one `fingerprint.json` and require `cmake --build` to print the fingerprint line again.
- [ ] **Step 5:** Run `sp_field_fps,sp_field_camera,sp_overhead_choice,build_gen_fp`, then the two opt-out runs. Expected: PASS, then FAIL.
- [ ] **Step 6:** Commit.

### Task 2: Room screens name the tag team mode

`text_make_hook` (`menu_settings.cpp`) already renames "Group Battle" inside longer texts. It skips a text that is exactly "Group Battle", to protect the start menu's retail row, which leaves out any title that is exactly that.

**Files:** Modify `games/dissidia/runtime/menu_settings.cpp`; Test `tools/tagteam_test.py`

- [ ] **Step 1:** Screenshot Create Room and Room Search with `mp_menus.py` and log the text of every `text_make_hook` call on them. Write down which string is the title. If the title is a texture and not a text, skip Step 3 and report it: that needs new title art.
- [ ] **Step 2: Failing check** `mp_room_title`: host and joiner open Create Room and Room Search in tag team mode; each logs `[MENUSET] text renamed: Tag Team Battle` for the title. Then plain retail Group Battle (Review Focus 3): no renamed line.
- [ ] **Step 3:** Allow the exact match unless the start menu's update (`MAIN_TICK`) ran in the last 500 ms. Opt-out: the existing `PSPRECOMP_TAGTEAM_GBRENAME_OLD`.
- [ ] **Step 4:** Run `mp_room_title,mp_team1v1`, look at both screenshots. Commit.

### Task 3: Our own leave dialog in the team lobby

Today Circle on the online players screen reaches retail, whose dialog (text 0/188, "leaving disconnects everybody") opens over retail's Group Battle screen.

**Files:** Modify `games/dissidia/runtime/tagteam_menu.cpp`; Test `tools/tagteam_test.py`

**Interfaces:** Produces `bool leavedlg_up()` and `void leavedlg_open()`. Task 9's offline host does not use them: offline Circle goes to the Mode Select.

- [ ] **Step 1: Failing check** `mp_leave_dialog`: Circle on the players screen logs `[LEAVEDLG] open`; Circle again logs `[LEAVEDLG] stay` and the players screen still takes input; Circle then YES logs `[LEAVEDLG] leave` and both copies are back in the room menu within 10 s. No frame between shows retail (`[FFAFLASH]` count 0). `PSPRECOMP_TAGTEAM_LEAVEDLG_OLD=1`: FAIL.
- [ ] **Step 2:** Circle with no panel, drawer or grid open is hidden from retail (as `menu_pad_inner` does for a panel) and opens the dialog: "Leave the room?", host text "The room closes for everybody.", rows STAY (default) / LEAVE.
- [ ] **Step 3:** LEAVE keeps our cover drawn, passes retail its Circle, then its Cross once the retail dialog is up, using the press countdown that `g_linkdlg_ok` uses.
- [ ] **Step 4: Dropped member** (Review Focus 4): with `--kill` on the other copy while the dialog is open, the dialog closes and the existing `mp_link_lost_dialog` path runs.
- [ ] **Step 5:** Run `mp_leave_dialog,mp_link_lost_dialog,mp_room_host_leave,mp_party_panel`. Commit.

### Task 4: Host picks the CPU fighters in an online Free-for-all

The party panel already lets the host edit CPU fighters, but only when `budget_on()` (FIGHTERS 3 or more) is true, through `dissidia_tagteam_cpuedit_on()`.

**Decision:** CPU edits apply at every fighter limit in every online mode. This also settles the PR #253 question about the 2-fighter limit.

**Files:** Modify `games/dissidia/runtime/tagteam.cpp` (`dissidia_tagteam_cpuedit_on`), `games/dissidia/runtime/tagteam_menu.cpp`; Test `tools/tagteam_test.py`

- [ ] **Step 1: Failing check** `mp_ffa_cpu_pick`: online FFA with the default 2 fighters; the host sets a CPU row's main to 24 and its tag-in to 11 by `tt.` events. Both copies' `[CPUPLAN]` show 24 / 11, both spawn them, `NETSYNC` 0 mismatches. `PSPRECOMP_TAGTEAM_FFACPUPICK_OLD=1`: FAIL.
- [ ] **Step 2:** `dissidia_tagteam_cpuedit_on()` drops the `budget_on()` condition unless the opt-out is set; the host's Cross on a CPU row's MAIN / TAG-IN opens the grid that the panel uses.
- [ ] **Step 3:** Run `mp_ffa_cpu_pick,mp_party_panel,mp_cpu_lineup,mp_cpu_jobs12,mp_ffa_own_session`. Commit.

### Task 5: Eyes stuck closed: find the trigger

Not RP6 only: any device, trigger unknown (user, 22 Dec). Known facts:

- `FUN_0886E5D0` steps each face group (0x60 bytes, table at `*(model + 0x84)`): `+0x24` wanted pattern, `+0x4A` current pattern, `+0x46` state, `+0x4C` step, `+0x4E` ticks left, `+0x30` / `+0x32` shown cell, `+0x44` cell-changed flag.
- State 0 loads a step, 1 counts it down. **Any other state (2 = ten jumps in a row, or negative) is never stepped again** until `FUN_0886A9B0` sets a pattern. So a group can freeze on a closed cell.
- Pattern setters: `08831CEC`, `08831DBC`, `0886A54C`, `0886AA98`, `08ACAC60`. A `face_texture` event (0x0214) must put the default pattern back when its range ends.
- The cell reaches the texture by a GE block transfer. Three layers can therefore hold a closed eye: the stepper, a lost transfer, a stale texture (hash memo, pack entry).

**Files:** Modify `games/dissidia/runtime/framerate.cpp` (beside `face_step_hook`); Create `games/dissidia/tools/eye_sweep.py`

**Interfaces:** Produces the log line `[EYESTUCK] obj=%08X group=%u layer=<state|pattern|ticks|transfer|texture> want=%d cur=%d state=%d step=%d left=%d cell=%d,%d script=%u fps=%d event=<last trigger>`.

- [ ] **Step 1:** Always-on detector: a group in 0 / 1 whose cell has not changed for 6 s of play while its default pattern has more than one cell. `layer` is the first that fails: not stepped (ticks 0), state not 0 / 1, pattern not the default, flag set but no transfer followed, target texels differ from the source cell. At most 20 lines a run.
- [ ] **Step 2: No false alarms** (Review Focus 5): a fighter in a script whose `face_texture` range is active, a KO'd fighter and a paused fight are skipped. A 3 min CPU fight with `PSPRECOMP_FACE_LOG=1` at 30 and 120 fps gives no `[EYESTUCK]`.
- [ ] **Step 3: The detector works:** test aid `PSPRECOMP_TEST_EYESTUCK=state|pattern|transfer` breaks one layer at 20 s; the line names that layer. Check `sp_eyestuck_detect`.
- [ ] **Step 4:** `eye_sweep.py` runs short fights and prints one row per case with the `[EYESTUCK]` count. Cases, one change each: 30 / 60 / 90 / 120 / unlocked fps; LOGIC30 off; HD pack on / off; summon cut-in; EX Burst; KO and tag-in rebuild; pause and resume; assist; second battle in one run; settings menu opened mid-fight; fps changed mid-fight; forced rollback.
- [ ] **Step 5:** Commit the detector and sweep, and give the user the result table. **If a case reproduces it:** write its failing check, fix the layer it names, opt-out, commit. **If none does:** the detector ships, and the next `last_run.log` from a device that shows it names the layer and the event before it. No guessed fix.

### Task 6: Online rematch without Party Select

Reported 6 Dec. Since then every online mode returns to the players screen, so it may be gone.

- [ ] **Step 1:** `mp_menus.py --rematch 2` for team 2 vs 2, 3 vs 3 and FFA. Check `mp_rematch_direct`: between `back from the battle` and the next battle no copy logs `[PARTYSEL]` as visible or `[FFAFLASH]`, and teams and picks are unchanged.
- [ ] **Step 2:** PASS: delete the item. FAIL: restore the party table `0x09B6E056`, registrations and owner bytes before state 37 on every copy (the item's 10 Dec note), and rerun. Commit.

### Task 7: Strange sound at battle start (#18)

- [ ] **Step 1:** Detector in the SAS mixer: a voice keyed on whose sample region was written after the key-on, or is all zero at key-on, logs `[SASSTALE] voice addr size age_ms`. Generic, so it may live in `runtime/src`.
- [ ] **Step 2:** 30 battle starts, 10 each at menu 30 / 60 / 120 fps, with `PSPRECOMP_AUDIO_DUMP`; report `[SASSTALE]` lines and peaks above the fight's median by more than 6 dB in the first 3 s.
- [ ] **Step 3:** If a stale voice is found: hold its key-on until the bank's load has finished, with a failing check. If not: keep the detector and leave #18 open. Commit.

### Task 8: Reports that need a look, not code

- [ ] **Step 1: #251** (Windows, v0.1.36, died after 9 s, not in battle): read the attached log's last lines; compare with fixes since v0.1.36. Record the finding for the user.
- [ ] **Step 2: Android install that never finishes:** list stored reports from the setup app with a build step over 30 min or a killed build. None: note that a report is needed.
- [ ] **Step 3: FoV / tall mode:** ask the user for screenshots of what is still wrong.

### Task 9: Offline Tag Team uses the online players screen

- [ ] Execute `2026-12-17-offline-shared-players-screen.md` (4 tasks). It replaces all single-player Free-for-all items. Do Tasks 3 and 4 here first: they change the same screen.

### Task 10: Close out

- [ ] **Step 1:** Run every new check plus `sp_tag,sp_plain,sp_team1v1,sp_modesel_last,mp_team1v1,mp_teams_mode,mp_view_settings`, and `ctest` in the build folder.
- [ ] **Step 2:** Merge the newest `rollback-solid` into `todo-sweep`, rebuild, rerun Step 1.
- [ ] **Step 3:** Ask the user before pushing or installing on devices (claim them in `~/dissidia/tt/headless/claims.md` first).

## Left out on purpose

- **Tag match items, skipped for now (user):** human Bartz desync, freeze after several tag matches, CPUs locking on to downed players, FFA lock-on HUD, Terra's summon after Kain falls, same-fighter rematch desync, Cecil's portrait and Sephiroth on the RP6, a spectating human coming back, the low-floor targeting test.
- **Removed (user):** "Keep fighting" during EX Bursts.
- **Already done, found while planning:** spectator HP move titles, stage blockouts 2 / 18 / 19 / 21 (`gen_blockouts.mjs`) and the chase camera's jump to the replacement.
- **Parked:** the EX Burst finale of a character built on Shantotto (needs traced device runs).
- **Projects of their own:** #255, #146, #227, #183, #184, #151, #132, MAKO frame generation, scene / HUD split with FSR 2/3.
