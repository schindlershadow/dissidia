# Dissidia spectator server

One self-contained Python (>= 3.9, stdlib only) asyncio process, separate from the unauthenticated UDP `adhoc_relay`.
Stack: the report service (`tools/report_service`) is stdlib Python behind Apache and the relay is a systemd user service; this follows
both. The relay has no Dockerfile, so none is shipped (a `python:3-slim` image with the four .py files would do).

Implements `docs/SPECTATOR_PROTOCOL.md` v1 (branch spectator-client) for ingest, and the shapes the web app (`spectator/web`, branch
spectator-web) expects. All publisher-protocol code is in `schema.py`; web-app shapes in `webcompat.py`.

```
game --UDP 27610--> ingest (HMAC tag, TOFU publisher binding, rate limits, replay guard, active-publisher election + ACK, dedupe by tick)
   -> per-match delay buffer (delay_ms, 750) -> KEY/DELTA/EVENT stream records
   -> viewers (WebSocket)   and   SQLite (finished matches)  -> history REST + replay
```
## Ingest (protocol sections 1-3, 9)
* Datagram parse + HMAC-SHA256 tag check with the token bound to `publisher_id` by the first HELLO (trust on first use; binding resets after
  `binding_ttl_days` idle). HELLO must be >= 64 bytes; WELCOME/ACK/ERROR go back to the source address only for valid tags.
* Per publisher 40 datagrams/s and 8 KB/s (config), per source IP bucket, 20 new publishers per IP per hour, replay window of 64 sequence numbers.
* Matches: by `match_id`; fallback merge by `room_hash` + `roster_hash` + ordinal within 90 s. Headers of later publishers must agree
  (roster hash, stage, fighters) or are refused.
* Election (2.1): one active publisher per match, lowest `rank` among those heard in the last `active_silence_s` (3 s), sticky while it
  sends ticks; a silent active is replaced on the next ranked heartbeat; the new active gets `want_key`. ACKs (<= 2/s per publisher) carry
  active / have_header / result_ok / last_tick / acked_event_seq / K_max / decimate (decimate 2 above `decimate_above_live` live matches).
  Ticks from any publisher are accepted and de-duplicated by tick number inside the delay window; events by (tick, type, a, b).
  The first RESULT wins, later ones are compared (mismatch counted + logged).
* A match ends when RESULT arrives (flushed after the delay), all publishers sent BYE/ended, or nothing arrives for `idle_timeout_s`
  (stored with `incomplete: true`). BYE reason 3 (opt-out) deletes the match (`delete_on_optout`). Matches under `min_store_frames` ticks are dropped.
* Spec ambiguities resolved in `schema.py` header (mtime +8 rule when bit3 clear, absent fighters carried forward): confirm with the client side.

## Stream records (native, binary)
One WS binary message = one stored record (see `schema.py`): INFO json, KEY (full state, every 60 ticks), DELTA (changed-field masks),
EVENT, END json. Live catch-up = INFO + last KEY + deltas/events since. Replay sends the stored records unchanged, so replay == live
byte for byte (tested for all modes, also `replay.bin`). Storage: SQLite, one zlib blob per match (about 30-40 KB/min for 4 fighters).

## API
Native and web-app endpoints are the same endpoints (the web app's shapes were adopted; nothing differs for a "good reason" except
the extra binary stream below).
| | |
|---|---|
| `GET /healthz`, `/metrics` | liveness; counters (json) |
| `GET /api/live` | `{matches:[header+live:true,viewers,duration]}` |
| `WS /ws/lobby` | `{type:'lobby',matches}` every second (web app) |
| `WS /ws/live/:id` | web app stream: `{type:'info',match}`, catch-up + live spec-section-9 tick json `{m,t,f:[{i,x,y,z,yaw,s,mo,mt,hp,brv,ex,as,fl,tg}],e:[{q,t,k,a,b,v}]}` (x/y/z = raw/32, yaw radians, mt = mtime/4, events ride on the next tick message), `{type:'viewers',n}`, `{type:'end',result}`, close |
| `GET /api/matches?mode=duel\|tag2\|tag3\|ffa\|group\|party\|pve\|assist\|other\|N&char=ID&player=substr&stage=N&result=time&sort=long&from=YYYY-MM-DD&to=..&limit=&offset=` | `{total,matches:[header]}`, header = web shape (`id,mode,stage_id,rules[8],team_count,start_unix,players,fighters[{fid,team,owner,char_id,costume,role,hp_max,brv_base,party_pos,char_name,name}],result{winner_team,end_kind,end_tick,fighters[...]},duration,live`) plus `frames,winner,reason,events,size,keys` |
| `GET /api/matches/ID` | header + `keys` (keyframe ticks) |
| `GET /api/matches/ID/replay` | web replay file `{format:'dissidia-spectator-replay',version:1,match,frames:[tick json]}` |
| `GET /api/matches/ID/replay.bin` | stored binary records, each prefixed u32 LE length |
| `GET /api/players?q=`, `/api/players/NAME` | `{players:[{name,matches,wins,last,chars}]}`, detail + `losses`, `recent` |
| `WS /ws/live?match=ID` (binary) | native compact stream: list json, `{"op":"sub"|"unsub"|"list"|"watch"}`, records |
| `WS /ws/replay/ID[?speed=2&seek=TICK]` (binary) | native replay at 1x/2x/seek: `{"op":"speed","x":2}`, `pause`, `play`, `{"op":"seek","frame":TICK}` (answered by text `{"t":"seek"}` + keyframe/deltas) |
| `DELETE /api/my/matches` | headers `X-Spectate-Publisher: <16 hex id>` + `X-Spectate-Token: <32 hex>`: deletes all matches that publisher took part in |
| `POST /admin/revoke?pub=<16hex>` / `unrevoke` | `Authorization: Bearer <admin_key>`; or CLI `spectate_server.py revoke <pub>`; revoked publishers get ERROR 4 |
| anything else | static web app from `static_dir` (SPA fallback) |
Web app build: `cd spectator/web && npm ci && npm run build`, then copy `dist/` into `static_dir` (the app uses relative URLs, same origin).
The web app's own mock server and this server speak the same shapes; `SPECTATOR_SERVER=http://host:8800 npm run dev` points the dev server at it.

## Privacy
Names are only what the client sent (HELLO display_name / header player names; `CPU` for CPU). No IP is stored (rate-limit buckets are memory
only). Only the publisher id + token (needed for the tag check) are kept; matches link to publisher ids for "delete my matches".
Retention: `keep_days` (90), `max_matches`, `max_db_mb` (oldest first, hourly or `purge`). In-progress matches are lost on a crash (SIGTERM stores them).

## Ops
JSON config (`spectate_server.example.json`; `--config` or `$SPECTATE_CONFIG`), stderr logs (journald) with a stats line per minute,
`/healthz`. CLI: `serve | tokens | revoke P | unrevoke P | purge | stats`.

### Deploy (NOT done; needs the user's go-ahead)
1. Files + config + web build per the header of `dissidia-spectate.service`; `systemctl --user enable --now dissidia-spectate`.
2. Router forward UDP 27610 to the host (like the relay's 27500); DNS name e.g. `watch.schindlershadow.com` (CNAME as for `party`); the game's
   spectator server setting defaults to `host:27610`.
3. TLS reverse proxy for HTTP/WS to 127.0.0.1:8800. Apache (the report service already uses it): `a2enmod proxy proxy_http proxy_wstunnel rewrite`
   ```
   <VirtualHost *:443>  ServerName watch.schindlershadow.com   # certbot certs
     RewriteEngine on
     RewriteCond %{HTTP:Upgrade} websocket [NC]
     RewriteRule ^/ws/(.*) ws://127.0.0.1:8800/ws/$1 [P,L]
     ProxyPass / http://127.0.0.1:8800/
     ProxyPassReverse / http://127.0.0.1:8800/
     ProxyTimeout 120
   </VirtualHost>
   ```
   Caddy: `watch.example.com { reverse_proxy 127.0.0.1:8800 }`. Never expose 8800 directly (X-Forwarded-For is trusted from loopback only).
4. Update: stop service, copy .py files, start, `curl localhost:8800/healthz`.

## Tools / tests (in `psprecomp/tools/`)
* `spectate_fake_pub.py` synthetic publisher, modes 1-9, full client behaviour (HELLO, header, heartbeats, active/ACK, events, RESULT, BYE), `--dup/--drop/--kill-first`.
* `test_spectate.py` (`python3 -I psprecomp/tools/test_spectate.py`, ~70 s): decode vs generated state for all modes, live == replay
  byte-identical, seek, takeover after host drop with 10% loss, idle finalisation, bad tag/TOFU/revoke/opt-out/rate limit, web-app shapes,
  filters, static, retention.
* `spectate_loadtest.py --matches 50 --viewers 500 --seconds 40 [--compat]`.
