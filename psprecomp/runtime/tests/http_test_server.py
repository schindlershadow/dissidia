#!/usr/bin/env python3
"""Local HTTP + HTTPS server for test_http (run_http.sh). Prints 'READY <http_port> <https_port>' when listening."""
import http.server, ssl, sys, threading, time

class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def _send(self, code, body=b"", extra=(), close=True):
        self.send_response(code)
        for k, v in extra: self.send_header(k, v)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)
    def do_any(self):
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n) if n else b""
        p = self.path
        if p == "/hello": self._send(200, b"hello")
        elif p == "/echo":
            self._send(200, body, [("X-Method", self.command), ("X-Auth", self.headers.get("Authorization", "")), ("X-Agents", "|".join(self.headers.get_all("User-Agent") or [])),
                                   ("X-Type", self.headers.get("Content-Type", ""))])
        elif p == "/redir": self._send(302, b"", [("Location", "/hello")])
        elif p == "/redir307": self._send(307, b"", [("Location", "/echo")])
        elif p == "/redir-x": self._send(302, b"", [("Location", "http://localhost:%d/echo" % PORTS[0])])
        # what Hugging Face answers small files with: a path on the same server, with an encoded query
        elif p == "/rel": self._send(307, b"", [("Location", "/rel-target?x=%2Fa")])
        elif p.startswith("/rel-target"): self._send(200, p.encode())
        elif p == "/to-http": self._send(302, b"", [("Location", "http://localhost:%d/hello" % PORTS[0])])
        elif p.startswith(("/fg/", "/fgcut/")):              # test_fg_install: a file is its name, 1000 lines
            data = (p.rsplit("/", 1)[1] + "\n").encode() * 1000
            if p.startswith("/fgcut/") and p not in CUT:      # the first try loses the connection half way
                CUT.add(p)
                self.send_response(200); self.send_header("Content-Length", str(len(data)))
                self.send_header("Connection", "close"); self.end_headers(); self.wfile.write(data[:len(data) // 2])
            else: self._send(200, data)
        elif p.startswith("/fgbig/"):                        # test_fg_install: the file and then more, without end (no length)
            self.send_response(200); self.send_header("Connection", "close"); self.end_headers()
            self.wfile.write((p.rsplit("/", 1)[1] + "\n").encode() * 1000)
            try:
                for _ in range(200): self.wfile.write(b"x" * (1 << 20))
            except OSError: pass
            self.close_connection = True
        elif p == "/404": self._send(404, b"nope")
        elif p == "/chunked":
            self.send_response(200); self.send_header("Transfer-Encoding", "chunked"); self.send_header("Connection", "close")
            self.end_headers()
            for part in (b"chunk1-", b"chunk2-", b"x" * 5000):
                self.wfile.write(b"%x\r\n%s\r\n" % (len(part), part))
            self.wfile.write(b"0\r\n\r\n")
        elif p == "/big": self._send(200, bytes((i * 31) & 255 for i in range(3 * 1024 * 1024)))
        elif p == "/noclen":
            self.send_response(200); self.send_header("Connection", "close"); self.end_headers()
            self.wfile.write(b"until-close")
        elif p == "/trunc":
            self.send_response(200); self.send_header("Content-Length", "100"); self.send_header("Connection", "close")
            self.end_headers(); self.wfile.write(b"short")
        elif p == "/slow": time.sleep(3); self._send(200, b"late")
        elif p == "/drip":                              # a download that takes 3 s
            self.send_response(200); self.send_header("Content-Length", "30000"); self.send_header("Connection", "close")
            self.end_headers()
            for _ in range(30): self.wfile.write(b"d" * 1000); time.sleep(0.1)
        else: self._send(400, b"?")
    do_GET = do_POST = do_PUT = do_DELETE = do_PROPFIND = do_any

PORTS = [0, 0]
CUT = set()
class S(http.server.ThreadingHTTPServer):
    daemon_threads = True
    request_queue_size = 64

servers = [S(("127.0.0.1", 0), H)]
if len(sys.argv) > 2:                                             # <cert> <key>: https as well
    secure = S(("127.0.0.1", 0), H)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(sys.argv[1], sys.argv[2])
    secure.socket = ctx.wrap_socket(secure.socket, server_side=True)
    servers.append(secure)
for i, s in enumerate(servers):
    PORTS[i] = s.server_address[1]
    threading.Thread(target=s.serve_forever, daemon=True).start()
print("READY %d %d" % tuple(PORTS), flush=True)
sys.stdin.read()    # lives until the test script closes our stdin
