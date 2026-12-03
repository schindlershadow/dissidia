#!/usr/bin/env python3
"""Dissidia spectator service: ingest (UDP + HTTP POST) -> live WebSocket API -> SQLite history/replay -> static web app.

stdlib only (Python >= 3.9), one process, asyncio, separate from the unauthenticated ad-hoc relay.
  spectate_server.py serve [--config FILE]
  spectate_server.py tokens | revoke TOKEN | unrevoke TOKEN | purge | stats   (TOKEN = the 16-hex publisher id; the token itself is a secret the server only uses to check tags)
Config: JSON, see spectate_server.example.json (all keys optional). See README.md for the API and deploy steps.
"""
import argparse, asyncio, base64, hashlib, hmac, json, logging, mimetypes, os, signal, struct, sys, time
from urllib.parse import urlsplit, parse_qs, unquote

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import schema as S
import webcompat as W
from store import Store, unpack_records

log = logging.getLogger("spectate")
TICK = 1 / 30
DEFAULTS = {
    "http_host": "127.0.0.1", "http_port": 8800, "udp_host": "0.0.0.0", "udp_port": 27610,
    "db_path": "~/.local/state/dissidia-spectate/spectate.db", "static_dir": "", "cors": True,
    "delay_ms": 750, "idle_timeout_s": 15, "min_store_frames": 90, "max_match_s": 3600,
    "active_silence_s": 3.0, "merge_window_s": 90, "binding_ttl_days": 30, "delete_on_optout": True,
    "max_live_matches": 200, "max_live_per_pub": 2, "max_viewers": 3000, "max_viewers_per_ip": 100,
    "pub_pps": 40, "pub_burst": 120, "pub_bps": 8192, "ip_pps": 1500, "ip_burst": 3000, "new_pubs_per_ip_hour": 20,
    "decimate_above_live": 300, "k_max": 4, "motd": "",
    "keep_days": 90, "max_matches": 20000, "max_db_mb": 4096, "purge_every_s": 3600,
    "admin_key": "", "trust_proxy_header": True, "log_level": "INFO",
}


def now_m():
    return time.monotonic()


class Bucket:
    __slots__ = ("rate", "burst", "t", "ts")

    def __init__(self, rate, burst):
        self.rate, self.burst, self.t, self.ts = rate, burst, burst, now_m()

    def take(self, cost=1):
        n = now_m()
        self.t = min(self.burst, self.t + (n - self.ts) * self.rate); self.ts = n
        if self.t >= cost:
            self.t -= cost
            return True
        return False


def ws_frame(op, payload):
    n = len(payload)
    h = bytes([0x80 | op]) + (bytes([n]) if n < 126 else b"\x7e" + struct.pack(">H", n) if n < 65536 else b"\x7f" + struct.pack(">Q", n))
    return h + payload


async def ws_read(reader, limit=65536):
    """-> (opcode, payload) of one complete message (control frames returned as they come)"""
    data, op0 = b"", None
    while True:
        b0, b1 = await reader.readexactly(2)
        op, fin, ln, masked = b0 & 15, b0 & 0x80, b1 & 0x7F, b1 & 0x80
        if ln == 126: ln = struct.unpack(">H", await reader.readexactly(2))[0]
        elif ln == 127: ln = struct.unpack(">Q", await reader.readexactly(8))[0]
        if ln > limit: raise ValueError("ws frame too big")
        mask = await reader.readexactly(4) if masked else None
        p = await reader.readexactly(ln) if ln else b""
        if mask and ln:
            p = (int.from_bytes(p, "big") ^ int.from_bytes((mask * (ln // 4 + 1))[:ln], "big")).to_bytes(ln, "big")
        if op >= 8:
            return op, p
        if op0 is None: op0 = op
        data += p
        if fin:
            return op0, data


class Viewer(dict):
    __hash__ = object.__hash__
    __eq__ = object.__eq__


class Pub:
    """one publisher inside one match"""
    __slots__ = ("pid", "rank", "last", "done", "ticks", "hb_state", "ev_acked", "acks", "last_ack", "want_key", "name", "mac")

    def __init__(self, pid, rank, mac):
        self.pid, self.rank, self.mac = pid, rank, mac
        self.last, self.done, self.ticks, self.hb_state = now_m(), False, 0, 0
        self.ev_acked, self.last_ack, self.want_key, self.name = None, 0.0, False, ""


class Live:
    """One in-progress match: merges all publishers' ticks, applies the delay buffer, produces stream records."""

    def __init__(self, mid, hdr, delay, cfg):
        self.mid = mid
        self.key = "%016x" % mid
        self.hdr = hdr
        self.n = len(hdr["fighters"])
        self.sig = (hdr["roster_hash"], self.n, hdr["stage"])
        self.pubs = {}
        self.names = {}                      # pid(player) -> (priority, name)
        self.started = int(time.time())
        self.pending, self.pev, self.evseen = {}, [], set()
        self.info_locked = False
        self.records = [b""]
        self.kidx, self.key_frames = None, []
        self.prev, self.last_key, self.last_tick, self.first_tick = None, 0, -1, None
        self.base = None                     # newest known state (decode base for the next datagram)
        self.max_seen = -1
        self.n_events = 0
        self.viewers = set()
        self.last_rx = self.last_tick_rx = now_m()
        self.result, self.result_at, self.result_ok = None, 0, set()
        self.end = None
        self.deleted = False
        self.active = None
        self.dups = self.late = 0
        self.delay = delay
        self.tflags = 0
        self.conv, self.cmsgs, self.cviewers = None, [], set()
        self.refresh_info()

    # --- info
    def refresh_info(self):
        if self.info_locked: return
        h = self.hdr
        players = []
        for p in h["players"]:
            nm = self.names.get(p["pid"], (0, p["name"]))[1] or p["name"]
            players.append({"pid": p["pid"], "rank": p["rank"], "team": p["team"], "name": nm, "flags": p["flags"] & 6})
        info = {"match": self.key, "mode": h["mode"], "mode_name": S.MODES[h["mode"]], "stage": h["stage"], "tick_hz": S.TICK_HZ,
                "rules": h["rules"], "teams": h["teams"], "players": players, "fighters": h["fighters"], "started": self.started}
        self.info = info
        self.records[0] = S.rec_info(info)

    def set_name(self, pid, prio, name):
        if name and self.names.get(pid, (-1, ""))[0] < prio:
            self.names[pid] = (prio, name); self.refresh_info()

    # --- publishers / election
    def elect(self, t, silence):
        alive = [(p.rank, k) for k, p in self.pubs.items() if not p.done and t - p.last < silence]
        cur = self.pubs.get(self.active)
        cur_ok = cur is not None and not cur.done and t - cur.last < silence
        if not alive:
            return self.active
        best = min(alive)[1]
        if cur_ok and cur.ticks > 0:
            return self.active                   # sticky while it works
        if best != self.active:
            self.active = best
            self.pubs[best].want_key = True
        return self.active

    # --- ticks
    def add_ticks(self, pub, ticks, tflags, t):
        p = self.pubs[pub]
        for tk, st in ticks:
            self.base = st
            if self.max_seen >= 0 and tk > self.max_seen + 36000: continue
            if tk <= self.last_tick:
                self.late += 1; continue
            if tk in self.pending:
                self.dups += 1; continue
            self.pending[tk] = (t, tflags, st)
            p.ticks += 1
            self.max_seen = max(self.max_seen, tk)

    def add_event(self, ev):
        k = (ev["tick"], ev["type"], ev["a"], ev["b"])
        if k in self.evseen: return False
        self.evseen.add(k)
        self.pev.append((ev["tick"], ev["type"], ev["a"], ev["b"], ev["value"], ev["extra"]))
        return True

    def _emit_events(self, upto, out):
        keep = []
        for ev in sorted(self.pev, key=lambda e: e[0]):
            if ev[0] <= upto:
                out.append(S.rec_event(*ev)); self.n_events += 1
            else:
                keep.append(ev)
        self.pev = keep

    def release(self, t, force=False):
        out = []
        self._emit_events(self.last_tick, out)
        while self.pending:
            f = min(self.pending)
            arr, tf, st = self.pending[f]
            if not force and arr + self.delay > t:
                break
            del self.pending[f]
            if self.prev is None or f - self.last_key >= S.KEY_EVERY:
                out.append(S.rec_key(f, tf, st))
                self.kidx = len(self.records) + len(out) - 1
                self.key_frames.append(f); self.last_key = f
                self.info_locked = True
            else:
                out.append(S.rec_delta(f, tf, self.prev, st))
            self.prev, self.last_tick = st, f
            if self.first_tick is None: self.first_tick = f
            self._emit_events(f, out)
        if force:
            self._emit_events(1 << 40, out)
        self.records.extend(out)
        return out

    def listing(self):
        return {"id": self.key, "mode": self.info["mode"], "mode_name": self.info["mode_name"], "stage": self.info["stage"],
                "started": self.started, "tick": max(self.last_tick, 0), "players": self.info["players"], "fighters": self.info["fighters"],
                "viewers": len(self.viewers)}

    def convert(self, recs):
        """feed released records to the shared JSON converter (only after the first compat viewer subscribed); -> new text messages"""
        if self.conv is None: return []
        out = []
        for r in recs:
            if r[0] == S.R_KEY: self.cmsgs = []
            for t in self.conv.feed(r):
                out.append(t); self.cmsgs.append(t)
        return out

    def compat_catchup(self):
        if self.conv is None:
            self.conv = W.Conv(self.key, self.n)
            self.cmsgs = []
            if self.kidx is not None:
                for r in self.records[self.kidx:]:
                    for t in self.conv.feed(r): self.cmsgs.append(t)
        return list(self.cmsgs)

    def catchup(self):
        """records a late joiner needs: info + last keyframe + everything after"""
        if self.kidx is None: return self.records[:1]
        return self.records[:1] + self.records[self.kidx:]


class Server:
    def __init__(self, cfg):
        self.cfg = cfg
        self.store = Store(os.path.expanduser(cfg["db_path"]))
        self.live = {}
        self.alias = {}                      # match_id (int) -> Live
        self.ipb, self.pubb, self.pubbw, self.newpub = {}, {}, {}, {}
        self.pubs = {}                       # pub hex -> [token, last_seen, revoked, seq_max, seq_bits, tx_seq]
        self.hello_name = {}                 # pub hex -> (name, mac_hash hex)
        self.viewers = {}
        self.ip_viewers = {}
        self.listwatch, self.lobbywatch = set(), set()
        self.pcache = (0, None)
        self.transport = None
        self.m = {k: 0 for k in ("rx_pkts", "rx_bytes", "bad", "bad_tag", "rate_drop", "no_match", "denied", "tx_bytes", "tx_msgs", "stored",
                                 "dropped_short", "slow_kicked", "dup_ticks", "late_ticks", "http_reqs", "ws_total", "replay_drop", "result_mismatch",
                                 "ack_tx", "takeovers", "optout_deleted")}
        self.t0 = time.time()
        self.static = os.path.realpath(os.path.expanduser(cfg["static_dir"])) if cfg["static_dir"] else ""
        self.delay = cfg["delay_ms"] / 1000

    # ------------------------------------------------------------ ingest
    def bucket(self, d, k, rate, burst):
        b = d.get(k)
        if b is None:
            if len(d) > 50000: d.clear()
            b = d[k] = Bucket(rate, burst)
        return b

    def udp_reply(self, addr, data):
        if self.transport is not None:
            self.transport.sendto(data, addr)
            self.m["tx_bytes"] += 0

    def txseq(self, rec):
        rec[5] = (rec[5] + 1) & 0xFFFFFFFF
        return rec[5]

    def error(self, addr, token, pid, code, text):
        self.udp_reply(addr, S.enc_error(token, pid, 0, code, text))

    def ingest(self, data, addr):
        """one datagram from addr=(ip,port)"""
        ip = addr[0]
        c, m = self.cfg, self.m
        m["rx_pkts"] += 1; m["rx_bytes"] += len(data)
        if not self.bucket(self.ipb, ip, c["ip_pps"], c["ip_burst"]).take():
            m["rate_drop"] += 1; return
        try:
            d = S.parse_datagram(data)
        except S.Bad as e:
            m["bad"] += 1; log.debug("bad datagram from %s: %s", ip, e); return
        pub = "%016x" % d["pid"]
        typ = d["type"]
        rec = self.pubs.get(pub)
        t = now_m()
        if typ == S.T_HELLO:
            self.on_hello(d, pub, rec, addr, ip, data)
            return
        if rec is None:
            m["bad_tag"] += 1; return
        if not hmac.compare_digest(S.tag(rec[0], d["signed"]), d["tag"]):
            m["bad_tag"] += 1; return
        if rec[2]:
            m["denied"] += 1; self.error(addr, rec[0], d["pid"], 4, "banned"); return
        if not self.bucket(self.pubb, pub, c["pub_pps"], c["pub_burst"]).take() or not self.bucket(self.pubbw, pub, c["pub_bps"], c["pub_bps"] * 3).take(len(data)):
            m["rate_drop"] += 1; return
        # replay guard (64-wide window)
        seq = d["seq"]
        if rec[3] is None: rec[3], rec[4] = seq, 1
        else:
            diff = (seq - rec[3]) & 0xFFFFFFFF
            if diff == 0 or (diff >= 0x80000000 and (rec[3] - seq) < 64 and rec[4] >> (rec[3] - seq) & 1):
                m["replay_drop"] += 1; return
            if diff < 0x80000000:
                rec[4] = ((rec[4] << diff) | 1) & ((1 << 64) - 1) if diff < 64 else 1; rec[3] = seq
            elif rec[3] - seq < 64:
                rec[4] |= 1 << (rec[3] - seq)
        rec[1] = time.time()
        try:
            self.dispatch(d, pub, rec, addr, t)
        except S.Bad as e:
            m["bad"] += 1; log.debug("bad %#x from %s: %s", typ, ip, e)

    def on_hello(self, d, pub, rec, addr, ip, data):
        c, m = self.cfg, self.m
        if len(data) < 64:
            m["bad"] += 1; return
        try:
            h = S.parse_hello(d["payload"])
        except S.Bad:
            m["bad"] += 1; return
        if h["pmin"] > 1 or h["pmax"] < 1:
            m["bad"] += 1; self.udp_reply(addr, S.enc_error(h["token"], d["pid"], 0, 1, "bad version")); return
        if not hmac.compare_digest(S.tag(h["token"], d["signed"]), d["tag"]):
            m["bad_tag"] += 1; return
        if rec is not None:
            stale = time.time() - rec[1] > c["binding_ttl_days"] * 86400
            if rec[0] != h["token"] and not stale:
                m["bad_tag"] += 1; return           # bound to another token (TOFU)
            if rec[2]: m["denied"] += 1; self.error(addr, h["token"], d["pid"], 4, "banned"); return
        else:
            if not self.bucket(self.newpub, ip, c["new_pubs_per_ip_hour"] / 3600, c["new_pubs_per_ip_hour"]).take():
                m["rate_drop"] += 1; self.error(addr, h["token"], d["pid"], 3, "rate limited"); return
        if rec is None or rec[0] != h["token"]:
            self.pubs[pub] = rec = [h["token"], time.time(), False if rec is None else rec[2], None, 0, 0]
            self.store.bind_pub(pub, h["token"], time.time())
        rec[1] = time.time()
        self.hello_name[pub] = (h["name"], h["mac_hash"].hex())
        for lm in self.live.values():
            if pub in lm.pubs:
                self.apply_hello_name(lm, pub)
        k = self.cfg["k_max"]
        dec = 2 if len(self.live) > c["decimate_above_live"] else 1
        self.udp_reply(addr, S.enc_welcome(rec[0], d["pid"], self.txseq(rec), k, dec, int(time.time()), c["motd"]))

    def apply_hello_name(self, lm, pub):
        name, mac = self.hello_name.get(pub, ("", ""))
        if not name: return
        for pl in lm.hdr["players"]:
            if pl["mac_hash"] == mac:
                lm.set_name(pl["pid"], 2, name)

    def find_match(self, mid, hdr):
        lm = self.alias.get(mid)
        if lm is not None and lm.end is None and lm.result is None:
            return lm
        if hdr is None: return None
        # fallback merge (2.2): same room + roster whose start is within the merge window
        for o in self.live.values():
            if o.end is None and o.result is None and o.sig == (hdr["roster_hash"], len(hdr["fighters"]), hdr["stage"]) \
                    and o.hdr["room_hash"] == hdr["room_hash"] and time.time() - o.started < self.cfg["merge_window_s"] and o.hdr["ordinal"] == hdr["ordinal"]:
                return o
        return None

    def ack(self, lm, pub, rec, addr, d, force=False):
        p = lm.pubs[pub]
        t = now_m()
        if not force and t - p.last_ack < 0.5: return
        p.last_ack = t
        act = 1 if lm.elect(t, self.cfg["active_silence_s"]) == pub else 0
        dec = 2 if len(self.live) > self.cfg["decimate_above_live"] else 1
        self.udp_reply(addr, S.enc_ack(rec[0], d["pid"], d["match_id"], self.txseq(rec), 1, act, 1 if (p.want_key and act) else 0,
                                   1 if pub in lm.result_ok else 0, max(lm.max_seen, 0), (p.ev_acked or 0) & 0xFFFF, self.cfg["k_max"], dec))
        if act: p.want_key = False
        self.m["ack_tx"] += 1

    def dispatch(self, d, pub, rec, addr, t):
        c, m = self.cfg, self.m
        typ, mid = d["type"], d["match_id"]
        if typ == S.T_HEADER:
            hdr = S.parse_header(d["payload"])
            lm = self.find_match(mid, hdr)
            if lm is None:
                if len(self.live) >= c["max_live_matches"] or sum(1 for x in self.live.values() if pub in x.pubs) >= c["max_live_per_pub"]:
                    m["denied"] += 1; return
                lm = Live(mid, hdr, self.delay, c)
                self.live[lm.key] = lm
                log.info("match %s start mode=%s fighters=%d", lm.key, lm.info["mode_name"], lm.n)
            else:
                sig = (hdr["roster_hash"], len(hdr["fighters"]), hdr["stage"])
                if sig != lm.sig or [(f["team"], f["char"]) for f in hdr["fighters"]] != [(f["team"], f["char"]) for f in lm.hdr["fighters"]]:
                    m["denied"] += 1; return
            self.alias[mid] = lm
            if pub not in lm.pubs:
                own = next((pl for pl in hdr["players"] if pl["flags"] & 1), None)
                lm.pubs[pub] = Pub(pub, own["rank"] if own else 255, own["mac_hash"] if own else "")
                if len(lm.pubs) > 1: log.info("match %s: publisher %d joined", lm.key, len(lm.pubs))
            p = lm.pubs[pub]; p.last = t; p.done = False
            lm.last_rx = t
            # names: a player's own entry (bit0, sent by that client) and HELLO names win over names others report
            for pl in hdr["players"]:
                lm.set_name(pl["pid"], 2 if pl["flags"] & 1 else 1, pl["name"])
            self.apply_hello_name(lm, pub)
            lm.elect(t, c["active_silence_s"])
            self.ack(lm, pub, rec, addr, d, True)
            return
        lm = self.alias.get(mid)
        if lm is None or pub not in lm.pubs or lm.end is not None:
            m["no_match"] += 1
            if typ in (S.T_TICKS, S.T_HB): self.error(addr, rec[0], d["pid"], 5, "unknown match")
            return
        p = lm.pubs[pub]; p.last = t; lm.last_rx = t
        if typ == S.T_HB:
            hb = S.parse_hb(d["payload"])
            p.hb_state = hb["state"]
            if hb["state"] == 2: p.done = True
            self.ack(lm, pub, rec, addr, d)
        elif typ == S.T_TICKS:
            flags, ebase, evs, ticks = S.decode_ticks(d["payload"], lm.n, lm.base)
            lm.add_ticks(pub, ticks, 1 if flags & 2 else 0, t)
            lm.last_tick_rx = t
            if evs:
                if p.ev_acked is None: p.ev_acked = (evs[0]["seq"] - 1) & 0xFFFF
                for e in sorted(evs, key=lambda e: (e["seq"] - p.ev_acked) & 0xFFFF):
                    if 0 < (e["seq"] - p.ev_acked) & 0xFFFF < 0x8000:
                        lm.add_event(e)
                        if (e["seq"] - p.ev_acked) & 0xFFFF == 1: p.ev_acked = e["seq"]
                    elif (e["seq"] - p.ev_acked) & 0xFFFF == 0 or (e["seq"] - p.ev_acked) & 0xFFFF >= 0x8000:
                        pass                         # old retransmit
        elif typ == S.T_RESULT:
            r = S.parse_result(d["payload"])
            if lm.result is None:
                lm.result, lm.result_at = r, t
            elif r["winner_team"] != lm.result["winner_team"] or r["end_kind"] != lm.result["end_kind"]:
                m["result_mismatch"] += 1; log.warning("match %s: result mismatch between publishers", lm.key)
            lm.result_ok.add(pub)
            self.ack(lm, pub, rec, addr, d, True)
        elif typ == S.T_BYE:
            reason = S.parse_bye(d["payload"])["reason"]
            p.done = True
            if reason == 3 and c["delete_on_optout"]:
                lm.deleted = True; self.m["optout_deleted"] += 1
                log.info("match %s: opt-out BYE, will not be stored", lm.key)
        else:
            m["bad"] += 1

    # ------------------------------------------------------------ live loop
    def send_viewers(self, lm, recs):
        if not recs: return
        buf = b"".join(ws_frame(2, r) for r in recs)
        for v in list(lm.viewers):
            self.vwrite(v, buf, len(recs))
        if lm.cviewers:
            txt = b"".join(ws_frame(1, t.encode()) for t in lm.convert(recs))
            if txt:
                for v in list(lm.cviewers): self.vwrite(v, txt)

    def vwrite(self, v, buf, nmsg=1):
        tr = v["w"].transport
        if tr is None or tr.is_closing():
            self.drop_viewer(v); return
        if tr.get_write_buffer_size() > 512 * 1024:
            self.m["slow_kicked"] += 1
            tr.abort(); self.drop_viewer(v); return
        tr.write(buf)
        self.m["tx_bytes"] += len(buf); self.m["tx_msgs"] += nmsg

    def drop_viewer(self, v):
        for lm in self.live.values(): lm.viewers.discard(v); lm.cviewers.discard(v)
        self.listwatch.discard(v); self.lobbywatch.discard(v)

    def finish(self, lm):
        if self.live.get(lm.key) is not lm or lm.end is not None:
            return
        out = lm.release(now_m(), force=True)
        end = dict(lm.result) if lm.result else {"end_kind": 0, "winner_team": 255, "end_tick": max(lm.last_tick, 0), "fighters": [], "players": [], "incomplete": True}
        lm.end = end
        er = S.rec_end(end)
        lm.records.append(er); out.append(er)
        self.send_viewers(lm, out)
        if lm.cviewers:
            tail = b"".join(ws_frame(1, t.encode()) for t in lm.conv.flush())
            tail += ws_frame(1, json.dumps({"type": "end", "result": W.header(lm.info, result=end)["result"]}).encode())
            for v in list(lm.cviewers): self.vwrite(v, tail)
        for v in list(lm.viewers) + list(lm.cviewers):
            try: v["w"].write(ws_frame(8, struct.pack(">H", 1000) + b"match over"))
            except Exception: pass
        lm.viewers.clear(); lm.cviewers.clear()
        del self.live[lm.key]
        for k in [k for k, v in self.alias.items() if v is lm]:
            del self.alias[k]
        ticks = lm.last_tick - (lm.first_tick or 0) + 1
        log.info("match %s end ticks=%d pubs=%d dups=%d late=%d result=%s", lm.key, ticks, len(lm.pubs), lm.dups, lm.late, bool(lm.result))
        self.m["dup_ticks"] += lm.dups; self.m["late_ticks"] += lm.late
        if lm.deleted or lm.first_tick is None or ticks < self.cfg["min_store_frames"]:
            self.m["dropped_short"] += 1; return
        mm = {"key": lm.key, "started": lm.started, "info": lm.info, "end": end, "first_frame": lm.first_tick,
              "last_frame": lm.last_tick, "key_frames": lm.key_frames, "n_events": lm.n_events}
        asyncio.get_running_loop().run_in_executor(None, self._store, mm, lm.records, list(lm.pubs))

    def _store(self, m, recs, pubs):
        try:
            mid = self.store.insert_match(m, recs, pubs)
            self.m["stored"] += 1
            log.info("stored match %d (%s)", mid, m["key"])
        except Exception:
            log.exception("store failed")

    async def tick_loop(self):
        nxt, last_list, last_purge, last_rev, last_stat, last_lobby = now_m(), 0, now_m(), now_m(), now_m(), 0
        c = self.cfg
        while True:
            t = now_m()
            for lm in list(self.live.values()):
                if lm.end is not None: continue
                self.send_viewers(lm, lm.release(t))
                lm.elect(t, c["active_silence_s"])
                maxd = c["max_match_s"] and time.time() - lm.started > c["max_match_s"]
                all_done = lm.pubs and all(p.done for p in lm.pubs.values()) and not lm.pending
                if (lm.result is not None and t - lm.result_at > self.delay + 0.4) or t - lm.last_rx > c["idle_timeout_s"] or maxd or all_done \
                        or (lm.first_tick is not None and t - lm.last_tick_rx > 2 * c["idle_timeout_s"]):
                    self.finish(lm)
            if t - last_list > 2 and self.listwatch:
                last_list = t
                msg = ws_frame(1, json.dumps({"t": "list", "matches": self.listing()}).encode())
                for v in list(self.listwatch): self.vwrite(v, msg)
            if self.lobbywatch and t - last_lobby > 1:
                last_lobby = t
                msg = ws_frame(1, json.dumps({"type": "lobby", "matches": self.live_headers()}).encode())
                for v in list(self.lobbywatch): self.vwrite(v, msg)
            if t - last_rev > 15:
                last_rev = t
                rv = self.store.revoked_set()
                for k, r in self.pubs.items(): r[2] = k in rv
            if t - last_purge > c["purge_every_s"]:
                last_purge = t
                await asyncio.get_running_loop().run_in_executor(None, self.purge)
            if t - last_stat > 60:
                last_stat = t
                log.info("stats live=%d viewers=%d rx=%d bad=%d badtag=%d drop=%d tx_MB=%.1f stored=%d", len(self.live), len(self.viewers),
                         self.m["rx_pkts"], self.m["bad"], self.m["bad_tag"], self.m["rate_drop"], self.m["tx_bytes"] / 1e6, self.m["stored"])
            nxt += TICK
            if nxt < now_m() - 1: nxt = now_m()
            await asyncio.sleep(max(0, nxt - now_m()))

    def purge(self):
        c = self.cfg
        n = self.store.purge(c["keep_days"], c["max_matches"], c["max_db_mb"] * 1048576)
        if n: log.info("retention: deleted %d matches", n)
        return n

    def live_headers(self):
        t = now_m()
        return [W.header(lm.info, True, len(lm.viewers) + len(lm.cviewers), max(lm.last_tick, 0) / S.TICK_HZ) for lm in
                sorted(self.live.values(), key=lambda x: x.started, reverse=True) if lm.first_tick is not None and t - lm.last_tick_rx < 10]

    def listing(self):
        t = now_m()
        return [lm.listing() for lm in sorted(self.live.values(), key=lambda x: x.started, reverse=True)
                if lm.first_tick is not None and t - lm.last_tick_rx < 10]

    # ------------------------------------------------------------ http
    async def http(self, reader, writer):
        peer = writer.get_extra_info("peername") or ("?", 0)
        ip = peer[0]
        try:
            while True:
                try:
                    head = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 60)
                except (asyncio.IncompleteReadError, asyncio.LimitOverrunError, asyncio.TimeoutError, ConnectionError):
                    return
                lines = head.decode("latin1").split("\r\n")
                try:
                    method, target, _ = lines[0].split(" ", 2)
                except ValueError:
                    return
                hd = {}
                for ln in lines[1:]:
                    if ":" in ln:
                        k, v = ln.split(":", 1); hd[k.strip().lower()] = v.strip()
                if self.cfg["trust_proxy_header"] and ip in ("127.0.0.1", "::1") and hd.get("x-forwarded-for"):
                    ip = hd["x-forwarded-for"].split(",")[0].strip()
                body = b""
                cl = int(hd.get("content-length", "0") or 0)
                if cl > 65536:
                    await self.reply(writer, 413, {"error": "too_big"}); return
                if cl: body = await reader.readexactly(cl)
                self.m["http_reqs"] += 1
                u = urlsplit(target)
                q = {k: v[0] for k, v in parse_qs(u.query).items()}
                if hd.get("upgrade", "").lower() == "websocket":
                    await self.websocket(reader, writer, u.path, q, hd, ip)
                    return
                keep = await self.route(writer, method, unquote(u.path), q, hd, body, ip)
                if not keep or hd.get("connection", "").lower() == "close":
                    return
        except (ConnectionError, asyncio.IncompleteReadError):
            pass
        except Exception:
            log.exception("http error")
        finally:
            try: writer.close()
            except Exception: pass

    async def reply(self, w, code, body, ctype="application/json", extra=None, head=False):
        if not isinstance(body, (bytes, bytearray)):
            body = json.dumps(body, separators=(",", ":")).encode()
        reason = {200: "OK", 204: "No Content", 400: "Bad Request", 401: "Unauthorized", 403: "Forbidden", 404: "Not Found", 405: "Method Not Allowed",
                  413: "Payload Too Large", 429: "Too Many Requests", 503: "Service Unavailable"}.get(code, "OK")
        h = ["HTTP/1.1 %d %s" % (code, reason), "Content-Type: " + ctype, "Content-Length: %d" % len(body), "X-Content-Type-Options: nosniff"]
        if self.cfg["cors"]:
            h += ["Access-Control-Allow-Origin: *", "Access-Control-Allow-Headers: X-Spectate-Token, Authorization, Content-Type",
                  "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS"]
        h += extra or []
        w.write(("\r\n".join(h) + "\r\n\r\n").encode() + (b"" if head else body))
        await w.drain()

    async def route(self, w, method, path, q, hd, body, ip):
        loop = asyncio.get_running_loop()
        if method == "OPTIONS":
            await self.reply(w, 204, b""); return True
        head = method == "HEAD"
        if method not in ("GET", "HEAD", "POST", "DELETE"):
            await self.reply(w, 405, {"error": "method"}); return True
        if path == "/healthz":
            await self.reply(w, 200, {"ok": True, "live": len(self.live), "uptime": int(time.time() - self.t0)}); return True
        if path == "/metrics":
            await self.reply(w, 200, dict(self.m, live=len(self.live), viewers=len(self.viewers), uptime=int(time.time() - self.t0),
                                          **{"db_" + k: v for k, v in self.store.stats().items()}))
            return True
        if path == "/api/live":
            await self.reply(w, 200, {"matches": self.live_headers()}, head=head); return True
        if path == "/api/matches":
            try:
                rows, total = await loop.run_in_executor(None, lambda: self.store.list_matches(
                    mode=self.mode_arg(q.get("mode")), char=int(q["char"]) if q.get("char") else None, player=q.get("player"),
                    since=self.date(q.get("from")), until=self.date(q.get("to"), True),
                    limit=max(1, min(200, int(q.get("limit", 50)))), offset=max(0, int(q.get("offset", 0))),
                    stage=int(q["stage"]) if q.get("stage") else None, end_kind=2 if q.get("result") == "time" else None, longest=q.get("sort") == "long"))
            except (ValueError, KeyError):
                await self.reply(w, 400, {"error": "bad_query"}); return True
            await self.reply(w, 200, {"total": total, "matches": [self.row_header(r) for r in rows]}, head=head); return True
        if path == "/api/players" or path.startswith("/api/players/"):
            idx = await self.players()
            if path == "/api/players":
                f = q.get("q", "").lower()
                await self.reply(w, 200, {"players": sorted((x for x in idx.values() if f in x["name"].lower()), key=lambda x: -x["matches"])[:200]}); return True
            name = path[len("/api/players/"):]
            pi = idx.get(name)
            if not pi:
                await self.reply(w, 404, {"error": "unknown player"}); return True
            rows, _ = await loop.run_in_executor(None, lambda: self.store.list_matches(player=name, limit=200))
            rec = [self.row_header(r) for r in rows if any(p["name"] == name for p in r["players"])][:12]
            await self.reply(w, 200, dict(pi, losses=pi["matches"] - pi["wins"], recent=rec)); return True
        if path.startswith("/api/matches/"):
            parts = path[len("/api/matches/"):].split("/")
            try: mid = int(parts[0])
            except ValueError:
                await self.reply(w, 404, {"error": "not_found"}); return True
            if len(parts) == 1 and method == "DELETE":
                await self.reply(w, 403, {"error": "use DELETE /api/my/matches"}); return True
            row = await loop.run_in_executor(None, self.store.get_match, mid)
            if not row:
                await self.reply(w, 404, {"error": "not_found"}); return True
            if len(parts) == 1:
                await self.reply(w, 200, self.row_header(row, True), head=head); return True
            if parts[1] == "replay":
                blob = await loop.run_in_executor(None, self.store.get_data, mid)
                rf = await loop.run_in_executor(None, lambda: W.replay_file(row["info"], unpack_records(blob), mid, row["duration"], row["result"]))
                await self.reply(w, 200, rf, head=head); return True
            if parts[1] == "replay.bin":
                blob = await loop.run_in_executor(None, self.store.get_data, mid)
                recs = unpack_records(blob)
                await self.reply(w, 200, b"".join(struct.pack("<I", len(r)) + r for r in recs), "application/octet-stream", head=head); return True
            await self.reply(w, 404, {"error": "not_found"}); return True
        if path == "/api/my/matches" and method in ("DELETE", "POST"):
            pub, tok = hd.get("x-spectate-publisher", ""), hd.get("x-spectate-token", "")
            try: pub = "%016x" % int(pub, 16); tokb = bytes.fromhex(tok)
            except ValueError: pub, tokb = "", b""
            if not pub or len(tokb) != 16 or not await loop.run_in_executor(None, self.store.check_token, pub, tokb):
                await self.reply(w, 401, {"error": "publisher/token"}); return True
            n = await loop.run_in_executor(None, self.store.delete_by_pub, pub)
            log.info("delete-my-matches: %d removed", n)
            await self.reply(w, 200, {"ok": True, "deleted": n}); return True
        if path.startswith("/admin/") and method == "POST":
            ak = self.cfg["admin_key"]
            if not ak or hd.get("authorization", "") != "Bearer " + ak:
                await self.reply(w, 401, {"error": "auth"}); return True
            try: th = "%016x" % int(q.get("pub", ""), 16)
            except ValueError: th = ""
            if path in ("/admin/revoke", "/admin/unrevoke") and th:
                await loop.run_in_executor(None, self.store.set_revoked, th, path == "/admin/revoke", q.get("note"))
                if th in self.pubs: self.pubs[th][2] = path == "/admin/revoke"
                await self.reply(w, 200, {"ok": True}); return True
            await self.reply(w, 400, {"error": "bad_admin"}); return True
        if path.startswith("/api/") or path.startswith("/ws/"):
            await self.reply(w, 404, {"error": "not_found"}); return True
        if method in ("GET", "HEAD"):
            await self.serve_static(w, path, head)
            return True
        await self.reply(w, 405, {"error": "method"}); return True

    def row_header(self, r, keys=False):
        x = W.header(r["info"], False, 0, r["duration"], r["result"], r["id"],
                     {"started": r["started"], "ended": r["ended"], "frames": r["frames"], "winner": r["winner"], "reason": r["reason"], "events": r["events"], "size": r["size"],
                      "tick_hz": r["tick_hz"], "active": 1})
        if keys: x["keys"] = r["keys"]
        return x

    async def players(self):
        t = now_m()
        if self.pcache[1] is None or t - self.pcache[0] > 30:
            rows, _ = await asyncio.get_running_loop().run_in_executor(None, lambda: self.store.list_matches(limit=100000))
            self.pcache = (t, W.players_index(rows))
        return self.pcache[1]

    @staticmethod
    def mode_arg(v):
        if v is None or v == "": return None
        if v in W.SHORT: return W.SHORT[v]
        if v.isdigit(): return int(v)
        for k, n in S.MODES.items():
            if n == v: return k
        raise ValueError

    @staticmethod
    def date(v, end=False):
        if not v: return None
        try: return float(v)
        except ValueError: pass
        import calendar
        t = calendar.timegm(time.strptime(v[:10], "%Y-%m-%d"))
        return t + 86400 if end else t

    async def serve_static(self, w, path, head):
        if not self.static:
            await self.reply(w, 404, {"error": "no_static"}); return
        rel = path.lstrip("/") or "index.html"
        fp = os.path.realpath(os.path.join(self.static, rel))
        if not (fp == self.static or fp.startswith(self.static + os.sep)):
            await self.reply(w, 403, {"error": "forbidden"}); return
        if os.path.isdir(fp): fp = os.path.join(fp, "index.html")
        if not os.path.isfile(fp):
            if "." in os.path.basename(rel):
                await self.reply(w, 404, {"error": "not_found"}); return
            fp = os.path.join(self.static, "index.html")       # SPA fallback
            if not os.path.isfile(fp):
                await self.reply(w, 404, {"error": "not_found"}); return
        data = await asyncio.get_running_loop().run_in_executor(None, lambda: open(fp, "rb").read())
        ct = mimetypes.guess_type(fp)[0] or "application/octet-stream"
        if ct.startswith("text/") or ct in ("application/javascript", "application/json"): ct += "; charset=utf-8"
        cc = "no-cache" if fp.endswith(".html") else "public, max-age=3600"
        await self.reply(w, 200, data, ct, ["Cache-Control: " + cc], head=head)

    # ------------------------------------------------------------ websockets
    async def websocket(self, reader, writer, path, q, hd, ip):
        if path not in ("/ws/live", "/ws/lobby") and not path.startswith("/ws/replay/") and not path.startswith("/ws/live/"):
            await self.reply(writer, 404, {"error": "not_found"}); return
        if len(self.viewers) >= self.cfg["max_viewers"] or self.ip_viewers.get(ip, 0) >= self.cfg["max_viewers_per_ip"]:
            await self.reply(writer, 503, {"error": "too_many_viewers"}); return
        k = hd.get("sec-websocket-key")
        if not k:
            await self.reply(writer, 400, {"error": "ws"}); return
        acc = base64.b64encode(hashlib.sha1((k + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        writer.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n" % acc).encode())
        await writer.drain()
        v = Viewer(w=writer, ip=ip)
        self.viewers[id(v)] = v
        self.ip_viewers[ip] = self.ip_viewers.get(ip, 0) + 1
        self.m["ws_total"] += 1
        try:
            if path == "/ws/live":
                await self.ws_live(reader, writer, v, q)
            elif path == "/ws/lobby":
                await self.ws_compat(reader, writer, v, None)
            elif path.startswith("/ws/live/"):
                await self.ws_compat(reader, writer, v, unquote(path.rsplit("/", 1)[1]))
            else:
                await self.ws_replay(reader, writer, v, path.rsplit("/", 1)[1], q)
        except (ConnectionError, asyncio.IncompleteReadError, ValueError):
            pass
        except Exception:
            log.exception("ws error")
        finally:
            self.drop_viewer(v)
            self.viewers.pop(id(v), None)
            self.ip_viewers[ip] = self.ip_viewers.get(ip, 1) - 1
            if self.ip_viewers[ip] <= 0: self.ip_viewers.pop(ip, None)
            try: writer.close()
            except Exception: pass

    @staticmethod
    def jmsg(d):
        return ws_frame(1, json.dumps(d, separators=(",", ":")).encode())

    def subscribe(self, v, key):
        lm = self.live.get(key)
        for o in self.live.values(): o.viewers.discard(v)
        if lm is None:
            self.vwrite(v, self.jmsg({"t": "error", "error": "no_such_match", "match": key})); return
        self.vwrite(v, self.jmsg({"t": "sub", "match": key, "delay_ms": self.cfg["delay_ms"]}))
        recs = lm.catchup()
        self.vwrite(v, b"".join(ws_frame(2, r) for r in recs), len(recs))
        lm.viewers.add(v)

    async def ws_compat(self, reader, writer, v, key):
        """web app shapes: /ws/lobby ({type:'lobby'}) and /ws/live/<id> ({type:'info'} + tick json + {type:'end'})"""
        if key is None:
            self.vwrite(v, self.jmsg({"type": "lobby", "matches": self.live_headers()}))
            self.lobbywatch.add(v)
        else:
            lm = self.live.get(key)
            if lm is None:
                writer.write(ws_frame(8, struct.pack(">H", 4404) + b"no such live match")); await writer.drain(); return
            self.vwrite(v, self.jmsg({"type": "info", "match": W.header(lm.info, True, len(lm.viewers) + len(lm.cviewers) + 1, max(lm.last_tick, 0) / S.TICK_HZ)}))
            msgs = lm.compat_catchup()
            self.vwrite(v, b"".join(ws_frame(1, t.encode()) for t in msgs), len(msgs))
            lm.cviewers.add(v)
            self.vwrite(v, self.jmsg({"type": "viewers", "n": len(lm.viewers) + len(lm.cviewers)}))
        while True:
            op, p = await asyncio.wait_for(ws_read(reader), 90)
            if op == 8: return
            if op == 9: writer.write(ws_frame(10, p))

    async def ws_live(self, reader, writer, v, q):
        self.vwrite(v, self.jmsg({"t": "list", "matches": self.listing()}))
        self.listwatch.add(v)
        if q.get("match"): self.subscribe(v, q["match"])
        while True:
            op, p = await asyncio.wait_for(ws_read(reader), 90)
            if op == 8: return
            if op == 9: writer.write(ws_frame(10, p)); continue
            if op != 1: continue
            try: msg = json.loads(p)
            except ValueError: continue
            o = msg.get("op")
            if o == "list": self.vwrite(v, self.jmsg({"t": "list", "matches": self.listing()}))
            elif o == "watch": 
                (self.listwatch.add if msg.get("on", True) else self.listwatch.discard)(v)
            elif o == "sub": self.subscribe(v, str(msg.get("match", "")))
            elif o == "unsub":
                for lm in self.live.values(): lm.viewers.discard(v)

    async def ws_replay(self, reader, writer, v, ids, q):
        loop = asyncio.get_running_loop()
        try: mid = int(ids)
        except ValueError: return
        row = await loop.run_in_executor(None, self.store.get_match, mid)
        blob = await loop.run_in_executor(None, self.store.get_data, mid) if row else None
        if not blob:
            writer.write(self.jmsg({"t": "error", "error": "not_found"})); return
        recs = await loop.run_in_executor(None, unpack_records, blob)
        hz = row["tick_hz"]
        fr = [S.rec_tick(r) for r in recs]
        st = {"speed": max(0.1, min(32.0, float(q.get("speed", 1)))), "pause": False, "seek": None, "ev": asyncio.Event()}
        writer.write(self.jmsg({"t": "replay", "id": mid, "frames": row["frames"], "tick_hz": hz, "keys": row["keys"], "last_tick": max(f for f in fr if f is not None)}))

        async def ctl():
            while True:
                op, p = await ws_read(reader)
                if op == 8: raise ConnectionError
                if op == 9: writer.write(ws_frame(10, p)); continue
                if op != 1: continue
                try: m = json.loads(p)
                except ValueError: continue
                o = m.get("op")
                if o == "speed": st["speed"] = max(0.1, min(32.0, float(m.get("x", 1))))
                elif o == "pause": st["pause"] = True
                elif o == "play": st["pause"] = False
                elif o == "seek": st["seek"] = int(m.get("frame", 0))
                st["ev"].set()
        ct = asyncio.ensure_future(ctl())

        def goto(target):
            """index to start from for `target` frame: last key record at/before it; catch-up sends key..target"""
            ki = 1
            for i, r in enumerate(recs):
                if r[0] == S.R_KEY and fr[i] <= target: ki = i
            j = ki
            while j < len(recs) and (fr[j] is None or fr[j] <= target): j += 1
            return ki, j
        try:
            writer.write(ws_frame(2, recs[0]))
            i, t0, f0 = 1, None, None
            target = int(q.get("seek", 0))
            if target > 0:
                ki, i = goto(target)
                writer.write(self.jmsg({"t": "seek", "frame": target}))
                writer.write(b"".join(ws_frame(2, r) for r in recs[ki:i]))
            while i < len(recs):
                if ct.done(): ct.result(); return
                if st["seek"] is not None:
                    target, st["seek"] = st["seek"], None
                    ki, i = goto(target)
                    writer.write(self.jmsg({"t": "seek", "frame": target}))
                    writer.write(b"".join(ws_frame(2, r) for r in recs[ki:i]))
                    t0 = None
                    continue
                if st["pause"]:
                    st["ev"].clear(); await st["ev"].wait(); t0 = None; continue
                f = fr[i]
                if f is not None:
                    if t0 is None: t0, f0, sp0 = now_m(), f, st["speed"]
                    wait = t0 + (f - f0) / (hz * sp0) - now_m()
                    if wait > 0.001:
                        st["ev"].clear()
                        try:
                            await asyncio.wait_for(st["ev"].wait(), wait)
                            if st["speed"] != sp0 or st["pause"]:
                                t0 = None
                            continue
                        except asyncio.TimeoutError:
                            pass
                writer.write(ws_frame(2, recs[i])); i += 1
                if writer.transport.get_write_buffer_size() > 65536: await writer.drain()
            writer.write(ws_frame(8, struct.pack(">H", 1000) + b"end"))
            await writer.drain()
        finally:
            ct.cancel()

    # ------------------------------------------------------------ run
    async def run(self):
        c = self.cfg
        self.pubs = {k: [v[0], v[1], v[2], None, 0, 0] for k, v in self.store.load_pubs().items()}
        loop = asyncio.get_running_loop()
        srv = self

        class UDP(asyncio.DatagramProtocol):
            def connection_made(self, tr): srv.transport = tr

            def datagram_received(self, data, addr):
                try: srv.ingest(data, addr)
                except Exception: log.exception("ingest error")
        await loop.create_datagram_endpoint(UDP, local_addr=(c["udp_host"], c["udp_port"]))
        http = await asyncio.start_server(self.http, c["http_host"], c["http_port"], limit=32768, backlog=1024)
        log.info("listening http %s:%d udp %s:%d db %s static %s", c["http_host"], c["http_port"], c["udp_host"], c["udp_port"], c["db_path"], self.static or "-")
        stop = asyncio.Event()
        for sg in (signal.SIGINT, signal.SIGTERM): loop.add_signal_handler(sg, stop.set)
        tl = asyncio.ensure_future(self.tick_loop())
        await stop.wait()
        log.info("shutting down: finalizing %d live matches", len(self.live))
        tl.cancel()
        for lm in list(self.live.values()): self.finish(lm)
        http.close()
        await asyncio.sleep(0.3)
        self.store.x("PRAGMA wal_checkpoint(TRUNCATE)")


def load_cfg(path):
    cfg = dict(DEFAULTS)
    if path:
        with open(os.path.expanduser(path)) as f: cfg.update({k: v for k, v in json.load(f).items() if not k.startswith("_")})
    return cfg


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", nargs="?", default="serve", choices=["serve", "tokens", "revoke", "unrevoke", "purge", "stats"])
    ap.add_argument("arg", nargs="?")
    ap.add_argument("--config", default=os.environ.get("SPECTATE_CONFIG", "~/.config/dissidia-spectate/config.json"))
    a = ap.parse_args()
    cfg = load_cfg(a.config if os.path.exists(os.path.expanduser(a.config)) else None)
    logging.basicConfig(level=cfg["log_level"], format="%(asctime)s %(levelname)s %(message)s", stream=sys.stderr)
    if a.cmd == "serve":
        os.makedirs(os.path.dirname(os.path.expanduser(cfg["db_path"])), exist_ok=True)
        asyncio.run(Server(cfg).run()); return
    st = Store(os.path.expanduser(cfg["db_path"]))
    if a.cmd == "tokens":
        for r in st.x("SELECT * FROM pubs ORDER BY last_seen DESC"):
            print(r["pub"], time.strftime("%F %T", time.localtime(r["last_seen"])), "REVOKED" if r["revoked"] else "", r["note"] or "")
    elif a.cmd in ("revoke", "unrevoke"):
        t = a.arg or sys.exit("publisher id (16 hex) required")
        th = "%016x" % int(t, 16)
        st.set_revoked(th, a.cmd == "revoke"); print(a.cmd + "d", th, "(running server picks it up within 15 s)")
    elif a.cmd == "purge":
        print("deleted", st.purge(cfg["keep_days"], cfg["max_matches"], cfg["max_db_mb"] * 1048576))
    else:
        print(st.stats())


if __name__ == "__main__":
    main()
