#!/usr/bin/env python3
"""Diff the per-frame rollback dumps ([FDUMPV]/[FDUMPS], PSPRECOMP_ROLLBACK_FDUMP) of two copies.
Usage: fdiff.py run_A.log run_B.log [context frames]
For each frame keeps every pass that produced it (o = played, r = re-simulated, s = after a resync, e = lock step, no record),
finds the first frame whose FINAL 66 values differ, and prints the history of both copies around it."""
import re, sys
from collections import defaultdict

RV = re.compile(r'\[FDUMPV\] (\w) frame (\d+):(.*)')
RS = re.compile(r'\[FDUMPS\] (\w) frame (\d+) (.*)')
RB = re.compile(r'\[ROLLBACK\] rolled back to frame (\d+), re-simulated (\d+) frame')

def load(path):
    hist = defaultdict(list)   # frame -> [(seq, kind, vals, state)]
    rbs = []                   # (seq, from, n)
    seq = 0; pend = {}
    with open(path, errors='replace') as f:
        for line in f:
            seq += 1
            m = RV.search(line)
            if m:
                k, fr = m.group(1), int(m.group(2))
                hist[fr].append([seq, k, m.group(3).split(), None]); continue
            m = RS.search(line)
            if m:
                fr = int(m.group(2))
                if hist[fr]: hist[fr][-1][3] = m.group(3)
                continue
            m = RB.search(line)
            if m: rbs.append((seq, int(m.group(1)), int(m.group(2))))
    return hist, rbs

def main():
    a, b = load(sys.argv[1]), load(sys.argv[2])
    ctx = int(sys.argv[3]) if len(sys.argv) > 3 else 12
    ha, hb = a[0], b[0]
    common = sorted(set(ha) & set(hb))
    first = None
    for fr in common:
        if ha[fr][-1][2] != hb[fr][-1][2]: first = fr; break
    print('frames dumped: A %d, B %d, common %d' % (len(ha), len(hb), len(common)))
    if first is None: print('no differing frame'); return
    print('FIRST DIFFERING FINAL STATE: frame %d' % first)
    for fr in range(first - ctx, first + 3):
        if fr not in ha or fr not in hb: continue
        fa, fb = ha[fr][-1], hb[fr][-1]
        diff = [i for i, (x, y) in enumerate(zip(fa[2], fb[2])) if x != y]
        print('frame %d  A passes %s  B passes %s  final differs at %s' % (fr, ''.join(p[1] for p in ha[fr]), ''.join(p[1] for p in hb[fr]), diff[:12]))
        if fa[3] != fb[3]: print('   A state: %s\n   B state: %s' % (fa[3], fb[3]))
        for name, h in (('A', ha[fr]), ('B', hb[fr])):
            for p in h[:-1]:
                d2 = [i for i, (x, y) in enumerate(zip(p[2], h[-1][2])) if x != y]
                if d2: print('   %s earlier pass %s differs from its final at %s' % (name, p[1], d2[:12]))
    for name, (h, rbs) in (('A', a), ('B', b)):
        near = [r for r in rbs if first - 12 <= r[1] <= first + 2]
        print('%s rollbacks from frames near %d: %s' % (name, first, [(r[1], r[2]) for r in near]))

if __name__ == '__main__':
    main()

def pads(path):
    R = re.compile(r'\[PADLOG\] (\w) frame (\d+) (.*)')
    last = {}
    for line in open(path, errors='replace'):
        if line.startswith('[PADLOG]'):
            m = R.match(line)
            if m: last[int(m.group(2))] = (m.group(1), m.group(3))
    return last

if __name__ == '__main__' and len(sys.argv) > 1:
    pa, pb = pads(sys.argv[1]), pads(sys.argv[2])
    bad = [f for f in sorted(set(pa) & set(pb)) if pa[f][1] != pb[f][1]]
    print('PADLOG: %d frames on both, final pads differ at %d frames; first: %s' % (len(set(pa) & set(pb)), len(bad), [(f, pa[f], pb[f]) for f in bad[:5]]))
