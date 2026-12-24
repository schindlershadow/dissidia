# Battle Replays that play back as recorded

A Battle Replay stores the setup, a random seed and the pads, never positions. It is right only if every frame is simulated exactly as it was recorded.
Code: `runtime/replay_walk.cpp`, `runtime/input.cpp` (`walk_input_hook`).

## What broke it (measured 23 December 2026)

**1. Analogue walking.** The record keeps the 15 buttons, 8 stick directions included, but not the stick's angle. With this port's full-angle walking in battle
(on by default, [native-build.md](native-build.md)) the fighter walks at the stick's angle, and the replay walked the nearest of the 8 ways. The fighters part within seconds.

| Recorded with | Walking | Replay against the recording |
|---|---|---|
| offline | 8 ways (`PSPRECOMP_ANALOG_WALK_BATTLE=0`) | equal (373 of 373 and 633 of 633 ticks) |
| offline | analogue | drifts for good from tick 257 / 430 |
| online 1v1, with and without rollback (60 ms) | 8 ways (also `PSPRECOMP_ONLINE_INPUT_OLD=1`, else online play ignores the setting) | equal |
| online 1v1, with and without rollback | analogue | drifts for good from about tick 300 |

So neither the online exchange, nor rollback, nor the recorder is at fault: both copies of an online fight record the same pads.

**2. Tag team battles.** The record has room for two fighters and two pads. A third fighter, a change of character after a KO and the entrances of partners are not in it, so such a
replay cannot play back. The two saves from November 2026 are of this kind: ten players, 5 a side. One replay ends at frame 597 of 2458 (the recorded fighter stands still for a
partner's entrance, the replayed one walks on); the other never ends (cause taken from its log, not followed frame by frame).

## What the runtime does now

- **The walk is kept.** While the game records, the heading of every walked frame is noted per side, indexed by the recorder's own frame count, so a rollback that simulates a frame
  again overwrites it. When the game saves the replay, it goes into `WALK.BIN` next to `REPLAY.BIN`; on playback the walk takes its heading from there. `REPLAY.BIN` is unchanged.
  Checked: offline 349 of 349 and 491 of 491 ticks equal; with the right stick turning the camera 372 of 372; online with rollback both copies equal to the last tick, also from a save made on the result screen.
- **A battle with more than two fighters offers no replay.** "Save Replay" is greyed out on the result screen, as the game does it for a record that ran full (`FUN_088CA528`).

`WALK.BIN`, little endian: `DSPWALK1`, u64 FNV-1a of the pads (per side: run count, runs in use), u32 frames, u32 entries, then entries of `{u32 2 * frame + side, u32 kind, f32 x, f32 y}`;
kind 1 = the local stick, 2 = the lock-step's heading. A file whose hash does not match its replay is ignored. Export, backups and cloud sync carry it along.

| | |
|---|---|
| `PSPRECOMP_REPLAY_WALK=0` | headings are neither kept nor used |
| `PSPRECOMP_REPLAY_TAG_SAVE=1` | tag team replays may be saved all the same |
| `PSPRECOMP_REPLAY_WALK_OUT=<file>` | test aid: the running recording's `WALK.BIN`, rewritten every recorded frame (hash 0) |

## Limits

- Replays saved before this change cannot be repaired: the angles were never stored.
- On a PSP, in PPSSPP or in an older build the replay still walks 8 ways and drifts. For replays meant for those, play with `PSPRECOMP_ANALOG_WALK_BATTLE=0`.
- A copy of the save without `WALK.BIN` drifts too. Copy the whole folder.
- Not checked: loading such a replay from the game's own replay menu (the checks read the folder directly).
