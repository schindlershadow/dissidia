#!/usr/bin/env python3
"""test_nt_sparks.py - ntmod/sparks.py: a new effect picture has 012's size x 8, brightness and colours, and NT's shape."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import sparks   # noqa: E402

rng = np.random.default_rng(1)
old = np.dstack([np.full((64, 128), 1.0), np.full((64, 128), 0.5), np.zeros((64, 128)), rng.random((64, 128)) ** 2])
nt = np.ones((256, 256, 4))
nt[..., 3] = np.linspace(0, 1, 256)[None]                 # brighter to the right
for how in ('tile', 'detail', (1, 1)):
    new = sparks.paint(old, [((0, 0, 128, 64), 'x', 0, how) + (() if isinstance(how, str) else (0,))], lambda *_: nt)
    assert new.shape == (512, 1024, 4) and new.min() >= 0 and new.max() <= 1, how
    if how == 'tile':
        assert abs(sparks.strength(new).mean() - sparks.strength(old).mean()) < 0.01, 'as bright as before'
        assert np.allclose(new[..., :3], old[0, 0, :3], atol=0.01), "012's colour"
        assert new[:, 600:900, 3].mean() > new[:, 100:400, 3].mean() + 0.1, "NT's shape"
half = sparks.paint(old, [((0, 0, 64, 64), 'x', 0, 'tile')], lambda *_: nt)
same = sparks.paint(old, [], None)
assert np.allclose(half[:, 512 + 16:-16], sparks.paint(old, [((0, 0, 64, 64), 'x', 0, 'tile')], lambda *_: nt * 0.5)[:, 512 + 16:-16]), 'the rest of the picture is left alone'
assert abs(same.mean() - old.mean()) < 0.01
print('ok: effect pictures')
