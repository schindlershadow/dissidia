#!/usr/bin/env python3
"""ntmod/tops.py: a cape that hangs from under a mantle, all of it on its own swinging bone, stays under the mantle after join, its hem still swings,
and a clasp above its edge stays with the mantle. Built models: python3 -m ntmod.tops MODEL.gmo... (docs/nt-models.md)."""
import os
import sys
from types import SimpleNamespace as NS

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import motion, tops  # noqa: E402


def sheet(z, high, low, wide, n=12, rows=20):
    x, y = np.meshgrid(np.linspace(-wide, wide, n), np.linspace(high, low, rows))
    co = np.stack([x, y, np.full_like(x, z)], -1).reshape(-1, 3)
    q = np.array([(j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i) for j in range(rows - 1) for i in range(n - 1)])
    return co, np.concatenate([q[:, [0, 1, 2]], q[:, [0, 2, 3]]])


def main():
    (a, ta), (b, tb), (c, tc) = sheet(-0.12, 1.5, 1.2, 0.2), sheet(-0.1, 1.25, 0.1, 0.18), sheet(-0.11, 1.35, 1.3, 0.05, 4, 3)      # mantle, cape, clasp
    co, tri = np.concatenate([a, b, c]), np.concatenate([ta, tb + len(a), tc + len(a) + len(b)])
    cape, clasp = slice(len(a), len(a) + len(b)), slice(len(a) + len(b), None)
    bones = [NS(name='root', parent=-1), NS(name='chest', parent=0), NS(name='l_mant1a', parent=1)]
    at = np.tile(np.eye(4), (3, 1, 1)); at[1:, 1, 3] = 1.3, 1.4
    motion.bind_rest = lambda ch: np.linalg.inv(at)
    ch, names = NS(bones=bones), [b.name for b in bones]
    W = [{'chest': 1.0}] * len(a) + [{'l_mant1a': 0.8, 'chest': 0.2} for _ in range(len(b) + len(c))]
    old = tops.slip(ch, co, tri, tops._matrix(W, names), names)
    assert len(old) == 1 and old[0][2] > tops.LEAST, old
    kept, hold = [dict(w) for w in W], np.ones(len(co), bool)
    tops.join(co, tri, kept, names, hold, lambda s: None)
    assert kept == W, 'held vertices keep theirs'
    tops.join(co, tri, W, names, ~hold, lambda s: None)
    new = tops.slip(ch, co, tri, tops._matrix(W, names), names)
    assert new[0][2] < 0.005, new
    y = co[cape, 1]
    assert all(w.get('l_mant1a', 0) > 0.79 for w, h in zip(W[cape], y) if h < 0.9), 'the rest swings as before'
    assert all(w == {'chest': 1.0} for w in W[clasp]), W[clasp][0]
    assert all(abs(sum(w.values()) - 1) < 1e-6 for w in W)
    print('nt tops: ok')


if __name__ == '__main__':
    main()
