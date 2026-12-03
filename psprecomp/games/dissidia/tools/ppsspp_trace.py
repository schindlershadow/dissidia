#!/usr/bin/env python3
"""ppsspp_trace.py - per-frame battle trace of a running PPSSPP (breakpoint at the game's per-frame exchange FUN_0890D664, state read through the
debugger API) and the comparison with this game's own trace (PSPRECOMP_RETAIL_TRACE=1 with PSPRECOMP_NET_LINK=0: `[RTRACE]` lines).
  ppsspp_trace.py trace OUT.txt [--port-file F]     # runs until killed; arms itself when a battle object with two fighters exists (a stalled
                                                    # CPU in the lobby would drop the room)
  ppsspp_trace.py cmp OURS.log PPSSPP_TRACE.txt     # first differing frame and the raw float words around it
Each line: frame (net +0x48), battle clock bits, both fighters' origin words (+0x80/+0x84/+0x88): what the game's own check value sums."""
import base64, os, re, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ENTRY = 0x0890D664


def trace(out_path, port_file):
    from ppsspp_ws import PP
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
        if user(bo) and user(u(bo + 0x38)) and user(u(bo + 0x3C)) and user(u(0x089D8364)) and u(u(0x089D8364) + 0x10D8 + 0x48) < 5:
            break
        time.sleep(0.3)
    try:
        p.call('cpu.breakpoint.remove', address=ENTRY)
    except Exception:
        pass
    p.call('cpu.breakpoint.add', address=ENTRY, enabled=True, log=False)
    p.send(dict(event='cpu.resume'))
    last = None
    while True:
        try:
            r = p.recv(60)
        except Exception:
            continue
        if r.get('event') != 'cpu.stepping':
            continue
        try:
            bo, ses = u(0x089D6A10), u(0x089D8364)
            if user(bo) and user(ses):
                fr = u(ses + 0x10D8 + 0x48)
                if fr != last:
                    f0, f1 = u(bo + 0x38), u(bo + 0x3C)
                    if user(f0) and user(f1):
                        a = struct.unpack('<3I', rd(f0 + 0x80, 12))
                        b = struct.unpack('<3I', rd(f1 + 0x80, 12))
                        out.write('[RTRACE] f=%u clk=%08X p0=%08X,%08X,%08X p1=%08X,%08X,%08X\n' % ((fr, u(bo + 0x60)) + a + b))
                        out.flush()
                        last = fr
        finally:
            p.send(dict(event='cpu.resume'))


def load(path):
    d = {}
    for l in open(path, errors='replace'):
        m = re.search(r'RTRACE\] f=(\d+) clk=(\w+) p0=(\w+),(\w+),(\w+) p1=(\w+),(\w+),(\w+)', l)
        if m:
            d[int(m.group(1))] = m.groups()[1:]
    return d


def compare(ours, pp):
    a, b = load(ours), load(pp)
    com = sorted(set(a) & set(b))
    print('ours %d frames, ppsspp %d frames, common %d' % (len(a), len(b), len(com)))
    first = next((f for f in com if a[f] != b[f]), None)
    print('first differing frame:', first)
    if first is not None:
        print('(clk, p0 x y z, p1 x y z as raw float words)')
        for f in range(first - 2, first + 4):
            if f in a and f in b:
                print(f, 'ours', a[f], '\n    ppsspp', b[f])
    return 0 if first is None else 1


if __name__ == '__main__':
    if len(sys.argv) >= 3 and sys.argv[1] == 'trace':
        pf = sys.argv[sys.argv.index('--port-file') + 1] if '--port-file' in sys.argv else os.path.expanduser('~/dissidia/proadhoc_out/vs/port.txt')
        trace(sys.argv[2], pf)
    elif len(sys.argv) == 4 and sys.argv[1] == 'cmp':
        sys.exit(compare(sys.argv[2], sys.argv[3]))
    else:
        print(__doc__)
