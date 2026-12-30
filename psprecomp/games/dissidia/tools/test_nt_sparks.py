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

# the files of a mod: made-up pictures, 012's in the game's own format are read by old_pictures (not here)
import tempfile   # noqa: E402

SHARED, OWN, ELSE = sparks.SMOOTH[0], sparks.SMOOTH[1], sparks.SMOOTH[2]
sparks.old_pictures = lambda data, want: {k: old[:8, :8] * (0.5 if k == OWN else 1) for k in (SHARED, OWN, ELSE) if k.encode() in data}


class Disc:
    FILES = {sparks.SHARED: (SHARED + ' ' + ELSE).encode(), 'obj/p_aaa100.objx': OWN.encode(), 'obj/p_bbb100.objx': b'nothing of his own'}
    read = FILES.__getitem__
    try_read = FILES.get


def files(folder):
    d = os.path.join(folder, 'install', 'textures')
    return {n[:-4]: open(os.path.join(d, n), 'rb').read() for n in os.listdir(d)}


def listed(folder):
    with open(os.path.join(folder, 'install', 'nt_effects.txt')) as f:
        return {l.strip() for l in f if not l.startswith('#')}


with tempfile.TemporaryDirectory() as a, tempfile.TemporaryDirectory() as b:
    portrait = os.path.join(b, 'install', 'textures', ELSE + '.png')
    os.makedirs(os.path.dirname(portrait))
    with open(portrait, 'wb') as f:
        f.write(b'a portrait')
    for _ in range(2):                                    # (again: over an earlier build)
        for folder, code in ((a, 'aaa100'), (b, 'bbb100')):
            assert set(sparks.write(None, Disc(), {'mod': {'code': code}}, folder)) == listed(folder)
        x, y = files(a), files(b)
        assert set(x) == listed(a) == {SHARED, OWN, ELSE}, 'the shared ones and his own'
        assert listed(b) == {SHARED} and x[SHARED] == y[SHARED], 'the shared ones only, the same bytes'
        assert y[ELSE] == b'a portrait', 'what was there stays, and is not in the list'
print('ok: the files of a mod')
