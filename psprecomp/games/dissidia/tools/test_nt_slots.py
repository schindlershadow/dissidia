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

# the shut lid's lashes (prep.close_lashes, face.lid_cells): the upper card moves down to the lash line and points lower, the lower one stays
import importlib.util
if importlib.util.find_spec('scipy'):                                           # (the tools' own venv has it)
    from ntmod import prep
    gx, gz = [a.ravel() for a in np.meshgrid(np.linspace(1, 4, 9), np.linspace(-1.5, 1.5, 9))]
    q = np.array([[k, k + 1, k + 9, k + 1, k + 10, k + 9] for k in range(72) if k % 9 < 8]).reshape(-1, 3)
    front = np.c_[gx, -8 + 0.1 * gz ** 2, gz]                                   # the lid's shell, and its back wall 4 cm behind
    cap = Mesh(np.r_[front, front + [0.01, 4, 0.01]], np.r_[q, q[:, ::-1] + 81], np.zeros((256, 3, 2)))
    n = 256
    info = {'t_top': [0.2] * n, 't_line': [0.6] * n, 't_low': [0.8] * n, 'box': (1, 4, -1.5, 1.5), 'cap': (cap, np.arange(162)),
            'top': 19, 'line': 58, 'low': 77}
    card = lambda z, tip: [[2, -8, z], [3, -8, z], [2.5, -8.6, z + tip]]
    lash = Mesh(card(0.9, 0.3) + card(-0.9, -0.2), [[0, 1, 2], [3, 4, 5]], np.zeros((2, 3, 2)), attrs={'lash': np.ones(6, int)})
    pic = np.ones((96, 256, 4))
    prep.close_lashes([lash], {1: (pic, info)}, log=lambda *_: None)
    shut = lash.co[lash.attrs['lash'] == 3]
    assert len(lash) == 12 and np.allclose(shut[:2, 2], -0.3, atol=0.1) and shut[2, 2] < -0.3 and np.allclose(shut[3:, 2], lash.co[3:6, 2])
    assert np.allclose(shut[:2, 1], -8, atol=0.2), shut                         # on the front of the lid, not inside the eye
    cells = FA.lid_cells({1: (pic, info), 2: (pic, None)}, np.full((8, 8, 4), 255, np.uint8))
    shown = lambda e, st: [bool(cells[(e, st)][y:y + FA.LASH, :, 3].any()) for y in (FA.LID, FA.LID + FA.LASH)]
    assert shown(0, 'open') == shown(0, 'angry') == [True, False] and shown(0, 'closed') == shown(0, 'half') == [False, True]
    assert shown(1, 'open') == shown(1, 'half') == [True, False] and shown(1, 'closed') == [False, False]   # no copy for that eye
    for lash_, r in B.LASH.items():
        assert r[1] + r[3] <= FA.CH and r[1] == FA.LID + (lash_ > 2) * FA.LASH

# live lighting: an EX section's own settings (light.json) reach only its draws, and every draw sets the glow (one shared program)
import charmod_light as LT
a, b = [d['uniforms'] for d in LT.fx_draws('x', [1, 2], LT.settings({'lighting': True}), over={'%016x' % 2: {'glow': 0.8, 'glow_colour': '#ff0000'}})]
assert (a['u_glow'], b['u_glow'], b['u_glow_colour'], b['u_rim']) == (0.0, 0.8, '#ff0000', a['u_rim'])
print('ok')
