# Two Chases at Once Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task (native, one session, no subagents: the user's choice). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In tag team, two separate pairs can each play a full chase at the same time, offline, in lock-step and in rollback.

**Architecture:** A second controller ("B") with retail's 0x24-byte layout in guest memory, run by retail's own functions, which all take the controller in a0. The start hook gives a new pair the free controller. Hooks on the few functions that read the pointer `0x08AB6738` show them the controller that matters. The state both chases share (slow motion, effect step, prompt, camera foe) is kept per controller and merged by us.

**Tech Stack:** C++17 game module `psprecomp/games/dissidia/runtime/`, Python harness `psprecomp/games/dissidia/tools/`.

**Spec:** GitHub issue #227 and the user's request of 22 Dec 2026. Findings: `docs/battle-engine/camera-hud.md` "Chase (wall rush) controller".

## Decisions

**Second instance, not swapping one controller's state per pair.**

| | Second instance (chosen) | Swap the state per pair |
|---|---|---|
| Retail code | Runs unchanged: a0 is the controller | Runs unchanged, but only between a swap-in and a swap-out |
| Places to handle | About 12 readers of the pointer, all listed | The same readers, plus every host read of `09AEEFB0` (about 40) |
| A missed place | Sees only chase A, as today | Reads or writes the wrong pair's chase |
| Rollback | Fixed address, plain saved memory | What the address means depends on where in the frame it is read |

Swapping would not remove the shared-state work either.

**Proposed rules, for the user to confirm**
1. A viewer outside both chases keeps their own normal camera, at normal speed, as with one chase today. A knocked-out or spectating viewer follows the watched fighter, including that fighter's chase camera.
2. A fighter pulled from one chase into another: the first chase ends the retail way (`FUN_08AB54E4`), then the new one starts. The partner left behind is free at once.
3. A third chase at the same time (possible in 3v3 and six-player Free-for-all) is refused, as a second one is today.
4. With "Chase slow: Everyone (retail)", everyone gets the slower of the two chases' speeds.

## Global Constraints

- Branch `two-chases`, worktree `~/code/dissidia-chase2`, from local `rollback-solid` 290da947. Own work folder `~/dissidia/work_chase2`. Never touch other sessions' worktrees, work folders or processes.
- 1v1 stays exactly as it is: every new branch is gated on a tag battle (`g_nextra > 0`).
- Opt-out `PSPRECOMP_TAGTEAM_CHASE2_OLD=1` brings the refusal back. `PSPRECOMP_TAGTEAM_CHASESTEAL_OLD` keeps its meaning.
- Guest writes go through `wr` / `wrf` / `gw_*` (the rollback journal). No game code in `runtime/src`. Never edit generated code.
- New host state is serialized in `ttser::battle()` and reset in `tt_battle_reset()`.
- Checks: `PSPRECOMP_CLOUD=0 PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1 nice python3 tagteam_test.py --work ~/dissidia/work_chase2 --out ~/dissidia/chase2/<name> --only <check>`. "Run `<check>`" means this. Every new check must fail with `--env PSPRECOMP_TAGTEAM_CHASE2_OLD=1` unless its task says otherwise.
- Every new check gets a row in `docs/testing.md`. Local commits only: no push, PR or device install without asking.

## Review Focus

1. One chase ends while the other is in slow motion: the other pair stays slow, outsiders stay normal (Task 2, `sp_chase_two_slow`).
2. A break on one side pauses both chases (retail tests the side): both must go on and end after it (Task 4, `sp_chase_two_break`).
3. A person who drives an extra fighter online gets the prompt of their own chase, once (Task 5, `mp_chase_two_prompt`).
4. The battle ends, or a rematch starts, during two chases: the next battle starts with both controllers idle (Task 4, `sp_chase_two_rematch`).
5. Copies with different settings hold B at the same address (Task 5, `mp_chase_two_lan`).

---

### Task 1: The second controller, offline 2v2

**Files:** Modify `runtime/tagteam.cpp` (chase block at 12679-12990, FORCECHASE / FORCECHAIN at 18593-18655, `ttser`, `tt_battle_reset`), `tools/tagteam_test.py`, `docs/testing.md`.

**Interfaces (produces):**
- `constexpr int CHASE_N = 2;` `uint32_t chase_ctl(int k)`: 0 = `rd(0x08AB6738)`, 1 = B. B is a 0x40-byte region 2 block reserved at install, before any block whose size depends on settings. Its words from +0x24: +0x24 / +0x28 = rate of A / B, +0x2C / +0x30 = the same rates as they were when the global step was last computed.
- `bool chase_on(int k)`, `bool chase_any()`, `int chase_of(uint32_t actor)` (-1 = in none; covers assist actors and masters, as `chase_member` does), `int chase_pick(uint32_t att, uint32_t opp)` (-1 = refused).
- `struct ChaseHost { ChasePair pair[2]; uint32_t gen; float t0; ChaseInt hit; } g_ch[CHASE_N];` replaces `g_cpair*`, `g_chase_int` and `g_chase_t0`.

- [ ] **Step 1:** Create the work folder from this worktree and build. Run `sp_chase_steal`, `sp_chase_real`, `sp_chase_noslow` and `sp_clkwatch` on the unmodified tree. Expected: PASS (baseline). Record the furthest state one forced chase reaches; that is `FULL` below.
- [ ] **Step 2:** Add the check `sp_chase_two` (`sp_chase_steal`'s setup) and the always-parsed log lines `[CHASE2] start k=<0|1> ...`, `[CHASE2] state k=<k> <old> -> <new>`, `[CHASE2] end k=<k> ...`. Assertions:

```python
v.check(starts == {0, 1}, 'each pair got its own controller')
v.check(overlap >= 0.5, 'both chases ran at once for at least 0.5 s')
v.check(min(top[0], top[1]) >= FULL, 'both chases got as far as a single one does')
v.check(not steal and not rec and not interrupted, 'no refusal, recovery or interruption')
v.check(all(moves[f] > 0 for f in four_fighters), 'all four start moves afterwards')
```

- [ ] **Step 3:** Run it. Expected: FAIL, "each pair got its own controller".
- [ ] **Step 4:** Implement the interfaces. `chase_hook` sets a0 to `chase_ctl(chase_pick(att, opp))`. `chase_pick`: the same pair keeps its controller (reversal); a member of a running chase ends that chase first (rule 2); else a free controller; else -1 with the `[CHASESTEAL]` line. `chase_pair_*` and `chase_interrupt_step` loop over `k`; the recovery sweep skips the members of either chase.
- [ ] **Step 5:** Run B: hook `FUN_08AB5534` to call `FUN_08AB58A4(B)` after A's. End or clear B next to A at the call sites `FUN_0888B21C`, `FUN_08A3EB70`, `FUN_08AB55E8`, `FUN_0888C4C8` and `FUN_0888DFA4`.
- [ ] **Step 6:** "Does a chase run?" readers: `FUN_08B3362C`, `FUN_08A7F154`, `FUN_08AA141C` and `FUN_08B02784` see the controller of the fighter (or side) they ask for, and as today any running chase when that fighter is in none. `FUN_08B5CFA8` sees any chase. Done by pointing `0x08AB6738` at that controller for the length of the call.
- [ ] **Step 7:** FORCECHASE and FORCECHAIN start through the same `chase_pick`. Convert the other host readers of `g_chase_ctl_now` to `chase_any()` or `chase_of()`, and give `spectate.cpp`'s event the chosen controller.
- [ ] **Step 8:** Run `sp_chase_two`. Expected: PASS, and FAIL with the opt-out. Make `sp_chase_steal` set the opt-out itself; expected PASS. Commit.

### Task 2: Slow motion and prompts per chase

**Files:** Modify `runtime/tagteam.cpp` (13775-13945), `tools/tagteam_test.py`, `docs/testing.md`. `framerate.cpp` keeps calling the same functions.

**Interfaces:** Consumes Task 1. Produces `float chase_scale(int k, float ticks)`: the factor from the global step to the step chase `k` should have; `k = -1` means "outside", which is today's `chase_other_scale`. `[CHSTEP]` rows gain `k=`.

- [ ] **Step 1:** Add `sp_chase_two_slow` (`sp_chase_two`'s setup at 30, 120 and 1000 fps, `CHASESTEPLOG`):

```python
v.check(not wrong_in, "each chaser's step follows its own chase's rate (within 2%)")
v.check(not slowed_out, 'nobody outside is slowed')
v.check(second_kept_slow, 'the first end does not lift the second slow motion')
v.check(second_effect_step_ok, 'the effect step stays 2.0 until the second chase ends')
v.check(max_prompts <= 1, 'never two prompts at once')
```

- [ ] **Step 2:** Run it. Expected: FAIL on the first assertion (the last writer's rate is used for both).
- [ ] **Step 3:** Hook `FUN_08AB58A4`, `FUN_08AB54E4` and `FUN_08AB564C` to know which controller is running. Channel 1 set (`FUN_08A62020`) or cleared (`FUN_08A620B0`, new hook) from there stores that controller's rate; the real channel gets the lower of the two. The latched rates are updated where the global step is computed, because it lags a frame.
- [ ] **Step 4:** Use `chase_scale(chase_of(owner), ticks)` in `dissidia_tt_chase_actor_scale`, `dissidia_tt_chase_cam_scale` and `gs_hook`. Run each controller's update at its own step. With one chase the factor for its members must be exactly 1.0, as today.
- [ ] **Step 5:** Put the effect step back to 2.0 when a chase ends and the other still runs.
- [ ] **Step 6:** Prompts: `FUN_08AB5264` / `FUN_08AB5330` return 0 for every controller except the one the local fighter is in (A when in none).
- [ ] **Step 7:** Run `sp_chase_two_slow`, `sp_chase_two`, `sp_chase_noslow`, `sp_chase_real` and `sp_clkwatch`. Expected: PASS. Run `sp_chase_two` once with "Everyone (retail)": every step equals the slower rate (rule 4). Commit.

### Task 3: Cameras

**Files:** Modify `runtime/tagteam.cpp` (18400-18442, 18520), `tools/tagteam_test.py`, `docs/testing.md`, `docs/tag-team.md`.

**Interfaces:** Consumes `chase_of()`. Produces the log `[CHASE2CAM] viewer <actor> k=<k> shown <lock block owner> foe <+0x8B4>`.

- [ ] **Step 1:** Add `sp_chase_two_cam`, three runs: the human in the first chase, in the second, and in neither (3v3).

```python
v.check(own_view, "the view is always the human's own lock block")
v.check(foe_ok, 'the camera foe is the partner in the chase, and never comes from the other chase')
v.check(outside_plain, 'outside both chases the human keeps the normal camera (mode not 0x834 / 0x83E)')
```

- [ ] **Step 2:** Run it. Expected: FAIL on the camera foe (the last start overwrites `+0x8B4`). If all three pass, record that no fix is needed and skip Step 3.
- [ ] **Step 3:** After a start, put `+0x8B4` back when the local fighter is not in the new pair.
- [ ] **Step 4:** Run it. Expected: PASS. Look at one screenshot per run, and one of a knocked-out viewer following a chaser. Commit.

### Task 4: Events during two chases, 3v3 and Free-for-all

**Files:** Modify `runtime/tagteam.cpp` (test aid and the fixes the checks call for), `tools/tagteam_test.py`, `docs/testing.md`.

**Interfaces:** Produces the test aid `PSPRECOMP_TAGTEAM_CHASE2_EVENT=<ko|exburst|assist|tagin|pull|break|hit>:<k>:<frames>`, which does the event to chase `k` that many frames after both run. It reuses the existing aids (KOLIST, CHASE_FAKEHIT, forced assist and tag) where there is one.

- [ ] **Step 1:** Add the checks below, each run with `k` = 0 and 1. All share one end assertion: within 10 s both controllers are idle, no fighter has chase leftovers (`CHASECHK`), and every standing fighter starts a move.

| Check | Extra assertion |
|---|---|
| `sp_chase_two_ko`, `sp_chase_two_hit` | the chase hit ends; the other one is not interrupted |
| `sp_chase_two_exburst` | both chases end (retail ends the chase at an EX Burst) |
| `sp_chase_two_assist`, `sp_chase_two_tagin` | same result as with a single chase; the other chase goes on |
| `sp_chase_two_pull` | the first chase ends before the new one starts; the partner left behind moves within 2 s |
| `sp_chase_two_break` | both chases go on after the break |
| `sp_chase_two_rematch` | the next battle starts with both controllers idle |
| `sp_chase_two_3v3`, `sp_chase_two_ffa` | two chases run, a third start is refused |

- [ ] **Step 2:** Run them all; note which fail. Fix each root cause, one commit per cause.
- [ ] **Step 3:** Run them again, then `--baseline`. Expected: PASS.

### Task 5: Online lock-step

**Files:** Modify `runtime/netplay.cpp` (`NVALUES`, `build_names`, `collect`), `runtime/tagteam.cpp`, `tools/tagteam_test.py`, `docs/testing.md`.

**Interfaces:** Produces `uint32_t dissidia_tagteam_chase_sig()`: a hash over both controllers' state, count, `+8` byte, timers, rates, and the pair as fighter indexes. It is 0 outside a tag battle. The handles `+0xC` / `+0x10` are left out. New desync field `chase`, placed after the camera fields and before the optional wide fields.

- [ ] **Step 1:** Add `mp_chase_two_lan` (team2, copies at 30 and 120 fps with different saves, FORCECHASE + FORCECHAIN on both copies) and `mp_chase_two_ffa`. Assertions: both chases run on both copies, 0 mismatches, B's address is equal on both copies.
- [ ] **Step 2:** Add `mp_chase_two_sig`: a test aid changes one word of B on copy A only. Expected before the field exists: FAIL (nothing notices). After: the report names `chase`.
- [ ] **Step 3:** Implement the field. Run all three. Expected: PASS. If a timer differs on healthy copies, leave that timer out and write down why.
- [ ] **Step 4:** Add `mp_chase_two_prompt`: the second copy's person drives an extra that is in chase B; that copy shows one prompt, the other copy none for that chase. If a person on an extra gets no prompt even with one chase, fix it inside the two prompt tests (use `dissidia_tagteam_local_fighter()`).
- [ ] **Step 5:** Add `mp_1v1_chase_same`: `mp_fast.py --mode plain --env-a PSPRECOMP_TAGTEAM_CHASE2_OLD=1` with forced chases. Expected: 0 mismatches between a copy with the change and one without it (it passes with the opt-out too: it guards 1v1).
- [ ] **Step 6:** Run `mp_div_team2_lan`, `mp_div_team3_lan` and `mp_div_ffa_lan`. Expected: PASS. Commit.

An older build does not send the new field, so it reports a mismatch against this one. Different builds already show the "different build" notice.

### Task 6: Rollback

**Files:** Modify `runtime/rollback.cpp` (`sim_ranges`), `tools/tagteam_test.py`, `docs/testing.md`, `docs/rollback-qa.md`, `docs/tag-team.md`.

**Interfaces:** Consumes `chase_ctl(k)`. In a tag battle `sim_ranges()` gains, for both controllers, `[+0, +0xC)` and `[+0x14, +0x24)`, plus B's rate words.

- [ ] **Step 1:** Add `mp_rb_chase_two` (rollback and tag rollback on, `ROLLBACK_FORCE=5`, FORCECHASE + FORCECHAIN) for team2, and the same in Free-for-all. Assertions: 0 mismatches, both chases reach `FULL`, both end, no prompt is left behind after a re-simulation.
- [ ] **Step 2:** Add `mp_rb_chase_two_repair`: copy B changes one word of controller B once. Expected before the ranges exist: FAIL. After: one repair, no further mismatch, both chases end.
- [ ] **Step 3:** Add the ranges. Run both checks 10 times each, since rollback failures can hit only 1 run in 2-3. Expected: 10 of 10 PASS.
- [ ] **Step 4:** Run `rollback_suite.py` for 1v1 with its normal gate, and `mp_rb_team3_force`. Expected: no worse than the same runs on 290da947.
- [ ] **Step 5:** Update the docs: `rollback-qa.md` F22 (refusal replaced), `tag-team.md` (rules 1-4, the opt-out). Commit, then report and ask about device tests, push and PR.
