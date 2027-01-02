#!/usr/bin/env python3
"""NT's other colours of an outfit (ntmod/colours.py): which picture stands for which, the parts that moved, the list, and nt_mod.py's step for it."""
import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import types

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nt_mod as N  # noqa: E402
from ntmod import colours as C  # noqa: E402

assert C.name_of({'package': 'character/p_six100_2p1c/p_six100_2p1c.gmpk'}) == ('six100_2p', 1)
assert C.name_of({'package': 'character/p_one100_2p1c/p_one100_2p1c.gmpk', 'colours': '3p2c'}) == ('one100_2p', 2)
assert [C.turned(1, s) for s in (1, 2)] == [2, 3] and [C.turned(2, s) for s in (1, 2)] == [3, 1]


def part(name, x, picture, uv=0.):
    """a square of two triangles at x, its UVs moved by uv"""
    c = np.array([[0, 0], [1, 0], [1, 1], [0, 1]], float)
    co, tri = np.c_[np.c_[c[:, 0] + x, c[:, 1]], c[:, 1]], np.array([[0, 1, 2], [0, 2, 3]])
    return types.SimpleNamespace(co=co, tri=tri, uv=c[tri] * .4 + uv, attrs={'part': [name]}, maps={3: picture + 10}, images=[picture])


# the same parts: the pictures' new numbers, colour and normal map, the UVs as they are in the other colour
A, B = [part('a', 0, 0), part('b', 3, 1)], [part('a', 0, 5), part('b', 3, 4, .5)]
m = C.match(A, B)
assert {t: [x[1] for x in v] for t, v in m.items()} == {0: [5], 10: [15], 1: [4], 11: [14]}, m
assert np.allclose(m[1][0][2] - m[1][0][0], .5) and np.allclose(m[0][0][2], m[0][0][0])
# in other pieces: by place. A part the other colour does not have stays out
m = C.match(A + [part('c', 9, 2)], [part('z', 3, 4), part('y', 0, 5)])
assert {t: {x[1] for x in v} for t, v in m.items() if t < 10} == {0: {5}, 1: {4}}, m

# moved triangles are drawn at the first colour's place
src = np.zeros((40, 40, 4), np.uint8)
src[:20, 20:] = 200                                       # (v goes up: the upper right quarter)
pic = np.zeros((40, 40, 4), np.uint8)
at = np.array([[[.5, .5], [1, .5], [1, 1]], [[.5, .5], [1, 1], [.5, 1]]])
C._copy(pic, at - .5, src, at)
assert (pic[21:39, 1:19] == 200).all() and not pic[:18].any() and not pic[:, 22:].any()

# the shades: as many per colour, and different where the colours are
a = np.zeros((256, 256, 4), np.uint8)
a[:128, :, 0] = 200
a[128:, :, 2] = 90
b = a[..., [2, 1, 0, 3]]
s = C.shades([a, b], 2)
assert len(s) == 2 and len(s[0]) == len(s[1]) == 2 and all(x != y for x, y in zip(*s)), s
assert C.shades([a, a]) == [['808080']] * 2

# a colour of our own where NT has none (`dyes`), NT's pictures kept outside the box and hues kept where it gets too bright
from ntmod import prep  # noqa: E402
d = prep.dye(np.full((10, 10, 4), 100, np.uint8), (4, 2, .5), (.5, 0, 1, 1))
assert (d[:, :5] == 100).all() and d[0, 5].tolist() == [255, 128, 32, 100], d[0, 5]
suit = {'package': 'character/p_x100_1p1c/p_x100_1p1c.gmpk', 'dyes': {2: {0: ((2, 1, 1), (0, 0, 1, 1))}}}
none = types.SimpleNamespace(by_path={})
was, C.load = C.load, lambda nt, path: None
assert C.recoloured(none, suit, 2)['dye'] == suit['dyes'][2] and C.recoloured(none, suit, 3) is None
C.load = was

quiet = lambda: contextlib.redirect_stdout(io.StringIO())


def put(path, text=''):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(text)


with tempfile.TemporaryDirectory() as t:
    mods, old, new = t + '/mods', '1' * 16, '2' * 16
    for name in ('terra-nt', 'cloud-nt', 'tifa-nt'):
        put('%s/%s/mod.json' % (mods, name), json.dumps({'source': 'mine' if name == 'tifa-nt' else N.SOURCE}))
        put('%s/%s/install/textures/%s.png' % (mods, name, old), 'first')
    asked = []

    def run(argv, **k):
        r, out = argv[argv.index('--recipe') + 1], argv[argv.index('--out') + 1]
        asked.append(r)
        if r == 'cloud' and len(asked) < 3:
            return types.SimpleNamespace(returncode=1, stdout='x\nMemoryError\n')
        put('%s/textures/%s.png' % (out, new), 'other')
        put(out + '/' + C.LIST, '11 1 six100_1p1 1 %s %s 0a0b0c\n11 1 six100_1p1 2 %s %s 0a0b0c\n' % (old, old, old, new))
        return types.SimpleNamespace(returncode=0, stdout='')
    import pydeps
    have = subprocess.run, N.find_nt, pydeps.require, N.free_memory
    subprocess.run, N.find_nt, pydeps.require, N.free_memory = run, lambda g=None: 'nt', lambda: None, lambda: 8 << 30
    with quiet() as said:
        assert N.main(['colours', '--work', t, '--if-outdated']) == 0 and not asked      # never chosen: an update adds nothing
        assert N.main(['colours', '--work', t]) == 1
    assert sorted(asked) == ['cloud', 'terra'] and said.getvalue().endswith('error: the colours of Cloud failed: not enough memory\n'), said.getvalue()
    there = lambda n: sorted(os.listdir('%s/%s/install/textures' % (mods, n))) + [os.path.isfile('%s/%s/install/%s' % (mods, n, C.LIST))]
    assert there('terra-nt') == [old + '.png', new + '.png', True] and there('cloud-nt') == [old + '.png', False] == there('tifa-nt')
    with quiet():
        assert N.main(['colours', '--work', t, '--if-outdated']) == 0 and asked[2:] == ['cloud']      # the rest only
        assert N.main(['colours', '--work', t]) == 0 and len(asked) == 3
        assert not os.path.exists(mods + '/.ntsrc')
        assert N.main(['colours', '--work', t, '--off']) == 0
    assert there('terra-nt') == there('cloud-nt') == [old + '.png', False] and not os.path.exists(mods + '/' + N.COLOURS)
    subprocess.run, N.find_nt, pydeps.require, N.free_memory = have
print('nt colours: ok')
