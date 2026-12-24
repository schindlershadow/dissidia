# Watch mode: matches from the spectator site, shown by the game

Communications > **Watch** lists the live and stored matches of the spectator server and plays one with the game's own stage, fighters, effects, HUD, camera and
sounds. Code: `runtime/watch.cpp` (all of it), `runtime/watch_stream.h` (the stream decoder), `runtime/watch_json.h`; the menu row is in `menu_settings.cpp`.
Related: [battle-replay.md](battle-replay.md) (the replay battle it runs on), [spectator.md](spectator.md) (where the stream comes from).

## For the viewer

| Button | |
|---|---|
| Cross | pause / go on |
| Left / Right | 5 s back / forward |
| Up / Down | speed: 0.25x, 0.5x, 1x, 2x, 4x |
| Triangle | the camera follows the other fighter |
| Square | the free camera (Select + R3, or F5, leaves it) |
| Circle or Start | leave, back to the start menu |

A live match starts about a second behind the newest tick, follows the stream, and can be rewound; it stays on its last picture when the match is over. A match that
ends in a KO shows the game's VICTORY, then returns to the menu by itself. The list needs a spectator server (Settings > Network); it uses the same address as sharing.

**Limits.** Two-fighter matches only: Tag Team and Free-for-all matches are listed but refused with a note that points to the website. A fighter from a character mod the
viewer does not have is refused too. EX Cores, magic and other objects are the viewer's own game's: they appear where the moves make them, not where the stream says, so
an "EX Core in play" message or a projectile's exact path can differ. At other speeds than 1x the effects keep their own speed.
Breakable stage parts are also the viewer's own game's: Watch skips the stream's STAGE_STATE events, so after a seek or a late join a part can stand that was already broken in the match.

## How it works

The battle is a real one in the game's replay mode (mode 9, [battle-replay.md](battle-replay.md)) with an empty pad recording, so no pad, CPU or network drives it. It never touches
lock-step or rollback, is not published (`dissidia_watch_active()` in `spectate.cpp`), and every hook is removed when it is left.

1. **Download.** `GET /api/live` and `/api/matches`; then `replay.bin` of the match. A live match is asked for new records every 500 ms
   (`GET /api/live/KEY/replay.bin?from=N`, header `X-Next`). HTTP runs on its own thread.
2. **Battle record.** `make_record` builds the 48568-byte record of a replay save from the match's INFO: both sides with `FUN_088FA2AC` (the game's own maker of a CPU
   fighter's setup), character, costume, assist, level, and the stage as the menu's map row (table `0x08AB23A0`).
3. **Puppets.** The two fighters and their assists get their state from the stream on every frame:
   - *Scripts.* Every script start goes through **`FUN_0882F0D4`** (`FUN_0882FA10`, the state logic and follow-up moves all end there). The hook lets only the stream's script
     start, so the move runs its own events: effects, weapon trails, sounds, camera. Hooking `FUN_0882FA10` alone is not enough: the state logic restarts scripts such as the fall (101).
   - *Pose.* The base update `0x0883C2E8` poses the model at the motion time it finds, and the time moves on outside it. So the time is written right before that update.
     Position and yaw are written there too, interpolated between two ticks.
   - *Numbers.* HP, Bravery, EX and assist gauges are written to the status block, the stage Bravery to its own object; the retail HUD shows them.
   - *EX Mode* is entered and left with the game's own functions (`0x08ACAFAC` / `0x08ACA77C` on the fighter's EX controller, actor + 0x784).
4. **Events.** The match's sound events are compared with the sounds the puppets' scripts asked for; what is still missing after 3 ticks is played from the stream. Music
   follows the stream's track. Names of HP attacks are shown at the side of the fighter that uses them.
5. **Leaving.** `FUN_0888A8EC` (the replay editor's "Return to Creation") ends the battle; its callback `FUN_0888A8C8` would open the replay editor, so a hook opens the start
   menu there instead, with the Communications list open (`0x09B6D830` = 2, `0x09B6D83C` = 1).
6. **The save is not touched.** A replay battle with a KO pays out AP, gil and PP like a normal one. The match is left before the reward pages, and the save image in memory
   (`0x08BAED38 + 0xF08`, `0x3ECC8` bytes) is copied at the start and put back before the menu and its autosave come up.

The replay editor's own pause menu (camera data, "Save data") is not reachable: Watch takes the whole pad.

## Accuracy

Measured with a watched match recorded again (`PSPRECOMP_SPECTATE_RECORD`) and compared with its source over 5530 ticks: position within 0.25 unit, yaw, script, motion, HP and
Bravery equal on every tick, motion time equal. At 60 and 120 fps the frames between two ticks show positions between them; in the first 616 ticks of a match every sample after the first tick lies between two neighbouring source ticks. `PSPRECOMP_WATCH_LOG=1` prints how far the game's own movement was off before each correction (0.000-0.018 m).

## Testing

    tools/watch_test.py --work W RECORDING.dspcrec        # local server, menu row, match, leaving, a normal fight after it; no menu walk, ~40 s
    tests/run_watch_stream_test.sh [replay.bin]           # the decoders, with sanitizers and damaged data
    psprecomp/tools/test_spectate.py TResume.test_live_replay_bin

| Variable | |
|---|---|
| `PSPRECOMP_WATCH_FILE=<replay.bin>` | with `PSPRECOMP_TEST_FAST_BOOT=1`: straight into this match, no server |
| `PSPRECOMP_WATCH_FROM=<tick>` | a stored match starts there |
| `PSPRECOMP_TEST_FAST_WATCH=<live \| stored \| id \| fight>[,...]` | with the fast boot: the start menu opens on its Communications list, Watch opens and picks a match by itself; after leaving, the next one. `fight` = a normal Quick Battle fight |
| `PSPRECOMP_WATCH_LOG=1` | accuracy, sounds made from the stream |
| `PSPRECOMP_WATCH_OFF=1` | no Watch row |

The debug socket's `S` picture has no menu layer: use `V` (the window) for the Watch list. The server hides fights against CPUs; a test server needs
`store_cpu_matches` for them. Automated runs stay off the live site: set `PSPRECOMP_SPECTATE_HTTP` to a local server.
