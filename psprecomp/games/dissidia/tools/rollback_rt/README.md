# rollback_rt: real-device online fights for the rollback netcode

Two copies of the game play an Online Lobby 1-on-1 fight against each other over the party relay (run on the host), driven by script.
The copies can be on any of these: the host (`host`), the Steam Deck (`deck`, over ssh) or the RP6 (`rp6`, over adb).
Afterwards, each copy's log gives the rollback, sync, held-frame and music numbers.

| File | What it does |
|---|---|
| `rt.py` | One fight: `rt.py --a deck --b rp6 --out DIR [--relay local] [--simlag ms,jitter,loss] [--secs N] [--extra "ENV=.."] [--extra-a ".."] [--extra-b ".."]`. Starts both copies (menu walk + event-driven lobby step), then runs `fight_drive.py` for `--secs`, then stops the copies and restores the RP6's `env.txt`. |
| `drt.sh TAG "ENV" [secs]` | Deck (A) vs RP6 (B). Claims both devices, retries a start that missed the battle group, and prints per copy: checks agreed / differing, resyncs, ATRAC errors after rollback start, held frames, music silent decodes, rollback depth histogram. |
| `deckrt.sh TAG [simlag]` | Host (A) vs Deck (B), the same numbers. |
| `claim.sh DEVICE "what" [done]` | Reads `claims.md` (`CLAIMS=`, default `~/dissidia/tt/headless/claims.md`). It refuses a device that another session holds open; otherwise it writes the DEVICE / DONE line. |
| `fight_drive.py secs ports..` | Random presses on every copy. `FD_WALK=<port>`: that copy only walks in circles, with a new stick value every 0.12 s. `FD_IDLE=<port>`: that copy is left alone. |
| `lobby_step.py` | The Online Lobby challenge: A sends the request, and B accepts until it is in A's battle group. |
| `fdiff.py A.log B.log [ctx]` | Needs `PSPRECOMP_ROLLBACK_FDUMP=1,100000 PSPRECOMP_ROLLBACK_FDUMP_NOPAGES=1 PSPRECOMP_ROLLBACK_PADLOG=1` on both copies. Prints the first frame whose 66 hashed values differ, the passes before it, and whether the final pads ever differed. |

## Knobs (environment)

- `RT_STAGE_RIGHT=<n>`: the host's battle screen (Enter Battle / STAGE / RULES / JUDGMENT): DOWN to STAGE, RIGHT n times from Random, then UP. 11 = Order's Sanctuary (stage id 12).
- `RT_SHOTS=<dir>`: screenshots of both copies at each step of the walk.
- `RT_INI="key=value;.."`: extra `settings.ini` lines for every copy.
- `RT_FAST=1`: main's menu-free boot (`PSPRECOMP_TEST_FAST_BOOT` + `_FAST_COMM=0`). It lands in a matching screen, not the Online Lobby group, so it is off by default.
- `RT_SHIP`, `RT_HOSTWORK`, `RT_SAVE`, `RT_DECK_WORKDIR`, `RT_OUT`: where the builds, the host workdir, the save, the Deck's install and the output live.
- `DRT_LAG=ms,jitter,loss`: `PSPRECOMP_NET_SIMLAG` for `drt.sh`.

The builds come from `ship.sh`: the Deck runtime and shaders under `$RT_SHIP/build_deck`, and the APK `$RT_SHIP/dissidia_rollback.apk`.

## Recipes

- The music test, where the RP6 player walks and the Deck idles (constant rollbacks on the Deck):
  `RT_STAGE_RIGHT=11 FD_WALK=9312 FD_IDLE=9311 drt.sh walk1 "" 240`.
  Passing means `music_silent` stays at the 1-2 start-up decodes.
- The sync test with random inputs on both copies and 40 ms of lag:
  `RT_STAGE_RIGHT=11 DRT_LAG=40,10,1 drt.sh rg1 "PSPRECOMP_ROLLBACK_FDUMP=1,100000 PSPRECOMP_ROLLBACK_FDUMP_NOPAGES=1 PSPRECOMP_ROLLBACK_PADLOG=1" 240`,
  then `fdiff.py rg1/run_A.log rg1/run_B.log`.

## Notes

- Never run two of these at once: they share the relay port 47990 and the debug ports 9311 / 9312.
- A run stopped with SIGINT can leave an `ssh -L` tunnel on 9311 and a copy on the Deck (`~/dissidia/xdev/work`). Check for both before the next run.
- The RP6 must end with no `env.txt`. `drt.sh` prints whether one is left.
