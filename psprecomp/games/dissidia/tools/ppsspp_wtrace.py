#!/usr/bin/env python3
"""ppsspp_wtrace.py - which instructions of the game write the fighters' origin (+0x80..+0x88) in a running PPSSPP: memory write breakpoints (CPU stops, we log
the PC and the net frame, resume). A lead for desync hunting: where does this game's code produce the position that differs from ours? Same arming as
ppsspp_trace.py (waits for a battle object with two fighters).   ppsspp_wtrace.py OUT.txt [--port-file F] [--player 0|1|both]
Each line: [WTRACE] f=<net frame> pc=<pc after the store> now=<the fighter's origin words at that moment> (player 1's, or 0's with --player 0) ra a0 a1 src (the 16 bytes a1 points to: the
vector copy routines at 0x089A3868.. store a1's words into a0)."""
import base64, os, struct, sys, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ppsspp_ws import PP


def main(out_path, port_file, which):
    out = open(out_path, 'w')
    p = PP(int(open(port_file).read()))

    def rd(a, n):
        return base64.b64decode(p.call('memory.read', address=a, size=n, timeout=20)['base64'])

    def u(a):
        return struct.unpack('<I', rd(a, 4))[0]

    def user(a):
        return 0x08000000 <= a < 0x0C000000
    while True:
        bo = u(0x089D6A10)
        if user(bo) and user(u(bo + 0x38)) and user(u(bo + 0x3C)) and user(u(0x089D8364)):
            break
        time.sleep(0.3)
    f0, f1 = u(bo + 0x38), u(bo + 0x3C)
    ses = u(0x089D8364)
    for k, f in ((0, f0), (1, f1)):
        if which in ('both', str(k)):
            p.call('memory.breakpoint.add', address=f + 0x80, size=12, write=True, read=False, enabled=True, log=False)
    out.write('# fighters %08X %08X\n' % (f0, f1)); out.flush()
    p.send(dict(event='cpu.resume'))
    seen = 0
    while True:
        try:
            r = p.recv(60)
        except Exception:
            continue
        if r.get('event') != 'cpu.stepping':
            continue
        try:
            if seen < 3:
                out.write('# event %s\n' % json.dumps(r)); seen += 1
            fr = u(ses + 0x10D8 + 0x48)
            w = struct.unpack('<3I', rd(f1 + 0x80, 12)) if which != '0' else struct.unpack('<3I', rd(f0 + 0x80, 12))
            g = p.call('cpu.getAllRegs', timeout=20)['categories'][0]['uintValues']
            src = struct.unpack('<4I', rd(g[5], 16)) if user(g[5]) else (0, 0, 0, 0)
            out.write('[WTRACE] f=%u pc=%08X now=%08X,%08X,%08X ra=%08X a0=%08X a1=%08X src=%08X,%08X,%08X,%08X\n' % ((fr, r.get('pc', 0)) + w + (g[31], g[4], g[5]) + src))
            out.flush()
        finally:
            p.send(dict(event='cpu.resume'))


if __name__ == '__main__':
    a = sys.argv[1:]
    pf = a[a.index('--port-file') + 1] if '--port-file' in a else os.path.expanduser('~/dissidia/proadhoc_out/vs/port.txt')
    w = a[a.index('--player') + 1] if '--player' in a else 'both'
    main(a[0], pf, w)
