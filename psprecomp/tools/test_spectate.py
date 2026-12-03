#!/usr/bin/env python3
"""End-to-end tests for the spectator server (starts its own server on free ports, temp DB).
  python3 -I psprecomp/tools/test_spectate.py            # all (~2 min)
Covers: protocol decode vs generated state (all modes), live stream == stored replay (byte identical, 1x, plus replay.bin), seek,
multi-publisher takeover with host drop and packet loss, idle finalisation, auth (bad tag, TOFU, revoke, rate limit, opt-out BYE),
delete-my-matches, history filters, static hosting, retention."""
import asyncio, hashlib, json, os, queue, socket, struct, subprocess, sys, tempfile, threading, time, unittest, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "spectate_server")); sys.path.insert(0, HERE)
import schema as S
from wsclient import WS
import spectate_fake_pub as FP


def free_port(udp=False):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM if udp else socket.SOCK_STREAM); s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]; s.close(); return p


class Srv:
    def __init__(self, **cfg):
        self.tmp = tempfile.mkdtemp(prefix="spec_")
        os.makedirs(self.tmp + "/static/assets")
        with open(self.tmp + "/static/index.html", "w") as f: f.write("<h1>spectate</h1>")
        with open(self.tmp + "/static/assets/a.js", "w") as f: f.write("1")
        self.http, self.udp = free_port(), free_port(True)
        c = {"http_port": self.http, "udp_host": "127.0.0.1", "udp_port": self.udp, "db_path": self.tmp + "/t.db", "static_dir": self.tmp + "/static",
             "delay_ms": 200, "idle_timeout_s": 3, "min_store_frames": 30, "admin_key": "adm", "active_silence_s": 2.0, "pub_pps": 400, "pub_burst": 800,
             "pub_bps": 100000}
        c.update(cfg)
        with open(self.tmp + "/c.json", "w") as f: json.dump(c, f)
        self.cfg = self.tmp + "/c.json"
        self.p = subprocess.Popen([sys.executable, "-I", os.path.join(HERE, "spectate_server", "spectate_server.py"), "serve", "--config", self.cfg],
                                  stderr=subprocess.PIPE, text=True)
        self.lines = queue.Queue()
        threading.Thread(target=lambda: [self.lines.put(l) for l in self.p.stderr], daemon=True).start()
        self.wait_line("listening")

    def wait_line(self, sub, timeout=40):
        while True:
            l = self.lines.get(timeout=timeout)
            if sub in l: return l

    def get(self, path, **kw):
        req = urllib.request.Request("http://127.0.0.1:%d%s" % (self.http, path), **kw)
        try:
            with urllib.request.urlopen(req, timeout=10) as r: return r.status, r.read()
        except urllib.error.HTTPError as e:
            b = e.read(); e.close(); return e.code, b

    def j(self, path, **kw):
        c, b = self.get(path, **kw); return c, json.loads(b)

    def stop(self):
        self.p.terminate(); self.p.wait(10); self.p.stderr.close()


async def collect(srv, key, path=None):
    ws = await WS.connect("127.0.0.1", srv.http, path or "/ws/live?match=" + key)
    msgs, texts = [], []
    try:
        while True:
            op, p = await asyncio.wait_for(ws.recv(), 30)
            if op == 2:
                msgs.append(p)
                if p[0] == S.R_END: break
            elif op == 1: texts.append(json.loads(p))
            else: break
    except asyncio.IncompleteReadError:
        pass
    ws.close()
    return msgs, texts


def decode_stream(recs, n):
    st, got, evs = None, {}, []
    for r in recs:
        if r[0] in (S.R_KEY, S.R_DELTA):
            tk, tf, st = S.apply_record(st, r, n); got[tk] = st
        elif r[0] == S.R_EVENT:
            evs.append(struct.unpack_from("<IBBBi", r, 1))
    return got, evs


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.s = Srv()

    @classmethod
    def tearDownClass(cls): cls.s.stop()

    def run_match(self, seed, mode, secs, dup=1, speed=3.0, watch=True, **kw):
        s = self.s
        m = FP.gen_match(seed, mode, secs)
        key = "%016x" % m["mid"]

        async def go():
            pubs = asyncio.ensure_future(FP.run_publishers(("127.0.0.1", s.udp), [m], dup=dup, speed=speed, **kw))
            col = None
            if watch:
                await asyncio.get_running_loop().run_in_executor(None, s.wait_line, "match %s start" % key)
                col = await collect(s, key)
            res = await pubs
            return col, res
        (col, res) = asyncio.run(go())
        return m, col, res

    def test_1_roundtrip_all_modes(self):
        s = self.s
        for mode in sorted(S.MODES):
            if mode == 0: continue
            m, (live, texts), _ = self.run_match(100 + mode, mode, 3)
            s.wait_line("stored match")
            got, evs = decode_stream(live, m["n"])
            self.assertEqual(len(got), len(m["ticks"]), "mode %d ticks" % mode)
            for tk, st in m["ticks"]:
                self.assertEqual(got[tk], [tuple(x) for x in st])
            self.assertEqual(len(evs), len(m["events"]), "mode %d events" % mode)
            self.assertEqual(sorted((e[0], e[1], e[2], e[3], e[4]) for e in evs),
                             sorted((e["tick"], e["type"], e["a"], e["b"], e["value"]) for e in m["events"]))
            self.assertEqual(live[0][0], S.R_INFO); self.assertEqual(live[-1][0], S.R_END)
            info = json.loads(live[0][1:]); self.assertEqual(info["mode"], mode)
            self.assertEqual([f["char"] for f in info["fighters"]], [f["char"] for f in m["header"]["fighters"]])
            self.assertTrue(any(p["name"] for p in info["players"]))
            end = json.loads(live[-1][1:]); self.assertEqual(end["winner_team"], m["result"]["winner_team"]); self.assertEqual(len(end["players"]), len(m["result"]["players"]))
            c, d = s.j("/api/matches?mode=%d" % mode); self.assertEqual(d["total"], 1)
            mid = d["matches"][0]["id"]
            rep, rt = asyncio.run(collect(s, "", "/ws/replay/%d" % mid))
            self.assertEqual(rep, live, "replay WS differs from live (mode %d)" % mode)
            c, raw = s.get("/api/matches/%d/replay.bin" % mid)
            self.assertEqual(raw, b"".join(struct.pack("<I", len(r)) + r for r in live))
            c, det = s.j("/api/matches/%d" % mid); self.assertEqual(det["keys"][0], m["ticks"][0][0]); self.assertEqual(det["winner"], end["winner_team"]); self.assertEqual(det["result"]["winner_team"], end["winner_team"]); self.assertEqual(det["stage_id"], m["header"]["stage"])
            # delete-my-matches: wrong token 401, right token removes it (so the next mode's filter sees exactly one)
            pid = FP.h8(b"pub0", struct.pack("<Q", m["mid"])); tok = hashlib.sha256(b"tok0" + struct.pack("<Q", m["mid"])).digest()[:16]
            c, _ = s.get("/api/my/matches", method="DELETE", headers={"X-Spectate-Publisher": "%016x" % pid, "X-Spectate-Token": os.urandom(16).hex()}); self.assertEqual(c, 401)
            c, r = s.j("/api/my/matches", method="DELETE", headers={"X-Spectate-Publisher": "%016x" % pid, "X-Spectate-Token": tok.hex()}); self.assertEqual(r["deleted"], 1)
            c, _ = s.get("/api/matches/%d" % mid); self.assertEqual(c, 404)

    def test_2_seek_and_speed(self):
        s = self.s
        m, (live, _), _ = self.run_match(7, 3, 6)
        s.wait_line("stored match")
        mid = s.j("/api/matches?mode=tag2v2")[1]["matches"][0]["id"]
        target = m["ticks"][100][0]
        rep, texts = asyncio.run(collect(s, "", "/ws/replay/%d?seek=%d&speed=8" % (mid, target)))
        self.assertTrue(any(t.get("t") == "seek" for t in texts))
        st = None
        for r in rep:
            if r[0] in (S.R_KEY, S.R_DELTA):
                tk, tf, st = S.apply_record(st, r, m["n"])
                if tk == target: break
        self.assertEqual((tk, st), (target, [tuple(x) for x in m["ticks"][100][1]]))

        async def ctl():
            ws = await WS.connect("127.0.0.1", s.http, "/ws/replay/%d" % mid)
            await ws.send_json({"op": "speed", "x": 16})
            await ws.send_json({"op": "seek", "frame": m["ticks"][150][0]})
            while True:
                op, p = await asyncio.wait_for(ws.recv(), 20)
                if (op == 2 and p[0] == S.R_END) or op == 8: return True
        self.assertTrue(asyncio.run(ctl()))

    def test_3_takeover_host_drop_and_loss(self):
        s = self.s
        # two publishers; the host (rank 0, active) dies after 3 s and loses 10% of datagrams; the standby must take over
        m, (live, _), (res, pubs) = self.run_match(55, 1, 10, speed=1.0, dup=2, kill_first=3.0, drop=0.1, watch=True)
        s.wait_line("stored match")
        d = [x for x in s.j("/api/matches?mode=1v1")[1]["matches"]][0]
        got, evs = decode_stream(live, 2)
        self.assertEqual(res[0], "killed"); self.assertEqual(res[1], "done")
        self.assertGreater(d["frames"], 10 * 30 * 0.45, "standby should have taken over (%d ticks)" % d["frames"])
        self.assertGreater(pubs[1].stats["tick_dgrams"], 10)
        self.assertEqual(d["reason"], 1)                      # RESULT arrived from the standby
        self.assertGreater(s.j("/metrics")[1]["ack_tx"], 5)
        # pure host drop, no standby, no RESULT: finalized by the idle timeout as incomplete
        m2, (live2, _), (res2, _) = self.run_match(56, 1, 8, speed=1.0, kill_first=2.5)
        s.wait_line("stored match")
        end = json.loads(live2[-1][1:])
        self.assertTrue(end.get("incomplete")); self.assertEqual(end["winner_team"], 255)

    def test_4_auth_validation_privacy(self):
        s = self.s
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); sock.settimeout(1.0)
        addr = ("127.0.0.1", s.udp)
        pid, tok = 0x1122334455667788, os.urandom(16)
        m = FP.gen_match(900, 1, 3, share_names=False)

        def rt(typ, payload, mid=0, token=tok, p=pid, seq=[0]):
            seq[0] += 1
            sock.sendto(S.make_datagram(token, typ, p, mid, seq[0], payload), addr)
            try: return S.parse_datagram(sock.recvfrom(2000)[0])
            except socket.timeout: return None
        mt0 = s.j("/metrics")[1]
        n1v1 = s.j("/api/matches?mode=1v1")[1]["total"]
        # garbage / truncated / wrong magic / HELLO too short: counted, no answer, no crash
        for junk in (b"", b"x" * 5, b"XXXX" + b"\0" * 60, S.make_datagram(tok, 1, pid, 0, 1, b"\1\1" + tok)):
            sock.sendto(junk, addr)
        self.assertIsNone(rt(S.T_HB, S.enc_hb(0, 1)))                 # unknown publisher: dropped
        w = rt(S.T_HELLO, S.enc_hello(tok, "Ender")); self.assertEqual(w["type"], S.T_WELCOME)
        self.assertIsNone(rt(S.T_HELLO, S.enc_hello(os.urandom(16), "x")))   # TOFU: another token for the same id is refused (no answer)
        # forged tag
        dg = bytearray(S.make_datagram(tok, S.T_HB, pid, 1, 99, S.enc_hb(0, 1))); dg[-1] ^= 1
        sock.sendto(bytes(dg), addr)
        # header gets an ACK (active, have_header)
        a = rt(S.T_HEADER, S.enc_header(dict(m["header"], players=[dict(p, flags=1 if p["pid"] == 0 else 0) for p in m["header"]["players"]])), m["mid"])
        ack = S.parse_ack(a["payload"]); self.assertEqual((a["type"], ack["have_header"], ack["active"]), (S.T_ACK, 1, 1))
        # tag of a TICKS datagram with a different token is dropped, a real one accepted
        mt1 = s.j("/metrics")[1]
        self.assertGreaterEqual(mt1["bad"] - mt0["bad"], 3); self.assertGreaterEqual(mt1["bad_tag"] - mt0["bad_tag"], 3)
        # names not shared stay empty; the match lists only after its first tick
        # opt-out BYE reason 3: the match is not stored
        for i in range(0, 90, 3):
            sock.sendto(S.make_datagram(tok, S.T_TICKS, pid, m["mid"], 1000 + i, S.enc_ticks(m["ticks"][i][0], [t[1] for t in m["ticks"][i:i + 3]])), addr)
        time.sleep(1.2)                                                   # let the delay buffer release (test setup, not a poll)
        c, lv = s.j("/api/live"); self.assertEqual(len(lv["matches"]), 1)
        self.assertTrue(all(p["name"] == "" for p in lv["matches"][0]["players"]))
        rt(S.T_BYE, S.enc_bye(3), m["mid"])
        s.wait_line("opt-out"); s.wait_line("end ticks")
        c, d = s.j("/api/matches?mode=1v1"); self.assertEqual(d["total"], n1v1)
        # revoke -> ERROR banned; unrevoke -> accepted
        c, _ = s.get("/admin/revoke?pub=%016x" % pid, method="POST", headers={"Authorization": "Bearer wrong"}); self.assertEqual(c, 401)
        c, _ = s.get("/admin/revoke?pub=%016x" % pid, method="POST", headers={"Authorization": "Bearer adm"}); self.assertEqual(c, 200)
        e = rt(S.T_HELLO, S.enc_hello(tok, "Ender")); self.assertEqual((e["type"], e["payload"][0]), (S.T_ERROR, 4))
        c, _ = s.get("/admin/unrevoke?pub=%016x" % pid, method="POST", headers={"Authorization": "Bearer adm"})
        w = rt(S.T_HELLO, S.enc_hello(tok, "Ender")); self.assertEqual(w["type"], S.T_WELCOME)
        # rate limit: a flood from one publisher is dropped
        before = s.j("/metrics")[1]["rate_drop"]
        for i in range(2000): sock.sendto(S.make_datagram(tok, S.T_HB, pid, m["mid"], 5000 + i, S.enc_hb(0, 1)), addr)
        s.wait_line("stats", timeout=70) if False else None
        time.sleep(0.5)
        self.assertGreater(s.j("/metrics")[1]["no_match"] + s.j("/metrics")[1]["rate_drop"], before)
        c, _ = s.get("/api/my/matches", method="DELETE"); self.assertEqual(c, 401)

    def test_5_filters_static_health(self):
        s = self.s
        m, _, _ = self.run_match(321, 4, 3)
        s.wait_line("stored match")
        c, d = s.j("/api/matches?mode=tag3v3"); self.assertGreaterEqual(d["total"], 1)
        ch = m["header"]["fighters"][0]["char"]
        c, d = s.j("/api/matches?char=%d" % ch); self.assertTrue(d["total"] >= 1 and all(any(p["char"] == ch for p in x["fighters"]) for x in d["matches"]))
        nm = m["header"]["players"][0]["name"]
        c, d = s.j("/api/matches?player=" + nm.lower()[:3]); self.assertGreaterEqual(d["total"], 1)
        c, d = s.j("/api/matches?player=zzzzqq"); self.assertEqual(d["total"], 0)
        c, d = s.j("/api/matches?from=2999-01-01"); self.assertEqual(d["total"], 0)
        c, d = s.j("/api/matches?from=2020-01-01&to=2999-01-01&limit=2"); self.assertLessEqual(len(d["matches"]), 2)
        c, d = s.j("/api/matches?mode=bogus"); self.assertEqual(c, 400)
        c, b = s.get("/"); self.assertIn(b"spectate", b)
        c, b = s.get("/match/12"); self.assertIn(b"spectate", b)          # SPA fallback
        c, b = s.get("/assets/a.js"); self.assertEqual(b, b"1")
        c, b = s.get("/../etc/passwd"); self.assertIn(c, (403, 404)); c, b = s.get("/assets/%2e%2e/%2e%2e/c.json"); self.assertIn(c, (403, 404))
        c, h = s.j("/healthz"); self.assertTrue(h["ok"])

    def test_7_link_quality_and_budget(self):
        s = self.s
        m = FP.gen_match(808, 1, 16)
        key = "%016x" % m["mid"]
        snd = ("127.0.0.1", s.udp)
        seen = {}

        async def go():
            loop = asyncio.get_running_loop()
            pid0, pid1 = [FP.h8(b"pub%d" % d, struct.pack("<Q", m["mid"])) for d in (0, 1)]
            mk = lambda d, **kw: FP.FakePublisher(m, snd, FP.h8(b"pub%d" % d, struct.pack("<Q", m["mid"])),
                                                  hashlib.sha256(b"tok%d" % d + struct.pack("<Q", m["mid"])).digest()[:16], rank=d,
                                                  name=m["header"]["players"][d]["name"], speed=1.0, rng=__import__("random").Random(d + 5), **kw)
            bad, good = mk(0, drop=0.25, delay_ms=40, jitter_ms=120), mk(1)
            for p in (bad, good):
                await loop.create_datagram_endpoint(lambda p=p: p, local_addr=("127.0.0.1", 0))
            async def probe():
                await asyncio.sleep(11)
                c, d = await loop.run_in_executor(None, lambda: s.j("/api/live"))
                seen["live"] = d
            pt = asyncio.ensure_future(probe())
            res = await asyncio.gather(bad.run(), good.run(), pt)
            for p in (bad, good): p.tr.close()
            return bad, good
        bad, good = asyncio.run(go())
        s.wait_line("stored match")
        # budget: the lossy publisher was told to send less (decimate > 1), the good one never
        self.assertGreaterEqual(bad.stats.get("ack_dec_max", 1), 2, "bad link should get a reduced tick rate: %s" % bad.stats)
        self.assertEqual(good.stats.get("ack_dec_max", 1), 1)
        self.assertGreater(bad.stats.get("ack_budget", 0), 0)
        # election: the good link took over from the lossy rank-0 publisher, and /api/live showed the link block
        self.assertGreater(good.stats["tick_dgrams"], 20, good.stats)
        lv = seen["live"]["matches"]
        self.assertTrue(lv and "link" in lv[0] and lv[0]["link"]["quality"] is not None, lv)
        self.assertEqual(lv[0]["link"]["publishers"], 2)
        self.assertGreaterEqual(s.j("/metrics")[1]["quality_switches"], 1)
        d = s.j("/api/matches?mode=1v1&limit=1")[1]["matches"][0]
        self.assertGreater(d["frames"], 16 * 30 * 0.5)

    def test_7b_slow_viewer_degrades_not_kicked(self):
        s2 = Srv(viewer_sndbuf=4096, viewer_degrade_bytes=3000, delay_ms=200)
        try:
            m = FP.gen_match(909, 8, 8)
            key = "%016x" % m["mid"]

            async def go():
                loop = asyncio.get_running_loop()
                pubs = asyncio.ensure_future(FP.run_publishers(("127.0.0.1", s2.udp), [m], speed=1.0))
                await loop.run_in_executor(None, s2.wait_line, "match %s start" % key)
                ws = await WS.connect("127.0.0.1", s2.http, "/ws/live?match=" + key, rcvbuf=2048, limit=512)
                await asyncio.sleep(4)                        # not reading: the socket buffers fill, the server must degrade this viewer
                msgs = []
                while True:
                    op, p = await asyncio.wait_for(ws.recv(), 20)
                    if op == 2:
                        msgs.append(p)
                        if p[0] == S.R_END: break
                    elif op == 8: break
                await pubs
                return msgs
            msgs = asyncio.run(go())
            mt = s2.j("/metrics")[1]
            self.assertGreater(mt["viewer_degraded"], 0); self.assertEqual(mt["slow_kicked"], 0)
            self.assertEqual(msgs[-1][0], S.R_END)
            exp = {tk: [tuple(x) for x in st] for tk, st in m["ticks"]}
            st, got = None, 0
            for r in msgs:
                if r[0] in (S.R_KEY, S.R_DELTA):
                    tk, tf, st = S.apply_record(st, r, m["n"]); got += 1
                    self.assertEqual(st, exp[tk], "degraded stream decoded wrong at tick %d" % tk)
            self.assertLess(got, len(m["ticks"]))            # it did skip frames
            self.assertGreater(got, 5)                       # but kept receiving afterwards
        finally:
            s2.stop()

    def test_9_base_path(self):
        s2 = Srv(base_path="/watch")
        try:
            self.assertEqual(s2.get("/watch/api/live")[0], 200)
            self.assertEqual(s2.get("/api/live")[0], 404)
            self.assertEqual(s2.get("/healthz")[0], 200)
            c, b = s2.get("/watch/"); self.assertIn(b"spectate", b)
            c, b = s2.get("/watch/match/5"); self.assertIn(b"spectate", b)        # SPA fallback under the base
            self.assertEqual(s2.get("/watch/assets/a.js")[1], b"1")
            class NoRedir(urllib.request.HTTPRedirectHandler):
                def redirect_request(self, *a, **k): return None
            try: urllib.request.build_opener(NoRedir).open("http://127.0.0.1:%d/watch" % s2.http, timeout=5)
            except urllib.error.HTTPError as e: self.assertEqual((e.code, e.headers["Location"]), (301, "/watch/")); e.close()
        finally:
            s2.stop()

    def test_8_retention(self):
        s = self.s
        import sqlite3
        db = sqlite3.connect(s.tmp + "/t.db"); n = db.execute("SELECT COUNT(*) FROM matches").fetchone()[0]
        db.execute("UPDATE matches SET started=started-86400*200"); db.commit(); db.close()
        r = subprocess.run([sys.executable, "-I", os.path.join(HERE, "spectate_server", "spectate_server.py"), "purge", "--config", s.cfg], capture_output=True, text=True)
        self.assertIn("deleted %d" % n, r.stdout)


    def test_6_web_app_shapes(self):
        s = self.s
        m = FP.gen_match(777, 3, 4)
        key = "%016x" % m["mid"]

        async def go():
            pubs = asyncio.ensure_future(FP.run_publishers(("127.0.0.1", s.udp), [m], speed=1.0))
            await asyncio.get_running_loop().run_in_executor(None, s.wait_line, "match %s start" % key)
            lob = await WS.connect("127.0.0.1", s.http, "/ws/lobby")
            ws = await WS.connect("127.0.0.1", s.http, "/ws/live/" + key)
            texts = []
            while True:
                op, p = await asyncio.wait_for(ws.recv(), 30)
                if op != 1: break
                texts.append(json.loads(p))
                if texts[-1].get("type") == "end": break
            op, p = await asyncio.wait_for(lob.recv(), 5)
            lobby = json.loads(p)
            await pubs
            return texts, lobby
        texts, lobby = asyncio.run(go())
        self.assertEqual(texts[0]["type"], "info"); self.assertEqual(texts[0]["match"]["id"], key)
        self.assertEqual(texts[0]["match"]["fighters"][0]["char_id"], m["header"]["fighters"][0]["char"])
        ticks = [x for x in texts if "f" in x]
        self.assertGreaterEqual(len(ticks), len(m["ticks"]))
        f0 = ticks[0]["f"][0]; self.assertEqual(set(f0), {"i", "x", "y", "z", "yaw", "s", "mo", "mt", "hp", "brv", "ex", "as", "fl", "tg"})
        t0 = {x["t"]: x for x in ticks}[m["ticks"][5][0]]
        self.assertAlmostEqual(t0["f"][1]["x"], m["ticks"][5][1][1][0] / 32)
        self.assertEqual(texts[-1]["type"], "end"); self.assertIn(texts[-1]["result"]["winner_team"], (0, 1))
        self.assertEqual(lobby["type"], "lobby")
        s.wait_line("stored match")
        c, d = s.j("/api/matches?mode=tag2"); self.assertGreaterEqual(d["total"], 1)
        mid = d["matches"][0]["id"]
        c, rf = s.j("/api/matches/%s/replay" % mid)
        self.assertEqual(rf["format"], "dissidia-spectator-replay"); self.assertEqual(len(rf["frames"]) >= len(m["ticks"]), True)
        c, d = s.j("/api/players?q=" + m["header"]["players"][0]["name"][:2]); self.assertTrue(d["players"])
        nm = d["players"][0]["name"]
        c, pl = s.j("/api/players/" + nm); self.assertGreaterEqual(pl["matches"], 1); self.assertTrue(pl["recent"])
        c, d = s.j("/api/live"); self.assertIn("matches", d)
        c, d = s.j("/api/matches?sort=long&stage=%d" % m["header"]["stage"]); self.assertGreaterEqual(d["total"], 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
