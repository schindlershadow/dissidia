#!/usr/bin/env python3
"""rb_jitter.py: how smoothly a rollback copy shows the other player's fighter (PSPRECOMP_ROLLBACK_POSLOG=1 logs of both copies).

  rb_jitter.py OUT/run_A.log OUT/run_B.log [--fighter auto|0|1]

The owner (the copy whose player moves the fighter) has its true path; the viewer shows guessed frames and corrections. Per copy:
frames, mean / max step, reversals (a step against the previous one, both longer than 20 % of the mean step: the fighter goes back and
forth) and jumps (a step longer than 2.5 x the mean); for the viewer also the distance to the true position of the same frame.
"""
import argparse
import math
import re

PAT = re.compile(r'^\[POSLOG\] (\d+) ([\d.]+) (\d+) (\S+) (\S+) (\S+) (\S+)$')


def load(path):
    rows = {}
    for ln in open(path, errors='replace'):
        m = PAT.match(ln.strip())
        if m:
            f = int(m.group(1))
            rows[f] = (float(m.group(2)), int(m.group(3)), [float(m.group(i)) for i in range(4, 8)])
    return rows


def path(rows, k):
    return {f: (v[2][2 * k], v[2][2 * k + 1]) for f, v in rows.items()}


def moved(p):
    fs = sorted(p)
    return sum(math.dist(p[a], p[b]) for a, b in zip(fs, fs[1:]) if b == a + 1)


def stats(p, rb=None):
    fs = sorted(p)
    steps = [(b, (p[b][0] - p[a][0], p[b][1] - p[a][1])) for a, b in zip(fs, fs[1:]) if b == a + 1]
    lens = [math.hypot(*d) for _, d in steps]
    moving = [x for x in lens if x > 1e-4]
    mean = sum(moving) / len(moving) if moving else 0.0
    rev = jumps = 0
    rev_rb = jump_rb = 0
    for (f0, d0), (f1, d1) in zip(steps, steps[1:]):
        l0, l1 = math.hypot(*d0), math.hypot(*d1)
        if mean and l1 > 2.5 * mean:
            jumps += 1
            if rb and rb.get(f1, 0) > rb.get(f1 - 1, 0):
                jump_rb += 1
        if mean and l0 > 0.2 * mean and l1 > 0.2 * mean and d0[0] * d1[0] + d0[1] * d1[1] < -0.5 * l0 * l1:
            rev += 1
            if rb and rb.get(f1, 0) > rb.get(f1 - 1, 0):
                rev_rb += 1
    return len(fs), mean, max(lens) if lens else 0.0, rev, jumps, rev_rb, jump_rb


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('--fighter', default='auto')
    a = ap.parse_args()
    A, B = load(a.a), load(a.b)
    if not A or not B:
        raise SystemExit('no [POSLOG] lines (PSPRECOMP_ROLLBACK_POSLOG=1)')
    for k in (0, 1):
        pa, pb = path(A, k), path(B, k)
        common = sorted(set(pa) & set(pb))
        # which copy owns fighter k: the one whose path the other copy's differs from least is unknown; take the copy with fewer reversals as the owner
        sa, sb = stats(pa, {f: v[1] for f, v in A.items()}), stats(pb, {f: v[1] for f, v in B.items()})
        owner, viewer, ps, pv, rows_v, so, sv = ('B', 'A', pb, pa, A, sb, sa) if sb[3] + sb[4] <= sa[3] + sa[4] else ('A', 'B', pa, pb, B, sa, sb)
        errs = [math.dist(ps[f], pv[f]) for f in common]
        print('fighter%d: moved %.1f (A) / %.1f (B) over %d common frames' % (k, moved(pa), moved(pb), len(common)))
        for name, s in ((owner + ' (owner?)', so), (viewer + ' (viewer?)', sv)):
            print('  %-12s frames %d, mean step %.4f, max step %.4f, reversals %d (%d at a rollback), jumps %d (%d at a rollback)' % (name, s[0], s[1], s[2], s[3], s[5], s[4], s[6]))
        if errs:
            errs_s = sorted(errs)
            print('  viewer vs owner position: mean %.4f, p95 %.4f, max %.4f (mean step %.4f)' % (sum(errs) / len(errs), errs_s[int(0.95 * (len(errs_s) - 1))], errs_s[-1], so[1]))


if __name__ == '__main__':
    main()
