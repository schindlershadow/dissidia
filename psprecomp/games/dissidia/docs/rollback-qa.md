# Rollback netcode QA suite

`tools/rollback_suite.py` runs the rollback netcode (pad link 1-on-1 and tag team lock-step) through scripted two-copy fights and gives a PASS / FAIL
verdict per run with machine-readable output (`results.json`, `summary.txt`). It is an orchestrator over the existing test infrastructure
(`mp_test.py` copies and debug socket, `mp_diverge.py` for tag team, `tagteam_test.py --baseline`, `rt.py` for real devices) plus rollback-specific log
parsing. Everything runs in the foreground with timeouts; there are no sleep / poll waits (one event loop per run drives the pads, tails both logs,
samples RSS and fires the scenario's timeline).

## Running

Own build and work dir (never the shared ones): `~/dissidia/work_rollback_qa` (symlinks to the shared work files, own `ms0` copy, own `build/`;
`build.sh` there configures like `build_rollback`) and rigs under `~/dissidia/rollback_qa` (`runs/<stamp>/`). Override with `RBQA_WORK` / `RBQA_RIG`.
No `cloud.ini` may exist in the work dir (the suite refuses to start if it does).

    tools/rollback_suite.py list                                  # scenarios and sets
    tools/rollback_suite.py run --set smoke                       # < 10 min, after each change
    tools/rollback_suite.py run --set net --repeats 5 --jobs 3    # failure RATES need >= 5 repeats
    tools/rollback_suite.py run --only fault_stall5,net_250 --repeats 3
    tools/rollback_suite.py analyze run_A.log run_B.log           # same checks on two existing logs (no timing checks)
    tools/rollback_suite.py device --a host --b deck --simlag 100,20,2   # real devices through ~/dissidia/rollback_rt/rt.py (claims.md rule, DEVICE lines)

Exit status: 0 all PASS, 1 a FAIL, 2 only ERRORs. A run that never reaches the fight (menu walk failed, timeout) is ERROR and is left out of the
failure rates. Each run dir has `spec.json`, `run_A.log`, `run_B.log`, `result.json` (checks with value / limit, metrics: agree / differ counts,
divergence episodes with repair time, max gap between checks, fps, RSS slope, undo size, scan cost, rollback depth ...).

One run = two copies of the game on this host (LAN mode, own UDP span and debug ports per slot, `--jobs N` pairs in parallel), walked through the real
menus into an Online Lobby 1-on-1 (Lightning vs Lightning, about 3 minutes), then `--secs` of random pads. The test lag starts when the fight is
entered (`PSPRECOMP_NET_SIMLAG_FILE=<file>`, test hook added for this suite in `psp_hle_adhoc.cpp`: the file holds `one-way ms,jitter ms,loss %`, re-read
every 200 ms, no file = no lag; changing it mid-fight gives lag steps, loss 100 gives a blackout).
The fight HUD is not checked (no screenshots): "in the fight" means both copies logged `[NETLINK] linked with` and the check lines advance.

## Scenarios (`list`) and pass criteria

Sets: `smoke` (3 runs in parallel, ~6 min), `determinism`, `net`, `fault`, `modes`, `soak` (10 min fight), `all` (everything but soak).

| Class | Scenario | What it does |
|---|---|---|
| determinism | `det_force7_30`, `det_force5_start`, `det_force_30v60`, `det_force_30v240`, `det_force_fullscan` | `PSPRECOMP_ROLLBACK_FORCE=n`: roll back 4 frames every n frames with unchanged pads; every re-simulated frame's hash must equal the original (`VERIFY` lines = 0) |
| determinism | `det_force_barrier` | `FORCE_BARRIER`: roll back across every loading barrier with unchanged pads |
| net | `net_0 / 50 / 100 / 150 / 250 / jit / reorder`, `net_30v60_100` | SIMLAG `{0,0,0} {50,10,0} {100,20,2} {150,40,5} {250,60,10} {100,80,0} {20,120,0}` (jitter above the delay reorders packets), 90 s |
| soak | `soak_10min` | 10 min of random pads, lag step every 40 s through the lag file |
| fault | `fault_corrupt_300`, `_20_load`, `fault_corrupt_pad_300`, `_lag` | forced desync (`ROLLBACK_CORRUPT[_PAD]`, also during the fight-start loads): must be detected and repaired by a resync |
| fault | `fault_loss_burst`, `fault_stall5`, `fault_peer_leaves`, `fault_fps_mix_30v120`, `fault_rb_off_one` | 100 % loss bursts, copy B SIGSTOPped for 5 s, B killed mid-fight, 30 vs 120 fps, `ROLLBACK=0` on one side only |
| modes | `mode_rb0_0/100` | 1-on-1 `ROLLBACK=0` baselines |
| modes | `tag2_rb_*`, `tag2_rb0_*` | tag team 2 vs 2 with two humans through `mp_diverge.py` (divergent copies: Deck save? no, same save here; line-up / banter / result compare), rollback on and off |

Checks per run (all must hold; the name is what `failing checks` lists):

- `copies_alive`, `no_crash` (SIGSEGV / abort / 0xCDCDCDCD ...), `no_cloud_sync`, `no_drawsync_timeout` (DrawSync timeout, GE command limit), `rollback_active`, `checks_ran`.
- `no_divergence` / `repaired_in_time` / `agree_at_end`: a differing state check (`check at frame N differs`) must be followed by an agreeing one on the same copy within 10 s; none may stay open; fault scenarios additionally need `fault_detected`.
- `resim_exact` (determinism): no `VERIFY` line; `forced_rollbacks_ran`: enough forced rollbacks happened.
- `no_stall`: at most 1.5 s between two agreeing checks (every 10 frames), outside injected fault windows; `fps`: lowest 5 s sample >= 93 % of the setting (copies <= 60 fps).
- `no_wait_storm` (<= 15 `waiting for the other player` / `rollback: waiting` lines in 10 s), `rollback_depth` (<= `PSPRECOMP_ROLLBACK_MAX` 8, +4 for forced rollbacks), `scan_cost` (<= 4 ms/frame), `undo_size` (<= 400 kB/frame),
  `no_memory_growth` (RSS slope <= 25 MB/min after the first 20 s; 8 MB/min in the soak), `battle_not_ended_early`.
- `fault_rb_off_one`: PASS when the copies agree and play on, or the mix is reported (toast / fallback line); FAIL on a silent desync.
- `fault_peer_leaves`: the survivor must stay alive and answer its debug socket, and log `battle ends` within 30 s.
- Baselines (`rollback=False`) only check crash / agree / link; stall and fps are not judged (lock step at 100 ms is slow by design).

Not covered: PvE tag battles (no scripted walk), 3+ humans (`mp_diverge --mode team3|ffa`, `tagteam_test.py --baseline` cover those), real-display / HUD checks.
