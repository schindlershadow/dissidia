#!/usr/bin/env python3
"""spectate_sink.py - a tiny local spectator server for testing the game's publisher (docs/SPECTATOR_PROTOCOL.md v1).

  spectate_sink.py [--port 27610] [--bind 127.0.0.1] [--quiet] [--ticks N] [--jsonl FILE] [--idle-exit S] [--exit-after-result]

Receives datagrams, checks them against the spec (magic, version, length, HMAC tag with trust-on-first-use of the HELLO token, message layouts, tick
decoding with the delta rules, value ranges, monotonic ticks), answers WELCOME / ACK like the real server (elects ONE active publisher per match: the
lowest rank heard in the last 3 s), de-duplicates events, and prints headers, events, results and per-publisher bandwidth. Anything that does not
match the spec is printed as "[BAD] ..." and counted; the exit code is 1 when there was any (with --idle-exit / --exit-after-result it exits by itself).
It never touches a game; the game only sends when PSPRECOMP_SPECTATE_SERVER=127.0.0.1:<port> is set explicitly.
"""
import argparse
import hashlib
import hmac
import json
import math
import signal
import socket
import struct
import sys
import time

EV_NAMES = {1: 'BRV_BREAK', 2: 'BRV_HIT', 3: 'HP_HIT', 4: 'KO', 5: 'EX_MODE_START', 6: 'EX_MODE_END', 7: 'EXB_START', 8: 'EXB_END', 9: 'SUMMON', 10: 'ASSIST_CALL',
            11: 'TAG_IN', 12: 'TAG_OUT', 13: 'WALL_RUSH', 14: 'CHASE', 15: 'EX_CORE_PICKUP', 16: 'STAGE_TRAP', 17: 'PLAYER_LEFT', 18: 'PAUSE', 19: 'LOW_HP',
            20: 'LOCK_ON', 21: 'MATCH_START', 22: 'MATCH_END', 23: 'HP_MOVE', 24: 'SE', 25: 'VOICE', 26: 'BGM', 27: 'BRV_MOVE', 28: 'CHASE_END', 29: 'BANTER', 30: 'BANTER_TEXT'}
MODES = {0: 'unknown', 1: '1v1', 2: 'group battle', 3: 'tag 2v2', 4: 'tag 3v3', 5: 'ffa', 6: 'pve tag', 7: 'assist', 8: 'party 5v5', 9: 'other'}
FLAGS = ['ko', 'down', 'broken', 'ex_mode', 'ex_burst', 'summon', 'assist', 'tagged_out', 'spectating', 'airborne', 'frozen', 'invuln', 'local', 'cpu', 'form', 'hp_attack']


class Bad(Exception):
    pass


class R:
    def __init__(self, b):
        self.b, self.i = b, 0

    def need(self, n):
        if self.i + n > len(self.b):
            raise Bad('truncated (need %d at %d of %d)' % (n, self.i, len(self.b)))

    def u8(self):
        self.need(1); v = self.b[self.i]; self.i += 1; return v

    def u16(self):
        self.need(2); v = struct.unpack_from('<H', self.b, self.i)[0]; self.i += 2; return v

    def i16(self):
        self.need(2); v = struct.unpack_from('<h', self.b, self.i)[0]; self.i += 2; return v

    def u32(self):
        self.need(4); v = struct.unpack_from('<I', self.b, self.i)[0]; self.i += 4; return v

    def u64(self):
        self.need(8); v = struct.unpack_from('<Q', self.b, self.i)[0]; self.i += 8; return v

    def var(self):
        v = s = 0
        while True:
            c = self.u8(); v |= (c & 0x7F) << s; s += 7
            if not c & 0x80:
                return v
            if s > 63:
                raise Bad('varint too long')

    def zz(self):
        v = self.var(); return (v >> 1) ^ -(v & 1)

    def raw(self, n):
        self.need(n); v = self.b[self.i:self.i + n]; self.i += n; return v

    def str(self):
        n = self.u8(); return self.raw(n).decode('utf-8', 'replace')

    def done(self):
        return self.i == len(self.b)


def parse_header(p):
    r = R(p); h = {}
    if r.u8() != 1: raise Bad('header_version')
    h['mode'] = r.u8(); h['nf'] = r.u8(); h['teams'] = r.u8(); h['stage'] = r.u16(); h['rules'] = list(r.raw(8))
    h['room_hash'] = r.u64(); h['roster_hash'] = r.u64(); h['ordinal'] = r.u32(); h['start'] = r.u32()
    if not 1 <= h['nf'] <= 16: raise Bad('fighter_count %d' % h['nf'])
    if not 2 <= h['teams'] <= 8: raise Bad('team_count %d' % h['teams'])
    h['players'] = []
    for _ in range(r.u8()):
        pl = {'pid': r.u8(), 'rank': r.u8(), 'mh': r.raw(8).hex(), 'flags': r.u8(), 'team': r.u8(), 'name': r.str()}
        h['players'].append(pl)
    h['fighters'] = []
    for _ in range(h['nf']):
        f = {'fid': r.u8(), 'team': r.u8(), 'owner': r.u8(), 'char': r.u8(), 'costume': r.u8(), 'role': r.u8(), 'hp_max': r.u16(), 'brv_base': r.u16(), 'party_pos': r.u8(), 'name': r.str()}
        if f['team'] >= h['teams'] and f['team'] != 0xFF: raise Bad('fighter %d team %d >= team_count' % (f['fid'], f['team']))
        if f['char'] > 63: raise Bad('char id %d' % f['char'])
        h['fighters'].append(f)
    h['rev'] = r.u8()   # header_rev, the last byte
    if not r.done(): raise Bad('header: %d trailing byte(s)' % (len(p) - r.i))
    return h


def dec_full(r, prev_unused=None):
    mask = r.var(); t = {'mask': mask, 'f': {}}
    if mask >= 1 << 16: raise Bad('mask %x' % mask)
    for i in range(16):
        if mask >> i & 1:
            f = {'x': r.i16(), 'y': r.i16(), 'z': r.i16(), 'yaw': r.u8(), 'script': r.u16(), 'motion': r.u16(), 'mtime': r.u16(), 'hp': r.var(), 'brv': r.zz(), 'ex': r.u8(), 'assist': r.u8(), 'flags': r.u16(), 'target': r.u8()}
            if f['ex'] > 200: raise Bad('ex gauge %d' % f['ex'])
            if f['assist'] > 200 and f['assist'] != 255: raise Bad('assist gauge %d' % f['assist'])
            t['f'][i] = f
    return t


def dec_delta(r, prev):
    changed = r.var(); t = {'mask': prev['mask'], 'f': {i: dict(f) for i, f in prev['f'].items()}}
    if changed & ~prev['mask']: raise Bad('delta changes a fighter not in the mask')
    for i in range(16):
        if not changed >> i & 1:
            continue
        f = t['f'][i]; fm = r.u8()
        sm = False
        if fm & 1: f['x'] += r.zz(); f['y'] += r.zz(); f['z'] += r.zz()
        if fm & 2: f['yaw'] = (f['yaw'] + r.zz()) & 255
        if fm & 4: f['script'] = r.u16(); f['motion'] = r.u16(); sm = True
        if fm & 8: f['mtime'] = r.u16()
        elif not sm: f['mtime'] = (f['mtime'] + 8) & 0xFFFF
        else: raise Bad('script change without motion time')
        if fm & 16: f['hp'] += r.zz()
        if fm & 32: f['brv'] += r.zz()
        if fm & 64: f['ex'] = r.u8(); f['assist'] = r.u8()
        if fm & 128: f['flags'] = r.u16(); f['target'] = r.u8()
        if f['hp'] < 0: raise Bad('hp below 0')
    return t


def dec_ticks(p, d=1):
    r = R(p); first = r.u32(); k = r.u8(); fl = r.u8(); evbase = r.u16(); ne = r.u8()
    if not 1 <= k <= 4: raise Bad('tick_count %d' % k)
    if not fl & 1: raise Bad('first record is not full')
    ticks = [dec_full(r)]
    for _ in range(1, k):
        ticks.append(dec_delta(r, ticks[-1]))
    evs = []
    for n in range(ne):
        seq = r.u16(); tick = r.var(); ty = r.u8(); a = r.u8(); b = r.u8(); v = r.zz(); xn = r.u8(); extra = r.raw(xn)
        if ty not in EV_NAMES: raise Bad('event type %d' % ty)
        evs.append({'seq': seq, 'tick': tick, 'type': ty, 'a': a, 'b': b, 'v': v})
    if ne and evs[0]['seq'] != evbase: raise Bad('event_base_seq %d != first event seq %d' % (evbase, evs[0]['seq']))
    for x, y in zip(evs, evs[1:]):
        if (y['seq'] - x['seq']) & 0xFFFF != 1: raise Bad('event seq not consecutive')
    if not r.done(): raise Bad('ticks: %d trailing byte(s)' % (len(p) - r.i))
    return first, fl, ticks, evs, d


def parse_result(p):
    r = R(p)
    if r.u8() != 1: raise Bad('result_version')
    res = {'end_kind': r.u8(), 'winner': r.u8(), 'end_tick': r.u32(), 'fighters': [], 'players': []}
    for _ in range(r.u8()):
        res['fighters'].append({'fid': r.u8(), 'hp': r.u16(), 'brv': r.i16(), 'kos': r.u16(), 'hp_dealt': r.u32(), 'brv_dealt': r.u32(), 'combo': r.u16(), 'res': r.u16()})
    for _ in range(r.u8()):
        res['players'].append({'pid': r.u8(), 'place': r.u8(), 'score': r.u32()})
    if not r.done():   # optional trailer (SPECTATOR_PROTOCOL.md 6): u8 ext_count; each u8 type, u16 len, bytes
        for _ in range(r.u8()):
            t, ln = r.u8(), r.u16(); e = R(bytes(p[r.i:r.i + ln])); r.i += ln
            if r.i > len(p): raise Bad('result: ext past the end')
            if t == 1:
                res['started'] = [e.u8() for _ in range(ln)]
            elif t == 2:
                res['planned'] = [(e.u8(), e.u8()) for _ in range(e.u8())]
        if not r.done(): raise Bad('result: trailing bytes')
    return res


class Pub:
    def __init__(self, pid):
        self.id = pid; self.token = None; self.addr = None; self.last = 0.0; self.bytes = 0; self.dgrams = 0; self.seq_last = None; self.lost = 0
        self.name = ''; self.version = ''; self.last_ack = 0.0; self.t0 = time.time(); self.tick_bytes = 0


class Match:
    def __init__(self, mid):
        self.id = mid; self.header = None; self.rev = 0; self.events = {}; self.ev_order = []; self.last_tick = 0; self.result = None; self.pubs = {}; self.ticks = 0; self.t0 = time.time()
        self.acked = 0; self.state = None; self.first_tick = None; self.tick_errors = 0


def start_http(port, registry, say):
    import http.server, secrets, threading
    codes = {}   # recovery code -> id
    class H(http.server.BaseHTTPRequestHandler):
        def log_message(self, *x): pass
        def reply(self, code, obj):
            b = json.dumps(obj).encode(); self.send_response(code); self.send_header('Content-Type', 'application/json'); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
        def body(self):
            n = int(self.headers.get('Content-Length') or 0); return json.loads(self.rfile.read(n) or b'{}') if n else {}
        def do_POST(self):
            path = self.path.split('?')[0]
            if path == '/watch/api/register':
                pid = secrets.randbits(63) | 1; tok = secrets.token_bytes(16); code = '-'.join(secrets.token_hex(2).upper() for _ in range(5)); registry[pid] = tok; codes[code] = pid
                say('REGISTER (HTTPS stub): new publisher issued')
                return self.reply(200, {'proto': 2, 'publisher_id': '%016x' % pid, 'token': tok.hex(), 'recovery_code': code, 'udp_port': 0})
            if path == '/watch/api/recover':
                code = str(self.body().get('recovery_code', '')); pid = codes.pop(code, None)
                if pid is None: return self.reply(403, {'error': 'wrong code'})
                tok = secrets.token_bytes(16); ncode = '-'.join(secrets.token_hex(2).upper() for _ in range(5)); registry[pid] = tok; codes[ncode] = pid
                say('RECOVER (HTTPS stub): token and code replaced')
                return self.reply(200, {'proto': 2, 'publisher_id': '%016x' % pid, 'token': tok.hex(), 'recovery_code': ncode, 'udp_port': 0})
            if path == '/watch/api/weblogin':
                pid = int(self.headers.get('X-Spectate-Publisher', '0') or '0', 16)
                if registry.get(pid) != bytes.fromhex(self.headers.get('X-Spectate-Token', '00')): return self.reply(403, {'error': 'bad token'})
                c = secrets.token_hex(5).upper(); return self.reply(200, {'code': c[:5] + '-' + c[5:], 'expires_in': 600, 'link': 'http://127.0.0.1:%d/watch/#/me?code=%s-%s' % (port, c[:5], c[5:])})
            self.reply(404, {})
        def do_DELETE(self):
            pid = int(self.headers.get('X-Spectate-Publisher', '0') or '0', 16)
            if registry.get(pid) != bytes.fromhex(self.headers.get('X-Spectate-Token', '00')): return self.reply(403, {'error': 'bad token'})
            say('DELETE my matches (HTTPS stub)'); self.reply(200, {'deleted': 0, 'anonymised': 0})
    srv = http.server.ThreadingHTTPServer(('127.0.0.1', port), H); threading.Thread(target=srv.serve_forever, daemon=True).start()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port', type=int, default=27610)
    ap.add_argument('--bind', default='127.0.0.1')
    ap.add_argument('--quiet', action='store_true', help='print only problems, headers, results and the summary')
    ap.add_argument('--ticks', type=int, default=0, help='print every Nth tick of the first fighters')
    ap.add_argument('--jsonl', help='write decoded headers / events / results / ticks as JSON lines')
    ap.add_argument('--idle-exit', type=float, default=0, help='exit this many seconds after the last datagram (once one arrived)')
    ap.add_argument('--exit-after-result', type=float, default=0, help='exit this many seconds after the first RESULT arrived')
    ap.add_argument('--decimate', type=int, default=1, help='tell publishers to send every Nth tick (v1.1 addendum: 1 / 2 / 3 / 15)')
    ap.add_argument('--http-port', type=int, default=0, help='also serve the registration API (POST /watch/api/register, /recover, DELETE /my/matches, POST /weblogin) on this port; REQUIRED for a game to get an identity')
    ap.add_argument('--no-ack', action='store_true', help='never answer (tests the client without a server)')
    a = ap.parse_args()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); sock.bind((a.bind, a.port)); sock.settimeout(0.25)
    out = open(a.jsonl, 'w') if a.jsonl else None
    pubs, matches = {}, {}
    registry = {}   # publisher id -> token (filled by the HTTP stub below)
    if a.http_port: start_http(a.http_port, registry, lambda *x: print(time.strftime('%H:%M:%S'), *x, flush=True))
    bad = [0]; stop = [False]; first_result = [0.0]; last_rx = [0.0]
    signal.signal(signal.SIGINT, lambda *x: stop.__setitem__(0, True)); signal.signal(signal.SIGTERM, lambda *x: stop.__setitem__(0, True))
    def say(*s):
        print(time.strftime('%H:%M:%S'), *s, flush=True)
    def problem(what, pub=None):
        bad[0] += 1; say('[BAD]', ('pub %016x:' % pub.id) if pub else '', what)
    def js(o):
        if out: out.write(json.dumps(o) + '\n'); out.flush()
    def send(pub, ty, mid, payload):
        d = b'DSPC' + struct.pack('<BBHQQIH', 2, ty, 0, pub.id, mid, 0, len(payload)) + payload
        d += hmac.new(pub.token, d, hashlib.sha256).digest()[:8]
        if not a.no_ack: sock.sendto(d, pub.addr)
    def elect(m):
        now = time.time(); live = [p for p in m.pubs.values() if now - p['last'] < 3.0]
        return min(live, key=lambda p: (p['rank'], p['pub'])) if live else None
    def ack(pub, m, force=False):
        now = time.time()
        if not force and now - pub.last_ack < 0.5: return
        pub.last_ack = now; pub.first_ack = getattr(pub, 'first_ack', now); act = elect(m); active = 1 if act and act['pub'] == pub.id else 0
        if getattr(pub, 'told_active', None) != active: pub.told_at = now
        pub.told_active = active
        # acked_event_seq = highest seq of the contiguous run we hold from this publisher's list: events are keyed by (tick,type,a,b); we ack the newest seq seen from it
        s = m.pubs.get(pub.id, {}).get('last_seq', 0)
        send(pub, 0x82, m.id, struct.pack('<BBBBIHHB', 1 if m.header else 0, active, 0, 1 if m.result else 0, m.last_tick, s, 4, a.decimate) + struct.pack('<IBBI', 0, 1 if a.decimate > 1 else 0, 100, pub.seq_last or 0))
    say('spectate_sink listening on %s:%d' % (a.bind, a.port))
    stats_t = time.time()
    while not stop[0]:
        now = time.time()
        if a.idle_exit and last_rx[0] and now - last_rx[0] > a.idle_exit: break
        if a.exit_after_result and first_result[0] and now - first_result[0] > a.exit_after_result: break
        if now - stats_t >= 5 and not a.quiet:
            stats_t = now
            for p in pubs.values():
                if now - p.last < 10:
                    say('[BW] pub %016x %-10s rtt %3sms %5.2f KB/s (%d datagrams, ticks %.2f KB/s)' % (p.id, p.name, getattr(p, 'rtt', '?'), p.bytes / max(1e-3, now - p.t0) / 1000, p.dgrams, p.tick_bytes / max(1e-3, now - p.t0) / 1000))
        try:
            d, addr = sock.recvfrom(2048)
        except socket.timeout:
            continue
        last_rx[0] = time.time()
        try:
            if len(d) < 38 or d[:4] != b'DSPC': raise Bad('not a datagram (len %d)' % len(d))
            ver, ty, fl, pid, mid, seq, ln = struct.unpack_from('<BBHQQIH', d, 4)
            if ver != 2: raise Bad('version %d (v2 only)' % ver)
            if 30 + ln + 8 != len(d): raise Bad('length field %d vs datagram %d' % (ln, len(d)))
            if len(d) > 1200 + 38: raise Bad('datagram larger than the spec limit (%d)' % len(d))
            pl = d[30:30 + ln]; pub = pubs.get(pid)
            if ty in (0x01, 0x02, 0x03, 0x04, 0x05, 0x06) and pid not in registry:   # v2: no TOFU; the untagged answer is ERROR 6 "register first"
                say('unknown publisher %016x: ERROR 6 (register first)' % pid)
                e = b'DSPC' + struct.pack('<BBHQQIH', 2, 0x83, 0, pid, 0, 0, 9) + bytes([6]) + b'\x08register' + b'\0' * 8
                if not a.no_ack: sock.sendto(e, addr)
                continue
            if ty == 0x01:
                if pub is None:
                    pub = pubs[pid] = Pub(pid); pub.token = registry[pid]
                if hmac.new(pub.token, d[:-8], hashlib.sha256).digest()[:8] != d[-8:]: raise Bad('bad tag on HELLO')
                r = R(pl); pmin = r.u8(); pmax = r.u8(); platform = r.u8(); fl2 = r.u8(); ver_s = r.str(); name = r.str(); mh = r.raw(8)
                if (pmin, pmax) != (2, 2): raise Bad('HELLO proto %d..%d' % (pmin, pmax))
                if len(d) < 64: raise Bad('HELLO shorter than 64 bytes (%d)' % len(d))
                pub.addr = addr; pub.name = name; pub.version = ver_s; pub.seq_last = None
                say('HELLO pub %016x name=%r version=%s platform=%d discord=%d from %s:%d' % (pid, name, ver_s, platform, fl2 & 1, addr[0], addr[1]))
                send(pub, 0x81, 0, struct.pack('<BBHBI', 2, 0, 4, 1, int(time.time())) + b'\x00')
            else:
                if pub is None: raise Bad('datagram from an unknown publisher (no HELLO)')
                if hmac.new(pub.token, d[:-8], hashlib.sha256).digest()[:8] != d[-8:]: raise Bad('bad tag')
                pub.addr = addr
            if pub is None: continue
            pub.last = time.time(); pub.bytes += len(d); pub.dgrams += 1
            if pub.seq_last is not None and ((seq - pub.seq_last) & 0xFFFFFFFF) > 1 and ((seq - pub.seq_last) & 0xFFFFFFFF) < 1000: pub.lost += ((seq - pub.seq_last) & 0xFFFFFFFF) - 1
            pub.seq_last = seq
            if ty == 0x01:
                continue
            m = matches.get(mid)
            if ty in (0x02, 0x03, 0x04, 0x05) and mid == 0: raise Bad('match_id 0')
            if m is None and ty in (0x02, 0x03, 0x04, 0x05):
                m = matches[mid] = Match(mid); say('new match %016x' % mid)
            if ty == 0x02:
                h = parse_header(pl)
                if m.header is None or h['rev'] > m.rev:
                    m.header = h; m.rev = h['rev']
                    rank = min([p['rank'] for p in h['players'] if p['flags'] & 1] or [0])
                    say('HEADER match %016x rev %d: mode=%s stage=%d fighters=%d teams=%d ordinal=%d players=%s' % (mid, h['rev'], MODES.get(h['mode'], h['mode']), h['stage'], h['nf'], h['teams'], h['ordinal'], [p['name'] for p in h['players']]))
                    for f in h['fighters']:
                        say('   fid %d team %d owner %s char %d costume %d role %d hp_max %d brv_base %d %s' % (f['fid'], f['team'], 'CPU' if f['owner'] == 255 else f['owner'], f['char'], f['costume'], f['role'], f['hp_max'], f['brv_base'], f['name']))
                    js({'t': 'header', 'match': '%016x' % mid, **{k: v for k, v in h.items()}})
                me = [p for p in h['players'] if p['flags'] & 1]   # the sender's OWN entry in ITS header gives its rank
                m.pubs.setdefault(pid, {'pub': pid, 'rank': me[0]['rank'] if me else 0, 'last': time.time()})['last'] = time.time()
                ack(pub, m, True)
            elif ty == 0x03:
                if m.header is None: raise Bad('TICKS before MATCH_HEADER of match %016x' % mid)
                dec = ((fl >> 4) & 15) + 1
                first, fl2, ticks, evs, dec = dec_ticks(pl, dec)
                if not a.no_ack and dec != a.decimate and not (dec == 1 and time.time() - pub.t0 < 600 and a.decimate > 1 and time.time() - getattr(pub, 'first_ack', time.time()) < 2.5): problem('publisher sends decimate %d, was told %d' % (dec, a.decimate), pub)
                if dec > 1 and (first % dec): problem('decimated datagram starts on tick %d, not a multiple of %d' % (first, dec), pub)
                pi = m.pubs.get(pid) or {'pub': pid, 'rank': 0, 'last': 0, 'ghost': True}; pi['last'] = time.time(); m.pubs.setdefault(pid, pi)
                if m.first_tick is None: m.first_tick = first
                if getattr(pub, 'told_active', 1) == 0 and time.time() - getattr(pub, 'told_at', 0) > 1.5 and not a.no_ack: problem('TICKS from a publisher that was told it is standby (rank %d)' % pi['rank'], pub)
                for k, t in enumerate(ticks):
                    for i, f in t['f'].items():
                        if i >= m.header['nf']: raise Bad('fighter %d beyond fighter_count' % i)
                        if not math.isfinite(f['x']) or abs(f['x']) > 32767: raise Bad('position out of range')
                m.last_tick = max(m.last_tick, first + (len(ticks) - 1) * dec); m.ticks += len(ticks); pub.tick_bytes += len(d)
                for e in evs:
                    key = (e['tick'], e['type'], e['a'], e['b'])
                    pi['last_seq'] = e['seq']
                    if key in m.events: continue
                    m.events[key] = e; m.ev_order.append(e)
                    nm = EV_NAMES[e['type']]
                    def fn(x): return '-' if x == 255 else str(x)
                    if not a.quiet or e['type'] in (1, 4, 7, 8, 9, 10, 21, 22):
                        say('EVENT tick %6d (%6.2fs) %-14s a=%s b=%s v=%d' % (e['tick'], e['tick'] / 30.0, nm, fn(e['a']), fn(e['b']), e['v']))
                    js({'t': 'event', 'match': '%016x' % mid, **e})
                if a.ticks and (first // 30) % max(1, a.ticks) == 0 and ticks:
                    t = ticks[0]; s = []
                    for i, f in sorted(t['f'].items()):
                        s.append('f%d (%.1f,%.1f,%.1f) yaw%3d scr %5d mo %5d mt %6.2f hp %5d brv %5d ex %3d as %3d fl %s tg %s' % (i, f['x'] / 32, f['y'] / 32, f['z'] / 32, f['yaw'], f['script'], f['motion'], f['mtime'] / 4, f['hp'], f['brv'], f['ex'], f['assist'], ','.join(n for b, n in enumerate(FLAGS) if f['flags'] >> b & 1) or '-', '-' if f['target'] == 255 else f['target']))
                    say('TICK %d: ' % first + ' | '.join(s))
                js({'t': 'ticks', 'match': '%016x' % mid, 'first': first, 'n': len(ticks), 'f0': {str(i): f for i, f in ticks[0]['f'].items()}}) if out and first % 30 == 0 else None
                ack(pub, m)
            elif ty == 0x04:
                r = R(pl); tk = r.u32(); st = r.u8(); act = r.u8(); rtt = r.u16(); pub.rtt = rtt
                pi = m.pubs.get(pid)
                if pi: pi['last'] = time.time()
                if m.header is not None: ack(pub, m)
            elif ty == 0x05:
                res = parse_result(pl)
                if m.result is None:
                    m.result = res; first_result[0] = time.time()
                    say('RESULT match %016x: end_kind=%d winner_team=%s end_tick=%d (%.1fs)' % (mid, res['end_kind'], 'none' if res['winner'] == 255 else res['winner'], res['end_tick'], res['end_tick'] / 30))
                    for f in res['fighters']: say('   fid %d hp_left %d brv_left %d kos %d hp_dealt %d brv_dealt %d' % (f['fid'], f['hp'], f['brv'], f['kos'], f['hp_dealt'], f['brv_dealt']))
                    for p in res['players']: say('   player %d placement %d' % (p['pid'], p['place']))
                    js({'t': 'result', 'match': '%016x' % mid, **res})
                elif (res['winner'], res['end_kind']) != (m.result['winner'], m.result['end_kind']):
                    problem('publishers disagree about the result: %s vs %s' % ((res['winner'], res['end_kind']), (m.result['winner'], m.result['end_kind'])), pub)
                ack(pub, m, True)
            elif ty == 0x06:
                say('BYE pub %016x reason %d' % (pid, pl[0] if pl else -1))
            else:
                raise Bad('unknown message type 0x%02x' % ty)
        except Bad as e:
            problem('%s (type 0x%02x, %d bytes)' % (e, d[5] if len(d) > 5 else -1, len(d)), pubs.get(struct.unpack_from('<Q', d, 8)[0]) if len(d) >= 16 else None)
        except (struct.error, IndexError, KeyError) as e:
            problem('malformed: %r' % (e,))
    say('--- summary ---')
    for p in pubs.values():
        dur = max(1e-3, p.last - p.t0)
        say('publisher %016x %-12s %d datagrams, %.1f KB, avg %.2f KB/s, lost %d' % (p.id, p.name, p.dgrams, p.bytes / 1000, p.bytes / dur / 1000, p.lost))
    for m in matches.values():
        by = {}
        for e in m.ev_order: by[EV_NAMES[e['type']]] = by.get(EV_NAMES[e['type']], 0) + 1
        say('match %016x: header %s, %d ticks (last %d), events %s, result %s' % (m.id, 'yes' if m.header else 'NO', m.ticks, m.last_tick, by, 'yes' if m.result else 'no'))
    say('%d problem(s)' % bad[0])
    sys.exit(1 if bad[0] else 0)


if __name__ == '__main__':
    main()
