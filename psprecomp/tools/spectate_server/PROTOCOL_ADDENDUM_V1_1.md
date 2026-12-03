# Spectator protocol v1.1 addendum: link quality and budget (server -> client, all optional)

Wire version stays 1: every addition is a trailing field or a previously reserved field, which v1 readers already ignore (spec section 10).
A client that implements none of this keeps working; the server just keeps the defaults (decimate 1).

1. **HEARTBEAT (0x04)**: the old `u16 reserved` becomes `u16 rtt_ms` = the client's own smoothed round-trip time to the server in ms
   (0 = unknown). The client measures it with (2): time between sending datagram `seq` and receiving the ACK whose `echo_seq` equals it.
2. **ACK (0x82)**: after the existing fields (13 bytes) the server appends 10 optional bytes:
   `u32 budget_bps` (target upstream bytes/s for this publisher, 0 = no limit), `u8 bflags` (bit0 = degraded: the state stream is
   decimated, events keep full priority), `u8 quality` (0..100, the server's score of this publisher's link), `u32 echo_seq` (the `seq` of the
   publisher datagram this ACK answers). Parse them only if the payload is >= 23 bytes.
3. **decimate** (existing ACK field) is now actually driven by link quality: 1 = 30 Hz, 2 = 15 Hz, 3 = 10 Hz, 15 = 2 Hz (worst links,
   bflags bit0 set). `K_max` stays 4. The client applies a new value from the next TICKS datagram on.
4. **TICKS with decimate d > 1**: the client sends every d-th logic tick; tick `i` of a datagram is `first_tick + i*d` (not +i).
   The sender writes `d-1` into bits 4..7 of the datagram `flags` field (0 for d = 1); the server decodes with that value, so a change of
   decimate in flight can never mis-number ticks. Event records are unaffected and must still be sent for every event (events are cheap).
5. **Budget use**: `budget_bps` is advisory; a client may also lower K or skip HP/BRV deltas it can derive, but must never stop heartbeats
   or events. The server raises/lowers levels with hysteresis (degrade after 3 s of bad score, recover one level per 10 s), so the
   client does not need its own smoothing.
6. **Active election by link quality** (server side only, nothing to implement): score = 100 - loss (sequence gaps, up to 60) - jitter
   (up to 25) - RTT (up to 15) - late ticks (up to 15). The best link becomes active when it is better by 15 points for 3 s; a silent active
   is replaced immediately. Standby clients should keep sending 1 Hz heartbeats with `rtt_ms` so their score is known; the `ACK.active` flag
   remains the only thing that tells a client to send ticks.
Link data is also exposed to the web app: `link` object in `/api/live` entries.
