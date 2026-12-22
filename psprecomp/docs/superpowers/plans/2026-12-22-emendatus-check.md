# Emendatus Check and Online Hang Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The full regression shows that Emendatus installs, runs one offline fight, and plays one basic online 1v1 (rollback on) and one basic online 2v2 in sync; and the causes of today's failures are proven.

**Architecture:** Three checks in `tagteam_test.py` (`sp_emendatus`, `mp_emendatus_1v1`, `mp_emendatus_2v2`), so `full_regression.sh` runs them in its `tagteam` step. They reuse `fast_start.py`, `mp_fast.py` and `mp_diverge.py`. The cause is tested first with switches that already exist, not with code changes. Work stops for the user's decision before any fix.

**Tech Stack:** Python 3 harnesses (`games/dissidia/tools/`), C++17 game module (`games/dissidia/runtime/`, read-only until Task 5).

**Spec:** `~/dissidia/emendatus_handoff/PROMPT.md`, plus the user's additions of 22 Dec: a basic online 2v2, and the 12.5.26 patch as the latest.

## Global Constraints

- Branch `emendatus-check` (from `rollback-solid` 552734e5), worktree `~/code/dissidia-emendatus`, work dir `~/dissidia/work_emendatus` with its own `build/`. Never write in `~/code/dissidia-rbsolid`, `~/dissidia/work_rbsolid*` or `~/dissidia/rbsolid`.
- Every run: `PSPRECOMP_CLOUD=0 PSPRECOMP_NO_SAVE=1 PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1`, under `nice`. No `cloud.ini` in the work dir.
- At most 2 of our game pairs at once, and 4 on the host counting other sessions (`ps -eo args | grep -c '[p]sprecomp_runtime'` / 2). On 22 Dec at planning time the other session used all 4.
- The patch and anything made from it are never committed.
- No patch on the machine: the check says `SKIPPED`, also in the run's summary.
- **No fix before the user agrees to it** (Task 4).
- Commit and push the branch; no pull request.
- Paths below are relative to `psprecomp/games/dissidia/`. `$X` = `~/dissidia/emd` (all run output).

## What the reading already shows

Read from the five handoff logs and the mod's files, all 11.18.26. No game was run.

| Fact | Evidence |
|---|---|
| State `-1` is our own fallback, not a game value | `runtime/tagteam_menu.cpp:1890` prints `0xFFFFFFFF` when the pointer `M` is not in `0x08800000..0x0A000000` |
| With the mod, the setup screen is outside that range | `102B1F40` in t1, t3, rb0 and ext; `09E4xxxx` in runs without the mod |
| It is there because our "fixed layout" of the model heaps never happens | With the mod: `model file heap ... at 0x10000000`. Without: `fixed layout: ... model file heap ... at 0x09B90000` |
| The mod replaces the call our hook waits for | EBOOT `088667F4`: `jal 0x0888204C` (hooked in `hooks_models.cpp`) becomes `jal 0x089CB080` (the mod's code); `0886671C` also raises the pool from `0x780000` to `0xA80000` |
| The fast start has the same kind of limit | `okp()` at `tagteam_menu.cpp:252` stops at `0x0C000000`; `fb_app_frame` then never sees state 16 |
| The online hang comes after the battle overlay loads and before the copies link | t3 and rb0 have `OVL_BATTLE` lines and no `[NETLINK] linked` |

**Hypothesis H1:** the misplaced heap causes the `-1` state and the fast start's stop. **H2:** it also causes the online hang. H2 is weaker: the 19 Nov build logged no such heap and still never linked, so a second cause is possible.

## Review Focus

- **No patch, or no save, on the machine:** SKIPPED with the reason, never PASS or a crash (Task 2, Step 1).
- **Two patches with unpadded dates** (`Emendatus9.1.26`, `Emendatus12.5.26`, `Emendatus1.2.27`): the newest date wins, not the last by name (Task 2, Step 1).
- **The mod silently off** (failed import, wrong folder): the fight would pass without testing anything, so every copy must log `[XMOD] emendatus: on` (Tasks 2 and 3).
- **The battle starts but nothing is compared:** `mp_fast.py` exits 0 without lock-step statistics, so the check needs a minimum frame count (Task 3).
- **Rollback silently off:** the 1v1 must see `[ROLLBACK] rollback netcode on` on both copies (Task 3).

---

### Task 1: Work dir, build and baseline

**Files:** none in the repo.

**Interfaces:**
- Produces: `~/dissidia/work_emendatus`; `$X/mods1118` and `$X/mods125` (11.18.26 and 12.5.26, installed by this build); `$X/ms0` (copy of `~/dissidia/emendatus_handoff/ms0`).

- [ ] **Step 1:** Make `~/dissidia/work_emendatus`: the same symlinks into `~/dissidia/work` as `work_rbsolid`, real copies of its `analysis*.grafted.json` and `ms0/`, no `build/`, `output/` or `overlays/`.
- [ ] **Step 2:** Run `nice tools/pipeline.sh ~/dissidia/work_emendatus --skip-analyze` from the new worktree, in the background. Expected: exit 0 and `build/psprecomp_runtime`; `CMakeCache.txt` names `dissidia-emendatus`.
- [ ] **Step 3:** Install both patches with `PSPRECOMP_XMOD_IMPORT`. Expected: exit 0 and an `emendatus/mod.json` each, with versions `11.18.26` and `12.5.26`. If 12.5.26 is refused, record the `[XMOD_IMPORT]` lines as a finding and go on with 11.18.26.
- [ ] **Step 4:** Controls without the mod: `fast_start.py 1v1`, `mp_fast.py --mode plain`, `mp_diverge.py --same --mode team2 --net lan`. Expected: all pass. A failure here is not the mod's, and is settled first.

### Task 2: Offline check `sp_emendatus`

**Files:**
- Modify: `tools/tagteam_test.py` (check, `ext` table in `run_check()`, default names in `main()`, `KNOWN_FAIL`, summary)
- Modify: `tools/full_regression.sh` (the `grep` after the tagteam step)
- Test: `tools/test_emendatus_check.py`, added to `.github/workflows/psprecomp-pr-check.yml` beside `test_xdelta_mod.py`

**Interfaces:**
- Produces:
  - `emendatus_patch(folder: str) -> str | None`: newest by (year, month, day) read from `Emendatus<month>.<day>.<year>.xdelta`.
  - `emendatus_setup(a, out: str, v: Verdict) -> tuple[str, str] | None`: imports the patch and returns `(mods, ms0)`. None means stop: SKIPPED or failed, already recorded in `v`.
  - `check_sp_emendatus(a, out) -> (bool, list[str])`.

- [ ] **Step 1: Write the failing test** (no game, no patch):

```python
def test_newest_by_date(tmp):
    for n in ('Emendatus9.1.26', 'Emendatus11.18.26', 'Emendatus12.5.26', 'Emendatus1.2.27'):
        open(os.path.join(tmp, n + '.xdelta'), 'w').close()
    assert os.path.basename(t.emendatus_patch(tmp)) == 'Emendatus1.2.27.xdelta'

def test_no_patch_is_skipped(tmp):
    os.environ['PSPRECOMP_TEST_XDELTA_DIR'] = tmp
    ok, lines = t.check_sp_emendatus(argparse.Namespace(work=tmp, env_extra=[]), os.path.join(tmp, 'out'))
    assert ok and lines[0].startswith('SKIPPED')

def test_no_save_is_skipped(tmp):   # a patch file, but <work>/ms0 holds no GameData00
    ...same call with an empty Emendatus12.5.26.xdelta in tmp; same assertion
```

- [ ] **Step 2:** Run `python3 tools/test_emendatus_check.py`. Expected: FAIL, `emendatus_patch` is not defined.
- [ ] **Step 3:** Implement, starting from `~/dissidia/emendatus_handoff/sp_emendatus.py`, with these changes:
  - `v.note('SKIPPED: <reason>')` replaces the draft's `v.check(True, ...)`.
  - The fight is `1v1` (the request is one basic offline fight).
  - The import environment gets the two rumble switches.
  - The save is made from `<work>/ms0` as in the draft (`GameData00` copied to `EMDTGameData00`), so the check needs no file from the handoff folder.
  - The draft's `[OWNGUARD]` assertion is left out: it tests the item guard, not the mod.
  - Assertions: import exit 0; `[XMOD] emendatus: on`; `[TEST] battle started`; the last `t=` is at least 15 s; no `[CRASH`, `SIGSEGV`, `unknown op` or `ALLOC FAILED`.
- [ ] **Step 4:** In the summary, a check whose log has a line starting with `SKIPPED` prints `SKIPPED` and the reason instead of `PASS`. `full_regression.sh` greps only `PASS|FAIL`: add `SKIPPED|KNOWN-FAIL`.
- [ ] **Step 5:** Run the unit test. Expected: PASS. Run `tagteam_test.py --work ~/dissidia/work_emendatus --only sp_emendatus`. Expected **today**: FAIL at "battle started" (the known fast-start stop), with the import and "mod is on" lines passing.
- [ ] **Step 6:** Add the name to `KNOWN_FAIL`, pointing at `docs/xdelta-mods.md`, so the regression stays usable until the fix. Commit: `Full regression: Emendatus installs and runs an offline fight (known fail)`.

### Task 3: Online checks `mp_emendatus_1v1` and `mp_emendatus_2v2`

**Files:**
- Modify: `tools/tagteam_test.py`
- Modify: `docs/testing.md` (one row in "Pick the fastest harness first")

**Interfaces:**
- Consumes: `emendatus_setup()`, `mp_slot()`.
- Produces: `check_mp_emendatus_1v1(a, out)`, `check_mp_emendatus_2v2(a, out)`, both `-> (bool, list[str])`.

- [ ] **Step 1:** 1v1: `mp_fast.py --mode plain --slot <mp_slot> --secs 40 --env "PSPRECOMP_MODS=<mods> MP_SAVE=<ms0> PSPRECOMP_ROLLBACK=1"`. Assert on **both** logs: the mod is on; `[NETLINK] linked with`; `[ROLLBACK] rollback netcode on`; the last `[NETSYNC] so far` line has at least 600 frames compared and 0 mismatched; no desync line; exit 0.
- [ ] **Step 2:** 2v2: `mp_diverge.py --same --mode team2 --net lan` with the same `PSPRECOMP_MODS` and `MP_SAVE` in `--env`. That is two players, each with a CPU partner, on the default netcode for Tag Team. Its own verdict already covers frames compared, mismatches and equal results on both copies; also assert that the mod is on in both logs.
- [ ] **Step 3:** Run the same two commands without `PSPRECOMP_MODS` and `MP_SAVE`. Expected: every assertion except "the mod is on" passes. This proves the checks can pass.
- [ ] **Step 4:** Run both checks with the mod. Expected today: FAIL, a timeout before the battle. Add both to `KNOWN_FAIL`. Commit: `Full regression: basic online 1v1 and 2v2 with Emendatus (known fail)`.

### Task 4: Prove the causes, then stop and ask

**Files:**
- Modify: `docs/xdelta-mods.md` ("Open issues")

One change per run, 11.18.26 first because the handoff logs are from it. A run that hangs is kept until its app state is recorded.

- [ ] **Step 1 (the handoff's first request):** `mp_test.py` with `MP_PICK_OLD=1` and the handoff save that has `EMDTExtGameData00`, run to its end. It reaches the fight: the missing second save was the cause of the online hang. It hangs: ruled out.
- [ ] **Step 2 (H1):** Offline `fast_start.py 1v1` with `PSPRECOMP_MODEL_LAYOUT_OLD=1` as the only change. H1 predicts no `model file heap ... at 0x10000000` line and `[TEST] battle started`.
- [ ] **Step 3 (H1, H2):** The online 1v1 with `PSPRECOMP_MODEL_LAYOUT_OLD=1`. H1 predicts a setup screen below `0x0A000000` and states 7 and 5. H2 predicts `[NETLINK] linked`.
- [ ] **Step 4 (H1 the other way round):** Without the mod, show that the misplaced heap alone is enough: a throwaway local build, never committed, in which the fixed layout is skipped. H1 predicts state `-1` and the same fast-start stop.
- [ ] **Step 5 (only if Step 3 still hangs):** Run with and without the mod with `PSPRECOMP_TEST_APPTRACE=1`, find the first app state or link flag that differs after `[OVL] resident overlay id=1 (battle)`, and follow it back to the code that waits. Then one hypothesis and one run at a time.
- [ ] **Step 6:** `--boot replay` ending in Story 000: take screenshots at each recorded press and name the first screen that differs from a run without the mod.
- [ ] **Step 7:** Repeat the runs that decided each cause with 12.5.26.
- [ ] **Step 8:** Rewrite "Open issues": each issue with its proven cause and evidence, or "not known" and what was ruled out. Commit and push.
- [ ] **Step 9: STOP.** Give the user the causes, the fix options with their risks, and a recommendation. Two options already visible, if H1 holds:
  - Reserve the model file heap in main RAM before the mod's own pool call. This fixes every hook at once, but changes the memory layout with a mod on. Main RAM had only 4.9 MB free at that point in the logs, against the 19 MB heap, so the order matters.
  - Make the hooks accept the high region with `psp_guest_user_ok()`. The layout stays, but at least 16 files have such limits, and rollback is one of them.

### Task 5: After the user's decision

- [ ] **Step 1:** Plan the approved fix as an addition to this file. Its failing tests exist already: the three checks.
- [ ] **Step 2:** With the fix, remove the three `KNOWN_FAIL` entries and the fixed "Open issues". The three checks must pass with 12.5.26, and the controls of Task 1, Step 4 must still pass.
- [ ] **Step 3:** Run `full_regression.sh --work ~/dissidia/work_emendatus --rollback-set smoke`, compare its failures with "Intermittent checks" in `docs/testing.md`, push, and send the Gotify.

If the user wants no fix now, the three checks stay as `KNOWN FAIL`, and the regression reports them without failing.
