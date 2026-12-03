# Spectator protocol v2 (delta over SPECTATOR_PROTOCOL.md v1) - the one document for the client side

v2 changes three things: (A) the token never travels over UDP any more (registration and recovery over HTTPS), (B) the server tells each
publisher a link budget, (C) web sign-in for deleting your matches. Everything else (match_id, MATCH_HEADER, TICKS, events, RESULT,
the per-tick state, ACK/active election) is exactly v1. The server speaks v2 only (datagram version byte 2).
Base URL: `https://dissidia.schindlershadow.com/watch` (`<base>` below); UDP `dissidia.schindlershadow.com:27610`.

## A. Identity: register once over HTTPS, never send the token on UDP
1. **Register** (once per install, when sharing is first used): `POST <base>/api/register` (empty JSON body) ->
   `{"proto":2,"publisher_id":"<16 hex>","token":"<32 hex>","recovery_code":"XXXX-XXXX-XXXX-XXXX-XXXX","udp_port":27610}`.
   Rate limited per IP (HTTP 429: retry later, do not loop). Persist `publisher_id` (u64), `token` (16 bytes) and `recovery_code` next to
   settings.ini. The publisher_id and token are secrets: never show them, never log them, never put them in a URL, a report or a screenshot.
   Show the recovery code to the player ONCE with the text "Write this down. It lets you get your match history back after a reinstall,
   and delete your matches if you lose the game."
2. **Datagrams**: header byte `version = 2`; `publisher_id` = the registered id; `tag` = first 8 bytes of HMAC-SHA256(token, datagram bytes before the tag), as in v1.
3. **HELLO (0x01)** no longer contains the token. New payload: `u8 proto_min(2), u8 proto_max(2), u8 platform, u8 flags, str game_version,
   str display_name, u8[8] mac_hash` (padded to >= 64 bytes total, as before). It is tagged like every other datagram.
4. **No TOFU, no rebinding over UDP.** If the server does not know the publisher_id it answers ERROR code **6 "register first"**
   (the only untagged answers are ERROR 6 and ERROR 1; their tag field is 8 zero bytes). On 6: register (step 1), save, retry HELLO. A
   datagram with a bad tag is dropped silently. ERROR 4 = banned (stop, back off 60 s, as in v1).
5. **Sequence numbers**: `seq` counts up per datagram per session; a valid HELLO resets the server's replay window, so start at any value
   (1 is fine) after every HELLO; never reuse a seq within one session.
6. **Recovery** (reinstall, lost settings): `POST <base>/api/recover` `{"recovery_code":"..."}` (the code alone is enough: it is 100 bits and
   identifies the publisher; `"publisher_id"` may be added but is optional) -> same JSON as register, with the old publisher_id, a NEW token and
   a NEW recovery code (the old token and old code are dead; replace all three on disk). 403 = wrong code, 429 = rate limited (per IP, and
   5 wrong codes per id per hour; back off and tell the player). Settings entry "Reconnect with recovery code" asks only for the code.
   An id can only be re-keyed by this call or by the server admin; there is no takeover by timing out.
7. **Delete my matches from the game**: `DELETE <base>/api/my/matches` with headers `X-Spectate-Publisher: <id hex>` and
   `X-Spectate-Token: <token hex>` -> `{"deleted":n,"anonymised":m}`. Semantics: matches nobody else shared are deleted; in matches other
   players also shared, your name becomes "Player N". (A player who lost the install can do the same on the website, or via
   `POST <base>/api/my/matches/delete {"recovery_code":"..."}`.)
8. **Opt-out BYE (reason 3)** follows the same rule: a match nobody else contributed to is not stored; otherwise it stays and your
   own name claims are dropped ("Player N" unless another player's client sent a name for you).

## B. Link quality and budget (server -> client, optional trailing fields; v1 readers ignore them)
- **HEARTBEAT (0x04)**: the old `u16 reserved` is `u16 rtt_ms` = the client's smoothed round-trip time to the server (0 = unknown),
  measured with the ACK's `echo_seq` (below).
- **ACK (0x82)** after the 13 v1 bytes: `u32 budget_bps` (0 = no limit), `u8 bflags` (bit0 = degraded: event-only, no ticks; `decimate` is authoritative for the tick rate), `u8 quality` (0..100),
  `u32 echo_seq` (the `seq` of the client datagram this ACK answers). Parse only if the payload is >= 23 bytes.
- **decimate** (existing ACK field) now follows link quality: 1 = 30 Hz, 2 = 15 Hz, 3 = 10 Hz, 15 = 2 Hz (worst links, bflags bit0 set);
  `K_max` stays 4. With decimate d the client sends every d-th logic tick; tick i of a datagram is `first_tick + i*d`, and the sender writes
  `d-1` into bits 4..7 of the datagram `flags`. Events are never decimated.
- Standby clients keep sending 1 Hz heartbeats (with `rtt_ms`); the server picks the active publisher by link score (loss, jitter, RTT,
  late ticks) with hysteresis (better by 15 points for 3 s); `ACK.active` stays the only thing that tells a client to send ticks.

## C. Web sign-in from the game (so players can manage their matches on the website)
`POST <base>/api/weblogin` with headers `X-Spectate-Publisher` and `X-Spectate-Token` ->
`{"code":"XXXXX-XXXXX","expires_in":600,"link":"https://dissidia.schindlershadow.com/watch/#/me?code=XXXXX-XXXXX"}`.
The code is single use and valid 10 minutes; the link carries it in the URL fragment (never sent to servers, never in access logs).
Settings > Network > Spectator gets a button **"Manage my matches on the web"** that calls this and shows the link as selectable text plus a
QR code of `link` (and "valid 10 minutes, one use"). Do not store the code. Rate limited (429) per publisher.

## Client checklist (in order)
1. Setting "Share my online matches" (opt-out, default on) unchanged. On first use or after ERROR 6: `POST /api/register`, persist, show recovery code once.
2. Switch all datagrams to version 2; HELLO without token (A.3); tag with the registered token; seq restarts after HELLO.
3. Parse the optional ACK fields; apply `decimate` (+ flags bits 4..7 on TICKS); report `rtt_ms` in HEARTBEAT.
4. Settings entries: "Manage my matches on the web" (C), "Delete my matches" (A.7), "Reconnect with recovery code" (A.6).
5. Never print publisher_id, token or recovery code to last_run.log, reports or the UI except the one-time recovery code display.
