"""Minimal websocket client for PPSSPP's /debugger API (raw, no extensions; PPSSPP sends fragmented text frames, the `websockets` package hangs on its
handshake) plus the helpers tools/ppsspp_vs.py needs: taps, VRAM screenshots (software renderer: the PSP framebuffer is real emulated VRAM, 5551, two
512x272 buffers at 0x04000000 / 0x04044000; gpu.buffer.screenshot does not work headless), memory reads.
Docs: docs/multiplayer.md "Real PPSSPP vs this game"."""
import socket, os, base64, struct, json, time

class PP:
    def __init__(self, port, host='127.0.0.1'):
        self.s = socket.create_connection((host, port), 120)
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall(('GET /debugger HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n' % (host, port, key)).encode())
        buf = b''
        while b'\r\n\r\n' not in buf:
            buf += self.s.recv(1)
        self.buf = b''
    def _rd(self, n):
        while len(self.buf) < n:
            d = self.s.recv(65536)
            if not d: raise EOFError
            self.buf += d
        r, self.buf = self.buf[:n], self.buf[n:]
        return r
    def send(self, obj):
        d = json.dumps(obj).encode()
        hdr = bytearray([0x81])
        n = len(d)
        if n < 126: hdr.append(0x80 | n)
        elif n < 65536: hdr += bytes([0x80 | 126]) + struct.pack('>H', n)
        else: hdr += bytes([0x80 | 127]) + struct.pack('>Q', n)
        m = os.urandom(4)
        self.s.sendall(bytes(hdr) + m + bytes(b ^ m[i % 4] for i, b in enumerate(d)))
    def recv(self, timeout=10):
        self.s.settimeout(timeout)
        msg = b''
        while True:
            h = self._rd(2)
            fin = h[0] & 0x80; op = h[0] & 0xf; n = h[1] & 0x7f
            if n == 126: n = struct.unpack('>H', self._rd(2))[0]
            elif n == 127: n = struct.unpack('>Q', self._rd(8))[0]
            d = self._rd(n)
            if op == 8: raise EOFError
            if op in (1, 0):
                msg += d
                if fin:
                    return json.loads(msg)
    def call(self, event, timeout=40, **kw):
        t = str(time.time())
        self.send(dict(event=event, ticket=t, **kw))
        while True:
            r = self.recv(timeout)
            if r.get('ticket') == t or r.get('event') == 'error' and r.get('ticket') == t:
                return r

def shot(p, path):
    r = p.call('gpu.buffer.screenshot', type='render') if False else p.call('gpu.buffer.screenshot', type='display')
    u = r.get('uri') or ''
    if ',' in u:
        open(path, 'wb').write(base64.b64decode(u.split(',', 1)[1]))
    return r.get('event'), len(u), r.get('message')

def readmem(p, addr, size, chunk=0x40000):
    out = b''
    while size > 0:
        n = min(size, chunk)
        r = p.call('memory.read', address=addr, size=n, timeout=30)
        out += base64.b64decode(r['base64'])
        addr += n; size -= n
    return out

def vram_png(p, path, base=0x04000000, fmt='8888', stride=512):
    from PIL import Image
    d = readmem(p, base, 512 * 272 * (4 if fmt == '8888' else 2))
    if fmt == '8888':
        im = Image.frombuffer('RGBA', (512, 272), d, 'raw', 'RGBA', 0, 1).crop((0, 0, 480, 272)).convert('RGB')
    else:
        im = Image.frombuffer('RGB', (512, 272), d, 'raw', 'BGR;16', 0, 1).crop((0, 0, 480, 272))
    im.save(path)

def shot2(p, path):
    p.send(dict(event='cpu.stepping'))
    time.sleep(0.3)
    try:
        r = p.call('gpu.buffer.screenshot', type='base64', timeout=30)
    finally:
        p.send(dict(event='cpu.resume'))
    u = r.get('base64') or ''
    if u:
        open(path, 'wb').write(base64.b64decode(u))
        return True
    return r

def fb_png(p, path, base=0x04000000, mode='8888'):
    """Decode a 512x272 PSP framebuffer from VRAM (software renderer draws into VRAM)."""
    from PIL import Image
    if mode == '8888':
        d = readmem(p, base, 512 * 272 * 4)
        Image.frombuffer('RGBA', (512, 272), d, 'raw', 'RGBA', 0, 1).crop((0, 0, 480, 272)).convert('RGB').save(path)
    else:
        d = readmem(p, base, 512 * 272 * 2)
        v = struct.unpack('<%dH' % (512 * 272), d)
        px = bytearray()
        for x in v:
            if mode == '565': r, g, b = x & 31, (x >> 5) & 63, x >> 11; r, g, b = r * 255 // 31, g * 255 // 63, b * 255 // 31
            elif mode == '5551': r, g, b = x & 31, (x >> 5) & 31, (x >> 10) & 31; r, g, b = r * 255 // 31, g * 255 // 31, b * 255 // 31
            else: r, g, b = (x & 15) * 17, ((x >> 4) & 15) * 17, ((x >> 8) & 15) * 17
            px += bytes((r, g, b))
        Image.frombuffer('RGB', (512, 272), bytes(px), 'raw', 'RGB', 0, 1).crop((0, 0, 480, 272)).save(path)

def tap(p, btn, frames=4):
    r = p.call('input.buttons.press', button=btn, duration=frames)
    return r

def fb2(p, tag='/tmp/pp'):
    fb_png(p, tag + '_a.png', 0x04000000, '5551'); fb_png(p, tag + '_b.png', 0x04044000, '5551')
