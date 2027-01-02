"""ntmod/portraits.py on made-up pictures: python3 test_nt_portraits.py"""
import os

import numpy as np
from PIL import Image

from ntmod import portraits as P

rng = np.random.default_rng(1)


def rows(q):
    return np.nonzero(q[..., 3].max(1) > 200)[0]


# one drawing (560 x 760, a figure with a horn), as NT has it: icon_chr = its middle in colour, load_stl = all of it, 1.25 x, one colour, dots, edges fading
art = np.zeros((760, 560, 4), np.float32)
art[200:, 60:500] = art[20:210, 260:300] = (200, 60, 40, 255)
noise = np.repeat(np.repeat(rng.uniform(.5, 1.2, (76, 56)), 10, 0), 10, 1)[..., None]
art[..., :3] *= noise
a = art[80:756, 100:460].copy()
b = P.place(art, (760, 968), 1.25, (0, 0), (30, 10))
yy, xx = np.mgrid[:968, :760]
b[..., :3] = b[..., :3].mean(2, keepdims=True) + 20 * (np.cos(2 * np.pi * (xx + yy) / 9) + np.cos(2 * np.pi * (xx - yy) / 9))[..., None]
b[..., :3] = b[..., :3].clip(0, 255)
top = np.interp(np.arange(968), [0, 8, 24, 56, 88, 136], [6, 18, 50, 125, 197, 255]) / 255
b[..., 3] *= top[:, None]
f = np.abs(np.fft.fft2(P.clean(b)[400:850, 200:560, 0]))
assert f[50, 40] < .2 * np.abs(np.fft.fft2(b[400:850, 200:560, 0]))[50, 40]           # the dots (period 9 both ways) are gone
q, (px, py) = P.whole(a, b)
horn = q[py - 20, px + 180]                                                             # above the close view: there, and in its colour
assert horn[3] > 200 and horn[0] > 1.5 * horn[2], horn
assert q[py + 300, px + 345 + 20, 3] > 200                                              # beside it too
assert abs(q[py + 300, px + 100:px + 200, :3] - a[300, 100:200, :3]).max() < 1          # the close view itself stays as it is

k, face = P.HUD, (px + 180, py + 180)
for horns in (False, True):                                                             # nothing over the HP numbers
    h = P.fight(q.copy(), face, horns)
    assert h.shape == (128 * k, 128 * k, 4) and rows(h)[-1] <= 103 * k and rows(h)[0] < 40 * k
s = P.select(q, face, P.FIGURE)
assert s.shape == (256 * P.SELECT, 256 * P.SELECT, 4) and rows(s)[0] <= 40 * P.SELECT and s[235 * P.SELECT, :, 3].max() == 255
assert P.outfit('fiv200', '3p') == ('fiv200', 1) and P.outfit('sev100', '1p') == ('sev100', 0)
assert set(P.FACE) >= {P.NT_CODE.get(c, c) for c in P.ID}

# the grey corners the menus draw the dark band behind face and name with
import gim_encode
bar = {r: np.array(Image.fromarray(P.strip(np.zeros((400, 400, 4), np.float32), .33, (200, 200), r).astype(np.uint8)).resize((128, 32), Image.BOX)) for r in (False, True)}
assert (bar[False][29:, [0, 2, 125, 127]] == (128, 128, 128, 255)).all() and not bar[False][28, :, 3].any() and not bar[False][31, 3:125, 3].any()
assert (bar[True][28:, [0, 3]] == (128, 128, 128, 255)).all() and not bar[True][31, 4:, 3].any()
for k in (1, 4):
    name = np.array(gim_encode.render_name('Noctis Lucis Caelum', (128, 32), sharp=k))
    assert name.shape == (32 * k, 128 * k, 4) and (name[29 * k:, :3 * k] == (128, 128, 128, 255)).all() and not name[31 * k:, 3 * k:, 3].any()
assert os.path.isfile(gim_encode.SCHOLA)

# clothes under a coat go in where it covers them
from ntmod.build import tucked
u, v = [x.ravel() for x in np.meshgrid(np.linspace(-.3, .3, 41), np.linspace(.6, 1.2, 41))]
quad = np.array([(i, i + 1, i + 41) for i in range(1639) if i % 41 < 40] + [(i + 1, i + 42, i + 41) for i in range(1639) if i % 41 < 40])
co = np.concatenate([np.c_[u, v, 0 * u], np.c_[u / 2, v / 2 + .45, 0 * u + .03]])          # a sheet, and a smaller one 3 cm before it
off = tucked(co, np.concatenate([quad, quad + 1681]), np.repeat([0, 8], 1681), (0,), (.3, 1.5), (0, 8), log=lambda *_: None)
assert np.allclose(off[840], (0, 0, -.03)) and not off[1681:].any() and not off[0].any()
half = tucked(co, np.concatenate([quad, quad + 1681]), np.repeat([0, 8], 1681), (0,), (.3, 1.5), (0, 8), top=.85, log=lambda *_: None)      # not above the height the coat hangs from: fades out over 10 cm
k = 1681 * 2 + np.arange(4)                                # a buckle on the sheet: it stays, or goes in with what it sits on
both = np.r_[co, [[-.01, .9, .002], [.01, .9, .002], [0, .92, .002], [0, .91, -.002]]], np.concatenate([quad, quad + 1681, [k[:3], k[[0, 2, 3]]]]), np.r_[np.repeat([0, 8], 1681), [0] * 4]
plain, held = [tucked(*both, (0,), (.3, 1.5), (0, 8), small=x, log=lambda *_: None) for x in (False, True)]
assert not plain[k].any() and np.allclose(held[k], (0, 0, -.03)) and np.allclose(plain[840], held[840]) and not held[0].any() and np.abs(np.diff(held[:1681, 2].reshape(41, 41))).max() < .012      # (no step where the coat ends)
lined = np.r_[co, co[:1681] - (0, 0, .004)], np.concatenate([quad, quad + 1681, quad[:, ::-1] + 3362]), np.repeat([0, 8, 0], 1681)      # a lining on its inner side goes with it, and does not count as what shows
assert np.allclose(tucked(*lined, (0,), (.3, 1.5), (0, 8), small=True, log=lambda *_: None)[[840, 4202]], (0, 0, -.03))
assert not tucked(*lined, (0,), (.3, 1.5), (0, 8), small=1700, log=lambda *_: None).any()      # a number: pieces up to so many vertices follow, and here nothing bigger leads
near = co.copy(); near[1681:, 2] = .005                    # a coat that lies 5 mm off: what looks inwards goes in too, not out through it
lined = np.r_[near, near[:1681] - (0, 0, .004)], *lined[1:]
assert np.allclose(tucked(*lined, (0,), (.3, 1.5), (0, 8), small=True, log=lambda *_: None)[[840, 4202]], (0, 0, -.03))
assert np.allclose(half[840], (0, 0, -.015)) and not half[:1681][v > .951].any() and np.allclose(half[v.tolist().index(v[600]) + 20], off[v.tolist().index(v[600]) + 20])

from ntmod.build import _follow
W = [{'neck': 1.}, {'neck': 1.}, {'neck': 1.}, {'chest': 1.}]
_follow(np.array([(0, 0, 0), (1, 0, 0), (2, 0, 0), (0, 0, .1)]), W, np.array([1., .25, 0, 0]), np.array([3]))
assert W[0] == {'neck': 0, 'chest': 1} and W[1] == {'neck': .75, 'chest': .25} and W[2] == {'neck': 1}

# the skin a coat lies on: the outer side of a trouser leg, not its inner one; two legs next to each other are two limbs
from ntmod.coat import outward
a = np.linspace(0, 2 * np.pi, 24, endpoint=False)
N = np.c_[np.cos(a), 0 * a, np.sin(a)]
P = np.concatenate([N * .08 + (x, .6, 0) for x in (-.1, .1)] * 2)
assert outward(P, np.concatenate([N, N, -N, -N]), np.tile(np.repeat([5, 10], 24), 2)).tolist() == [True] * 48 + [False] * 48
print('ok')
