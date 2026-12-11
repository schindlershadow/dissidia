#!/usr/bin/env python3
"""rb_walk.py: make one copy of an mp_fast fight walk with the analogue stick (rollback jitter tests).

  rb_walk.py --log OUT/run_B.log --port 9312 [--secs 40] [--pattern walk|zigzag|tap]

Waits for the rollback battle proper in the copy's log ("the battle proper runs"), then holds the left stick through the debug socket
(A <x> <y> <ms>): walk = 1.2 s right / 0.4 s stop / 1.2 s left / 0.4 s stop; zigzag = the direction turns every 0.3 s; tap = 0.25 s
pushes with 0.25 s pauses. Pair it with PSPRECOMP_ROLLBACK_POSLOG=1 and rb_jitter.py.
"""
import argparse
import re
import socket
import time

PATTERNS = {
    'walk': [((255, 128), 1.2), ((128, 128), 0.4), ((0, 128), 1.2), ((128, 128), 0.4)],
    'zigzag': [((255, 60), 0.3), ((255, 200), 0.3), ((0, 200), 0.3), ((0, 60), 0.3)],
    'tap': [((255, 128), 0.25), ((128, 128), 0.25), ((0, 128), 0.25), ((128, 128), 0.25)],
}


def cmd(port, line):
    with socket.create_connection(('127.0.0.1', port), timeout=5) as s:
        s.sendall(line.encode() + b'\n')
        return s.makefile('rb').readline().decode(errors='replace').strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--log', required=True)
    ap.add_argument('--port', type=int, default=9312)
    ap.add_argument('--secs', type=float, default=40)
    ap.add_argument('--pattern', choices=sorted(PATTERNS), default='walk')
    ap.add_argument('--timeout', type=float, default=600)
    a = ap.parse_args()
    t0 = time.time()
    while time.time() - t0 < a.timeout:
        try:
            if re.search(r'the battle proper runs', open(a.log, errors='replace').read()):
                break
        except OSError:
            pass
        time.sleep(0.5)
    else:
        raise SystemExit('rb_walk: no battle proper in %s' % a.log)
    time.sleep(1.0)
    end = time.time() + a.secs
    steps = 0
    while time.time() < end:
        for (x, y), d in PATTERNS[a.pattern]:
            cmd(a.port, 'A %d %d %d' % (x, y, int(d * 1000) + 40))
            time.sleep(d)
            steps += 1
    print('rb_walk: %d stick steps (%s)' % (steps, a.pattern))


if __name__ == '__main__':
    main()
