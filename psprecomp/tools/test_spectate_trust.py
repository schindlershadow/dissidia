#!/usr/bin/env python3
"""Spectator server: who may publish into a match, whose RESULT is rated, and a hostile tick number does not stop the other matches."""
import json, os, socket, sys, time, unittest
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "spectate_server")]
import test_spectate as T
import schema as S


class Pub:
    def __init__(self, s):
        c = s.j("/api/register", method="POST", data=b"{}")[1]
        self.s, self.id, self.tok, self.seq = s, int(c["publisher_id"], 16), bytes.fromhex(c["token"]), 0
        self.so = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    def send(self, typ, mid, payload):
        self.seq += 1
        self.so.sendto(S.make_datagram(self.tok, typ, self.id, mid, self.seq, payload), ("127.0.0.1", self.s.udp))

    def rated(self):
        return self.s.j("/api/my/rank", headers={"X-Spectate-Publisher": "%016x" % self.id, "X-Spectate-Token": self.tok.hex()})[1]["rated"]


def header(own=0, names=("Alice", "Bob"), macs=(0xA11CE, 0xB0B), rev=1, room=0x5EC2E7, roster=77):
    f = lambda i: dict(fid=i, team=i, owner=i, char=i + 1, costume=0, role=0, hp_max=9000, brv_base=100, party_pos=0, char_name="c%d" % i)
    return S.enc_header(dict(mode=1, stage=3, teams=2, rules=[3] + [0] * 7, room_hash=room, roster_hash=roster, ordinal=1, start_unix=int(time.time()),
                             players=[dict(pid=i, rank=i, mac_hash="%016x" % macs[i], flags=1 if i == own else 0, team=i, name=n) for i, n in enumerate(names)],
                             fighters=[f(0), f(1)], rev=rev))


state = lambda k: [(k % 1000, 0, 0, 0, 1, 1, k % 60000, 9000, 100, 0, 0, 0, 1), (0, k % 1000, 0, 0, 1, 1, k % 60000, 8000, 100, 0, 0, 0, 0)]
result = lambda win, end: S.enc_result(dict(end_kind=1, winner_team=win, end_tick=end, fighters=[], players=[]))


def until(fn, secs=8):
    end = time.time() + secs
    while time.time() < end:
        if fn(): return True
        time.sleep(0.1)
    return False


class TTrust(unittest.TestCase):
    MID = 0xABCD01

    def setUp(self):
        self.s = T.Srv(min_store_frames=20, min_rated_matches=1, result_wait_s=2); self.addCleanup(self.s.stop)

    def live(self): return self.s.j("/api/live")[1]["matches"]
    def stored(self): return self.s.j("/api/matches")[1]["matches"]

    def match(self):
        a, b = Pub(self.s), Pub(self.s)
        a.send(S.T_HEADER, self.MID, header(0)); time.sleep(0.2); b.send(S.T_HEADER, self.MID, header(1)); time.sleep(0.2)
        self.ticks(a, 1, 40)
        self.assertTrue(until(lambda: len(self.live()) == 1))
        return a, b

    def ticks(self, p, first, last):
        for k in range(first, last + 1): p.send(S.T_TICKS, self.MID, S.enc_ticks(k, [state(k)])); time.sleep(0.01)

    def test_a_stranger_cannot_join_or_end_a_match(self):
        """all a stranger can know is what the site shows: the public match id, stage and names"""
        a, b = self.match()
        x = Pub(self.s)
        x.send(S.T_HEADER, self.MID, header(0, names=("Mallory", "z"), macs=(1, 2), rev=100, room=1, roster=9)); time.sleep(0.2)
        x.send(S.T_RESULT, self.MID, result(1, 40)); time.sleep(1.5)
        self.assertEqual([p["name"] for p in self.live()[0]["players"]], ["Alice", "Bob"])
        self.ticks(a, 41, 60)
        for p in (a, b): p.send(S.T_RESULT, self.MID, result(0, 60))
        self.assertTrue(until(lambda: self.stored()))
        self.assertEqual(self.stored()[0]["result"]["winner_team"], 0)
        self.assertEqual([p.rated() for p in (a, b, x)], [1, 1, 0])

    def test_players_who_disagree_are_not_rated(self):
        a, b = self.match()
        b.send(S.T_RESULT, self.MID, result(1, 40)); time.sleep(0.2); a.send(S.T_RESULT, self.MID, result(0, 40))
        self.assertTrue(until(lambda: self.stored()))
        self.assertEqual([a.rated(), b.rated()], [0, 0])

    def test_a_player_cannot_end_a_running_match_alone(self):
        a, b = self.match()
        b.send(S.T_RESULT, self.MID, result(1, 40))
        for k in range(41, 440, 4):      # the other player's fight goes on for longer than result_wait_s
            a.send(S.T_TICKS, self.MID, S.enc_ticks(k, [state(k + i) for i in range(4)])); time.sleep(0.03)
        self.assertEqual(self.stored(), [])
        a.send(S.T_RESULT, self.MID, result(0, 440))
        self.assertTrue(until(lambda: self.stored()))
        self.assertEqual(self.stored()[0]["result"]["winner_team"], 0)
        self.assertGreater(self.stored()[0]["frames"], 400)
        self.assertEqual([a.rated(), b.rated()], [1, 1])

    def test_one_publisher_is_still_rated(self):
        a = Pub(self.s)
        a.send(S.T_HEADER, self.MID, header(0)); time.sleep(0.2); self.ticks(a, 1, 40)
        a.send(S.T_RESULT, self.MID, result(0, 40))
        self.assertTrue(until(lambda: self.stored())); self.assertEqual(a.rated(), 1)

    def test_a_huge_tick_does_not_stop_the_other_matches(self):
        for n, tick in enumerate((0xFFFFFFFF, 0x7FFFFFFF)):
            x = Pub(self.s)
            x.send(S.T_HEADER, 0x2222 + n, header(0, macs=(n + 3, n + 9), room=n + 8, roster=9 + n)); time.sleep(0.1)
            x.send(S.T_TICKS, 0x2222 + n, S.enc_ticks(tick, [state(1), state(2)]))
        time.sleep(1.2)
        a, b = self.match()
        for p in (a, b): p.send(S.T_RESULT, self.MID, result(0, 40))
        self.assertTrue(until(lambda: any(m["result"]["winner_team"] == 0 for m in self.stored())))


class TGuard(unittest.TestCase):
    def test_a_match_that_raises_is_dropped_alone(self):
        import asyncio, spectate_server as SS, tempfile
        d = tempfile.mkdtemp(prefix="spec_guard_")
        self.addCleanup(__import__("shutil").rmtree, d, True)
        srv = SS.Server(dict(SS.DEFAULTS, db_path=d + "/t.db", db=d + "/t.db"))
        mk = lambda mid: SS.Live(mid, S.parse_header(header(0)), 0.0, srv.cfg)
        bad, good = mk(1), mk(2)
        for lm in (bad, good): srv.live[lm.key] = lm; srv.alias[lm.mid] = lm
        bad.release = lambda *a, **k: 1 / 0
        seen = []; good.release = lambda *a, **k: seen.append(1) or []

        async def go():
            t = asyncio.create_task(srv.tick_loop()); await asyncio.sleep(0.4)
            self.assertFalse(t.done()); t.cancel()
        asyncio.run(go())
        self.assertGreater(len(seen), 2); self.assertNotIn(bad.key, srv.live); self.assertNotIn(1, srv.alias)


if __name__ == "__main__":
    unittest.main()
