#!/usr/bin/env python3
"""Spectator server: one viewer cannot fill its memory, and visitors behind the proxy keep their own address."""
import asyncio, http.client, os, sys, unittest
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "spectate_server")]
import test_spectate as T
import spectate_server as SS


class TFrames(unittest.TestCase):
    def read(self, chunks):
        async def go():
            r = asyncio.StreamReader(limit=1 << 28); [r.feed_data(c) for c in chunks]; r.feed_eof()
            return await SS.ws_read(r)
        return asyncio.run(go())

    def test_the_whole_message_is_limited(self):
        part = lambda op, fin, p: bytes([(128 if fin else 0) | op]) + SS.ws_frame(op, p)[1:]
        self.assertEqual(self.read([part(1, 0, b"ab"), part(0, 0, b"cd"), part(0, 1, b"e")]), (1, b"abcde"))
        with self.assertRaises(ValueError):
            self.read([part(1, 0, b"x" * 60000)] + [part(0, 0, b"x" * 60000)] * 20 + [part(0, 1, b"")])
        with self.assertRaises(ValueError):       # pieces without data
            self.read([part(1, 0, b"")] + [part(0, 0, b"")] * 100000 + [part(0, 1, b"")])


class TProxy(unittest.TestCase):
    def test_each_request_has_its_own_address(self):
        s = T.Srv(trust_proxy_header=True, code_attempts_per_ip_hour=2); self.addCleanup(s.stop)
        c = http.client.HTTPConnection("127.0.0.1", s.http, timeout=5); self.addCleanup(c.close)      # one connection, as the proxy keeps it

        def attempt(ip):
            c.request("POST", "/api/session", b'{"code":"WRONG"}', {"X-Forwarded-For": ip, "Content-Type": "application/json"}); r = c.getresponse(); r.read(); return r.status
        self.assertEqual([attempt("203.0.113.1") for _ in range(3)], [403, 403, 429])
        self.assertEqual(attempt("203.0.113.2"), 403)


if __name__ == "__main__":
    unittest.main()
