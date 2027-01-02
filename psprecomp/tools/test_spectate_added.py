#!/usr/bin/env python3
"""Added fighters (char id >= 34, numbered per install) on the spectator server: counted by name, old databases moved once, HP attack flag.
  python3 -I psprecomp/tools/test_spectate_added.py"""
import asyncio, json, os, sqlite3, sys, tempfile, time, unittest
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "spectate_server")]
import schema as S, spectate_fake_pub as FP, spectate_server as SS, store as ST, test_spectate as TS
import ranking as R

TAG_IN = next(k for k, v in S.EVENT_NAMES.items() if v == "tag_in")


def match(key, chars, started=100.0, **info):
    """chars: [(char, name)] of players 0, 1, ...: each on a team of their own, player 0 wins"""
    n = range(len(chars))
    i = {"match": key, "mode": 1, "mode_name": "1v1", "rules": [0] * 8, "started": started, "stage": 1, "tick_hz": 30, "teams": 2,
         "players": [{"pid": p, "rank": p, "team": p, "name": "P%d" % p, "flags": 0} for p in n],
         "fighters": [{"fid": p, "team": p, "owner": p, "char": c, "costume": 1, "role": 0, "char_name": nm} for p, (c, nm) in enumerate(chars)], **info}
    end = {"end_kind": 1, "winner_team": 0, "end_tick": 899, "fighters": [], "players": []}
    return {"key": key, "started": started, "info": i, "end": end, "first_frame": 0, "last_frame": 899, "key_frames": [0], "n_events": 0}


class TStore(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory(prefix="spec_"); self.addCleanup(d.cleanup); self.path = d.name + "/t.db"; self.st = self.open()

    def open(self):
        st = ST.Store(self.path); self.addCleanup(st.db.close); return st

    def put(self, m, recs=(b"\0",), pubs=(("a", 0), ("b", 1))): return self.st.insert_match(m, list(recs), list(pubs))
    def chars(self, mid): return self.st.x("SELECT chars FROM matches WHERE id=?", (mid,))[0][0]
    def recs(self): return [json.loads(r[0]) for r in self.st.x("SELECT rec FROM rating_records ORDER BY key")]

    def test_names_not_numbers(self):
        m1 = self.put(match("k1", [(35, "Noctis"), (36, "Zack")])); m2 = self.put(match("k2", [(36, " noctis "), (35, "ZACK")]))      # two installs, numbers swapped
        self.assertEqual({self.chars(m1), self.chars(m2)}, {"|1000|1001|"})
        self.assertEqual([[p["chars"] for p in r["p"]] for r in self.recs()], [[[[1000, 1]], [[1001, 1]]]] * 2)
        self.assertEqual(self.st.get_match(m2)["fighters"][0]["char"], 36)                                                            # the match itself keeps the raw number
        self.assertEqual(self.st.list_matches(char=1000)[1], 2); self.assertEqual(self.st.list_matches(char=35)[1], 0)
        e = R.compute(self.st.rating_rows(), lambda p: p, 1)["a"]
        self.assertEqual((e["chars"], e["char_wl"], e["costumes"], R.top_costume(e)), ({"1000": 2}, {"1000": [2, 0]}, {"1000:1": 2}, (1000, 1)))
        f = self.st.filters(); self.assertEqual(f["chars"], [1000, 1001]); self.assertEqual(sorted(f["char_names"].values(), key=str.lower), ["Noctis", "Zack"])
        names = f["char_names"]; self.st = self.open(); self.assertEqual(self.st.filters()["char_names"], names); self.assertEqual(self.st.stat_id("NOCTIS"), self.st.stat_id("Noctis"))      # a restart keeps them

    def test_odd_names(self):
        st = self.st
        self.assertIsNone(st.stat_id("")); self.assertIsNone(st.stat_id(" \n\u3164 "))
        self.assertEqual(st.stat_id("Dark  Knight"), st.stat_id("dark knight"))
        odd = "\U0001F5E1" * 24; self.assertEqual(st.stat_id(odd), st.stat_id(S.clean_name(odd, S.CHAR_NAME_MAX))); self.assertGreaterEqual(st.stat_id(odd), 1000)
        mid = self.put(match("k", [(40, "Cloud"), (13, "Cloud")])); ids = self.chars(mid).strip("|").split("|")                         # a retail name: not the retail fighter; a retail fighter's own name changes nothing
        self.assertIn("13", ids); self.assertTrue(any(int(c) >= 1000 for c in ids))
        self.assertEqual(self.chars(self.put(match("k2", [(40, ""), (3, "")]))), "|3|40|")

    def test_without_added_fighters_nothing_is_added(self):
        mid = self.put(match("k", [(5, ""), (33, "")]))
        self.assertEqual(self.chars(mid), "|33|5|"); self.assertNotIn("char_names", self.st.filters()); self.assertNotIn("added", self.st.get_match(mid)["info"])
        self.assertEqual(self.st.x("SELECT COUNT(*) FROM added_chars")[0][0], 0)

    def test_cap(self):
        old, ST.MAX_ADDED = ST.MAX_ADDED, 2
        try:
            a, b = self.st.stat_id("A"), self.st.stat_id("B"); self.assertEqual((a, b), (1000, 1001)); self.assertIsNone(self.st.stat_id("C")); self.assertEqual(self.st.stat_id("a"), a)
            self.assertEqual(self.chars(self.put(match("k", [(35, "C"), (36, "B")]))), "|1001|35|")
        finally: ST.MAX_ADDED = old

    def test_deleting_keeps_the_count(self):
        self.put(match("k", [(35, "Noctis"), (3, "")])); mid2 = self.put(match("k2", [(35, "Noctis"), (3, "")]))
        self.assertEqual(self.st.delete_by_pub("a"), (0, 2)); self.assertEqual(self.chars(mid2), "|1000|3|")
        self.st.erase_profile(["a"]); self.assertEqual([r["p"][0]["chars"] for r in self.recs()], [[[1000, 1]]] * 2); self.assertEqual(self.recs()[0]["p"][0]["pub"], "")
        self.st.refresh_rating(mid2); self.assertEqual(self.chars(mid2), "|1000|3|")

    def test_swapped_in_fighter(self):
        hdr = S.parse_header(S.enc_header(dict(FP.gen_match(1, 1, 1, added=(35, "Noctis"))["header"], rev=1)))
        lm = SS.Live(5, hdr, 0, dict(SS.DEFAULTS)); self.assertNotIn("added", lm.info)
        new = [dict(hdr["fighters"][0], char=36, char_name="Zack"), hdr["fighters"][1]]
        self.assertTrue(lm.apply_header(dict(hdr, rev=2, fighters=new)))
        lm.prev = None; state = json.loads(json.dumps(lm.dump())); lm = SS.Live.load(state, [b""], 0, dict(SS.DEFAULTS))                # a restart in between
        self.assertEqual(lm.info["added"], [[0, 35, "Noctis"], [0, 36, "Zack"]])
        m = dict(match("k", []), info=lm.info)
        mid = self.put(m, [b"\0", S.rec_event(50, TAG_IN, 0, 255, 36 | 35 << 8), S.rec_event(90, TAG_IN, 0, 255, 37 | 36 << 8)])      # 37: no header ever named it
        self.assertEqual(set(self.chars(mid).strip("|").split("|")), {"1000", "1001", "37", str(new[1]["char"])})
        self.assertEqual(sorted(c for c, _ in self.recs()[0]["p"][0]["chars"]), [37, 1000, 1001])

    def old(self, n=12):
        """n matches as a server without statistics ids stored them: raw numbers, no table, no mark"""
        put, self.st.stat_info = self.st.stat_info, lambda i: i
        for i in range(n): self.put(match("k%02d" % i, [(35 + i % 2, "Noctis"), ([3, 40][i % 3 == 0], "")], 100.0 + i), pubs=[("a", 0), ("b", 1)])
        self.st.x("DELETE FROM matches WHERE key='k01'")                                                                                 # its rating record stays
        self.st.x("DROP TABLE added_chars"); self.st.x("DELETE FROM meta WHERE k='stat_ids'")

    def dump(self): return [tuple(r) for t in ("matches", "rating_records", "match_pubs") for r in self.st.x("SELECT * FROM %s" % t)]

    def test_old_database(self):
        self.old(); before = self.recs(); rate = lambda: {k: (e["mu"], e["sigma"], e["rank"], e["wins"], e["matches"], e["history"]) for k, e in R.compute(self.st.rating_rows(), lambda p: p, 1).items()}
        r0, d0 = rate(), self.dump(); real = ST.Store.chars_col; calls = []

        def breaks(info):
            calls.append(1)
            if len(calls) == 5: raise KeyboardInterrupt
            return real(info)
        ST.Store.chars_col = staticmethod(breaks)
        try:
            with self.assertRaises(KeyboardInterrupt): self.open()                                                                       # stopped half way: nothing changed
        finally: ST.Store.chars_col = staticmethod(real)
        self.assertEqual(self.dump(), d0)
        self.st = self.open(); after = self.recs()
        self.assertEqual(rate(), r0)
        for i, (a, b) in enumerate(zip(before, after)):
            self.assertEqual(b["p"][0]["chars"], a["p"][0]["chars"] if i == 1 else [[1000, 1]])
            a["p"][0]["chars"] = b["p"][0]["chars"]; self.assertEqual(a, b)                                                              # only those changed; 40 has no name and stays
        self.assertEqual(self.st.filters()["chars"], [3, 40, 1000])
        d1 = self.dump(); self.st = self.open(); self.assertEqual(self.dump(), d1)

    def test_old_database_is_quick(self):
        self.old(1); db = self.st; blob = os.urandom(20000)
        m = match("", [(35, "Noctis"), (3, "")]); rec = json.dumps({"p": [{"pid": p, "team": p, "pub": "ab"[p], "placement": 0, "chars": [[[35, 3][p], 1]]} for p in (0, 1)], "w": 0})
        with db.lock:
            db.db.execute("BEGIN")
            db.db.executemany("INSERT INTO matches(key,started,mode,stage,info,result,chars,debug,evs,data) VALUES(?,1,1,1,?,?,?,0,'|',?)",
                              ((("q%d" % i), json.dumps(m["info"]), json.dumps(m["end"]), "|3|35|" if i % 4 == 0 else "|3|5|", blob) for i in range(2000)))
            db.db.executemany("INSERT INTO rating_records(key,started,mode,finished,rec) VALUES(?,1,1,1,?)", (("q%d" % i, rec) for i in range(2000)))
            db.db.execute("COMMIT")
        db.x("CREATE TABLE added_chars(id INTEGER PRIMARY KEY, key TEXT UNIQUE, name TEXT)")
        del db.stat_info; t = time.time(); db.backfill_stat_ids(); t = time.time() - t
        print("migration of 500 of 2000 matches: %.2f s" % t); self.assertLess(t, 20); self.assertEqual(db.list_matches(char=1000, limit=1)[1], 501)


class TServer(unittest.TestCase):
    def test_match_over_the_wire(self):
        s = TS.Srv(); self.addCleanup(s.stop)
        m = FP.gen_match(4242, 1, 4, added=(35, "Noctis")); plain = FP.gen_match(4242, 1, 4)
        self.assertEqual([st[1] for _, st in m["ticks"]], [st[1] for _, st in plain["ticks"]])                                            # only fighter 0 differs
        res, pubs = asyncio.run(FP.run_publishers(("127.0.0.1", s.udp), [m], dup=2, speed=3.0, http="http://127.0.0.1:%d" % s.http)); s.wait_line("stored match")
        d = s.j("/api/matches?char=1000")[1]; self.assertEqual(d["total"], 1); self.assertNotIn("char_names", d)
        h = d["matches"][0]; self.assertEqual((h["fighters"][0]["char_id"], h["fighters"][0]["char_name"]), (35, "Noctis"))
        blob = s.get("/api/matches/%d/replay.bin" % h["id"])[1]; o, recs = 0, []
        while o < len(blob): n = int.from_bytes(blob[o:o + 4], "little"); recs.append(blob[o + 4:o + 4 + n]); o += 4 + n
        got = TS.decode_stream(recs, 2)[0]                                                                                                # the flag comes through keyframes, deltas and two publishers
        self.assertEqual({t: [x[11] for x in st] for t, st in got.items()}, {t: [x[11] for x in st] for t, st in m["ticks"]})
        self.assertEqual({bool(st[0][11] & 0x8000) for st in got.values()}, {True, False}); self.assertFalse(any(st[1][11] & 0x8000 for st in got.values()))
        web = s.j("/api/matches/%d/replay" % h["id"])[1]["frames"]; self.assertTrue(any(f["f"][0]["fl"] & 0x8000 for f in web))
        N = {"1000": "Noctis"}; pl = s.j("/api/players")[1]; self.assertEqual(pl["char_names"], N)
        one = next(p for p in pl["players"] if p["top_chars"] == [1000]); two = next(p for p in pl["players"] if p is not one)
        self.assertEqual((one["chars"], one["top_costume"]["char"]), ({"1000": 1}, 1000))
        for p in ("/api/filters", "/api/players/" + one["id"], "/api/players/" + two["id"], "/api/rivals", "/api/rivals/%s/%s" % (one["id"], two["id"])): self.assertEqual(s.j(p)[1].get("char_names"), N, p)
        self.assertIn("1000", s.j("/api/players/" + one["id"])[1]["char_wl"])


if __name__ == "__main__":
    unittest.main()
