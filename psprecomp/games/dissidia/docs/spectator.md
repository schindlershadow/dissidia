# Spectator site: the game-side publisher (3 Dec 2026)

Online matches can be shown live on the spectator web app (history and replays too). The wire format is
[psprecomp/docs/SPECTATOR_PROTOCOL.md](../../../docs/SPECTATOR_PROTOCOL.md) (+ the server's v1.1 addendum for link quality); the server and the web app
are `psprecomp/tools/spectate_server/` and `spectator/web/`. This page is the client: `runtime/spectate.cpp`.

## What it does
- **Read only.** `frame_end_hook` calls `dissidia_spectate_frame()` every frame; once per 30 Hz logic tick (`floor(battle age / 2)`) the game thread copies
  position, facing, script id (+0x180), motion index (u16 at actor+0x17E, the p_se script row), motion time (+0x1A8), HP (status +0xC minus +0x8), BRV (status +0x14),
  EX / assist gauges (status +0x18 / +0x1C) and flags (EX mode actor+0x5B2 bit 2, EX Burst controller `*0x08A405E0`, summon / assist objects, parked, KO) of
  every fighter into a 256-entry single-producer ring (~6 us per tick measured, `[SPECSITE] game thread:` with `PSPRECOMP_SPECTATE_LOG=1`).
  Events (BRV break / hit, HP hit, KO, EX mode, EX Burst, summon, assist, tag in / out, low HP, lock-on, chase, match start / end) come from the change against the previous tick.
- **A separate sender thread** (nice 19 / lowest Windows priority) encodes and sends UDP, never blocks the game, drops the newest tick when the ring is full.
- **Who publishes:** every client sends HELLO, the header and a 1 Hz heartbeat; the server elects ONE active publisher per match (lowest MAC rank by default, best link
  later) and only that client sends ticks. The fallback without any server answer: rank 0 sends. A host drop cannot end the broadcast.
- **Same match on every client:** `match_id` = hash(room key, sorted MACs, roster signature, stage, battle ordinal). Fighter ids are in a canonical order (owner MAC rank,
  role, character; teams numbered by first appearance), so the header is the same whatever a client's own slot order is (retail puts the local fighter in slot 0).
- Online matches only (ad-hoc session with >= 2 players); offline and single-player matches are never sent. Tick numbers count the battle age including the intro.

## Settings (Settings > Network > Spectator Site)
Share My Online Matches (default ON, `spectate=0|1`), Name On The Site (Discord name | save name, `spectate_name=discord|save`; the Discord name is only read when
Discord Status is connected), Spectator Server (`spectate_server=host[:port]`, default `dissidia.schindlershadow.com:27610`), Delete My Shared Matches
(HTTP `DELETE https://<server host>/watch/api/my/matches` with the install's publisher id + token). Env: `PSPRECOMP_SPECTATE=0|1`, `PSPRECOMP_SPECTATE_SERVER`,
`PSPRECOMP_SPECTATE_NAME`, `PSPRECOMP_SPECTATE_HTTP` (base URL for Delete, tests), `PSPRECOMP_SPECTATE_ID` (identity file; default `<settings file>.spectate_id`),
`PSPRECOMP_SPECTATE_LOG=1`. Tests (`PSPRECOMP_NO_SAVE=1`, the fast harness) never send unless `PSPRECOMP_SPECTATE_SERVER` is set explicitly.

## Identity, registration, secrets (protocol v2, psprecomp/tools/spectate_server/PROTOCOL_V2.md)
The install's publisher id, token and recovery code live in their own file, `spectate.key` next to settings.ini (mode 600; a settings file with another name gets
`<settings path>.spectate.key`), never in settings.ini (settings.ini goes into logs and "Report an issue" uploads). `psp_report.cpp` `is_forbidden` excludes every path containing
`spectate.key` from the report zip, the crash report and the debug log pulls; no log line prints the id, token, recovery code or a weblogin link. Sharing is only used once the
install is registered: the first online match (or switching sharing on) runs `POST <base>/api/register` on a background thread (at most one try per 30 s, 429 backs off 10 min) and
stores `{publisher_id, token, recovery_code}`; the recovery code is shown once in a dialog the next time the Network page is open ("Write this down..."). UDP is v2: HELLO has no token,
the datagram tag is HMAC(token); an untagged ERROR 6 ("register first") makes the client register again and say HELLO again; `seq` restarts at 1 after every HELLO; sharing switched off
during a match sends BYE reason 3. Settings > Network > Spectator Site: Show Recovery Code (private; dialog), Reconnect With Recovery Code (on-screen keyboard; `POST /api/recover
{"recovery_code"}` replaces id/token/code; the sender reloads the key and says HELLO again), Manage My Matches On The Web (`POST /api/weblogin` with the token headers -> link + code,
shown as text and a QR, valid 10 minutes, one use, never stored), Delete My Shared Matches (`DELETE /api/my/matches` -> deleted / anonymised). The HTTP base is
`https://<server host>/watch` (`PSPRECOMP_SPECTATE_HTTP` overrides it for tests; `spectate_sink.py --http-port` is a stub of these endpoints). Link quality: ACK trailing fields, decimate
(TICKS flags bits 4-7), rtt_ms in the HEARTBEAT are implemented; the budget is advisory and unused.

## Testing
`tools/spectate_sink.py [--port P] [--jsonl F] [--decimate N] [--idle-exit S] [--exit-after-result S]` is a tiny server that validates every datagram against the spec,
answers WELCOME / ACK like the real server (elects one active publisher) and prints headers, events, results and bandwidth. Run a fast online fight against it:

    spectate_sink.py --port 27631 --idle-exit 60 &
    mp_fast.py --work W --work-b W2 --mode plain|team2|team3|ffa [--n 3|4] --env 'PSPRECOMP_SPECTATE_SERVER=127.0.0.1:27631 PSPRECOMP_SPECTATE_LOG=1'

Measured (1v1 / tag 2v2 / 4 fighters): ~1.0 / ~1.4 KB/s from the active publisher, standby publishers ~0.05 KB/s, 6 us of game thread per tick, NETSYNC mismatches 0.
Rollback: under rollback only confirmed frames may be published; `dissidia_spectate_frame_confirmed(frame)` is the stub the rollback session wires (not done).
Known gaps: wall rush, EX core pickup and stage trap events (no stable signal found), aux entities (assist / summon actors), per-mode rules bytes, owner of tag-extra
fighters is the tag code's driver index (verified for 2 and 3 humans only).

## Spectator-2 additions (3 Dec 2026, branch spectator-2)
- **HP_MOVE event (0x17)**: `spectate.cpp` wraps FUN_08856D70 (the game's move-name banner start: manager, fighter, text bank, string index, variant) read only, queues
  (fighter, name) and collect_tick emits the event with the title in `extra`. Status: the hook fires for every HP attack and the fighter + string index are captured
  (`PSPRECOMP_SPECTATE_BANNER_TEST=1` logs them offline), but the strings of the character text bank are in the game's own glyph-code table (not UTF-16 / ASCII; the XOR key of
  the mess paks does not apply), so the title cannot be turned into text yet and **no HP_MOVE is sent for real titles**. `PSPRECOMP_SPECTATE_BANNER_RAW=1` names a banner "Move <index>" to exercise the path.
  Server stores / replays the event (extra up to 32 bytes, web JSON field `x`); web plate (`fx-move`) is done and tested with the mock.
- **Stage blockouts**: `PSPRECOMP_STAGE_PROBE=<sec>:<file>:<half>:<step>:<ymin>:<ymax>` (tagteam.cpp `stage_probe`, tag battles) drops the game's own movement sweep down on a grid;
  `tools/stage_blockout.py probe|build|all` turns the raw floor heights into `spectator/web/public/stages/<id>.json` (floor levels as rounded boxes, bounds, centre, base height; no game data).
  The viewer (`view3d/blockout.js`) uses it as the ground for fighters (heuristic fallback), draws the slabs, hides levels above the fighters and clamps the camera to the bounds.
- **Recovery code**: `psp_settings.cpp` opens the menu and shows the "Write this down" dialog once, as soon as the install registered and the player is out of multiplayer.
  Test: `tools/spectate_settings_e2e.py --work W --server-http http://127.0.0.1:PORT/watch` (keyboard events drive Settings; screenshots of all Spectator Site rows).
