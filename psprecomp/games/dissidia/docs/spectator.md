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

## Spectator-3 additions (3 Dec 2026, branch spectator-3)
- **Objects (protocol 4.4, 0x07 ENTITIES).** `spectate.cpp` tracks the battle's non-fighter objects read only and sends them after each TICKS datagram (32 max, delta coded, full first tick).
  Magi bullets (projectiles, orbs, beams) are not actors: the battle overlay's bullet update `FUN_08AD2AF4(bullet)` is wrapped and only notes the bullet's address (`bullet_hook`, battle overlay,
  falls through to the menu / extra overlay's own code at that address); `collect_ents` reads pos `+0` (floats), dir `+0x20`, emitter `+0x64` (its magi record `+0x24`, id = u16 at `+0`), owner actor `+0x68`,
  age `+0x78`, state `+0x80` (0 birth / 1 flight / 2 death), size `+0xB8`, lifetime `+0xE8` (9999 = persistent). Actors of kind != 0 (assist 1, summoned object 3, EX core 6) are noted by framerate.cpp's
  actor step (`dissidia_spectate_note_actor`). `PSPRECOMP_SPECTATE_ENT_TEST=1` (offline, fast_start) logs `[ENT]` lines (raw bullet / emitter words once per bullet). `ok()` accepts the high RAM region (0x0F..).
  Server: R_ENT record before the tick's KEY / DELTA (only when the list changed), web JSON `o`. Web: orbs / bolts / crystals / beams with trails by owner character and type (hand-made table
  `src/fx/entstyle.js`), summons as pillar + ring, assists as a translucent stand-in figure, cores as a spinning crystal; 2D draws glowing dots, rings and discs. The retail effect models are not used (the
  stream carries no effect id; the ISO rigs only pose fighters).
- **HP move titles decoded (no more raw glyph guessing).** The character's text bank (`*(pack+4)` blob of the plain layout) stores LEB128 glyph codes, not UTF-16: after the length prefix, `0x1C 0x00` is a style
  code, space is 0x20, A..Z = 0x60..0x79 (ASCII + 31), a..z = 0x7A..0x93 (ASCII + 25), 0x12D = '!', 0 ends. Read from live banks ("Final Requiem", "Meltdown", "Seraphic Star", "Lightning Strike"); digits
  (0x56..0x5F) and punctuation other than '!' are guesses / unknown ('?'). `FUN_0887AD78` / `FUN_0887A800` / `FUN_0887A940` show the other two layouts (OFF4, UTF8). The hook dedupes the same (actor, index)
  within 1.5 s and drops prompts ("Bravery Break!", "Rapidly tap ..").
- **BRV Break fix.** a = victim, b = attacker was right all along in the chain; the bug was the *detection*: an HP attack leaves its attacker at 0 BRV (spend), which was reported as a break of the attacker.
  Now a break needs a foe that GAINS bravery in the same tick and no HP-attack window (banner / HP hit in the last 1-3 s) on the victim; F_BROKEN is a latch (set by the break, cleared when BRV is back at the
  base BRV, as retail), not "BRV <= 0". The web no longer derives breaks from BRV 0.
- **Web fixes.** 2D freeze: a negative ellipse radius (`rad * (1 - lift/400)` with the game's absolute y) threw out of the frame loop; the loop is now fault tolerant and y is ground relative. 2D gestures
  (pointer pinch / two-finger pan / wheel zoom about the cursor; `touch-action: none`). Floors: levels follow the real floor height learned from standing fighters (the probe rounds to 1 m), upper levels fade
  with hysteresis instead of popping. Retail-style HUD panels (vertical EX tube, big BRV number with BREAK over it until the base BRV is back, purple lethal BRV, framed green / yellow / red HP bar with a damage
  trail, exact mirror for the right team). Lock-on ring on the followed fighter's target; the per-fighter camera follows the replacement after a tag-out / KO. Chase: speed lines follow both fighters,
  the interpolation no longer snaps for fast movement (teleport threshold 30 m).
- **Lock target:** published as before (`target`, actor `+0x2FC`, the lock block's cached target, the retail opponent `+0x300` is the fallback); `+0x2FC` is 0 during intros.
- Tests: web `npm test` (checks, ents_parse, hud_states, view2d_anim, iso_persist, fullscreen), `tools/test_spectate.py` (test_0_entities), real e2e: `mp_fast.py` against a local server (`PSPRECOMP_SPECTATE_SERVER`,
  `PSPRECOMP_SPECTATE_HTTP=http://127.0.0.1:PORT`) + `tests/live_ents.mjs` / `replay_ents.mjs` screenshots.

## Spectator-4 additions (3 Dec 2026, branch spectator-4)
- **Real stage from the viewer's own ISO** (`spectator/web/src/iso/stagemodel.js`, `stageload.js`, `view3d/realstage.js`). The stage is `map/<name>.gmo` on the disc (PACKAGE.BIN by path hash, same reader as the character rigs); stage id -> map name is
  `STAGE_MAP` (one00 two00 - thr00 for00 fiv00 six00 sev00 eht00 nin00 ten00 - org50 - - ele00 twe00 thn00 vsi00 vni00 vth00 vtw00, from the refl-surfaces stage table; ids 2 / 11 / 13 / 14 have no map and keep the generated arena).
  The GMO is decoded in the browser (bones -> world matrices, parts baked into world space, one geometry per layer + texture + alpha flag; 20-35 draw calls), GIM textures decoded to RGBA. **Alignment is identity:** game x/y/z metres equal
  the model's units (checked by ray-casting the model at every blockout level: stage 6 5/5 levels exact); the stage group is just shifted by `-baseY` like the fighters. Nothing is stored: decoded data lives in memory for the session (cached per stage id).
- Layers by bone group name: `*SKY*` roots = far background (own render pass first, follows the camera, never covers the stage), `CA_` / `CO_` / `ID_` roots (camera / collision / id helpers) are not drawn, bones under `UV<n>` = scrolling
  surfaces (texture offset animated), everything else = main. Material flags (GMO 0x8081 = 5 -> alpha) + texture alpha (partial alpha -> blended, 0/255 -> cut-out) pick transparent parts; opaque parts are single sided (the stages are interior shells:
  walls between the camera and the fighters are culled instead of hiding them). No lighting (vertex colour x texture, like the PSP).
- **Stage detail** (Settings, `stageDetail`: full / simple; default simple on touch devices): simple skips the sky model (flat colour of the sky texture), soft transparent parts and scrolling, trims scenery beyond ~2.4 x the blockout radius and drops mipmaps.
  Draw calls (phone viewport 390x844, whole scene incl. 4 real rigs): stage 27-32, total 85-105 (tests/stage_check.mjs budget: stage <= 40, total <= 220).
- A progress bar (`.stage-load`) shows during the load; the blockout slabs and the generated arena are hidden (the slabs stay as the ground: `floorAt`), and come back if no ISO / the stage fails. Without an ISO nothing changes.
- Not done: gear / door / elevator animation (the game drives them from script; the GMO has no motions), per-stage fog and the sky's own motion, collision from the `.id` file.
- Tests: `tests/stage_check.mjs` (in `npm test`; the ISO part needs `ISO=<disc> REPLAY=<replay.json>`, read-only, test-only file input), `tests/real_stage.mjs` (screenshots + `renderer.info`). The old `checks.mjs` "Watch replay opens the stored match" race
  is fixed (the client polled the server 12 x 1.5 s for the stored match; now 40 x, and the test waits 60 s).

## Spectator-audio additions (3 Dec 2026, branch spectator-audio)
Sound effects, voice lines and music in the spectator stream and the web app. Protocol: events 0x18 SE, 0x19 VOICE, 0x1A BGM (`docs/SPECTATOR_PROTOCOL.md` section 5).
- **Game side (read only, `spectate.cpp`).** `FUN_088A24D4(1, cue, category, 0)` is the game's one sound request function (category 1 = effect, 2 = voice; the cue is `100 x bank id + slot`, the engine
  has already added the variant offset). The wrapper chains after tagteam_menu.cpp's own wrapper of the same address. Who asked: `FUN_0883834C` (timeline `sound` op 0x0303) and `FUN_0884EA08` (the fighter's voice slot,
  arg0 = actor + 0xCF0) set the acting fighter while they run, and framerate.cpp's `actor_dt_hook` marks the actor whose step is running (`dissidia_spectate_step_actor`), so footsteps, hit-spawned sounds and
  anything else an actor's step requests are attributed to it; requests outside any step (hit sounds from the damage code, stage SE) carry emitter 0xFF. Music: `FUN_0889F234` (a1 = bgm_entry.bin id, the track usually
  starts while the battle loads, so the state is tracked always) and `FUN_0889F264` (fade out). `collect_tick` dedupes (same kind + cue + emitter within 2 ticks), limits to 4 SE and 3 voices per tick and emits
  the music state at the match start, on every change and every 5 s (`id | seconds played << 10`, so a viewer who joins or seeks late hears the right track at the right place). Events per tick: 16 (was 10).
  `PSPRECOMP_SPECTATE_NOAUDIO=1` leaves the hooks out, `PSPRECOMP_SPECTATE_AUDIO_TEST=1` logs `[SPECAUDIO]` lines offline (any fast_start fight).
- **Server:** names `se` / `voice` / `bgm` in the web JSON (`k`, `a` emitter, `b`, `v`); the cross-publisher dedupe also compares the value for these types (two different sounds in the same tick are both kept).
- **Web (`spectator/web/src/audio/`, hooks: `protocol.js` default branches, `ui/matchview.js` construct / dispose, `ui/shell.js` settings rows).** `player.js` plays in step with the session clock: seek stops everything and restarts
  the music at the right offset, pausing suspends the audio context, speed other than 1x mutes voices and music (effects stay up to 2x), slow-motion lowers the pitch a little, panning follows the emitter's screen position
  (`viewer.project(fid)`). Muted (no AudioContext) until the first click / key / touch; the header Sound button is the on / off switch; Settings has Volume / Effects / Voices / Music sliders (stored in `localStorage`
  `dissidia-spectator-audio`).
  - *With the viewer's ISO* (`isoaudio.js`): effects and voices = cue -> SSCF bank (`vendor/sharedsnd.js`, `sndbank.js`: PS-ADPCM, random groups pick a member) -> PCM; music = `bgm_entry.bin` (member of `main.bin`) -> loose
    `PSP_GAME/USRDIR/DATA/BGM/<file>.AT3` (ATRAC3plus) -> carta5 (pure JS, ISC) in a Web Worker (about 2-3 s per 2 minute track, once per track). Everything stays in memory. Not covered: voice lines the game streams as
    `.at3` files (not requested through the banks), stage ambience that is not a request.
  - *Without it:* original WebAudio sounds from the gameplay events (hit, BRV hit, break, KO, EX, EX burst, summon, assist, tag, chase, wall rush, end), UI button ticks and a generated ambient loop for music.
  - Tests: `tests/audio_check.mjs` (Playwright: muted before the gesture, synth nodes on events, volumes / toggle / persistence, a generated mock disc in a real ISO 9660 + PACKAGE.BIN layout (`tests/mock_iso.mjs`, tones only)
    for disc SE + voice + ATRAC3plus music, replay pause / seek), `ISO=<disc> node tests/iso_audio.mjs` (decodes one SE, one voice and one track from the real disc read only and logs durations; writes nothing),
    `tests/audio_events_count.mjs` (event counts of a stored match on a local server), server `test_spectate.py test_0_audio_events`, real game: `mp_fast.py` against a local server.
