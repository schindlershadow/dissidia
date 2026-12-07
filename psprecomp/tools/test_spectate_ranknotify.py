#!/usr/bin/env python3
"""Rank-change notification tests (issue #179, PROTOCOL_V2.md D.6):  python3 -I psprecomp/tools/test_spectate_ranknotify.py
Pure rules (ranknotify.py) in-process; the HTTP part starts its own server (temp DB, free ports), never the live one."""
import json, os, sys, time, unittest, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "spectate_server")); sys.path.insert(0, HERE)
import ranknotify as RN, schema as S
from store import Store
import test_spectate as TS
from test_spectate_rank import matchrec

N = {"notify_all": False, "notify_off": False}
ALL = {"notify_all": True, "notify_off": False}
OFF = {"notify_all": False, "notify_off": True}


class TPure(unittest.TestCase):
    def test_classify(self):
        self.assertIsNone(RN.classify(5, 5)); self.assertIsNone(RN.classify(None, None)); self.assertIsNone(RN.classify(4, None))
        self.assertEqual(RN.classify(5, 3), {"kind": "up", "old": 5, "new": 3, "top3": True})
        self.assertEqual(RN.classify(5, 4)["top3"], False)
        self.assertEqual(RN.classify(None, 12), {"kind": "ranked", "old": None, "new": 12, "top3": False})
        self.assertTrue(RN.classify(None, 1)["top3"])                                  # unranked -> podium
        self.assertEqual(RN.classify(1, 2), {"kind": "down", "old": 1, "new": 2, "top3": False})   # a drop never carries the top-3 flag

    def test_up_always_notifies_down_only_from_top20(self):
        self.assertTrue(RN.qualifies(RN.classify(50, 49), N)); self.assertTrue(RN.qualifies(RN.classify(None, 40), N))
        self.assertTrue(RN.qualifies(RN.classify(20, 21), N))                          # was in the top 20 (20 itself counts)
        self.assertTrue(RN.qualifies(RN.classify(3, 4), N))
        self.assertFalse(RN.qualifies(RN.classify(21, 22), N)); self.assertFalse(RN.qualifies(RN.classify(40, 41), N))
        self.assertFalse(RN.qualifies(None, ALL))

    def test_notify_all_and_off(self):
        self.assertTrue(RN.qualifies(RN.classify(40, 41), ALL)); self.assertTrue(RN.qualifies(RN.classify(9, 8), ALL))
        for ch in (RN.classify(40, 39), RN.classify(2, 3), RN.classify(None, 1)): self.assertFalse(RN.qualifies(ch, OFF))
        self.assertFalse(RN.qualifies(RN.classify(2, 3), {"notify_all": True, "notify_off": True}))   # off wins

    def test_summary_collapses_to_net_change(self):
        ev = [{"old": 8, "new": 5}, {"old": 5, "new": 2}]
        s = RN.summarize(ev, N); self.assertEqual((s["kind"], s["old"], s["new"], s["top3"], s["notify"]), ("up", 8, 2, True, True))
        self.assertIsNone(RN.summarize([{"old": 3, "new": 2}, {"old": 2, "new": 3}], N))   # out and back: nothing to say
        self.assertIsNone(RN.summarize([], N))
        self.assertFalse(RN.summarize([{"old": 30, "new": 31}], N)["notify"]); self.assertTrue(RN.summarize([{"old": 30, "new": 31}], ALL)["notify"])

    def test_diff_baseline_and_new_pubs_are_silent(self):
        self.assertEqual(RN.diff({}, {"a": 1, "b": None})[0], [])                      # first run: baseline only (no flood on deploy)
        ev, snap = RN.diff({"a": 2, "b": None}, {"a": 1, "b": 3, "c": 5})
        self.assertEqual(sorted(ev), [("a", 2, 1), ("b", None, 3)]); self.assertEqual(snap, {"a": 1, "b": 3, "c": 5})   # c is new: silent
        self.assertEqual(RN.diff({"a": 1}, {"a": None})[0], [])                        # dropping to unranked is no event

    def test_ack_has_rank_flag(self):
        d = S.enc_ack(b"\0" * 16, 1, 1, 1, 1, 1, 0, 0, 0, 0, 4, 1, rflags=1)
        self.assertEqual(d[-11], 1); self.assertEqual(S.enc_ack(b"\0" * 16, 1, 1, 1, 1, 1, 0, 0, 0, 0, 4, 1)[-11], 0)


class THttp(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.s = TS.Srv(min_rated_matches=2, rank_per_pub_hour=100000)

    @classmethod
    def tearDownClass(cls): cls.s.stop()

    def req(self, method, path, body=None, headers=None):
        h = {"Content-Type": "application/json", "Origin": "http://127.0.0.1:%d" % self.s.http}; h.update(headers or {})
        r = urllib.request.Request("http://127.0.0.1:%d%s" % (self.s.http, path), data=(json.dumps(body or {}).encode() if method == "POST" else None), method=method, headers=h)
        try:
            with urllib.request.urlopen(r, timeout=10) as x: return x.status, json.loads(x.read() or b"{}")
        except urllib.error.HTTPError as e:
            b = e.read(); e.close(); return e.code, (json.loads(b) if b else {})

    def reg(self):
        c, j = self.req("POST", "/api/register"); self.assertEqual(c, 200); return j

    def auth(self, r): return {"X-Spectate-Publisher": r["publisher_id"], "X-Spectate-Token": r["token"]}
    def rank(self, r): c, j = self.req("GET", "/api/my/rank", headers=self.auth(r)); self.assertEqual(c, 200); return j

    def store(self, rows):
        st = Store(self.s.tmp + "/t.db")
        for key, started, players, kw, pubs in rows: st.insert_match(matchrec(key, started, players, **kw), [b"\0"], pubs)
        st.db.close()
        c, _ = self.req("POST", "/admin/rerate", headers={"Authorization": "Bearer adm"}); self.assertEqual(c, 200)

    def test_flow_ranked_podium_down_settings_ack(self):
        a, b = self.reg(), self.reg()
        pa, pb = a["publisher_id"], b["publisher_id"]
        t0 = time.time() - 9000
        def game(i, w): return ("g%d" % i, t0 + i, [(0, 0, "Alice"), (1, 1, "Bob")], {"winner": w}, [(pa, 0), (pb, 1)])
        self.store([game(0, 0)])                                    # 1 rated match each: unranked (min 2) = the silent baseline
        ra = self.rank(a); self.assertIsNone(ra["rank"]); self.assertEqual(ra["events"], []); self.assertFalse(ra["notify"])
        self.assertEqual(self.req("GET", "/api/my/rank")[0], 401)
        self.assertEqual(self.req("GET", "/api/my/rank", headers={"X-Spectate-Publisher": pa, "X-Spectate-Token": "00" * 16})[0], 401)
        self.store([game(1, 0)])                                    # 2nd: both become ranked, Alice 1st, Bob 2nd
        ra, rb = self.rank(a), self.rank(b)
        self.assertEqual((ra["rank"], rb["rank"]), (1, 2)); self.assertTrue(ra["top3"])
        self.assertEqual(len(ra["events"]), 1); s = ra["summary"]
        self.assertEqual((s["kind"], s["old"], s["new"], s["top3"], s["notify"]), ("ranked", None, 1, True, True)); self.assertTrue(ra["notify"])
        self.assertEqual((rb["summary"]["kind"], rb["summary"]["new"]), ("ranked", 2))
        # ack clears it (and is idempotent)
        c, j = self.req("POST", "/api/my/rank/ack", {"upto": ra["seq"]}, self.auth(a)); self.assertEqual((c, j["pending"]), (200, False))
        ra = self.rank(a); self.assertEqual(ra["events"], []); self.assertIsNone(ra["summary"]); self.assertEqual(ra["previous_rank"], None)
        self.assertEqual(self.req("POST", "/api/my/rank/ack", {"upto": "x"}, self.auth(a))[0], 400)
        self.assertEqual(len(self.rank(b)["events"]), 1)           # Bob's own event is unaffected by Alice's ack
        # Bob beats Alice 4 times: Bob 1st (up into the top 3), Alice 2nd (down, but she was in the top 20 -> notify)
        self.store([game(10 + i, 1) for i in range(4)])
        ra, rb = self.rank(a), self.rank(b)
        self.assertEqual((ra["rank"], rb["rank"]), (2, 1))
        self.assertEqual((ra["summary"]["kind"], ra["summary"]["old"], ra["summary"]["new"], ra["summary"]["notify"]), ("down", 1, 2, True))
        self.assertEqual((rb["summary"]["kind"], rb["summary"]["old"], rb["summary"]["new"], rb["summary"]["top3"]), ("ranked", None, 1, True))   # Bob never acked: net unranked -> 1
        # settings: off silences, all keeps; stored per player, set from the game
        c, j = self.req("POST", "/api/my/rank/settings", {"notify_off": True}, self.auth(a)); self.assertEqual((c, j["settings"]), (200, {"notify_all": False, "notify_off": True}))
        ra = self.rank(a); self.assertFalse(ra["notify"]); self.assertFalse(ra["summary"]["notify"]); self.assertTrue(ra["events"])      # still reported, just not notifying
        self.req("POST", "/api/my/rank/settings", {"notify_off": False, "notify_all": True}, self.auth(a)); self.assertTrue(self.rank(a)["notify"])
        self.assertEqual(self.rank(b)["settings"], {"notify_all": False, "notify_off": False})
        self.assertEqual(self.req("POST", "/api/my/rank/settings", {"notify_all": 1}, self.auth(a))[0], 400)
        # a drop from outside the top 20 only notifies with notify_all (events injected the way the server stores them)
        st = Store(self.s.tmp + "/t.db"); snap = st.rank_states()
        st.rank_apply([(pa, 40, 41)], snap, time.time()); st.db.close()
        self.req("POST", "/api/my/rank/ack", {"upto": 10 ** 9}, self.auth(a))
        st = Store(self.s.tmp + "/t.db"); st.rank_apply([(pa, 40, 41)], st.rank_states(), time.time()); st.db.close()
        self.assertTrue(self.rank(a)["notify"])                                     # notify_all is on
        self.req("POST", "/api/my/rank/settings", {"notify_all": False}, self.auth(a))
        ra = self.rank(a); self.assertEqual((ra["summary"]["old"], ra["summary"]["new"], ra["notify"]), (40, 41, False))
        self.req("POST", "/api/my/rank/ack", {"upto": ra["seq"]}, self.auth(a))
        # erase profile removes the rank data
        c, j = self.req("POST", "/api/my/profile", {}, self.auth(a)); self.assertEqual(c, 200)
        st = Store(self.s.tmp + "/t.db"); self.assertEqual(st.x("SELECT COUNT(*) FROM rank_settings WHERE pub=?", (pa,))[0][0], 0); st.db.close()


if __name__ == "__main__":
    unittest.main(verbosity=1)
