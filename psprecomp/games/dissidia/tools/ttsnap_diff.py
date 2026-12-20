#!/usr/bin/env python3
"""Diff the guest-RAM snapshots two copies wrote at the first NETSYNC mismatch (PSPRECOMP_TTRB_SNAP=<n>, tagteam_net.cpp).

Usage: ttsnap_diff.py <run dir with run_A.log / run_B.log> [--show 60] [--copies A,C]

Each copy logs `[TTSNAP] wrote <file> (state after frame F, ...)` for the last 4 confirmed frames that were multiples of n.
For every frame both copies have, the 64-byte lines that differ are listed. Lines that differ in every snapshot (per-machine
state: stacks, the local view, sound) are "old"; lines that are equal in an earlier snapshot and differ in a later one are
"new" and are printed word by word: the first of them is where the copies split.
"""
import argparse
import os
import re
import sys

BASE = 0x08800000
LINE = 64


def snaps(log):
    out = {}
    for l in open(log, errors='replace'):
        m = re.match(r'\[TTSNAP\] wrote (\S+) \(state after frame (\d+)', l)
        if m:
            out[int(m.group(2))] = m.group(1)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('run')
    ap.add_argument('--show', type=int, default=60)
    ap.add_argument('--copies', default='A,B', help='the two copies to diff (run_X.log), e.g. A,C')
    a = ap.parse_args()
    ca, cb = a.copies.split(',')
    sa, sb = snaps(os.path.join(a.run, 'run_%s.log' % ca)), snaps(os.path.join(a.run, 'run_%s.log' % cb))
    frames = sorted(set(sa) & set(sb))
    if not frames:
        print('no common snapshot frames (A %s, B %s)' % (sorted(sa), sorted(sb)))
        return 1
    diff = {}
    data = {}
    for f in frames:
        x, y = open(sa[f], 'rb').read(), open(sb[f], 'rb').read()
        data[f] = (x, y)
        n = min(len(x), len(y))
        d = set()
        for o in range(0, n, LINE):
            if x[o:o + LINE] != y[o:o + LINE]:
                d.add(o)
        diff[f] = d
        print('frame %u: %d lines differ' % (f, len(d)))
    always = set.intersection(*diff.values()) if len(frames) > 1 else set()
    seen = set()
    for i, f in enumerate(frames):
        new = sorted(diff[f] - seen) if i else []
        seen |= diff[f]
        if not i:
            continue
        print('\nframe %u: %d lines differ that were equal at frame %u' % (f, len(new), frames[i - 1]))
        x, y = data[f]
        for o in new[:a.show]:
            words = []
            for w in range(0, LINE, 4):
                p, q = x[o + w:o + w + 4], y[o + w:o + w + 4]
                if p != q:
                    words.append('+%02X %s/%s' % (w, p[::-1].hex().upper(), q[::-1].hex().upper()))
            print('  %08X  %s' % (BASE + o, '  '.join(words)))
    print('\nlines differing in every snapshot (per-machine): %d' % len(always))
    return 0


if __name__ == '__main__':
    sys.exit(main())
