# L30 slow-tick frame spread: off by default (4 Dec 2026), under investigation

## What it is
Commit 41400bf7 (30 Nov, "Spread the Deck frame spikes") added two things:

1. **Out-of-map sweeps spread over ticks** (tagteam.cpp `oob_jobs_run`): one sweep per gameplay tick instead of a fighter's 8 at once. Kept.
2. **Slow-tick frame spread** (framerate.cpp, L30 pacing): after a gameplay frame that took >= 30 ms (`PSPRECOMP_L30_SPREAD_MS`), the next gameplay tick is postponed by one frame and a drawn-only frame is presented first (`g_l30_slipped`). Same tick sequence; only wall-clock pacing changes. Meant to break up catch-up bursts on the Deck.

Part 2 is **off by default** now. Turn it on with `PSPRECOMP_L30_SPREAD=1` or Settings > Debug > Frame Spread.

## Why it was turned off
- **Rollback triggers it on every correction.** A rollback re-simulates several frames inside one live frame, so that frame almost always exceeds 30 ms. Every rollback then slipped that copy one frame. That's the opposite of what rollback is for.
- **The two machines' pacing drifts.** Only the machine that rolled back slips. Its lock-step input lead and waits grow, so the player feels added lag or stutter, although game logic stays in sync.
- **30 fps play gets drawn-only frames.** At 30 fps there are normally none. Drawn-only frames run code that 30 fps play never otherwise exercises: the camera step, `dissidia_tagteam_frame` parts not gated to gameplay frames, and the buffer-flip / parity words. The EX Burst restore had to be gated to gameplay frames for this reason (commit 060c571d).

It was **not** the cause of the forced-rollback freezes. A/B on 4 Dec gave 0 hangs with it on or off (8 + 8 forced team2 rounds, `~/dissidia/rollback_rt/ttsp0_*`, `ttsp1_*`). The freezes came from part 1's job queue and cell caches not being restored by rollback, fixed by saving them in ttser (`oob_save`, journalled caches).

## To investigate before turning it back on
- **Exclude re-simulation time** from the slow-tick test (measure only the live pass), so rollbacks never trigger it.
- **Online lock-step battles:** decide between off entirely, or at most one slip and never two in a row. Network timing already paces those frames.
- **Offline Deck check:** confirm it still smooths the spikes it was written for. Use the `[L30S]` / `[L30T]` lines and `PSPRECOMP_L30_TEST_SLOW=<every>:<ms>` for synthetic slow ticks.
- **Audit drawn-only frames at 30 fps** in tag battles, i.e. which per-frame tag code still runs on them.
