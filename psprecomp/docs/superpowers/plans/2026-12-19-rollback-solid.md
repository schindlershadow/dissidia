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

- [ ] Step 1: Find why `mp_fast --mode plain` stalls at the lobby on the desktop display (host passes). Fix the walk, not a sleep.
- [ ] Step 2: Gate on `work_rbdev` with Tasks 1-3 in:
  - rollback_suite `tag2_rb_100` x10 and `ffa_rb_100` x10.
  - The forced recipe of #228 / #224 (`RBQA_ENV='PSPRECOMP_ROLLBACK_FORCE=7;PSPRECOMP_ROLLBACK_FORCE_HOSTONLY=1;PSPRECOMP_NETSYNC_RING=1' --only ffa_rb_0 --repeats 10`).
  - `mp_rb_ground_guess` x5; 1v1 `gate` set.
  - Expected: 0 splits that are not repaired in 10 s, 0 VERIFY, 0 CLOCKSTALL (#230), 0 ge_garbage (#229).
- [ ] Step 3: Every FAIL goes through the systematic-debugging skill: name the first differing word (TTRB_SNAP / ttsnap_diff.py), find its writer, fix it at the root (new Task), rerun.
- [ ] Step 4: Commit.

### Task 6: Release the work

- [ ] Step 1: Full regression `tools/full_regression.sh --work ~/dissidia/work_rbdev --rollback-set all` (desktop or host per load). Compare its FAILs with rollback-qa.md's known flaky table.
- [ ] Step 2: Build the APK + Deck build; install on the RP6 and the Deck (claims.md); one 2v2 and one FFA device fight with rollback on.
- [ ] Step 3: Close each fixed issue with a link to its commit (`gh issue close N -c "Fixed in <url>"`): #233, #224, #228, then #230, #229, #182 when the gate shows them gone. Update the rest with findings.
- [ ] Step 4: Tag / FFA rollback on by default (Settings > Network > Rollback netcode "All modes"): the user decided (19 Dec) yes, once everything passes AND after the user has tested it on their devices. Do not flip the default before their go.
