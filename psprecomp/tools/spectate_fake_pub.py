#!/usr/bin/env python3
"""Synthetic spectator publisher: protocol-valid matches (docs/SPECTATOR_PROTOCOL.md v1) for every mode, with the full client behaviour:
HELLO/WELCOME, MATCH_HEADER until ACK, 1 Hz HEARTBEAT, TICKS only while ACK says active (3 ticks per datagram, first one full),
events retransmitted until acked, RESULT until result_ok, BYE.

  spectate_fake_pub.py --server 127.0.0.1:27610 --http http://127.0.0.1:8800 --matches 3 --mode all --seconds 20
  --seed N          deterministic matches (same seed+index => same match_id and states: several publishers merge)
  --dup K           K publishers per match (ranks 0..K-1; only the active one sends ticks)
  --drop P          each outgoing datagram is lost with probability P
  --kill-first S    publisher 0 goes silent after S seconds (host drop; the next ranked publisher must take over)
  --fast            do not pace
  --added ID:NAME   fighter 0 is an added fighter with this char id (34..255) and name; flag bit 15 (HP attack) is set in every second attack script
  --seed-token HEX  fixed 16-byte token for publisher 0 of match 0 (to test delete-my-matches / revoke)
Library: gen_match(seed, mode, seconds), FakePublisher, run_publishers().
"""
import argparse, asyncio, hashlib, json, os, random, struct, sys, time, urllib.request

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "spectate_server"))
import schema as S

# mode -> (teams per fighter, owner per fighter (0xFF cpu), role per fighter, humans, team_count)
LAYOUT = {1: ([0, 1], [0, 1], [0, 0], 2, 2), 2: ([0, 1], [0, 1], [0, 0], 2, 2), 3: ([0, 0, 1, 1], [0, 0, 1, 1], [0, 1, 0, 1], 2, 2),
          4: ([0, 0, 0, 1, 1, 1], [0, 0, 0, 1, 1, 1], [0, 1, 1, 0, 1, 1], 2, 2), 5: ([0, 1, 2, 3], [0, 1, 2, 3], [0] * 4, 4, 4),
          6: ([0, 0, 1, 1], [0, 0, 255, 255], [0, 1, 0, 1], 1, 2), 7: ([0, 1], [0, 1], [0, 0], 2, 2),
          8: ([0, 0, 0, 0, 0, 1, 1, 1, 1, 1], [0, 0, 0, 0, 0, 1, 1, 1, 1, 1], [0, 1, 1, 2, 2] * 2, 2, 2), 9: ([0, 1], [0, 1], [0, 0], 2, 2)}
NAMES = ["Zidane", "Cloud", "Squall", "Tidus", "Terra", "Kain", "Jecht", "Ender", "Lia", "Mog", "Vaan", "Yuna"]
K = 3


def h8(*parts):
    return struct.unpack("<Q", hashlib.sha256(b"|".join(parts)).digest()[:8])[0]


def gen_match(seed, mode, seconds, share_names=True, audio=False, added=None):
    """-> dict(header, ticks[(tick, states)], events[...], result). Deterministic from (seed, mode). added = (char id, name): fighter 0 is that added fighter."""
    r = random.Random(seed * 7919 + mode)
    teams, owners, roles, nh, tc = LAYOUT[mode]
    n = len(teams)
    mid = h8(b"fake%d/%d" % (seed, mode))
    players = [{"pid": i, "rank": i, "mac_hash": hashlib.sha256(b"mac%d/%d" % (seed, i)).digest()[:8].hex(), "flags": 0,
                "team": teams[owners.index(i)], "name": (NAMES[r.randrange(len(NAMES))] if share_names else "")} for i in range(nh)]
    fighters = [{"fid": i, "team": teams[i], "owner": owners[i], "char": r.randrange(1, 34), "costume": r.randrange(0, 4), "role": roles[i],
                 "hp_max": 10000 + 500 * r.randrange(8), "brv_base": 1500 + 100 * r.randrange(10), "party_pos": 0, "char_name": ""} for i in range(n)]
    if added: fighters[0]["char"], fighters[0]["char_name"] = added
    hdr = {"mode": mode, "teams": tc, "stage": r.choice([0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 18, 19, 20, 21]), "rules": [3, 1, 0, 0, 0, 0, 0, 0],
           "room_hash": h8(b"room%d" % seed), "roster_hash": h8(b"roster%d/%d" % (seed, mode)), "ordinal": 0, "start_unix": int(time.time()),
           "players": players, "fighters": fighters}
    pos = [[(-300 if teams[i] == 0 else 300) * 32 // 10 * 3 + r.randrange(-600, 600), 0, r.randrange(-3000, 3000)] for i in range(n)]
    hp = [f["hp_max"] for f in fighters]
    brv = [f["brv_base"] for f in fighters]
    f0 = 0
    ticks, events = [], []
    seq = [0]
    def ev(tick, ty, a, b, val, extra=b""):
        seq[0] += 1
        events.append({"seq": seq[0] & 0xFFFF, "tick": tick, "type": ty, "a": a, "b": b, "value": val, "extra": extra})
    ev(0, 21, 0xFF, 0xFF, 0)
    if audio: ev(0, 26, 0xFF, 1, 11362)     # BGM: playing, v = bgm_entry id | secs << 10 (the game repeats it every 5 s, below)
    total = int(seconds * 30)
    mt = [0] * n
    for t in range(total):
        sts = []
        for i in range(n):
            p = pos[i]
            tgt = next(j for j in range(n) if teams[j] != teams[i])
            p[0] += max(-420, min(420, (pos[tgt][0] - p[0]) // 6)) + r.randrange(-90, 90)
            p[1] = max(0, p[1] + (r.randrange(-300, 900) if p[1] > 0 or r.random() < 0.02 else 0))
            p[2] += r.randrange(-150, 150)
            script = 100 + (t // 25) % 30
            if t % 25 == 0: mt[i] = 0
            else: mt[i] += 8
            if t % 20 == 0 and r.random() < 0.3 and hp[i] > 0:
                d = r.randrange(100, 900); hp[i] = max(0, hp[i] - d); brv[i] = max(-500, brv[i] - d // 2)
                ev(t, 3, i, tgt, d)
                if hp[i] == 0: ev(t, 4, i, tgt, 0)
            c16 = lambda v: max(-30000, min(30000, v))
            p[0], p[1], p[2] = c16(p[0]), c16(p[1]), c16(p[2])
            sts.append((p[0], p[1], p[2], (t * 3 + i * 40) & 255, script, 59 + (t // 25) % 30, mt[i], hp[i], brv[i],
                        min(200, t // 12), 255 if i % 2 else min(200, t // 9), (1 if p[1] > 0 else 0) << 9 | (1 if hp[i] == 0 else 0) | (0x8000 if added and i == 0 and script & 1 else 0), 255 if tgt >= n else tgt))
        ticks.append((f0 + t, sts))
        if audio:   # sound requests: an effect every 6 ticks, a voice every 45, the music beacon every 150 (5 s)
            if t % 6 == 3: ev(t, 24, t % n, 0xFF, 21400096 + (t // 6) % 5)
            if t % 45 == 20: ev(t, 25, t % n, 0xFF, 21710000 + (t // 45) % 3)
            if t and t % 150 == 0: ev(t, 26, 0xFF, 1, (11362 & 1023) | ((t // 30) << 10))
    ev(total - 1, 22, 0 if sum(hp[i] for i in range(n) if teams[i] == 0) >= sum(hp[i] for i in range(n) if teams[i] != 0) else 1, 0xFF, 1)
    win = events[-1]["a"]
    res = {"end_kind": 1, "winner_team": win, "end_tick": total - 1,
           "fighters": [{"fid": i, "hp_left": hp[i], "brv_left": brv[i], "ko_count": int(hp[i] == 0), "hp_dmg": 100, "brv_dmg": 50, "max_combo": 3} for i in range(n)],
           "players": [{"pid": i, "placement": 1 + (i != 0), "score": 1000 * (i + 1)} for i in range(nh)]}
    return {"mid": mid, "header": hdr, "ticks": ticks, "events": events, "result": res, "n": n, "mode": mode}


class FakePublisher(asyncio.DatagramProtocol):
    def __init__(self, m, server, pid, token, rank=0, name="", speed=1.0, drop=0.0, kill_at=None, fast=False, rng=None, start_delay=0.0, bye=True, delay_ms=0, jitter_ms=0):
        self.m, self.server, self.pid, self.token, self.rank = m, server, pid, token, rank
        self.name, self.speed, self.drop, self.kill_at, self.fast = name, speed, drop, kill_at, fast
        self.rng, self.start_delay, self.bye = rng or random.Random(), start_delay, bye
        self.delay_ms, self.jitter_ms, self.sent_at, self.rtt = delay_ms, jitter_ms, {}, 0
        self.seq = 0
        self.welcome = False
        self.ack = {"have_header": 0, "active": 1 if rank == 0 and False else 0, "result_ok": 0, "acked_event_seq": 0}
        self.ever_ack = False
        self.tr = None
        self.sent = 0
        self.stats = {"tick_dgrams": 0}

    def connection_made(self, tr): self.tr = tr

    def datagram_received(self, data, addr):
        try:
            d = S.parse_datagram(data)
        except S.Bad:
            return
        if S.tag(self.token, d["signed"]) != d["tag"]:
            return
        if d["type"] == S.T_WELCOME: self.welcome = True
        elif d["type"] == S.T_ACK:
            self.ack = S.parse_ack(d["payload"]); self.ever_ack = True
            self.stats["ack_dec_max"] = max(self.stats.get("ack_dec_max", 1), self.ack["decimate"])
            self.stats["ack_budget"] = self.ack["budget_bps"]
            t0 = self.sent_at.pop(self.ack["echo_seq"], None)
            if t0 is not None: self.rtt = max(1, int((time.monotonic() - t0) * 1000) + self.delay_ms)

    def send(self, typ, payload, mid=0, force=False, flags=0):
        self.seq += 1
        dg = S.make_datagram(self.token, typ, self.pid, mid, self.seq, payload, flags)
        self.sent += 1
        self.sent_at[self.seq] = time.monotonic()
        if len(self.sent_at) > 200: self.sent_at.pop(next(iter(self.sent_at)))
        if self.dead: return
        if force or self.rng.random() >= self.drop:
            if self.delay_ms or self.jitter_ms:
                d = max(0, self.delay_ms + self.rng.uniform(-self.jitter_ms, self.jitter_ms)) / 1000
                asyncio.get_running_loop().call_later(d, lambda: (not self.tr.is_closing()) and self.tr.sendto(dg, self.server))
            else:
                self.tr.sendto(dg, self.server)

    dead = False

    def header_payload(self):
        h = dict(self.m["header"])
        h["players"] = [dict(p, flags=(1 if p["pid"] == self.rank else 0)) for p in h["players"]]
        return S.enc_header(h)

    async def run(self):
        m = self.m
        if self.start_delay: await asyncio.sleep(self.start_delay)
        t0 = time.monotonic()
        mac = bytes.fromhex(m["header"]["players"][self.rank % len(m["header"]["players"])]["mac_hash"])
        for _ in range(10):
            self.send(S.T_HELLO, S.enc_hello(self.name, mac), force=True)
            await asyncio.sleep(0.15)
            if self.welcome: break
        hdr = self.header_payload()
        mid = m["mid"]
        self.send(S.T_HEADER, hdr, mid, force=True)
        t_start = time.monotonic()
        nt = len(m["ticks"])
        idx, last_hb, last_hdr = None, 0, t_start
        evs = m["events"]
        while True:
            now = time.monotonic()
            if self.kill_at is not None and now - t0 >= self.kill_at:
                self.dead = True; return "killed"
            if now - last_hb >= 1.0:
                last_hb = now
                self.send(S.T_HB, S.enc_hb(idx or 0, 1, self.ack.get("active", 0), self.rtt), mid)
            if not self.ack["have_header"] and now - last_hdr > 0.5:
                last_hdr = now; self.send(S.T_HEADER, hdr, mid)
            active = self.ack["active"] or (not self.ever_ack and self.rank == 0)
            cur = int((now - t_start) * 30 * self.speed) if not self.fast else (idx or 0) + K
            if active:
                dec = max(1, min(15, self.ack.get("decimate", 1)))
                if idx is None: idx = max(0, cur - K) if not self.fast else 0
                while idx + K * dec <= min(cur, nt) or (idx < nt and cur >= nt):
                    grp = [t[1] for t in m["ticks"][idx:idx + K * dec:dec]]
                    last_tick = m["ticks"][min(nt - 1, idx + K * dec - 1)][0]
                    window = [e for e in evs if e["tick"] <= last_tick and ((e["seq"] - self.ack["acked_event_seq"]) & 0xFFFF) < 0x8000
                              and e["seq"] != self.ack["acked_event_seq"]][:32]
                    window.sort(key=lambda e: e["seq"])
                    ebase = window[0]["seq"] if window else 0
                    self.send(S.T_TICKS, S.enc_ticks(m["ticks"][idx][0], grp, flags=1, events=window, ebase=ebase), mid, flags=(dec - 1) << 4)
                    self.stats["tick_dgrams"] += 1
                    self.stats["max_dec"] = max(self.stats.get("max_dec", 1), dec)
                    idx += K * dec
                    if self.fast and self.stats["tick_dgrams"] % 50 == 0: await asyncio.sleep(0.001)
            if (idx is not None and idx >= nt) or (not self.fast and cur >= nt + 2):
                break
            await asyncio.sleep(0.01 if not self.fast else 0)
        # match over: result until acked
        for _ in range(60):
            self.send(S.T_RESULT, S.enc_result(m["result"]), mid)
            await asyncio.sleep(0.1)
            if self.ack["result_ok"]: break
        if self.bye: self.send(S.T_BYE, S.enc_bye(0), mid, force=True)
        return "done"

    def pending_ticks(self): return 0


def register(http, debug=False):
    """POST <http>/api/register -> {publisher_id, token, recovery_code, ...} (what the game does once per install, over HTTPS)"""
    req = urllib.request.Request(http.rstrip("/") + "/api/register", b'{"debug":1}' if debug else b"{}", method="POST", headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=10) as r:
        return json.loads(r.read())


async def run_publishers(server, matches, dup=1, kill_first=None, http=None, creds=None, **kw):
    loop = asyncio.get_running_loop()
    pubs = []
    for m in matches:
        for d in range(dup):
            cr = creds[d] if creds else await loop.run_in_executor(None, register, http)
            p = FakePublisher(m, server, int(cr["publisher_id"], 16), bytes.fromhex(cr["token"]), rank=d,
                              name=m["header"]["players"][d % len(m["header"]["players"])]["name"], kill_at=kill_first if d == 0 else None, **kw)
            p.creds = cr
            await loop.create_datagram_endpoint(lambda p=p: p, local_addr=("127.0.0.1", 0), family=__import__("socket").AF_INET)
            pubs.append(p)
    res = await asyncio.gather(*(p.run() for p in pubs))
    for p in pubs: p.tr.close()
    return res, pubs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--server", required=True, help="udp host:port"); ap.add_argument("--http", required=True, help="http(s) base of the server incl. base path, e.g. https://host/watch"); ap.add_argument("--matches", type=int, default=1); ap.add_argument("--mode", default="all")
    ap.add_argument("--seconds", type=float, default=20); ap.add_argument("--seed", type=int, default=None)
    ap.add_argument("--dup", type=int, default=1); ap.add_argument("--drop", type=float, default=0.0)
    ap.add_argument("--fast", action="store_true"); ap.add_argument("--kill-first", type=float, default=None)
    ap.add_argument("--speed", type=float, default=1.0); ap.add_argument("--audio", action="store_true", help="also publish SE / VOICE / BGM events")
    ap.add_argument("--added", metavar="ID:NAME", type=lambda v: (int(v.split(":")[0]), v.split(":", 1)[1]), help="fighter 0 is an added fighter, e.g. 35:Noctis, with HP attack flags")
    ap.add_argument("--creds-in", help="json list of credentials to reuse for publishers 0..dup-1 (from a previous --creds-out)")
    ap.add_argument("--creds-out", help="write the registered credentials (publisher_id, token, recovery_code) here")
    a = ap.parse_args()
    host, port = a.server.split(":")
    seed = a.seed if a.seed is not None else random.randrange(1 << 30)
    modes = [m for m in S.MODES if m] if a.mode == "all" else [next(k for k, v in S.MODES.items() if v == a.mode or str(k) == a.mode)]
    ms = [gen_match(seed + i, modes[i % len(modes)], a.seconds, audio=a.audio, added=a.added) for i in range(a.matches)]
    res, pubs = asyncio.run(run_publishers((host, int(port)), ms, dup=a.dup, kill_first=a.kill_first, http=a.http, drop=a.drop, fast=a.fast, speed=a.speed,
                                        creds=json.load(open(a.creds_in)) if a.creds_in else None))
    if a.creds_out: json.dump([p.creds for p in pubs], open(a.creds_out, "w"))
    print("done", res, "datagrams", sum(p.sent for p in pubs), "matches", ["%016x" % m["mid"] for m in ms])


if __name__ == "__main__":
    main()
