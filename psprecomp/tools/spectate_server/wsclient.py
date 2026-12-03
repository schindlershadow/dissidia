"""Minimal asyncio WebSocket client (stdlib) for tests and the load test."""
import asyncio, base64, os, struct


class WS:
    def __init__(self, r, w):
        self.r, self.w = r, w

    @classmethod
    async def connect(cls, host, port, path, rcvbuf=0, limit=65536):
        if rcvbuf:
            import socket
            so = socket.socket(); so.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf); so.setblocking(False)
            await asyncio.get_running_loop().sock_connect(so, (host, port))
            r, w = await asyncio.open_connection(sock=so, limit=limit)
        else:
            r, w = await asyncio.open_connection(host, port)
        key = base64.b64encode(os.urandom(16)).decode()
        w.write(("GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\n"
                 "Sec-WebSocket-Version: 13\r\n\r\n" % (path, host, key)).encode())
        head = await r.readuntil(b"\r\n\r\n")
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise ConnectionError(head.split(b"\r\n")[0].decode())
        return cls(r, w)

    async def recv(self):
        """-> (opcode, payload) ; opcode 1 text, 2 binary, 8 close"""
        while True:
            b0, b1 = await self.r.readexactly(2)
            ln = b1 & 0x7F
            if ln == 126: ln = struct.unpack(">H", await self.r.readexactly(2))[0]
            elif ln == 127: ln = struct.unpack(">Q", await self.r.readexactly(8))[0]
            p = await self.r.readexactly(ln) if ln else b""
            op = b0 & 15
            if op == 9: await self.send(10, p); continue
            return op, p

    async def send(self, op, payload):
        mask = os.urandom(4)
        n = len(payload)
        h = bytes([0x80 | op]) + (bytes([0x80 | n]) if n < 126 else b"\xfe" + struct.pack(">H", n))
        self.w.write(h + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))
        await self.w.drain()

    async def send_json(self, d):
        import json
        await self.send(1, json.dumps(d).encode())

    def close(self):
        self.w.close()
