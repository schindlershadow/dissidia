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

## Spectator-5 additions (3 Dec 2026, branch spectator-5, refs #179)
- **Breaks come from the game's own state.** A fighter's break lives in its damage handler (vtable 0x08AE7B50, owner +16, state +8): 3 = the break reaction (BRV zeroed), 4 = the refill, back to 0 when the break is finished. The handler is
  `*(*0x089D69F8 + 24 + 4 * side)` for the two slot fighters; the tag team code (`dissidia_tagteam_break_handler`, tagteam.cpp, read only) knows the extras' copies. `spectate.cpp` `find_handler()` publishes `F_BROKEN` = state 3 or 4 directly, and
  `E_BRV_BREAK` fires when the state rises (attacker = the last foe whose BRV hit landed, else the nearest foe), so a break with nothing to gain (no stage BRV left) is still a break. Without a handler the old BRV based latch is the fallback
  (BRV > 0 -> 0 from a foe's hit, not from the fighter's own HP attack window, no "attacker gains" condition). Measured (stage 3 / 8, fast_start, `PSPRECOMP_SPECTATE_BREAK_PROBE=1`): break at tick 57 (state 3), refill from tick 327 (state 4), state 0 at tick 719 with BRV back at base.
  The web label follows the flag: `tests/s5_break_labels.mjs` (REPLAY of a real fight: label on at the break, mid break, 0.25 s before the end; off after).
- **Offline publishing for tests:** `PSPRECOMP_SPECTATE_OFFLINE=1` + `PSPRECOMP_SPECTATE_SERVER=127.0.0.1:PORT` (+ `PSPRECOMP_SPECTATE_HTTP`, `PSPRECOMP_SPECTATE_ID`) makes a single-player `fast_start.py` fight publish to a local server (one command instead of two online copies).
  Real e2e: `spectate_server.py serve --config <local config>`, `fast_start.py plain --player jecht --cpu bartz --stage 8 --strength 7 --seconds 110 --env ...`, `GET /api/matches/N/replay`.
- **Stage BRV: NOT found.** The retail centre-top number was searched for with the handler words, the pair object `*0x089D69F8` (C+0x68 is the clock seconds), a RAM scan for the break bonus (it is a constant 1984 in every break seen, stage 3 and 12,
  booked at handler +36 of the attacker for one frame and added to its BRV) and the heap around it: no dynamic word. The web HUD already shows `.hud-sbrv` under the timer when the stream carries a pseudo entity of kind 7
  (`type` = the value, never drawn); the game does not publish it yet.
- **Assist gauge** sits under the HP bar, attached, two sections with a gap (retail), mirrored for the right side; on phones too (thin). **HP move banner** is retail's plate above the fighter's name tag, following it (clamped to the screen).
- **Stage ids and names: one source** `spectator/web/src/stages.js` (names from the game's own text `mess_pk_chara_select_0.bin` entry 1; map files from the game's PACKAGE.BIN reads). `public/stages/*.json` no longer carry names (the old ones were wrong: 9 "Planet's Core", 0 "Order's Sanctuary" ...).
  Measured with `fast_start.py --stage-index 1..34` and a log of the PACKAGE.BIN reads (`[HLE] sceIoLseekAsync` offsets -> entries): the 18 selectable stages are ids 0 one00, 1 two00, 3 thr00, 4 for00, 5 fiv00, 6 six00, 7 sev00, 8 eht00, 9 nin00, 10 ten00, 12 org50,
  15 ele00, 16 twe00, 17 thn00, 18 vsi00, 19 vni00, 20 vth00, 21 vtw00; all 15 Omega entries (index 19-34) load the SAME ids / maps (Omega is a rules flag, not another map). Ids 2 and 11 never come out of the stage list: the disc's map table has `two05` and `org00`
  (families of two00 / org50), used here for ids 2 and 11. Id 2 is CONFIRMED by data: the fighters of stored match 3 (stage 2) stand on a floor of the two05 blockout in 98.7 % of the samples (27 % on the two00 alias); id 11 is inferred; 13 and 14 have no file in the map table. Other maps on the disc: dun*, nar*, wld* (story / world map), sky*, org90, zzrrff.
- **Entities.** The gold "ghost" was an assist: the game keeps each fighter's assist actor all match, parked at the origin (script 1) until it is called. The publisher no longer sends a parked assist; the viewer hides one at the origin too. An assist is the assist
  character: a translucent copy of the character's model with the ISO, else the stand-in in the character's colour (`charColor`). The EX Core is a faceted crystal; unknown objects are glows, never humanoids. Projectile glow is capped, beams are at most 10 m, follow pitch, and
  trails reset on a jump; entities far outside the stage are not drawn.
- **Real stage visibility.** Scenery between the camera and a fighter is dithered away in the stage shader (4 fighter rays), every fighter has a team coloured X-ray silhouette where something is in front of it, the follow camera frames tighter on real stages.
- **Stage load status** (`.stage-status`): "Loading stage...", "Stage from your disc: simple|full detail" (2.6 s), "Stage not on disc", "Error: ...". The Stage detail setting reloads the stage at once. Found while testing: `isoState` emits on every progress tick of the OPFS copy and each emit reloaded all rigs; now the viewer only reacts when the disc changes.
  `tests/stage_paths.mjs` (ISO + REPLAY) runs file input / OPFS copy / saved handle at phone and desktop size.
- **Pause:** the per-fighter ground envelope (2D and 3D fallback) ran on wall-clock time and settled fighters while the replay was paused; it now runs on game time (`src/gdt.js`), a seek snaps. 2D: the icon, its lines, tag and effects share the ground x/z anchor, height shows as the shadow (smaller, fainter) and an air ring; 3D lines go chest to chest.
- Tests: `npm test` (+ `s5_checks.mjs`, `s5_ui.mjs`), `s5_break_labels.mjs`, `stage_paths.mjs`.
- **Blockouts from the real geometry (all stage ids, incl. 2 and 11).** `spectator/web/tools/gen_blockouts.mjs` (development time, `ISO=<disc> node tools/gen_blockouts.mjs [ids]`) takes the upward facing triangles of `map/<name>.gmo`, clusters them into floor levels by height,
  rasterises on a 1 m grid, downsamples to 2 m cells and merges them into coarse boxes; only numbers are written to `public/stages/<id>.json`. `tools/roi.json` holds each stage's playfield as the in-game probe saw it (the search area is that grown by 30 % + 10 m, levels
  below base - 40 m / `ymin` are scenery: clouds, the abyss). The old probe-only blockouts missed every floor the fighters had not visited (Crystal World had one level, now 8 levels / 75 boxes). Check: `tests/blockout_sheet.mjs` (real top-down map beside the boxes, coverage figure; the
  figure is low only where scenery below the stage was dropped on purpose: 3, 16, 17, 19) and the fighters of the stored matches: standing samples on a box of the right height 98.0 % (stage 8), 94.6 % (6), 98.7 % (2), 90.3 % (9) against 96.5 / 73.1 / 27.4 / 17.1 % before. Ids 13 and 14 have no map, so no blockout.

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
- **Disc files for the shared extract manifest (spectator-6):** `spectator/web/src/audio/disc_files.js` exports `AUDIO_DISC_FILES` (PACKAGE.BIN paths / patterns and the loose `DATA/BGM/*.AT3` with size estimates). All audio reads go through two functions (`source.pkg(path)`, `source.loose(path)` in `isoaudio.js`; default = the loaded ISO reader), replaceable with `setAudioSource({pkg, loose, available})` so extracted data can serve them without a whole-ISO copy.

## Spectator-6 additions (3 Dec 2026, branch spectator-6, refs #179)
- **Move effects** (`spectator/web/src/fx/movefx.js`, `view3d/movefx3d.js`, `view2d/movefx2d.js`): original slashes, dash streaks, ground waves, impact rings, pillars, beams and element bursts (fire flame, ice shards, thunder bolt, dark void, holy / steel cross, wind / water swirl) for moves
  that create no projectile object. A recipe is a list of timed steps in animation frames; the player is a pure function of each fighter's attack script (100..399, 10000..19999) and motion time `mt`, so pause / seek / slow motion stay in step. Table: `PROFILES` (all 31 characters: elements, HP default, BRV cycle by script id),
  `TITLES` (explicit HP titles per character, e.g. Lightning Strike = thunder dash slash, Razor Gale = wind spin, Crushing Blow = dive + ground wave, Hell's Judgement = holy pillar), then title keywords (element words, type words), then the profile. HP titles come from the `hpMove` event (normalised: `Hell?s` -> `hell s`).
  A move whose fighter owns a live bullet / beam entity gets no duplicate beam / pillar / burst. Reduced motion (`calm`): no sweeping primitives, rings and glows only fade; `off`: nothing. Effects are additive, thin or hollow, alpha-capped (the glow is a ring-like halo) so fighters stay visible.
- **EX Burst cinematic.** What the stream carries (stored matches 1, 4 and a local e2e): `exb_start` .. `exb_end` ~12 s (364 ticks); the burster's script goes 8000 (intro) -> 8101 / 8102 (hits, mt running) -> 8500 (finisher) -> 8600 (release), the victim's FL_EXB flag is set and its script is 550 / 551 / 700; **both fighters are teleported to the origin (0,0)** (the others stay), `mo` never changes
  (constant per fighter), and the burst's name is the `hp_move` event right after the start ("Time Compression", "Gestalt Drive"). `session.js` keeps burst windows (open at the event, close at `exb_end` or when the burster leaves 8xxx) with the pre-burst positions and `sample.cine`; the pair is shown where the fight was (offset kept, face to face when both sit on one spot).
  With the ISO the rig plays the real burst motions (script -> motion table has 8000 / 8101 ...). Camera (`fx/cine.js`, `view3d/index.js frameCamera`): close, low, orbiting shot per phase, blended in / out by the window ease; exposure lowered; 2D zooms on the pair. Overlay (`fx/exburst.js`, `style/cine.css`, state based): vignette, letterbox bars, the title, a stylised 12-segment input gauge following the phases, element-coloured flashes on every burst hit
  (`MoveFxPlayer.impact`: ring + halo at the victim), end splash with the damage (victim HP lost since the start). New event `exBurstEnd` (wire `exb_end`).
- **2D map.** `iso/stagemap.js` renders the stage model once from above (orthographic, textured, lit from the screen-space derivatives, height tinted, ceilings and props above the highest floor and scenery below the lowest floor clipped) into a canvas kept in memory (`stage.dataset.map2d = loading | real`); without the ISO `drawBlockout` draws the stage's blockout levels (the 2D view had no stage drawing besides a round arena before). Test: `tests/s6_map2d.mjs`.
- **Stage BRV found.** The retail centre-bottom number (between the two HP bars; the bonus a break pays, 1896 / 1857 / 1945 / 1978 in the runs; it changes during a fight, 1896 -> 2175) lives in a 3-word record pointed to by the battle overlay slot **`*0x08AE7CA0`**: word +8 is the current pool, +0 / +4 keep the opening value. How: RAM dump + screenshot at the same moment, every word equal to the displayed value, then poking each candidate and looking at the HUD: only a draw-side copy (`18001601, cur, shown`) changed the picture at once; the record behind `0x08AE7CA0` is where the value changes (it went 1896 -> 2175 with the HUD).
  `spectate.cpp collect_ents` publishes it read-only as a pseudo entity of kind 7 whose `type` is the value; the web HUD's `.hud-sbrv` shows it (`tests/s6_effects.mjs MODE=sbrv`). Verified on 3 configurations (Lightning vs Kain stage 8, Jecht vs Bartz stage 3, Lightning vs Terra stage 3 e2e: 1978 on all 817 ticks).
- **Assist gauge** is half the HP bar's width (attached, two sections, mirrored; phones too).
- **Saved disc.** Chromium keeps the file handle (granted -> silent load on reload; 'prompt' -> one-click "Use saved disc" and the first click anywhere asks again). Everything else (Firefox, Safari, phones) extracts only what the viewer needs into the OPFS (`iso/extract_manifest.js` lists the groups with size estimates, `iso/extract.js` is the store, `iso/isofs.js` reads it through `ISO.store`):
  characters (costume 1 model + motion table, ~100 MB measured), stages (11 MB), audio core / voices (audio module's `AUDIO_DISC_FILES`), lazily: other costumes (~160 MB) and stage sound banks when first read from the disc, music tracks when first played (`iso/audiosrc.js` -> `setAudioSource`). Measured on the US disc: 114 MB for the up-front part (the disc is 1.7 GB), 1 s. `localStorage dissidia-disc` = { name, size, id }; the status reads "Disc loaded from last visit";
  "Forget saved disc (N MB)" removes everything; a legacy whole-ISO OPFS copy is migrated (extracted, then deleted). Tests: `tests/iso_persist.mjs` (handle, extracted archive, migration, 'prompt' + first click), `tests/s6_extract.mjs` (real disc: size before / after, reload, models + stage from the archive alone, forget). Firefox: only emulated (the no-handle path in Chromium; the installed system Firefox cannot be driven by playwright-core).
- Tests: `npm test` (+ `s6_checks.mjs`), `s6_effects.mjs` (moves / burst / sbrv shots), `s6_map2d.mjs`, `s6_extract.mjs`.

## Identity, ranking and chase (spectator-7, 3 Dec 2026)
- **Identity sync** (`psp_spectate_cfg::identity_sync_async`, runtime/src/psp_spectate_cfg.cpp): `POST /api/identity {discord_id, link_uuid}` over HTTPS with the publisher headers, at registration and at every new match (deduped, re-sent every 30 min). The Discord id is the numeric READY user id
  (`psp_discord::user_id()`, memory only). The sidecar UUID lives in `DSPLAYER.UID` inside the `<disc>GameData00` save folder: packed by the cloud sync container (psp_cloudsync.cpp `pack_save`, not hashed), skipped by the save export / zip (psp_savearchive.cpp). When the server answers `regenerate`
  (the UUID was copied to another Discord account) a new UUID is written and posted. Server side, ranking and the full design: tools/spectate_server/PROTOCOL_V2.md section D. Test env: `PSPRECOMP_SPECTATE_DISCORD_ID` (mock Discord id), `PSPRECOMP_SPECTATE_SIDECAR_DIR` (a folder used as the save folder, also under `PSPRECOMP_NO_SAVE`).
- **CHASE** is emitted only when a foe's blow-away of the victim (scripts 700/701/750/751, not within 60 ticks of the previous one) is followed within 45 ticks by the attacker's dash (>= 2 ticks at >= 2.5 units per 30 Hz tick, closing from <= 30 units); the old rule fired on every blow-away (partners, stage hits and the 700/701 flip included:
  on the 6 stored matches 256 events became ~10 plausible ones). The game's own chase flag is not known. The web app additionally ignores chase events whose attacker is not moving fast (older replays) and repeats within 3 s.
- Real-game e2e: `tools/spectate_identity_e2e.py` (fast_start fight publishing to a local server with a mock Discord id and a sidecar dir: checks the stored identity row, no clear-text id, chase events each followed by a dash).

## Spectator-8 (4 Dec 2026, branch spectator-8, refs #179)
- **True colours.** The tint on the models came from the hidden-fighter silhouette pass: a team-coloured copy of every mesh drawn with depth test GREATER, which also passes where one part of the fighter is behind another (arm over torso, hat over face) and on z-noise of the surface itself, so it
  coloured the model all the time. Now (`view3d/index.js addXray`): the ghost is a neutral white edge glow (MeshNormalMaterial, fresnel alpha, no team colour) and it is drawn only where it is NOT on the fighter's own pixels: the fighter's materials write stencil 1 and the ghost refuses stencil 1
  (renderer created with `stencil: true`), so only real occluders (scenery, another fighter) show it. Lights are neutral white (the stage-hued hemisphere / rim lights tinted the lit stand-ins). Team colour is only on tags / rings / HUD with real teams, per-player neutral accents otherwise (unchanged, `fighterColor`).
  Remaining deliberate colour: the Players podium hue-shifts a STAND-IN to the player's costume 2 / 3 (a hint, real models need no tint). `Viewer3D.draw()` renders one frame on demand (used by the test), `setXray(on)` switches the ghost.
  Test `tests/s8_colors.mjs`: same frame rendered with the ghost hidden / shown, every fighter's screen box compared pixel by pixel (stand-ins: 0 differing pixels in 1v1, FFA, 2v2; with the stencil removed 15-23 % differ, so the test would catch a regression); `ISO=... node tests/s8_colors.mjs` for real models (1v1 2/7282, FFA 22/45912, 2v2 41/60081 pixels, genuine occlusion by the stage / the other fighter).
- **History on phones is static** (`style/theme.css` phone block, `ui/history.js`). The yellow flash: `.plate`'s own background is the GOLD frame gradient and the navy `.plate-in` paints over it; with `content-visibility: auto` Chrome skips the inner content of rows scrolled into view for a moment, showing the bare gold box.
  Removed on phones / touch: content-visibility (all lists), plate gradients, clip-paths, sheens, drop-shadows (a plate is one flat navy box with a hairline gold border), variable row heights (History rows 150 px, Players rows 68 px, explicit 3-row grid), images / canvases in lists.
  Live inserts are batched: at the top of the page a finished match is inserted at once, scrolled down (> 60 px) it waits behind a sticky "N new matches" pill (click: insert, jump to top; changing a filter drops the held ones). Test `tests/s8_history.mjs` (computed styles, gold-pixel share of screenshots after fast jumps, p95 frame time at 4x CPU slowdown, pill).
- **Perf overlay `?perf=1`** (`src/perfhud.js`; `https://dissidia.schindlershadow.com/watch/?perf=1#/history` or `#/history?perf=1`): fps, frame time p50 / p95 / max over 2 s, slow frames (> 33 ms), long tasks (> 50 ms; Chromium only, Firefox has no such API, the slow-frame count stands in), scroll speed; tap to collapse, "Copy" copies the line.
  **Profiling on Firefox for Android over USB:** on the phone enable Developer options > USB debugging, and in Firefox (Nightly / Beta / release) Settings > Remote debugging via USB; on the computer `adb devices` (accept the prompt), open `about:debugging` in desktop Firefox > Setup > enable USB devices > Connect the phone > Inspect the tab.
  Performance tab > record, scroll the History page on the phone for ~5 s, stop: look for long "Paint" / "Composite" bars, then the Frame rate graph; the Inspector's paint flashing (Settings > "Highlight repaints" in the Toolbox) shows which area repaints on every scroll step. Compare with and without `?perf=1`.
- **Players re-order animation** (`ui/players.js`): when the list changes while the page is open (server push or demo) rows FLIP-slide to their new place (Web Animations, 0.75 s), a row that climbed gets a gold rise trail, a "up N" chip and its rank number counts down to the new rank; podium plates re-enter (`.swap`) and the 3D figures sink / rise (`ui/podium.js`, new figure rises 0.9 s, the replaced one sinks 0.45 s). Reduced motion: none of it, the order just updates.
- **Demo mode** `#/players?demo=1` (`src/demo.js`): 25 made-up players (ranks, costumes, most-played characters) in browser memory, no request to the server and nothing written to it; a bar with "Simulate rank change" (three scenarios in turn: new number one + a list climber; silver / bronze swap + climbers; a new bronze) and "Reset". Works with and without a loaded disc (stand-ins / real models, the podium rebuilds when the disc loads).
  Test `tests/s8_players.mjs` (`ISO=... ` adds the real-model screenshots); shots `s8_players_demo_{desktop,phone,rising}[_iso]`.
- **Stand-in facing** (`spectator/web/src/facing.js`, used by the 3D stand-ins and the 2D wedge): moving (> 1.2 m/s on the ground) -> movement direction; standing still -> the stream's target if it is a live foe, else the nearest live foe; otherwise keep the heading. The stream's own yaw is not used (idle fighters looked away). Turn = exponential slerp (rate 8/s), a seek snaps. ISO rigs keep the stream yaw. Test `tests/s8_facing.mjs` (idle fighter with its target behind it ends up facing it, smoothing, movement, KO target, 3D + 2D mock match).
