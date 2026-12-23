# Online free-for-all without retail's parties and session waits (#231, #232) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** On the online players screen (Free-for-all, Teams, 2v2, 3v3) nobody joins a retail party, and the start waits for nothing on retail's session.

**Architecture:** Picks, records, the setup exchange, the ready barrier, teams and rotation are ours already. What is left of retail: Party Select (joins, format, lock), the setup app's confirm phases, the room view's messages and the PTP link check. The setup app itself stays loaded: Player Select and the row builder FUN_08AB78E8 live in it. Party lists stay as a data layout that every copy derives from the member table, never as something a player joins.

**Tech Stack:** C++17 runtime (`games/dissidia/runtime/`), Python 3 harness (`tools/tagteam_test.py`, `tools/mp_menus.py`).

**Spec:** issues #231 and #232; `games/dissidia/docs/own-session.md`; retail's side in `docs/battle-engine/menu-multilobby.md` 5-7.

## Global Constraints

- Branch `rt-capture-cost` in `~/code/dissidia-todo-sweep`. No push, no PR, unless the user asks.
- No game code in `runtime/src`; never edit `output/generated`.
- Every behaviour change: an `_OLD=1` opt-out, a check that fails with it, a `docs/testing.md` row, a `docs/ENV_FLAGS.md` row.
- Plain retail Group Battle (1v1) stays byte-compatible with unmodded PSP / PPSSPP: every hook acts only while `ffao_active()`.
- At most 8 game copies on this host; `PSPRECOMP_CLOUD=0 PSPRECOMP_RUMBLE=0 PSPRECOMP_NO_DEVICE_RUMBLE=1`, niced.

## Review Focus

- An overflow member (11th+ player) at the start: he sees a mirrored member table; expected: same lists as everyone. Pinned in Task 1 (`mp_room_overflow`).
- A player leaving between the room and the players screen: expected: the room closes with retail's message, nobody hangs. Pinned in Task 3.
- A rematch in the same room: expected: no Party Select, same lists. Pinned in Task 1 (`mp_ffa_own_session` plays two matches).
- A slow member (loads seconds later than the host): expected: the start waits for him. Pinned in Task 2.
- A normal Group Battle after a Free-for-all in the same run: expected: retail's Party Select as before. Pinned in Task 1.

---

### Task 1: No Party Select (#231)

**Files:** Modify `runtime/tagteam_menu.cpp` (`ps_screen_hook`); `tools/tagteam_test.py` (`check_mp_team_preset`, the FASTPS assert near line 4967, new `check_mp_no_partyselect`); docs.

**Interfaces:** Produces the log line `[OWNPARTY] <n> members placed from the member table (A: .. B: ..), Party Select skipped`; opt-out `PSPRECOMP_TAGTEAM_OWNPARTY_OLD=1` (the FASTPS joins).

- [x] **Step 1:** `check_mp_no_partyselect`: `mp_menus.py --mode ffa --n 3 --battle`; every copy logs `[OWNPARTY]` with the same lists, no copy logs `[FASTPS]`, `[TTFMT]` or a type 1 / 3 / 10 post (`PSPRECOMP_TTMENUS_POSTLOG=1`), `[TTLOCK] start`, NETSYNC 0.
- [x] **Step 2:** Run it. Expected: FAIL (no `[OWNPARTY]`).
- [x] **Step 3:** In `ps_screen_hook`, when the screen is in state 1 (`+0x228`) and the result code `0x09B6EEF0` is 6: member k goes to party k & 1 in the room table (`0x09B6DF08 + 0x118`), the party record's header `0x09B6E050` = `{0, 0, level >= 0, 7, 0, level}` with level = s16 at `*(app + 0x238) + 0x228 + 0x962`, `app + 0x274 = 1`, `FUN_08A79E68(app + 0x1B0, 12)`. No message is sent.
- [x] **Step 4:** Run it. Expected: PASS; with the opt-out: FAIL.
- [x] **Step 5:** `mp_team_preset`, `mp_room_overflow`, `mp_ffa_own_session`, `mp_ffa_group_picks`, `mp_teams_mode`, `mp_lobby_first`, `mp_ffa_rematch_lone`, `mp_team1v1` and a plain Group Battle. Expected: PASS.
- [x] **Step 6:** Commit.

### Task 2: The setup app's confirm phases on our channel (#232)

Retail: Enter Battle posts status bits (FUN_08AB5790 -> type 0x12) and waits in state 37 until every member has bit 0x10 (FUN_08AB5F38), then bit 4 (FUN_08AB5F70), then flag 0x100 (FUN_08AB5F14).

**Files:** Modify `runtime/own_session.cpp`, `runtime/tagteam_menu.cpp`, `runtime/tagteam.h`-style declarations next to the existing ones; tests and docs.

**Interfaces:** Consumes the side channel 7 barrier code. Produces `[OWNSTART] confirm phase <p>: every member is in`; opt-out `PSPRECOMP_TAGTEAM_OWNSTART_OLD=1`.

- [x] **Step 1:** `check_mp_own_confirm`: three copies, B delayed by 5 s before its Enter (test aid); all start, no type 0x12 post after Enter, no copy starts before B confirmed. Expected first: FAIL.
- [x] **Step 2:** Implement: while armed (set at our own Enter Battle), each phase is a barrier over our channel with its number; FUN_08AB5790's send is skipped.
- [x] **Step 3:** PASS; opt-out FAIL. Then `mp_ffa_own_session` (two matches). Commit.

### Task 3: Lost members from our own link, not retail's PTP (#232)

- [x] **Step 1:** Log which retail PTP channels still carry bytes from the players screen to the result (probe on the three channel objects `root + 0x808 / 0xAE8`, channel 2). Write the result in `own-session.md`.
- [x] **Step 2:** (covered by `mp_leave_dialog`, `mp_link_lost_dialog`) `check_mp_member_leaves`: three copies on the players screen, C is killed; A and B leave with a message inside 15 s and can host again. Expected: PASS already or a real bug to fix.
- [x] **Step 3:** (not needed: the check already reads our peer table, own-session.md) Only if step 1 shows the channels idle: the link check FUN_08907C0C answers from our peer list (opt-out `PSPRECOMP_TAGTEAM_OWNLINK_OLD=1`), check: a stalled PTP link during a battle does not end it. Otherwise record why it stays. Commit.

### Task 4: Close-out

- [x] **Step 1:** `own-session.md`: the retail pieces that remain and why (setup app as host of Player Select, connect handshake if kept); drop done items from the TODO doc.
- [ ] **Step 2:** The full FFA / Teams set, unit tests, one plain Group Battle. Expected: PASS.
