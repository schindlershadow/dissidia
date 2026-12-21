# Rollback Rock Solid Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Online rollback is exact in every mode: 1v1, Group Battle, Teams 2v2 and FFA. Re-simulations with unchanged pads give the same state, no silent splits happen, and the FFA / 2v2 gate passes, so tag rollback can be offered for every mode.

**Architecture:** The rollback restores guest RAM exactly (write journal, `rb_journal.cpp`). Host-side C++ state of the game-module hooks is restored only through hand-kept lists (`ttser::all` in `tagteam.cpp`, `P_host_save` in `rollback.cpp`, `dissidia_pause_host_save`, `dissidia_lockhold_host_save`, the schedule journal in `tagteam_net.cpp`). Every "replay with unchanged pads is not exact" split so far (#224, #228, #233, the F-series) was one more name missing from those lists, added after the fact. The root fix has three parts:
- An audit of every mutable global and every function-local static in the battle-time files.
- Restoring every one classed SIM.
- A checked-in classification plus a CI test, so a new global cannot skip the decision.

`PSPRECOMP_ROLLBACK_STARTDIFF=1` with forced rollbacks (`PSPRECOMP_ROLLBACK_FORCE=7`) is the runtime detector: every re-simulated frame's host record must equal the first pass's.

**Tech Stack:** C++17 game module (`games/dissidia/runtime/`), Python 3 harnesses (`games/dissidia/tools/`: `tagteam_test.py`, `rollback_suite.py`, `mp_fast.py`).

**Spec:** the user's request (19 Dec):
- Get rollback rock solid. Base-test 1v1 and Group Battle first (they worked last release), then FFA and 2v2 (disabled by default last release).
- Fix root causes, not symptoms. Close the GH issues each fix resolves, with a link to its commit.
- Update regressions and harnesses for main's changes.
- Rules: `~/dissidia/rbqa1211/continue_rollback.md`.

## Global Constraints

- Every fix: root cause; an `_OLD` env opt-out that restores the old behaviour; a `tagteam_test.py` or `rollback_suite.py` check that passes with the fix and FAILS with the opt-out.
- No game code in `runtime/src` (`psp_ge.cpp` changes stay generic).
- Experiments build in `~/dissidia/work_rbdev` (own `build/`). The base work dir `~/dissidia/work_rbsolid` is for base and gate runs only.
- Two-copy runs:
  - **Desktop .131:** real display (`~/dissidia/rbsolid/dpar.sh`: `MP_VIDEODRIVER=wayland`); the rollback_suite walk works there.
  - **Host:** at most 2-4 pairs, since its headless render path drops to 3 fps under load. `mp_fast` / `tagteam_test` checks run here.
  - Every run: `PSPRECOMP_CLOUD=0 PSPRECOMP_SPECTATE_DEBUG=1 PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1`.
- Rollback / tag-team input delay stays 0.
- After every step: update `games/dissidia/docs/rollback-qa.md`'s HANDOFF section, commit, push branch `rollback-solid`.
- Commit trailer `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`; no model ids in commits.
- Fixes are built and installed on both the RP6 and the Deck (claims.md first; never the Shield).

## Base results (19 Dec, main d0d57bd9; build `~/dissidia/work_rbsolid`)

| Area | Run | Result |
|---|---|---|
| 1v1 | rollback_suite smoke + net_0 / net_250 / det_force_30v240 / fault_stall5 / fault_peer_leaves (desktop display) | 7 PASS, 1 ERROR (det_force7_30: debug socket timeout at start) |
| 2v2 | tag2_rb_0 / tag2_rb_100 x2 (host) | 4/4 PASS |
| FFA | ffa_rb_0 / ffa_rb_100 (host) | PASS |
| tag rollback | mp_rb_ground_guess (#233) x5, mp_rb_floorq_miss, mp_rb_resync_over_load, mp_rb_late_start, mp_ffa_pending_tagin | all PASS |
| Group Battle | mp_watch_ko_rollback, mp_rb_cutin, mp_rb_hold_guess | desktop: harness walk stalls in the lobby (mp_fast); rerun on host |
| headless host, 12+ pairs | everything | 3 fps render, invalid (not a regression: the 18 Dec build is as slow) |

The default (unforced) runs pass. The splits in the open issues come from forced wrong guesses, where re-simulation exactness matters. The plan therefore targets exactness under `FORCE` / `MISPREDICT`.

## Review Focus

- A human-driven extra spawned in a frame that a rollback then undoes: the pad slot must not keep receiving words (Task 1 test).
- 1v1 hold-L lock-on held across a rollback: it fires on the same frame on both copies (Task 2 test: host records equal).
- FFA with CPU tag-ins plus rapid lock switching under forced rollbacks (#228 recipe): no split in 10 runs (Task 5 gate).
- A forfeit during a re-simulated range: the forfeit must survive the restore (Task 3: forfeit-applied state is never restored).
- A new global added to tagteam.cpp later without a classification: CI fails (Task 4 test).

- (20 Dec) A tag-in on a raised or lowered level with the fighter far from the stage origin: the camera stays above the fighter and does not swing (Task 9 test, spots 20-40 m from the origin).
- (20 Dec) Loading a fighter as a tag-in after several others came and went: the sound heap keeps the free memory it had before minus what the newcomer needs (Task 10 test).
- (20 Dec) A copy on a slow device (Deck) beside fast ones: its frame rate is set by its own cost, not by every remote input change (Task 11 measurement).
---

### Task 1: Stream pad binding journalled with the driver schedule

**Files:** Modify `games/dissidia/runtime/tagteam_net.cpp` (`SchedChange`, `sched_note`, `sched_revert`). Test: `games/dissidia/tools/tagteam_test.py` `check_mp_rb_streampad`.

**Interfaces:** Produces `SchedChange{seq, stream, before, pad, ctrl, gen}`. Log `[TTRB] stream N: pad slot X taken back (Y before)`. Opt-out `PSPRECOMP_TTRB_STREAMPAD_OLD=1`.

- [x] Step 1: journal `.pad/.ctrl/.gen` in `sched_note`; restore them in `sched_revert` (done 19 Dec).
- [x] Step 2: Test aid `PSPRECOMP_TTRB_TEST_SPAWN_GUESS=1`: a forced rollback (depth 4) right after the first human-extra `set_stream_pad`, so the revert crosses the spawn. **Dropped (19 Dec):** the tag signature barrier (rb_sig: g_nextra / extras) already keeps rollbacks off the spawn frame, so the journal is defence; forced FFA runs logged 0 "taken back" lines.
- [x] Step 3: Write `check_mp_rb_streampad`: (dropped with step 2)
  - Run: `mp_fast --mode ffa --n 3`, rollback on, with the test aid.
  - PASS when: the log has `pad slot .* taken back`; 0 `[ROLLBACK] check at frame N differs`; NETSYNC mismatches 0.
- [x] Step 4: Run it on `work_rbdev`: PASS. With `--env PSPRECOMP_TTRB_STREAMPAD_OLD=1`: FAIL. (dropped with step 2)
- [x] Step 5: Commit. 980663e0.

### Task 2: 1v1 battle age is rollback state

**Files:** Modify `games/dissidia/runtime/rollback.cpp` (`P_host_save`, `P_host_load`, `P_resim_begin`, `P_resim_end`, `P_resim_post`). Test: `check_mp_rb_age_resim`.

**Interfaces:**
- Host record layout: `[u32 n][tag bytes n][f32 age][lockhold bytes]`.
- Opt-out `PSPRECOMP_ROLLBACK_AGE_OLD=1`.
- Log `[ROLLBACK] battle age A after the re-simulation, L live`.

- [x] Step 1-4 (done 19 Dec):
  - With the fix: 0 STARTDIFF host lines.
  - With the opt-out: 40 lines; `mp_rb_age_resim` FAILs.
  - Both runs: 0 `VERIFY:` lines.
- [x] Step 5: Commit. Add the check to rollback-qa.md. 980663e0, docs 9dcbc8ad.

### Task 3: Restore the host state the audit classes SIM

**Files:** Modify `games/dissidia/runtime/tagteam.cpp` (`ttser::all`, `tdx_save`, `tt_ffa_tag_io`, `retail_assist_note`), plus the files the second pass names. Test: `check_mp_rb_tt_hostexact`.

**Interfaces:**
- Opt-out `PSPRECOMP_TTRB_AUDIT19_OLD=1`: one switch for the whole 19 Dec block.
- A second pass that finds more adds a second block under the same switch.
- Never restored: state written by the lock-step delivery (`dissidia_tagteam_forfeit_apply`, `g_ffout`, `g_sched_forfeit`).

- [x] Step 1: the first-pass SIM names are restored (done 19 Dec):
  - `g_spawn_busy_last/_gen`, `g_cputag`(+`_seat_of_char`, `_gen`, `_call`), `g_retail_assist`(+`_bs`).
  - `retail_assist_note`'s local `last_age` becomes `g_retail_assist_age`.
  - `g_own_seen/_prev/_gen`, `g_cg`, `g_tdx`(+`_gen`), `g_chase_ctl_now`, `g_port_obj`, `g_ffa_tag/_res/_gen`, `g_ffa_actor_pl`.
- [x] Step 2: Second-pass audit: the multi-declared globals and function-local statics (`~/dissidia/rbsolid/audit/e_*, f_*, g_*`). Restore every SIM line the same way. Done 639f8b97 + a third pass over 565 statics (h_static_*).
- [x] Step 3: Write `check_mp_rb_tt_hostexact`:
  - Run: `mp_fast --mode team2` and `--mode ffa --n 3`, with `PSPRECOMP_TTROLLBACK=1 PSPRECOMP_TAGTEAM_FFA_ROLLBACK=1 PSPRECOMP_ROLLBACK_FORCE=7 PSPRECOMP_ROLLBACK_FORCE_HOSTONLY=1 PSPRECOMP_ROLLBACK_STARTDIFF=1`, 120 s.
  - PASS when: 0 `host-side bytes at the start of re-simulated frame` lines; 0 `check at frame N differs`.
- [x] Step 4: Run it: PASS. With `PSPRECOMP_TTRB_AUDIT19_OLD=1`: FAIL. If it fails with the fix, the first differing byte offset names the field (`ttser::W::nm`, `PSPRECOMP_TAGTEAM_STATESIG=2`): classify and restore it, then rerun. PASS with the fix; with AUDIT19_OLD: FAIL (host diffs, and a real check split on team2 copy B at frame 1372).
- [x] Step 5: Commit. 639f8b97.

### Task 4: The classification is checked in and enforced

**Files:**
- Create `games/dissidia/runtime/rb_hoststate.tsv`: the merged audit; columns `name`, `file`, `class`, `reason`.
- Create `games/dissidia/tools/rb_hoststate_check.py`.
- Modify `runtime/CMakeLists.txt` or the existing ctest list (add test `rb_hoststate`); docs `rollback-qa.md`.

**Interfaces:**
- CLI: `rb_hoststate_check.py [--runtime DIR] [--table FILE]`.
- Exit 0 when every mutable namespace-scope global and non-const function-local static in the battle-time files is listed.
- Battle-time files: `tagteam.cpp`, `framerate.cpp`, `input.cpp`, `lockhold.cpp`, `tagteam_net.cpp`, `tagteam_hud.cpp`, `tagteam_fx.cpp`, `camera.cpp`, `hooks_models.cpp`, `comm_battle.cpp`, `netplay.cpp`.
- Every name listed SIM must appear in a save function. Exit 1 with `file:line name: not classified` otherwise.

- [x] Step 1: Write the self-test: a temp dir with a file declaring `int g_new_thing = 0;` gives exit 1 and names it; the real tree gives exit 0. Done as: deleting a row gives NEW + exit 1; the tree gives 0 problems.
- [x] Step 2: Implement it: the same scanner as the audit (multi-name declarations, statics), checked against the table. `tools/rb_hoststate_check.py`, table `docs/rb_hoststate.tsv` (2357 rows).
- [x] Step 3: Run `ctest -R rb_hoststate`: PASS. Changed: a `full_regression.sh` step `rb_hoststate` (it is a python script, no build target).
- [ ] Step 4: Commit.

### Task 5: Harness updates for main and the gate

**Files:** Modify `games/dissidia/tools/mp_test.py` (`MP_VIDEODRIVER`, done), `mp_fast.py` (the desktop lobby stall), `rollback_suite.py` (FFA scenarios: own-session flow after #253, if the walk needs it), `docs/testing.md`.

- [x] Step 1: Find why `mp_fast --mode plain` stalls at the lobby on the desktop display (host passes). Fix the walk, not a sleep. Done f64cfda4: `pick_plain` times each Cross by the `[TTGB] setup screen` state line (now also logged in the plain Group Battle); 2/2 plain runs picked and exited 0.
- [ ] Step 2: Gate on `work_rbdev` with Tasks 1-3 in:
  - rollback_suite `tag2_rb_100` x10 and `ffa_rb_100` x10.
  - The forced recipe of #228 / #224 (`RBQA_ENV='PSPRECOMP_ROLLBACK_FORCE=7;PSPRECOMP_ROLLBACK_FORCE_HOSTONLY=1;PSPRECOMP_NETSYNC_RING=1' --only ffa_rb_0 --repeats 10`).
  - `mp_rb_ground_guess` x5; 1v1 `gate` set.
  - Expected: 0 splits that are not repaired in 10 s, 0 VERIFY, 0 CLOCKSTALL (#230), 0 ge_garbage (#229).
- [ ] Step 3: Every FAIL goes through the systematic-debugging skill: name the first differing word (TTRB_SNAP / ttsnap_diff.py), find its writer, fix it at the root (new Task), rerun.
- [ ] Step 4: Commit.

### Task 6: Release the work

- [ ] Step 1: Full regression `tools/full_regression.sh --work ~/dissidia/work_rbdev --rollback-set all` (desktop or host per load). Compare its FAILs with rollback-qa.md's known flaky table.
  - 21 Dec on 03e021ee (tagteam step = --baseline run separately: 61/62 PASS after reruns, mp_ffa_concurrent_picks check fixed 03e021ee). full_regression.sh --skip pipeline,tagteam: build_all + ctest failed (test targets missing include/ for psp_env_hot.h), rb_hoststate 44 unclassified -> both fixed in 4f24c264. battle PASS, ppsspp PASS. rollback 33/44: no_memory_growth x9 (25-30 MB/min; known step/warm-up class, re-checking), net_30v60_100 fps (A 29.5 min, known mixed-rate), ffa_rb_100 1/10 and ffa_worst 1/1 mp_diverge_pass (battle_clock DESYNC on B at 6439, worst net: 60 % loss) -> rerunning det_force7_30, net_reorder, fault_loss_burst, ffa_worst x3 (rb_re1).
  - rb_re1 (x3): det_force7_30 / fault_loss_burst no_memory_growth 1 of 3 each, net_reorder 3/3. The growth is the old steady ~25-35 MB per 90 s fight (fullreg_1214b det_force7_30: 36.9 MB/min second half, worse than now): not new, not chased here. ffa_worst 2/3: r2 (1850 s) STALLED after a CPU tag-in: at 53.4 s "[CPUTAG] ... fell: its tag-in KAIN comes in", then the lock step crawls (each 5 s window ~3.6 s held on "tag-event", [TTLOCK] "a tag event is in flight ... entrance-io"), 70 % loss to B, the battle age (= lock-step frame / 30) stays 53.47, nothing drawn; it never finishes. Same symptom as #230 -> #230 REOPENED. [CLOCKSTALL] stayed silent: it counts frame ends with the clock unchanged, and the lock step barely delivered frames. Next: which tag-event message is lost and never re-sent (entrance-io wait = the entrance's file read state from B?), and a stall detector on the lock-step frame.
- [ ] Step 2: Build the APK + Deck build; install on the RP6 and the Deck (claims.md); one 2v2 and one FFA device fight with rollback on.
  - 21 Dec 10:50: 338167a5 built and installed on the desktop (`~/dissidia/play_rbsolid/play.sh`, real saves, mods and texture packs linked), the Deck (SD card), the laptop (`Dissidia012_rb\run_rb.bat`; mods bartz-dff / dissidia-dlc copied, `texpacks\d012hd` junction) and the RP6 (APK, adb 192.168.2.41:42691). The device fights are left to the user; next for the agent: #230, #229, seed 233 (handoff list).
- [ ] Step 3: Close each fixed issue with a link to its commit (`gh issue close N -c "Fixed in <url>"`): #233, #224 (closed 20 Dec), #228, then #230, #229, #182 when the gate shows them gone. Update the rest with findings.
- [ ] Step 4: Tag / FFA rollback on by default (Settings > Network > Rollback netcode "All modes"): the user decided (19 Dec) yes, once everything passes AND after the user has tested it on their devices. Do not flip the default before their go.

---

## 20 Dec additions (user matches: desktop + Deck + RP6 on mobile data through the relay)

User reports this day: the group battle stuck at "preparing for online battle"; "desync on tag-in AGAIN, rp6 still thinks kain is in"; the camera goes into the floor
for a moment on a tag-in; the Deck lags (under 15 fps) when another fighter moves; the RP6's screen froze red after many tag-ins; later the fight desynced and the
RP6's graphics went wild. Logs: `~/dissidia/rbsolid/t3` (crash match), `t4` (Deck), `t5` (desync match). Task 6 gains: install every fix below on the desktop,
the Deck and the RP6 (APK `~/dissidia/rbsolid/dissidia_rbsolid.apk`), and close the issues they fix.

### Task 7: A new room starts its own session fresh (done)

**Files:** `games/dissidia/runtime/own_session.cpp` (`Xchg::key`, `stale_x()`, `ownx_tick`, `barrier_own`, the 089080C0 hook). Test: `check_mp_newroom_fresh_host`, `tools/mp_menus.py --newroom`.

- [x] Root cause: the own setup exchange `g_x.done` from the previous room was reused, so the state-9 ready barrier waited for ever. The exchange now carries `psp_adhoc_group_key()` and is reset when the key changes. Opt-out `PSPRECOMP_TAGTEAM_OWNSESSION_GROUP_OLD=1` (fails the check: barrier stall). Commit 69167279.

### Task 8: A tag-in runs on a frame every copy has confirmed (done)

**Files:** `tagteam.cpp` (`g_tmenu_req_F`, `dissidia_tagteam_tagin_due`, `dissidia_tagteam_tmenu_sel`, `dissidia_tagteam_rb_gate`), `tagteam_net.cpp` (`strict` adds `tagin_due`, the `MISPREDICT_TAGIN` aid), `rollback.cpp` (NSW learning in 1/30 slices). Test: `check_mp_rb_tagin_guessed`.

- [x] Root causes: a SELECT tag-in ran in the pass that guessed it (DEFER), the rollback gate never opened without extras (NOEXTRA_GATE), and NSW page learning made 12 ms spikes (NSW_SLICE). Opt-outs `PSPRECOMP_TAGTEAM_TAGIN_DEFER_OLD`, `PSPRECOMP_TTRB_NOEXTRA_GATE_OLD`, `PSPRECOMP_ROLLBACK_NSW_SLICE_OLD`; each fails the check. Commit 0331a9dc. Installed on desktop, Deck, RP6.

### Task 9: The tag-in camera holds still (done 20 Dec, 985241a8)

**Files:** `tagteam.cpp` (`rebuild_begin`: `pre_pos` and `PLACE` right after `FIGHTER_CTOR`; the waiting branch of the rebuild loop: `RebuildJob::cam` written back on the fighter's current lock block; `[REBCAM]` log for the wait and 10 frames after the finish). Test: `check_mp_tagin_camera` (in `--baseline`).

**Interfaces:** Opt-out `PSPRECOMP_TAGTEAM_REBUILD_HOLDPOS_OLD=1`. Log `[REBCAM] rebuild A wait|after N: fighter (x,y,z) spot (x,y,z) camera eye (x,y,z) at (x,y,z)`; `PSPRECOMP_TAGTEAM_REBCAM_DUMP=1` adds the blocks' float words.

- [x] Step 1: Root cause found. The camera records the fighter where the constructor leaves it (the origin: the actor is zeroed) and then moves by however far he jumps. Placing him at the finish (old) or one frame after the constructor (ecf9bdbe) moved the camera the same 20-40 m: under the floor on a lower level (opt-out: eye 8.6 m under the fighter).
- [x] Step 2: The check asserts: fighter within 1.5 m of the spot after the first wait frame; look-at within its first distance + 2 m through the wait and the finish; eye 1 m or more above the fighter.
- [x] Step 3: Place the fighter right after the constructor at `pre_pos` (a parked body at 5000: the start spot `j.x/y/z`); remove the first-wait-frame placement. Run `--only mp_tagin_camera` 3x: PASS (spots far from the origin included). With the opt-out: FAIL.
- [x] Step 4: Regressions `mp_rb_tagin_guessed, mp_ffa_tagmenu, mp_tag_menu, mp_extra_ko_rb, mp_rotate_callin, sp_ffa_tagin`: PASS (20 Dec, c941e7a2 build; `mp_tagin_camera` PASS, with the opt-out FAIL: farthest 10.0 m).
- [x] Step 5: Update tag-team.md (20 Dec entry) and testing.md, commit, push.

### Task 10: The sound heap is not emptied by a tag-in load (Open C)

**Files:** `games/dissidia/runtime/hooks_models.cpp` (`fx_alloc_hook`, `hh_dump`, the free / compaction hooks), `tagteam.cpp` (`load_character`, `voice_banks_load`, the `[SNDREG]` registry), possibly `rollback.cpp` (`eligible_ram`, the sound task windows). Test: a new `check_mp_tagin_sndheap` in `tagteam_test.py`.

**Facts:**
- t5: at t=227.10 `load_character(5)` (Onion Knight) began with 9392256 B free in one block. The SE bank alloc (367664) succeeded, then alloc(290368) found 0 B free, on the RP6 AND the Deck alike; the match desynced at frame 7009 a few seconds later.
- t3: the desktop passed the same load; the RP6 failed with a heap 26368 B different, so the copies' heap histories diverge within a match.
- Offline repro (TEST_TAGIN=5, stalls, JP voices) never failed. The voice-bank block ids matched on both t5 copies (no rewind seen).

- [x] Step 1: Diagnostic, always on and rare: `[SNDHEAP] alloc(size) -> #id blk B: F B free after (largest L), caller C ra R, loading cN` for an alloc of 1 MB or more or one that leaves under 1 MB free; `[SNDHEAP] DUP id #id: N live blocks carry it`; each dumps the chain (`[HHEAP] snd blocks`) for the first 3. Quiet in a normal tag-in run (checked).
- [ ] Step 2: Commit, build and install on desktop, Deck, RP6; set `PSPRECOMP_HHEAP_LOG=1` in the RP6 / Deck env.txt for the user's next match.
- [x] Step 3 (20 Dec, from the seed-117 soak, not a device log): rollback kept the heap header words (0x09B4CF80 / 0x09B4D420 +0..+19) live, so a re-simulated tag-in load's allocations were reverted by LiveKeep: next id back, DUP ids, then `sound heap free 0 KB` and allocs FAILED after the next load. Was: from the first log with `[SNDHEAP] alloc ... free after` under 1 MB or a DUP id: name the allocation that took the heap (caller, size) and why (a size read from the wrong data, an id reused after a rollback restored the control struct 0x09B4CF80, or a block overrun). Systematic-debugging skill.
- [x] Step 4 (20 Dec): rollback.cpp `hhw` (the ten header words follow the journal), `PSPRECOMP_ROLLBACK_HEAPHDR_OLD=1`; the check is `mp_heaphdr` (3-copy FFA soak, seed 117) and not a new tag-in test: PASS with the fix, FAIL with the opt-out (emitters DESYNC, DUPs, sound heap 0 KB, 6 FAILED). Was: fix it at the root with an `_OLD` opt-out; write `check_mp_tagin_sndheap` that recreates the trigger (test aid if needed) and asserts no `[SNDHEAP] ... FAILED` / DUP and free after the load >= free before - 1 MB; FAIL with the opt-out.
- [ ] Step 5: Docs (tag-team.md, rollback-qa.md Open C), commit, push, install.

### Task 11: The Deck's frame rate in online fights

**Facts:**
- The Deck has always been at 30-45 fps online, with or without rollback (14 runs in its logs folder). At fps=60 it is exactly 30.0.
- The battle logic is clock-paced at 30 Hz; a gameplay frame (logic 8-13 ms + waiting 10-14 ms for the render thread) leaves no room for a drawn-only frame before the next tick. A 60 Hz late-tolerance change did nothing (reverted).
- The render thread needs 22 ms per frame on the Deck vs 2.6 on the desktop, and is ~37 % on the CPU (perf: GE list work + interpolation IpFlat / ip_apply ~22 %).
- Desktop, Deck renderer settings: RT reflections + shadows raise the render thread's list time 2.4 -> 3.8 ms and the game's drawsync wait 1.3 -> 2.6 ms.
- The extra drops when another player moves: a rollback re-simulates 1-2 frames at ~6 ms each on top of the frame.

- [ ] Step 1: Deck, Game Mode, a 3-player online fight: RT reflections / shadows / soft off vs on (the user changes the settings). Record `[PERF]` list / drawsync / ge_fps, and `perf record -e cpu-clock -p <pid>` of all threads for 20 s (symbols: the unstripped `~/dissidia/build_rbsolid_deck/psprecomp_runtime`).
- [ ] Step 2: From the profile, name what the render thread waits on in its off-CPU time (`CapPool::wait`, psp_ge_draw.cpp, or `render_queue_wait_for_work`) and fix the largest cost in the generic renderer (runtime/src stays game-free) with an `_OLD` opt-out. Measure on the desktop (Wayland, real display) with the Deck's settings.
- [ ] Step 3: Re-simulation cost on the Deck: 6 ms per re-simulated frame vs 2 on the desktop. Profile a forced-rollback fight (`PSPRECOMP_ROLLBACK_FORCE=7`) on the desktop and the Deck; cut the largest part.
- [ ] Step 4: Docs (rollback-qa.md "Deck frame rate"), commit, install, user test.

**20 Dec finding:** the Deck's under-10-fps fights were not the renderer's waits or the re-simulation. Vulkan had failed on every Deck run since 11 Dec, so the
game ran on OpenGL. The start-up splash's window surface made SDL recreate the window without SDL_WINDOW_VULKAN. Fixed in 23a593be (`PSPRECOMP_SPLASH_VKHINT_OLD`).
The user's Deck run on 23a593be logs `[VKGL] self-test passed`. Steps 1-3 now: re-measure on Vulkan first, and profile only if a fight still drops.

### Task 14: 20 Dec device reports (done)
- [x] Deck tag-in DESYNC at 90 Hz: the loading pass's run-now step call gives the gameplay step (23a593be, `mp_rb_loadstep90`, the first check with 30 Hz logic on).
- [x] A slow host: the game slows down (time sync), and every copy shows a SLOW icon (f5055e12, `mp_net_slowhost`).
- [x] The start disconnect at Cross on Opponent Info. Each side channel now keeps its own 512 unread messages (70d1f759), and the host's netcode choice goes out every
  100 ms instead of on every call (99988638). Both are checked by `mp_net_sidefill`.
- [x] FFA VS card levels by owner (70d1f759, `mp_ffa3_samechar` part 4).
- [ ] The user re-tests on the Deck, RP6 and laptop (99988638 installed on all three).

### Task 15: 20 Dec evening device reports (user: laptop + Deck + RP6, FFA with tag-ins)

- [x] The HUD of a machine that drives an extra: the own panel had no portrait star frame, assist gauge or EX gauge frame ("almost like everything is shifted";
  the Deck on 20 Dec, the RP6 now). The widgets' panel test FUN_08A22CF0 answered 0 for both sides once the extra was the local player. It now agrees with the
  layout test (`PSPRECOMP_TAGTEAM_HUDWIDGET_OLD`, check `mp_extra_hud`).
- [x] The 6 Dec acos diagnostic was on by default and filled the RP6 log buffer, so the fight start was lost. Now off by default (`PSPRECOMP_TT_ACOSLOG_OLD`, `mp_extra_hud`).
- [x] Tag-in level: Terra tagged in at her lobby level 1 came in with L100 HP. The tag menu / Tag Duel / mate rebuilds and the KO call-in took the record with no driver set, so
  `owner_record()` returned the side's last block of that char (another player's). `RebuildAs` names the driver on every rebuild path (`PSPRECOMP_TAGTEAM_TAGINBLK_OLD`);
  checks `mp_ffa_tagin_level` (menu) and `mp_ffa_tagin_level_ko` (KO call-in): PASS, FAIL with the opt-out (level 100).
- [x] Tag menu HP bar: the bench's max HP was read after the rebuild (the incoming fighter's), so the bar showed the wrong fraction (`PSPRECOMP_TAGTEAM_BENCHMAX_OLD`:
  9844/1200 in `mp_ffa_tagin_level`).
- [x] Banters play after the "VS <player>" zoom online (user 20 Dec; the host's save: Movie at Battle Start Short). A short intro is only retail's vs shot (camera
  0x7EE from 0.1 s); the hold waited for the human's script 1100 -> 1110, which a short intro never makes. The vs shot holds the flow now, both lengths
  (`PSPRECOMP_TAGTEAM_BANTER_VSSHOT_OLD`); check `mp_short_intro` (the user's laptop save on the host). Every machine plays the host's intro length (B and C too).
- [x] Deck online drops under 30 fps when players MOVE with the analog stick, keyboard 8-way does not (user 20 Dec). The analog heading in the stream word
  (tagteam_net.cpp sample_local) is quantised to ~2 degrees after the view turn, so a held stick changes the word nearly every frame: a misprediction and a
  re-simulation (6.5 ms per re-simulated frame on the Deck) per change. Hysteresis on the sender: the heading stays until the stick turned 8 degrees
  (`PSPRECOMP_TTLOCK_HEADING_HYST`, `_OLD`); check `mp_rb_analog_wobble` (4 degree wobble, 40 ms lag): 9 % rollbacks per predicted frame, 41 % with the opt-out.
  Device confirmation pending.
- [ ] Deck capped at ~60 with the cap at 90 (user 20 Dec): not a cap; frames over 11.1 ms (list 13 ms at ~2.0 GHz online vs 9.5 ms at 2.4-3.1 GHz offline,
  logic +2.2 ms) wait a whole extra vblank (FIFO). Follows from the item above and the game-thread cost.
- [x] RP6 extra HUD still wrong on 9be3deb9 (user 20 Dec): with a short intro the HUD places both panels' widgets at the battle setup, before a member has the
  host's roster (no plan), and only the own panel's again later. The plan is made at the HUD build now (the roster pumped, at most 300 ms;
  `PSPRECOMP_TAGTEAM_HUDPLAN_EARLY_OLD`); check `mp_short_intro` (copy C's [HUDAGREE]).
- [x] Deck online frame rate, render side: the live-list target walk ran on every list after the first rollback (+40-80 % render time). Only old lists and put-back target lines now (`PSPRECOMP_GE_LIVE_WALK_EVERY_OLD`, `mp_rb_gewalk`).
- [ ] Deck online frame rate, game thread side (the rest of the item below).
- [ ] Deck online frame rate: offline 90 fps (logic 2.5 ms, list 9.5 ms), online FFA ~42 fps (logic 7 ms, list 14 ms, drawsync 9 ms) with frames snapping to
  33 ms at the 60 cap, and a jerk when another player moves. Measure what the online fight adds per frame on the Deck (journal / scan / hash / re-simulation
  depth, more fighters) and fix the cost.
- [ ] Laptop (AMD iGPU, Windows): textures turn white after a forfeit, retail menus too (user 20 Dec, video). `[VKGL] image failed`: VMA hit the
  driver's 4096 memory-allocation limit (one VkDeviceMemory per texture, 5000+ live textures). Find what holds the textures (`PSPRECOMP_VK_TEXSITES=1`),
  then make small textures share blocks.
- [x] RP6: no analog movement (8-way only) while the laptop and Deck have it (user 20 Dec). Root cause: the RP6 drove an extra fighter, and only raw[0]/raw[1]
  had heading slots, so an extra's driver walked 8-way. Extra stream pads get slots 2+ (`PSPRECOMP_TTLOCK_HEADING_EXTRA_OLD`), check `mp_extra_analog`.
- [ ] Deck still drops under 30 fps when players move, vsync off did not help (user 20 Dec). The HUD sprite churn fix (7e0f2a7c) is on the devices; waiting for the user's 3+ player Deck test. Tried and NOT shipped: rollbacks taken in the drawn-only passes (p95 19.4 -> 17.7 ms at 90 fps), but it desyncs `mp_rb_loadstep90` (2 of 2) and `mp_soak_teams10` never reaches the fight (git stash "gap-resim default-on", check in ~/dissidia/rbsolid/gap_resim_tagteam_test.diff).
- [x] The host can't see the players' levels; the clients show every player as Lv 1 (user 20 Dec): levels in the beacon, the owner's own adjust (`LVBEACON_OLD`), `mp_ffa_mirror`.
- [x] Two players on the same fighter got the same outfit (user 20 Dec): seat-keyed outfit memo + the outfit from the loaded model (`LOOKSEAT_OLD`, `LOOKMODEL_OLD`), `mp_ffa_mirror`.
- [x] FFA (laptop hosting 3 players) showed retail's Party Select, picked by hand (user 21 Dec): 13420809 dropped the room-host flag when a STARTING room stopped its matching. Dropped only on a room search now (`ROOMHOSTSTART_OLD`), `mp_room_host_leave`.
- [x] BANTER INTRO row not in the FFA battle lobby (user 21 Dec): the FFA tag-row rule hid rows 13+ (`BANTERROWFFA_OLD`), `mp_ffa_tagmenu`.
- [ ] Deck: avg >80 fps now, dips to 32 (user 21 Dec, a99f7b04). Pull the Deck log and name the dip frames.
  - Dips = rollbacks re-simulating 5-6 frames at 6.1 ms each (494 rollbacks / 1991 predicted frames in the user's match). Deck perf (flat): getenv ~4% of the game thread.
  - [x] getenv in per-frame code: ~100k calls/s (PSPRECOMP_XMOD_INTERP_ALL 11.6 M in 2 min). 3390 literal getenv sites read once now (runtime/include/psp_env_hot.h ENV_HOT; names set at runtime excluded), `ENVONCE_OLD`, check `getenv_hot`. Desktop forced FFA: logic avg 2.96 -> 2.47 ms, p95 13.6 -> 11.2, re-sim 4.94 -> 4.74 ms/frame.
  - [ ] Next: the re-simulated frame's own cost (call graphs on the Deck did not unwind user frames; try frame pointers in the Deck build).
- [x] Host lobby setting BANTER INTRO On/Off (user 20 Dec, default On): On = the long intro with banters for everyone, Off = short for everyone. Retail reads the HOST's Movie at Battle Start (save byte 0x08BCCB46: 0 Short, 1 Long, 2 Random) before the setup, so the host holds the byte at BANTER INTRO for its whole session (frame end, menus too); a save write gets the own value (saveguard hook). A short intro now also drops the partners' banters. Checks: `mp_banter_host`, `mp_short_intro` (both saves); opt-outs PSPRECOMP_TAGTEAM_BANTERHOST_OLD / _SHORTBANTER_OLD fail them.
- [x] Two players shown as HOST (user 20 Dec: the RP6 made a room by mistake, picked a mode, left it and joined another room): a room closed after its Mode Select was done never dropped the room-host flag, so the RP6 kept saying "host" in its beacon. Cleared when the room closes; check `mp_room_host_leave` (PSPRECOMP_TAGTEAM_ROOMHOSTLEAVE_OLD fails it).
- [x] RP6 stuck after "A member has disconnected" while it hosted on the Battle Lobby (20 Dec rp6.log: the game kept running, no menu activity after it; the same message on the players screen recovered). Repro: `mp_menus.py --kill C:<regex>` (new).
  Root cause: the net layer closes cleanly (PtpRecv E_DISCONNECTED, adhocctl disconnect), but retail's dialog (FUN_08AB3C10, state 0x131) waits for a confirm and shows no button.
  The port presses OK after 2.5 s (`PSPRECOMP_TAGTEAM_LINKDLG_OLD`), check `mp_link_lost_dialog`. Open: does retail draw an OK prompt that we drop?
- [x] Deck lag only with 3+ players (user 20 Dec: a 2-player FFA has none). Deck log: ~480 new menu-layer textures a second, up to ~3000 when the fps dropped (47778 in one match). Root cause: every new HUD sprite is a GPU texture, and the netcode badge's pulsing halo (every frame), the overhead bars, the lock-on eye and chevron (every frame they moved or pulsed) made new ones. Pulses in 12 steps, the bob in 0.25-unit steps, moving parts drawn relative to an anchor (MenuLayer::anchor, whole-pixel placement out of the key). 3-player movement run: 8-10 new sprites a frame -> 1.0. Check `mp_hud_sprites`; opt-outs PSPRECOMP_MENU_ANCHOR_OLD / PSPRECOMP_NETBADGE_PULSE_OLD / PSPRECOMP_LOCKIND_STEPS_OLD fail it. To confirm on the Deck ([MENUSPR] lines).
- [x] Tag-in HUD: after tagging into Terra the portrait still showed Kain (2-player FFA with tag: no extras, the slot fighter rebuilt; the portrait followed only in a Tag Duel). Now in every mode without extras; check `mp_ffa_tagmenu` (PSPRECOMP_TAGTEAM_PORTRAITALL_OLD fails it).
- [x] Test copies uploaded their desync logs to the report service (a Gotify each): mp_test.py sets PSPRECOMP_AUTO_DESYNC=0 unless the test sets it.
- [x] GE texture cache (256 entries): measured in a 3-player battle with movement ([TEXCACHE] every 600 frames): 0-22 misses, no eviction of an entry used in the last 2 frames. Not the cause; the log stays (PSPRECOMP_TEXCACHE_LOG=0: off).
- [x] HUD layer texture churn: ~10 new sprite textures per tick (animated primitives re-keyed every frame, kept 90 frames): the Deck's 8-13 ms render list in battle (60 fps cap) and the laptop's 4096 VMA allocations (white textures). Fixed in 7e0f2a7c (anchored HUD sprites, stepped pulses; `mp_hud_sprites`: 8.4-10 -> 1.0 new a frame).
- [x] Extras' HP: an extra's big panel shows HP 1000 at full bar (RP6 Kain, host Prishe L57). Root cause: a party-table block counted only when byte +0x3FB (the first ability entry's character, not an id) matched; the extra's main block was dropped and every machine built it from its own save (level, loadout, items). The id is +0x3DE (`BLKID_OLD`), check `mp_extra_level` (max HP and record hash equal on every copy).

### Task 12: The stall at match start (done, 783a27fd)

- [x] Step 1 (cause: the non-sim write tasks 0885C348 / 088D15BC copied and diffed all 56 MB of user RAM around each of their first 120 calls under the journal engine, which does not need it): Deck t4: ~5 s of 65-80 ms logic frames at the fight start, while `[ROLLBACK] by-design differences learned from the state after frame 349` runs; 7 of 12 samples in guest FUN_08889ED4. Find what that function waits for and why the learning pass takes 367 ms.
- [x] Step 2: no full-RAM nsw learning under the journal (`PSPRECOMP_ROLLBACK_NSW_JM_OLD=1` = old); check `mp_rb_start_stall` PASS again on c8e47da8 (20 Dec). Device confirmation pending (the Deck has been offline).

- [ ] 21 Dec (user, 3 humans + 3 CPUs FFA, "the game became unwinable because laptop never got their tag-in to spawn"): laptop and RP6 both Kain + Terra on one side; the laptop's slot fell, `comms_next_entry` credited the RP6's live Kain to the laptop's fielded Kain row, so the laptop's Terra row waited for ever and the slot went "out for good" with a reserve left (battle never ends). Fix: a live extra counts for its driver, the slot fighter for its stage row (`PSPRECOMP_TAGTEAM_ONSTAGEOWNER_OLD`), check `mp_ffa_tagin_mateside` (3 mirrors + 3 CPUs, KO at 9 s).
- [ ] 21 Dec (user): "the lobby would not allow me to add 2 cpus, it was only 1 or 3" / "5 seats should be fine in FFA": ADD CPU TEAM skipped five seats. Now only the Teams mode skips five (`PSPRECOMP_TAGTEAM_FFA5_OLD`), check `mp_ffa_five`.
- [ ] 21 Dec (user, same match: "lots of lag and slow"): rollback WAS on (host's choice rollback; the Deck, being slowest, never had to predict: 2 predicted frames); the Deck was the slowest copy, game logic ~30 ms/frame with 6 fighters alive (8 ms with 2-3 left), later render list ~22 ms + drawsync ~15 ms with the GPU reading 200 MHz; every copy waits on the slowest one. Profile the per-fighter logic on the Deck (perf, 6-fighter FFA) and the render list cost; the [ROTATE] "off for" line logged every frame per extra (25k lines) goes too. Desktop 6-fighter single-player profile (21 Dec): logic p95 6.5-7.7 ms vs 3.3 ms with 2; our out-of-bounds guard's compass sweeps (FUN_0889DDBC, tagteam.cpp oob tick) are ~1/3 of the fight logic (OOB_OFF: p95 8.4 -> 6.6 ms; the 0889DDBC share 4.3% -> 0.7%); OOB_BUDGET=2 changed nothing: it counts sweeps made inside the fighter loop, but since 30 Nov the sweeps are queued and `oob_jobs_run` runs one per tick, so the budget never trips (dead knob); the guard costs one 150 m stage sweep per tick (~1 ms desktop) while a cell is queued. The rest is spread thin (bone matrices 089A/089B scale linearly). Deck settings: RT reflections + shadows (soft), HDR, render_scale 2, post_aa 2: 35 passes/frame vs 19 in tests, render list 23 ms on the Deck vs 3 ms desktop (6 fighters); RT's share on the desktop RX 7900 (6 fighters, 90 fps, remote headless): plain list ~10.5/8.8 ms after a ~30 ms shader warm-up, RT on ~10.3/8.9 ms, so RT adds no clear list cost there; the Deck's 22 ms list needs a Deck profile (render_scale 2 / HDR / its 2.3 GHz CPU are the suspects). Deck profile (21 Dec, single-player 6-fighter FFA, the user's settings, Vulkan on gamescope :1, perf cpu-clock:u + unstripped symfs; ~/dissidia/rbsolid/deckprof): game logic ~4 ms/frame (so online the 30 ms 'logic' was the wait for the slowest copy); RT reflections + shadows on: render list 17.5 ms, frame 22 ms (~45 fps); RT off, nothing else changed: list 9.7 ms, frame 11.3 ms (~88 fps). [RTCPU]: capture 3.7 ms/scene on the render thread, nearly all of it 924 skinned (fighter) draws per scene; the 6 capture workers (CapPool: rt_emit / fighter_emit / decode_poscolor) each ~6% of the samples. So the 6-fighter Deck lag is the RT scene capture's CPU cost per rendered frame, and online every copy waits on the Deck. (Headless offscreen falls back to GL: not representative.) OOB stale-job drop (sp_oob_stale): 0.44 -> 0.39 sweeps/tick, small. Deck follow-ups (same fight): CAPTURE_THREADS=3 list 16.2 ms, =2 16.6, CAPTURE_LAG=1 16.9 (vs 17.5 at 6 workers): the render thread does not wait on the workers; GPU 5.6 ms/frame with RT vs 2.9 without (not GPU-bound); per frame (same frame count) the render thread does ~5 ms more with RT, spread over fx_track, rt_persist_reuse, lod_slot, rml_capture, memcpy/bcmp (0.2-0.4 ms each) plus SMT contention from the workers on 4 cores: no single hot spot. Cheapest real fix for the user now: RT reflections/shadows off on the Deck for 5-6 fighter matches (~88 fps vs ~45). An RT capture-cost project (fighter capture at the logic rate under logic30, fewer passes per fighter) is open. Next: make the guard cheap (fewer sweeps per fighter, cache by cell across ticks), measure on the Deck. Measured 21 Dec after the stale-job drop (ffa4 with call-ins, 90 s, OOB_STATS): oob_tick 0.04-0.32 ms per tick on the desktop (0.04-0.42 sweeps/tick, 0 line sweeps), so ~1 ms on the Deck against ~4 ms of logic: no longer a main cost. The online slowness is the slowest copy's render settings (RT capture); the SLOW icon now names that copy (056e9afc).
- [ ] 21 Dec (user, correcting me): the laptop item was never his 1000 HP: it is the tag-in menu's HP bar, whose max was not the fighter's real max, so a full-HP member showed as low. Fixed 20 Dec in 4e4fbcdb (the bench bar keeps the outgoing fighter's own max HP, `PSPRECOMP_TAGTEAM_BENCHMAX_OLD`, check `mp_ffa_tagin_level`), on every device since d5bb2672: waits for the user's device confirmation.
- [x] 21 Dec (user): the Deck player's moves are invisible (Terra, late in a long 6-fighter match). Lead: [MODELS] heap 0x09944510 (a persistent manager heap load_character draws from) alloc FAILED at t=464 s after ~14 mid-battle loads; [MEMSUM] now prints the three manager heaps. Maybe #225. FIXED: retail MODEL_MANAGER heap (0x39400, ~20 KB free after a tag setup) made over a region-2 block +0x18000 (MGRHEAP_OLD; sp_mgrheap_room). Device confirmation pending.
- [x] (cause: the RP6's own RT settings) 21 Dec (user): with RT off on the Deck the match is still slow: the Deck and the laptop wait ~40 ms/frame (own work ~10 ms), so the RP6 is now the slowest copy; its log is needed (not on adb / LAN at .53). **Log pulled over the debug port (RP6 at 192.168.2.41, pull_log.py): the RP6 still has VK_RT=1 + VK_RT_REFL=1, render scale 4, SSAO on: render list ~28-30 ms/frame (6 fighters), ~29 fps, logic ~7 ms. The RP6's ray tracing is the bottleneck; told the user (their setting).**
- [x] 21 Dec (user): skill rules OFF (no equipment) but some fighters still have equipment (4af67ab7: the Opponent Info page showed unfiltered records; the battle was right; check mp_oppinfo_rules); fixed long ago, back now (regression). Likely extras / tag-ins built from records with equipment.
- [x] (4af67ab7, check sp_floor_moved; device confirmation pending) 21 Dec (user, MAJOR): on a stage that changes form mid-battle ("omega"), players can be left outside the map or tag in outside it; the RP6's player and a few CPUs ended up completely outside. Get the device logs, find which positions / OOB guard / tag-in spawn ignore the stage change, fix + check.
- [x] 21 Dec (user): the in-game network status icons (slow, delay, ...) get a blame line under them, naming the copy that causes it (e.g. the slowest peer by its own work ms / the one the others wait on), so the players know whose machine it is. Needs: per-peer own-work / wait figures in the netcode's peer messages (battle-irrelevant, display only), the icon text drawn under the icon. DONE without a protocol change: names from local held passes / time-sync slips (BLAME_OLD; mp_net_slowhost).

- [x] 21 Dec (user, Deck): "my kain tagged in and a cpu AI took it over then there was a desync": the rebuilt slot counted itself on the stage and skipped its own row (4af67ab7, check mp_ffa_bench_return).
- [x] 21 Dec: branch code review: 4 fixes (mod-pack co-receivers, TM battle number, heading slots per battle, spot lookups), 2 not bugs, 2 nits open (rollback-qa.md).

- [x] 21 Dec: #230 root cause fixed (tag clock during a pause without slot 0's tick; sp_pause_hitstop). ffa_worst repeats before closing.
- [x] 21 Dec: #229 root cause fixed (ge_walk went past no FINISH; ge_stale).
- [ ] 21 Dec: seed 233: (a) jobs read before the host's roster, (b) freed graphics entries held back: both fixed; 10-copy soaks on the desktop pending.
- [x] 21 Dec: ffa_worst split at frame 1502 (fixed, ffa_worst 4/4): a fallen player's last words that arrive after he left the stage are ignored (word_unused asks "out now", not "out then"); check mp_rb_out_lastwords.
- [x] 21 Dec: an extra's first tag-in freed his own damage / gauge blocks while in use (memory corruption, [BADHDL]): fixed, check `sp_tagin_xcopies`.
- [ ] 21 Dec: `emitters` split: ffa_rb_100 1/10 (frame 8151) and seed 233 v233/new3 (frame 3482), with garbage calls from an extra's damage handler state ([BADHDL]). Repeats with the tag-in fix pending. On bcca509b (with the tag-in fix, desktop `d229/rb100`): 2 of 10 split (r1 at 484, r9 at 2506), so the tag-in fix is not the cause. On 4b001f24 with TTRB_SNAP/POOLLOG/MAGI_LOG/FXREC_LOG tracing: 12 of 12 PASS on the desktop (no split; the tracing may change timing). Still open, rerun untraced on the next build. Next: snapshots of both copies around the split.
- [x] 21 Dec: #225 suite memory growth: debug-socket client threads never released (check `debug_threads`).
- [ ] #225: measure several rematches in one session on the RP6 before closing it.
- [x] 21 Dec (user): the RT capture cost is tabled: issue #255 has the measurements and ideas.
- [x] FIXED (sp_tex_reuse, TEX_REUSE_OLD): 21 Dec: #225: texture storage churn: evicted storage reused, soak 11 vs 24-30 MB/min.
- [x] FIXED (mp_snd_prelink, SNDPRELINK_OLD): 21 Dec evening (user, Deck): Kain tagged out and back in: wrong sound effects, lag. Banks registered twice (watch before the link).
- [ ] 21 Dec evening (user, same match): CPU Yuna's (char 28) moves show no effects and do no damage. Her attacks run ([HOMING] scripts 100-102, 10076); effect packs placed at 151.9 s; one of her banks had no registry slot until 181 s. Cause not found.
- [ ] 21 Dec evening (user, Deck on 03e1dc46, not to be fixed yet): one of Terra's moves is invisible again: her air wind HP attack (Tornado). Terra was tagged in by the tag menu at 45.6 s (Kain -> Terra, slot fighter 09CF00B0); no alloc FAILED, heaps fine (MODEL_MANAGER 223200/332800, 16 KB 16920/49152), her effect pack placed (handle 25). First Deck match with the texture storage reuse (2938f751): suspect it first (A/B on Vulkan: `--env PSPRECOMP_RENDERER=vulkan` with and without `PSPRECOMP_TEX_REUSE_OLD=1`). Log: ~/dissidia/rbsolid/dev1221t/deck.log.
- [ ] 21 Dec evening (user, RP6 on 03e1dc46, not fixed yet): "the RP6 screen is going crazy" once Firion tagged in: debug-socket screenshots show only the HUD over a white, black or inside-a-crystal view. RP6 log (~/dissidia/rbsolid/dev1221t/rp6.log): at 310.43 s the RP6 player's fresh tag-in Firion (extra 09DA12C0, char 3) becomes its local player ([LOCALPL] slot fighter 09CE9E90 -> extra 09DA12C0), the camera slot / manager hand-back to the extra's lock block runs ([TAGTEAM] camera slot 09AE9340 ... when the extra starts), then [CAMNAN] SetEye got NaN; Firion stands at his call-in spot (-6,0,4) in script 1 from then on. Start at the camera hand-back for an extra that becomes the local player.
- [ ] (Terra item above) Deck recording tool: ~/dissidia/rbsolid/deck_watch.py SECS FPS (debug-socket screenshots, Deck-local, pulled to ~/dissidia/rbsolid/deckwatch). Correction (user): the 21 Dec recording (~/dissidia/rbsolid/deckwatch, 466 shots over 90 s) shows the Tornado cast 10+ times (e.g. shots 00003-00008): Terra jumps, her hand glows, no tornado is drawn, and the foe's HP stays at 668 through every cast, so the move also does NO damage (not just a missing texture: suspect the move's effect object is never spawned, like Yuna's item, before the texture reuse). The [HOMING] lines log only some casts, so they cannot be used to find casts. Air HP scripts seen: 10010, 10031, 10091-10096. The Vulkan A/B of the texture reuse (NVIDIA, sp_tex_reuse) reused storage with no visible fault, but its shots do not show Terra's Tornado.
- [ ] 21 Dec evening (user, same match): Deck under 30 fps with RT off: logic time grows through the match (PERF logic avg 12.8 -> 37 ms). 2074 `camera foe X -> X` lines: the camera foe of the Deck (an extra) is written every frame from the slot human's foe (= the Deck's own Kain): use the local fighter (check rollback safety first).
- [x] 21 Dec (user): desync in a full FFA (Deck / laptop / RP6): Windows read DLC files from byte 8 (check `win_pread`).
- [x] 21 Dec (user): CPUs fight before the banters / intro are over in a full FFA: the partners' hold ran out at 12 s (check `sp_ffa_vshold`).
- [ ] 21 Dec: the user plays a full FFA laptop + Deck + RP6 on the new build: no desync, nobody acts before the fight starts.
- [x] 21 Dec (user, the match that desynced): after leaving it because of a disconnect the "Rollback Netcode" HUD stays on the screen. Fixed: a resync patched memory of another layout over this copy's objects, so the fighters were never destroyed and the tag state never dropped. Such a resync is refused now, and the menu drops a leftover state (`mp_rb_layout_split`).
- [x] 21 Dec (user, same match): leaving the Group Battle menu after that gives a white screen (Deck and RP6); the RP6 then crashed to its home screen. Same cause, same fix; white screen itself not shown on the devices again yet.
- [x] 21 Dec evening (user, full FFA on 4b001f24, laptop host + Deck + RP6 + CPUs): after the user's tag-in to Terra some of her moves (Holy) showed no effects; the same for the CPUs' later tag-ins. Logs `~/dissidia/rbsolid/dev1221e`. FIXED: regression of the MODEL_MANAGER move; the 16 KB manager heap inside it was no longer enlarged and filled (`heap 0x0B8A2C50 alloc FAILED`). `PSPRECOMP_TAGTEAM_SMALLMGR_MOVED_OLD`, check `sp_mgrheap_room`.
- [x] FIXED (sp_exb_field_view; opt-outs EXBFIELDCAM_OLD, EXBFIELDNEXUS_OLD): 21 Dec evening (same match): a CPU Feral Chaos (char 32, extra) did his EX Burst on a CPU Garland (char 1) at 111.6 s; everyone else's screen "went crazy" (screenshot: white world, HUD only). On the Deck the burst stayed in sub-stage 2 for 31 s until the burst-chance hold ran out at 145.2 s; three fighters fell under the floor.

### Task 13: The other open items

- [x] The extra fighter starts with no target and needs L twice (user, RP6): `mp_extra_lock_ffa` PASS on c8e47da8, FAIL with `PSPRECOMP_TAGTEAM_XLOCKSTART_OLD=1` ("no L press of the extra was spent on clearing a start override"), 20 Dec.
- [x] Soak harness: a hung or stalled copy fails the soak (`STUCK`, rc 3); the soak copies run with the rollback watchdog (20 Dec t10, seed 202: copy E hung at frame 1021 and the soak said CLEAN). Not reproduced in t10d (same seed: CLEAN, 8 tag-ins a copy); the desktop loops seeds 202-205 to catch it.
- [x] A mid-battle KO's finish (phase 4) ended the rollback engine on one copy while the fight went on (forced FFA splits). The engine now treats the mid-battle finish as fight time (`PSPRECOMP_TTRB_MIDFIN_OLD=1` = old); `mp_rb_midfin` PASS, FAIL with the opt-out (7d6e919e, 20 Dec).
- [x] 10-copy rebuild timing: a rebuild finished at a different frame on a copy whose files came in late (w212). The lock-step now waits for a due rebuild's files (`PSPRECOMP_TTLOCK_REBUILD_HOLD_OLD=1` = old); `mp_rb_rebuild_slow` PASS, FAIL with the opt-out (7d6e919e).
- [x] The game-thread spin in big fights: in a tag-in's destructor, the pool record walk FUN_089AB62C; pool 2's records live in the VRAM texture heap, which a rollback did not undo. VRAM texture heap undo on by default (`PSPRECOMP_ROLLBACK_VRAM_OLD=1` = old); 10-copy soaks are the check (0/7 vs 3/10 spun).
- [x] 10-copy block600 (actor+0x6F0): an extra's assist spawned in a re-simulated pass with guessed words, a late word rolled back across it. Assist changes wait for real words (`PSPRECOMP_TAGTEAM_XAS_HOLD_OLD=1` = old); `mp_rb_xas_hold`.
- [x] Relay: recover a dropped link; report the LAN address, not the router's, for players on the same LAN. 21 Dec: LAN address preferred + 0.0.0.0 INTRO fixed (5f3a6e54, mp_direct_lanpref); drop recovery already worked: net_pause_test.py --case reconnect --net internet PASS (12 s drop, paused + restored on both, NETSYNC 0).
- [ ] Spectate camera jitter.
- [x] 1v1: both copies agree on the netcode before the fight (rollback only when both want it; `fault_rb_off_one` PASS, FAIL with `PSPRECOMP_NETLINK_AGREE_OLD=1`, 20 Dec).
- [x] A guest's `ffao_tick` state left from the room before (agent finding with `--newroom`): cleared on a new battle group (`PSPRECOMP_TAGTEAM_FFAO_GROUP_OLD`, check `mp_newroom_fresh_host`).
- [ ] #230, #225: reproduce on this branch, fix or close.
- [ ] Seeds 233 (DESYNC at frame 2207, extras hash) and 234 (STUCK: whole 5 s waits on ABCDFGHIJ) of the 10-copy teams soak (mp_soak3.py --n 10 --mode teams --lagged 4,9 --secs 180), 21 Dec 00:06, on a build before the rebuild-on-guesses fix (seeds 228-239 clean after it). 21 Dec: re-running both on 056e9afc on the desktop (out reg_remote_rbsolid/out/s233, s234). Seed 233 on 056e9afc: DESYNC again (copy J, frame 4601, fighter0.block500): still open, rerun with NETSYNC_RING=1 (out/s233r). Seed 234 on 056e9afc: CLEAN. s233r CLEAN; s233r1 DESYNC at frame 1144 (host A alone differs, lock-step at that point, resync fixed it in 16 frames): first hashed split extra2 pos.y; already split in the ring at 1142: the extras' +0x3D8 float (A 1.2 / 1.0 vs 2.7 / 2.5, always 1.5 apart, on 3 extras) and camera manager +0xC880 (a code pointer, 08B9170C vs 08B91B4C). s233r2, r3 CLEAN (1 of 3 split). Next: MEM_WATCH on extra2 +0x3D8 (0x09D4ED68) on copies A (host) and B, to find the writer that differs on the host (desktop out/s233w1..3, stops at the first DESYNC). s233w1 CLEAN; s233w2 DESYNC at frame 4492, fighter1.block300 (the watch address was not the extra in that run: heap moved). Again the host alone: fighter1 +0x374 / +0x5D4 (colour FF7B7B7B vs FF787878), +0x5C8 (28.0 vs 0), +0x5CC (2 vs 3), and in both splits camera manager 0x09AE8C70 +0x880 = 0x08B9170C on the host vs 0x08B91B4C (a data record past the overlay text, 0x440 apart) on all 9 others. Next: MEM_WATCH 0x09AE94F0 (static) on host + one client (out/s233c1) to find what picks the host's record. s233c1 (CLEAN): +0x880 is set once at battle start by FUN_08B3BA40 -> FUN_08B41AD0(cam+0x878, FUN_088F47E0(7) != 0), a per-copy save option: a constant per-copy difference, also in clean runs, so not the cause. s233w2's split (frame 4492) is 2 frames before a tag-in (4494). Next: TTRB_SNAP=1 on host + one client (out/s233s1..4, stops at the first DESYNC), then tools/ttsnap_diff.py. s233s1 DESYNC at 4357: the only hashed word apart is fighter1 +0x384 bit 0x800000 (the BREAK bit, docs rollback-qa.md 'The BREAK bit, decompiled'), set on the 9 clients at 4357 and on the host one frame later; equal (0x200) in every snapshot up to 4354, fighter actors otherwise equal (no non-pointer word apart), dt 2.0 on both, equipment records (+0x310) equal. Same class as 12 Dec r2 / #224 (b). Next: TTRB_WATCH=1:384 + MEM_WATCH_MASK=00800000 on host + client (out/s233b1..4) for the frame and path of each set. s233b1 CLEAN; s233b2 DESYNC of another kind: at frame 3347 slot 1 is rebuilt (tag-in, char 24, loading barrier: file IO) on every copy on the same frame; the hashes split into two groups (B C G H I vs A D E F J) on fighter1.block800, yet the [NETDUMPX] words of block800 at 3347 are equal on all copies -> the hash and the ring capture saw different moments of a frame with a file load (hash taken mid-rebuild on some copies?). From 3348 copy I's fighter1 body.x reads 0 to the others, and I's resync GAVE UP ("a file load ran after its frame", then no answer for 10 s). BREAK-bit watch: set/clear frames equal on A and B in this run. Next: where the NETSYNC hash is taken relative to the rebuild's file load (netplay.cpp hash vs ring_capture), and why I's body stays 0 / the resync to I gives up.
- [ ] Spectate camera (user video 20 Dec, "jumps between two views"): sp ffa4 human KO'd at 15 s, CAM_EYELOG + ENTRCAM_LOG (~/dissidia/rbsolid/specjit2): during a CPU's warp-in the look-at snaps 27 m to the entrant in one update, holds 0.2 s, snaps back at the pose, then eases into the entrance shot (lines 8877 / 9150). Next: name the writer of that look-at during the warp-in (retail appear camera vs ours) and ease it / keep the watched view.
- [ ] #229 on this branch: forced ffa_rb_0 x4 (~/dissidia/rbsolid/f5a) 4/4 PASS, 0 lists into data, 0 [CLOCKSTALL]: #229 closed with links to 81efd4ad / 846980b5 / 98a20d3b (21 Dec). REOPENED 21 Dec: desktop f230b r4 (1 of 12 desktop runs on 056e9afc) still had one list run into data ([GE_GARBAGE_END] list 0x0989D000, pc 0x20872E6C, a state-only re-simulated list) after 9 [GE_STALE_SKIP] JUMP/CALL skips: contained (no stall), but the guard does not cover every case. Trace (run_A.log): the state-only re-simulated list 0x0989D000 CALLed 0x20872E3C (window B, the model pool) from 0x098B3064; the walk saw a RET at 0x20872E5C (and still does after the fault: [GE_WALK_WHY] R at 0x20872E5C), yet the GE ran on to 0x20872E60 (unknown 0x5A, 0x52, 0xED). Same bytes for both, so the bytes changed between the walk and the run: lead = the re-simulation (running at that moment) rewrites the model block while the GE thread runs a state-only list that CALLs into it. Next: confirm with a write watch on 0x20872E5C during re-simulations; root fix candidates: state-only lists skip CALLs into blocks the running re-simulation writes, or run after it. #230: 0 freezes / CLOCKSTALL in f230 + f230b (12 desktop runs), already closed.
- [ ] #230 (CPU tag-in clock freeze, seen only on the desktop, 2 of 12): 0 of 4 forced host runs; needs desktop forced runs before closing.
- [ ] Re-run `mp_pack3_corec` and the `mp_rb_agree` opt-out; read the f230 results; close #224, #228, #229, #182 if clean.
