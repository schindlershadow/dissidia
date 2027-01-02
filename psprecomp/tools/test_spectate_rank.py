#!/usr/bin/env python3
"""Ranking, identity and live-history tests of the spectator server (issue #179).
  python3 -I psprecomp/tools/test_spectate_rank.py
Pure parts (ranking.py, identity.py) run in-process; the HTTP / WebSocket parts start their own server on free ports with a temp DB.
Matches are inserted straight into the stored-match table (no UDP), so the whole file takes seconds."""
import asyncio, json, os, sys, time, unittest, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "spectate_server")); sys.path.insert(0, HERE)
import ranking as R, identity as ID, schema as S
from store import Store, pack_records
from wsclient import WS
import test_spectate as TS


def mk(mid, started, players, winner=None, placements=None, cpus=0, incomplete=False, mode=1):
    """players: [(pid, team, name)], cpus extra CPU fighters (owner 255, team 9)"""
    fighters = [{"fid": i, "team": t, "owner": pid, "char": 1 + pid, "costume": 0, "role": 0} for i, (pid, t, n) in enumerate(players)]
    fighters += [{"fid": len(fighters) + i, "team": 9, "owner": 255, "char": 50, "costume": 0, "role": 0} for i in range(cpus)]
    info = {"match": str(mid), "mode": mode, "mode_name": "Duel", "rules": [0] * 8, "started": 0, "stage": 1, "tick_hz": 30, "teams": 2, "players": [{"pid": pid, "team": t, "name": n, "flags": 0, "rank": pid} for pid, t, n in players], "fighters": fighters}
    res = {"incomplete": True, "end_kind": 0, "winner_team": 255, "end_tick": 0, "fighters": [], "players": []} if incomplete else \
        {"end_kind": 1, "winner_team": 255 if winner is None else winner, "end_tick": 900, "fighters": [],
         "players": [{"pid": pid, "placement": pl, "score": 0} for pid, pl in (placements or {}).items()]}
    return {"id": mid, "started": started, "info": info, "result": res, "slots": {pid: "pub%d" % pid for pid, _, _ in players}}


class TRank(unittest.TestCase):
    ident = staticmethod(lambda p: p)

    def comp(self, ms, min_rated=1, resolve=None):
        recs = []
        for m in ms:
            fin, mode, rec = Store.rating_rec(m["info"], m["result"], m["slots"])
            recs.append({"id": m["id"], "started": m["started"], "finished": bool(fin), "win": rec["w"], "players": rec["p"]})
        return R.compute(recs, resolve or (lambda p: p), min_rated)

    def test_1v1_winner_rises_loser_falls_deterministic(self):
        ms = [mk(1, 100, [(1, 0, "A"), (2, 1, "B")], winner=0)]
        e = self.comp(ms)
        self.assertGreater(e["pub1"]["mu"], R.MU0); self.assertLess(e["pub2"]["mu"], R.MU0)
        self.assertLess(e["pub1"]["sigma"], R.SIGMA0)
        self.assertAlmostEqual(e["pub1"]["mu"] - R.MU0, R.MU0 - e["pub2"]["mu"], places=6)       # symmetric for equal ratings
        self.assertEqual(self.comp(ms)["pub1"]["mu"], e["pub1"]["mu"]); self.assertEqual(self.comp(list(reversed(ms)))["pub1"]["mu"], e["pub1"]["mu"])   # input order irrelevant
        self.assertEqual((e["pub1"]["wins"], e["pub1"]["losses"], e["pub2"]["wins"], e["pub2"]["losses"]), (1, 0, 0, 1))

    def test_upset_moves_more_than_expected_win(self):
        ms = [mk(i, i, [(1, 0, "A"), (2, 1, "B")], winner=0) for i in range(1, 6)]
        e = self.comp(ms)
        before = (e["pub1"]["mu"], e["pub2"]["mu"])
        up = self.comp(ms + [mk(10, 50, [(1, 0, "A"), (2, 1, "B")], winner=1)])
        fav = self.comp(ms + [mk(10, 50, [(1, 0, "A"), (2, 1, "B")], winner=0)])
        self.assertLess(up["pub1"]["mu"], before[0]); self.assertGreater(up["pub2"]["mu"] - before[1], fav["pub1"]["mu"] - before[0])

    def test_teams_2v2_members_share_the_result(self):
        e = self.comp([mk(1, 1, [(1, 0, "A"), (2, 0, "B"), (3, 1, "C"), (4, 1, "D")], winner=0)])
        self.assertGreater(e["pub1"]["mu"], R.MU0); self.assertGreater(e["pub2"]["mu"], R.MU0)
        self.assertLess(e["pub3"]["mu"], R.MU0); self.assertLess(e["pub4"]["mu"], R.MU0)
        self.assertAlmostEqual(e["pub1"]["mu"], e["pub2"]["mu"])

    def test_ffa_uses_placements_any_team_count(self):
        for n in (3, 4, 5):
            pl = [(i, i, "P%d" % i) for i in range(n)]
            e = self.comp([mk(1, 1, pl, winner=0, placements={i: i + 1 for i in range(n)})])
            mus = [e["pub%d" % i]["mu"] for i in range(n)]
            self.assertEqual(mus, sorted(mus, reverse=True), n); self.assertGreater(mus[0], R.MU0); self.assertLess(mus[-1], R.MU0)
            self.assertAlmostEqual(sum(mus), n * R.MU0, delta=0.5)                        # roughly zero-sum

    def test_unequal_team_sizes_and_draw(self):
        e = self.comp([mk(1, 1, [(1, 0, "A"), (2, 0, "B"), (3, 1, "C")], winner=1)])
        self.assertGreater(e["pub3"]["mu"], R.MU0)
        d = self.comp([mk(1, 1, [(1, 0, "A"), (2, 1, "B")], winner=None)])               # draw: equal ratings stay equal
        self.assertAlmostEqual(d["pub1"]["mu"], d["pub2"]["mu"]); self.assertEqual(d["pub1"]["draws"], 1)

    def test_rivals_who_beat_whom(self):
        ms = [mk(1, 1, [(1, 0, "A"), (2, 1, "B")], winner=0), mk(2, 2, [(2, 0, "B"), (1, 1, "A")], winner=0), mk(3, 3, [(1, 0, "A"), (2, 1, "B")]),                # A, B, draw
              mk(4, 4, [(1, 0, "A"), (2, 0, "B"), (3, 1, "C")], winner=0),                                                                                      # A + B beat C
              mk(5, 5, [(1, 0, "A"), (2, 1, "B"), (3, 2, "C")], winner=2), mk(6, 6, [(1, 0, "A"), (2, 1, "B")], incomplete=True)]                                 # C won: nothing between A and B
        recs = []
        for m in ms:
            fin, _, rec = Store.rating_rec(m["info"], m["result"], m["slots"])
            recs.append({"id": m["id"], "key": "k%d" % m["id"], "started": m["started"], "finished": bool(fin), "win": rec["w"], "players": rec["p"]})
        pairs = R.rivals(reversed(recs), lambda p: p)
        self.assertEqual(pairs[("pub1", "pub2")], [(1, "k1", "pub1"), (2, "k2", "pub2"), (3, "k3", None)])
        self.assertEqual([w for _, _, w in pairs[("pub1", "pub3")]], ["pub1", "pub3"])
        ent = R.compute(recs, lambda p: p, 1)
        self.assertEqual(R.rival_order(pairs, ent)[0], ("pub1", "pub2"))
        self.assertEqual([t for t, _ in ent["pub1"]["history"]], [1, 2, 3, 4, 5]); self.assertAlmostEqual(ent["pub1"]["history"][-1][1], ent["pub1"]["score"])
        R.pick_names(ent, {p: [p] for p in ent}, {"pub1": ("Al", 1), "pub2": ("al", 1), "pub3": ("Bo", 1)})
        self.assertEqual([ent[p]["tag"] for p in ("pub1", "pub2", "pub3")], ["pub1", "pub2", ""])                     # one name, two players
        self.assertEqual(R.rivals(recs, lambda p: "one"), {})                       # a merged player is no rival of themselves

    def test_cpu_slots_ignored(self):
        with_cpu = self.comp([mk(1, 1, [(1, 0, "A"), (2, 1, "B")], winner=0, cpus=2)])
        without = self.comp([mk(1, 1, [(1, 0, "A"), (2, 1, "B")], winner=0)])
        self.assertEqual(with_cpu["pub1"]["mu"], without["pub1"]["mu"])
        # one human against CPUs, and two humans on the SAME team vs CPUs: nothing rated
        e = self.comp([mk(1, 1, [(1, 0, "A")], winner=0, cpus=1), mk(2, 2, [(1, 0, "A"), (2, 0, "B")], winner=0, cpus=2)])
        self.assertTrue(all(x["rated"] == 0 for x in e.values()))

    def test_unfinished_not_counted(self):
        e = self.comp([mk(1, 1, [(1, 0, "A"), (2, 1, "B")], incomplete=True)])
        self.assertEqual(e, {})

    def test_min_matches_for_ranking(self):
        ms = [mk(i, i, [(1, 0, "A"), (2, 1, "B")], winner=0) for i in range(1, 5)]
        e = self.comp(ms, min_rated=5)
        self.assertIsNone(e["pub1"]["rank"]); self.assertFalse(e["pub1"]["ranked"])
        e = self.comp(ms + [mk(5, 5, [(1, 0, "A"), (2, 1, "B")], winner=0)], min_rated=5)
        self.assertEqual((e["pub1"]["rank"], e["pub2"]["rank"]), (1, 2))
        self.assertEqual([x["id"] for x in R.order(e)], ["pub1", "pub2"])

    def test_merged_entities_rate_as_one_and_names_follow_latest(self):
        ms = [mk(1, 1, [(1, 0, "Old"), (2, 1, "B")], winner=0), mk(2, 2, [(3, 0, "New"), (2, 1, "B")], winner=0)]
        e = self.comp(ms, resolve=lambda p: {"pub1": "X", "pub3": "X"}.get(p, p))
        self.assertEqual(e["X"]["matches"], 2); self.assertEqual(e["X"]["wins"], 2)
        R.pick_names(e, {"X": ["pub1", "pub3"]}, {"pub1": ("Old", 1), "pub3": ("New", 2)}); self.assertEqual(e["X"]["name"], "New")
        # unmerged: separate players with a match each
        e = self.comp(ms); self.assertEqual((e["pub1"]["matches"], e["pub3"]["matches"]), (1, 1))

    def test_anonymous_human_counts_for_the_match_but_is_never_listed(self):
        m = mk(1, 1, [(1, 0, "A"), (2, 1, "Player 2")], winner=0); m["slots"] = {1: "pub1"}
        e = self.comp([m])
        self.assertEqual(set(e), {"pub1"}); self.assertGreater(e["pub1"]["mu"], R.MU0)


    def test_top_costume_of_most_played_character(self):
        ms = []
        for i in range(5):
            m = mk(i + 1, i, [(1, 0, "A"), (2, 1, "B")], winner=0)
            for f in m["info"]["fighters"]:
                if f["owner"] == 1: f["char"], f["costume"] = (3, 2) if i < 3 else (3, 1) if i < 4 else (7, 0)     # char 3 four times (costume 2 x3), char 7 once
            ms.append(m)
        e = self.comp(ms)
        self.assertEqual(R.top_costume(e["pub1"]), (3, 2))


class TIdent(unittest.TestCase):
    def res(self, pubs, ident, manual=()):
        m, regen = ID.resolve(pubs, ident, manual); return m, regen

    def test_discord_merges(self):
        m, _ = self.res(["a", "b", "c"], {"a": ("D1", "", ""), "b": ("D1", "", ""), "c": ("D2", "", "")})
        self.assertEqual(m["a"], m["b"]); self.assertNotEqual(m["a"], m["c"])

    def test_sidecar_links_pc_and_phone(self):
        m, regen = self.res(["pc", "phone", "x"], {"pc": ("D1", "U", ""), "phone": ("", "U", ""), "x": ("", "V", "")})
        self.assertEqual(m["pc"], m["phone"]); self.assertNotEqual(m["pc"], m["x"]); self.assertFalse(regen)

    def test_copied_sidecar_two_discords_does_not_merge_and_regenerates_phone(self):
        m, regen = self.res(["pcA", "pcB", "phone"], {"pcA": ("DA", "U", ""), "pcB": ("DB", "U", ""), "phone": ("", "U", "")})
        self.assertEqual(len({m["pcA"], m["pcB"], m["phone"]}), 3); self.assertEqual(regen, {"phone"})

    def test_conflict_still_honours_discord_links(self):
        m, regen = self.res(["a1", "a2", "b"], {"a1": ("DA", "U", ""), "a2": ("DA", "", ""), "b": ("DB", "U", "")})
        self.assertEqual(m["a1"], m["a2"]); self.assertNotEqual(m["a1"], m["b"]); self.assertFalse(regen)

    def test_manual_link_and_entity_id_stable_under_order(self):
        m, _ = self.res(["a", "b"], {}, [("a", "b")]); self.assertEqual(m["a"], m["b"])
        m2, _ = self.res(["b", "a"], {}, [("b", "a")]); self.assertEqual(m["a"], m2["a"])

    def test_claimed_discord_links_nobody_but_tells_copied_sidecars_apart(self):
        m, regen = self.res(["a", "b", "c"], {"a": ("D1", "", ""), "b": ("", "", "D1"), "c": ("", "", "D1")}); self.assertEqual(len(set(m.values())), 3)
        m, regen = self.res(["a", "b", "c"], {"a": ("", "U", "DA"), "b": ("DB", "U", ""), "c": ("", "U", "")})
        self.assertEqual((len(set(m.values())), regen), (3, {"c"}))

    def test_discord_hash_never_the_id(self):
        h = ID.discord_hash(b"s" * 32, "123456789012345678")
        self.assertTrue(h and "123456789012345678" not in h); self.assertNotEqual(h, ID.discord_hash(b"t" * 32, "123456789012345678"))
        self.assertEqual(ID.discord_hash(b"s", "12"), "")


def matchrec(key, started, players, **kw):
    m = mk(0, started, players, **kw)
    return {"key": key, "started": started, "info": m["info"], "end": m["result"], "first_frame": 0, "last_frame": 899, "key_frames": [0], "n_events": 0}


class THttp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dc = TS.fake_discord({"tok-alice-000001": ("1571969529272213605", "112233445566778899")})
        cls.s = TS.Srv(min_rated_matches=2, discord_api="http://127.0.0.1:%d" % cls.dc.server_port)

    @classmethod
    def tearDownClass(cls): cls.s.stop(); cls.dc.shutdown(); cls.dc.server_close()

    def post(self, path, body=None, headers=None, cookie=None):
        h = {"Content-Type": "application/json", "Origin": "http://127.0.0.1:%d" % self.s.http}
        h.update(headers or {})
        if cookie: h["Cookie"] = cookie
        req = urllib.request.Request("http://127.0.0.1:%d%s" % (self.s.http, path), data=json.dumps(body or {}).encode(), method="POST", headers=h)
        try:
            with urllib.request.urlopen(req, timeout=10) as r: return r.status, json.loads(r.read() or b"{}"), r.headers
        except urllib.error.HTTPError as e:
            b = e.read(); e.close(); return e.code, (json.loads(b) if b else {}), e.headers

    def reg(self, **body):
        c, j, _ = self.post("/api/register", body); self.assertEqual(c, 200); return j

    def auth(self, r): return {"X-Spectate-Publisher": r["publisher_id"], "X-Spectate-Token": r["token"]}

    def store(self, rows):
        """insert matches straight into the DB, then ask the server to re-rate (admin hook)"""
        st = Store(self.s.tmp + "/t.db")
        for key, started, players, kw, pubs in rows:
            st.insert_match(matchrec(key, started, players, **kw), [b"\0"], pubs)
        st.db.close()
        c, _, _ = self.post("/admin/rerate", headers={"Authorization": "Bearer adm"}); self.assertEqual(c, 200)

    def session(self, r):
        c, j, h = self.post("/api/session", {"recovery_code": r["recovery_code"]}); self.assertEqual(c, 200)
        return h["Set-Cookie"].split(";")[0]

    def players(self, **q):
        c, j = self.s.j("/api/players" + ("?" + "&".join("%s=%s" % kv for kv in q.items()) if q else "")); self.assertEqual(c, 200); return j

    def test_1_ranking_endpoint_identity_merge_and_delete(self):
        a, b, a2 = self.reg(), self.reg(), self.reg()
        t0 = time.time() - 5000
        rows = []
        for i in range(3):    # a beats b three times (a's slot 0, b's slot 1)
            rows.append(("k%d" % i, t0 + i, [(0, 0, "Alice"), (1, 1, "Bob")], {"winner": 0}, [(a["publisher_id"], 0), (b["publisher_id"], 1)]))
        rows.append(("kcpu", t0 + 10, [(0, 0, "Alice")], {"winner": 0, "cpus": 1}, [(a["publisher_id"], 0)]))
        rows.append(("kinc", t0 + 11, [(0, 0, "Alice"), (1, 1, "Bob")], {"incomplete": True}, [(a["publisher_id"], 0), (b["publisher_id"], 1)]))
        self.store(rows)
        p = self.players()
        self.assertEqual([x["name"] for x in p["players"]], ["Alice", "Bob"])
        al, bo = p["players"]
        self.assertEqual((al["rank"], bo["rank"]), (1, 2)); self.assertEqual((al["matches"], al["wins"], bo["losses"]), (3, 3, 3))   # the CPU match (1 human) and the unfinished one count nowhere
        self.assertGreater(al["rating"]["score"], bo["rating"]["score"]); self.assertEqual(al["rated"], 3)
        self.assertEqual(self.players(sort="name")["players"][0]["name"], "Alice")
        # Alice's second install (new name) signs in to the same Discord account -> merged; a later match under the new name renames her
        d = "112233445566778899"
        c, j, _ = self.post("/api/identity", {"discord_id": d}, self.auth(a)); self.assertEqual((c, j["regenerate"]), (200, False))
        for r in (a, a2): self.assertEqual(self.post("/api/me/discord", {"access_token": "tok-alice-000001"}, cookie=self.session(r))[0], 200)
        self.store([("k9", t0 + 100, [(0, 0, "Alicia"), (1, 1, "Bob")], {"winner": 0}, [(a2["publisher_id"], 0), (b["publisher_id"], 1)])])
        p = self.players()["players"]; self.assertEqual(len(p), 2); self.assertEqual(p[0]["name"], "Alicia"); self.assertEqual(p[0]["matches"], 4)
        raw = open(self.s.tmp + "/t.db", "rb").read()
        self.assertNotIn(d.encode(), raw)                                                   # the Discord id is never stored in clear
        self.assertNotIn(d, json.dumps(p))
        # bad values are refused
        self.assertEqual(self.post("/api/identity", {"discord_id": "12"}, self.auth(a))[0], 400)
        self.assertEqual(self.post("/api/identity", {"link_uuid": "nope"}, self.auth(a))[0], 400)
        self.assertEqual(self.post("/api/identity", {}, {"X-Spectate-Publisher": a["publisher_id"], "X-Spectate-Token": "00" * 16})[0], 401)
        # deleting the matches (game-authenticated) removes replays + names but NOT the rating records: the player keeps their rank, anonymously
        rk0 = {x["id"]: x for x in self.players()["players"]}
        mine = [x for x in rk0.values() if x["name"] == "Alicia"][0]
        c, j, _ = self.post("/api/my/matches", {}, self.auth(a2)); self.assertEqual(c, 200)
        c, j, _ = self.post("/api/my/matches", {}, self.auth(a)); self.assertEqual(c, 200)
        after = {x["id"]: x for x in self.players()["players"]}
        self.assertIn(mine["id"], after); self.assertEqual(after[mine["id"]]["rank"], mine["rank"]); self.assertEqual(after[mine["id"]]["matches"], mine["matches"])
        self.assertEqual(after[mine["id"]]["name"], "Anonymous player"); self.assertEqual(after[mine["id"]]["rating"], mine["rating"])
        st = Store(self.s.tmp + "/t.db"); self.assertIn(a2["publisher_id"], st.idents())
        rr = st.x("SELECT rec FROM rating_records"); self.assertTrue(rr); self.assertNotIn("Alic", json.dumps([r[0] for r in rr])); st.db.close()
        # explicit full erasure: ratings, links and name go; Bob (who played Alice) is re-rated against an anonymous opponent
        ck = self.session(a)
        c, j, _ = self.post("/api/me/erase-profile", {}, cookie=ck); self.assertEqual(c, 200)
        left = self.players()["players"]
        self.assertNotIn(mine["id"], [x["id"] for x in left])
        st = Store(self.s.tmp + "/t.db"); self.assertNotIn(a2["publisher_id"], st.idents()); st.db.close()

    def test_2_sidecar_copy_conflict_and_manual_link_unlink(self):
        pc, ph, pc2 = self.reg(), self.reg(), self.reg()
        u = "0f0e0d0c-0b0a-4908-8706-050403020100"
        self.post("/api/identity", {"discord_id": "223344556677889900", "link_uuid": u}, self.auth(pc))
        c, j, _ = self.post("/api/identity", {"link_uuid": u}, self.auth(ph)); self.assertEqual((c, j["regenerate"]), (200, False))   # shares the PC's sidecar: linked
        t0 = time.time() - 4000
        self.store([("s%d" % i, t0 + i, [(0, 0, "Pc"), (1, 1, "Opp")], {"winner": 0}, [(pc["publisher_id"], 0), (ph["publisher_id"], 1)]) for i in range(1)])
        # (the PC and the phone "played each other" only to give both a match; they are one player, so it is not rateable and they are listed once)
        names = [x["name"] for x in self.players()["players"]]
        self.assertEqual(sum(1 for n in names if n in ("Pc", "Opp")), 1)
        # a second PC with ANOTHER Discord id carries the same copied sidecar: conflict, the phone (no Discord) is told to regenerate
        c, j, _ = self.post("/api/identity", {"discord_id": "334455667788990011", "link_uuid": u}, self.auth(pc2)); self.assertEqual((c, j["regenerate"]), (200, False))
        c, j, _ = self.post("/api/identity", {"link_uuid": u}, self.auth(ph)); self.assertTrue(j["regenerate"])
        u2 = "1f0e0d0c-0b0a-4908-8706-050403020100"
        c, j, _ = self.post("/api/identity", {"link_uuid": u2}, self.auth(ph)); self.assertEqual((c, j["regenerate"]), (200, False))
        # manual link: ph signs in on the web and links pc2 with pc2's one-time code
        ck = self.session(ph)
        c, w, _ = self.post("/api/weblogin", {}, self.auth(pc2)); self.assertEqual(c, 200)
        c, j, _ = self.post("/api/me/link", {"code": w["code"]}, cookie=ck); self.assertEqual(c, 200); self.assertEqual(len(j["devices"]), 2)
        self.assertEqual(self.post("/api/me/link", {"code": w["code"]}, cookie=ck)[0], 403)                      # single use
        c, me = self.s.j("/api/me", headers={"Cookie": ck}); self.assertEqual(len(me["devices"]), 2); self.assertIn("manual", [v for d in me["devices"] for v in d["via"]])
        other = next(d for d in me["devices"] if not d["this"])
        c, j, _ = self.post("/api/me/unlink", {"device": other["id"]}, cookie=ck); self.assertEqual(c, 200)
        c, me = self.s.j("/api/me", headers={"Cookie": ck}); self.assertEqual(len(me["devices"]), 1)
        # linking by the other device's recovery code works too
        c, j, _ = self.post("/api/me/link", {"recovery_code": pc2["recovery_code"]}, cookie=ck); self.assertEqual(c, 200)
        self.assertEqual(self.post("/api/me/link", {"recovery_code": "AAAA-AAAA-AAAA-AAAA-AAAA"}, cookie=ck)[0], 403)

    def test_2b_deleting_covers_the_linked_devices(self):
        pc, ph, opp = self.reg(), self.reg(), self.reg(); ck = self.session(pc)
        self.assertEqual(self.post("/api/me/link", {"recovery_code": ph["recovery_code"]}, cookie=ck)[0], 200)
        t0 = time.time() - 2000; P, H, O = (r["publisher_id"] for r in (pc, ph, opp))
        self.store([(k, t0 + i, [(0, 0, "Dee"), (1, 1, "Opp")], {"winner": 0}, pubs) for i, (k, pubs) in enumerate(
            [("d-pc", [(P, 0)]), ("d-ph", [(H, 0)]), ("d-both", [(P, 0), (H, 0)]), ("d-opp", [(H, 0), (O, 1)]), ("d-one", [(H, 0)])])])
        mine = lambda: {m["id"] for m in self.s.j("/api/me", headers={"Cookie": ck})[1]["matches"]}
        ids = mine(); self.assertEqual(len(ids), 5)
        st = Store(self.s.tmp + "/t.db"); one = st.id_by_key("d-one"); st.db.close()
        h = {"Cookie": ck, "Origin": "http://127.0.0.1:%d" % self.s.http}
        req = urllib.request.Request("http://127.0.0.1:%d/api/me/matches/%d" % (self.s.http, one), method="DELETE", headers=h)
        with urllib.request.urlopen(req, timeout=10) as r: self.assertEqual(json.loads(r.read())["deleted"], 1)       # the other device's battle, listed here too
        self.assertEqual(mine(), ids - {one})
        c, j, _ = self.post("/api/me/delete-all", {}, cookie=ck)
        self.assertEqual((c, j["deleted"], j["anonymised"]), (200, 3, 1)); self.assertEqual(mine(), set())

    def test_3_history_and_players_update_live_over_ws_lobby(self):
        async def go():
            ws = await WS.connect("127.0.0.1", self.s.http, "/ws/lobby")
            await asyncio.wait_for(ws.recv(), 5)                                  # the first lobby message
            a, b = self.reg(), self.reg()
            await asyncio.get_running_loop().run_in_executor(None, lambda: None)
            # a real stored match arrives through the server's own store path
            m = TS.FP.gen_match(77, 1, 20)
            key = "%016x" % m["mid"]
            task = asyncio.ensure_future(TS.FP.run_publishers(("127.0.0.1", self.s.udp), [m], dup=1, speed=6.0, http="http://127.0.0.1:%d" % self.s.http))
            got = []
            end = time.time() + 60
            while time.time() < end and not any(g.get("type") == "history" for g in got):
                op, p = await asyncio.wait_for(ws.recv(), 60)
                if op == 1: got.append(json.loads(p))
            await task
            return got
        got = asyncio.run(go())
        h = next(g for g in got if g.get("type") == "history")
        self.assertIn("id", h["match"]); self.assertTrue(h["match"]["players"])
        c, j = self.s.j("/api/matches?limit=1"); self.assertEqual(str(j["matches"][0]["id"]), str(h["match"]["id"]))


if __name__ == "__main__":
    unittest.main(verbosity=2)
