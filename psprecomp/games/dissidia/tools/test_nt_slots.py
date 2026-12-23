#!/usr/bin/env python3
"""The draw order of an NT body's slots (ntmod/build.py _eyelid_material): skin, lids and lashes, mouth copies, hair, backs;
and the eyelid sheets' palette (ntmod/face.py sheet_palette): clear, lash steps and mouth markers exact."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import build as B, face as FA  # noqa: E402
from ntmod.mesh import Mesh  # noqa: E402

m = Mesh(np.zeros((21, 3)), np.arange(21).reshape(7, 3), np.zeros((7, 3, 2)))
m.images, m.cutout = [np.full((4, 4, 4), 9, np.uint8)], [True]
on = lambda *t: np.isin(np.repeat(np.arange(7), 3), t).astype(int)
# triangles: skin, lash, mouth copy 1, copy 2, a beard card in copy 2, hair, a card's back
m.attrs.update(lash=on(1), mouth=on(2) + 2 * on(3, 4), hair=on(4, 5), back=on(6))
B._eyelid_material(m)
order = np.argsort(m.mat, kind='stable').tolist()
assert order == [0, 1, 2, 3, 4, 5, 6], (order, m.mat)
assert len(set(m.mat.tolist())) == 7 and m.mat.max() < len(m.images) == len(m.cutout)
assert m.images[0] is m.images[m.mat[1]] and m.images[1] is not m.images[0]   # the lids' picture is the first material
assert [m.slot_names.get(s) for s in m.mat] == [None, None, 'mouth0', 'mouth1', 'mouth1', None, None], m.slot_names
assert 1 not in np.unique(B._lidless(m).tri // 3)                             # a body without face animation: no lashes

sheet = np.random.default_rng(1).integers(120, 256, (64, 64, 4)).astype(np.uint8); sheet[..., 3] = 255   # lid skin
sheet[0] = 0
for k in range(1, 6):
    sheet[k] = (*FA.LASH_RGB, k * FA.LASH_STEP)
for k, c in enumerate(FA.MARK_RGB):
    sheet[10 + k] = (*c, 255)
idx, pal = FA.sheet_palette(sheet)
got = pal[idx]
assert (got[1:5] == sheet[1:5]).all() and (got[10:18] == sheet[10:18]).all() and (got[0] == 0).all() and (got[5:, :, 3] == 255).all()
assert np.abs(got[20:].astype(int) - sheet[20:]).mean() < 12

pics = [np.full((8, 4, 4), 10 * n + 10, np.uint8) for n in range(5)]             # the weapons' shared sheet: every picture in its cell
pic, mat, cols, rows = B._sheet(pics, [None] * 5)
ch, cw = pic.shape[0] // rows, pic.shape[1] // cols
assert mat is None and all(x & (x - 1) == 0 for x in pic.shape[:2]) and cols * rows >= 5
assert all((pic[n // cols * ch:][:ch, n % cols * cw:][:, :cw] == 10 * n + 10).all() for n in range(5))
print('ok')
