#!/usr/bin/env python3
"""ntmod/layers.py: a sleeve 1 cm outside an arm, each bent by its own bone, covers the arm again after settle."""
import os
import sys
from types import SimpleNamespace as NS

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import layers  # noqa: E402


def tube(r, n=24, rows=20):
    a, z = np.meshgrid(np.arange(n) * 2 * np.pi / n, np.linspace(0.5, 1.0, rows))
    co = np.stack([r * np.cos(a), r * np.sin(a), z], -1).reshape(-1, 3)
    q = np.array([(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for j in range(rows - 1) for i in range(n)])
    return co, np.concatenate([q[:, [0, 1, 2]], q[:, [0, 2, 3]]])


def main():
    (a, ta), (b, tb) = tube(0.05), tube(0.06)
    co, tri = np.concatenate([a, b, [[0, 0, 0], [0, 0, 1.75]]]), np.concatenate([ta, tb + len(a)])
    part = np.r_[np.zeros(len(a), int), np.ones(len(b) + 2, int)]
    mesh = NS(co=co, tri=tri, uv=np.zeros((len(tri), 3, 2)), mat=np.zeros(len(tri), int), attrs={'part': part}, images=[None], cutout=[False])
    none = np.zeros(len(co), bool)
    c = layers.cover(mesh, none)
    v = part[c['v']]
    assert (c['out'] == (v == 0)).all() and len(np.unique(c['v'])) > 0.9 * (len(co) - 2), 'arm under sleeve'
    skip = part == 0
    assert not len(layers.cover(mesh, skip)['v']), 'skipped part takes no part'

    move = np.stack([np.eye(4), np.eye(4)]); move[1, 0, 3] = 0.03          # the sleeve's bone slides 3 cm: the arm stands out
    layers.bind_rest, layers.worlds = lambda ch: np.stack([np.eye(4)] * 2), lambda ch, mo, f: move
    ch = NS(bones=[NS(name='arm'), NS(name='sleeve')], motions=[NS(frame_start=0, frame_end=0)])
    W = [{'arm': 1.0} if p == 0 else {'sleeve': 1.0} for p in part]
    r = layers.settle(ch, co, tri, W, c, none, lambda b: False, lambda s: None)
    assert r['before'].max() > 0.015 and r['after'].max() < 0.002, (r['before'].max(), r['after'].max())
    assert all(abs(sum(w.values()) - 1) < 1e-6 for w in W)
    W = [{'arm': 1.0} if p == 0 else {'sleeve': 1.0} for p in part]
    layers.settle(ch, co, tri, W, c, part == 0, lambda b: False, lambda s: None)
    assert all(W[i] == {'arm': 1.0} for i in np.flatnonzero(part == 0)), 'still vertices keep their weights'
    print('ok')


if __name__ == '__main__':
    main()
