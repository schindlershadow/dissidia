#!/usr/bin/env python3
"""ntmod/shapes.py: NT's shapes go into a fighter's objx and nothing else of it changes. On made-up shapes; with the game's files too (NT_FOLDER DISC): every row of the table."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import shapes  # noqa: E402
from dfx import fep, objx  # noqa: E402


def refused(old, new):
    try:
        shapes.only_drawn(old, new)
    except ValueError:
        return True
    return False


def spike(at, up=1.0):
    """a pyramid without a floor -> points, triangles"""
    P = np.array([(0, up, 0), (1, 0, 1), (1, 0, -1), (-1, 0, -1), (-1, 0, 1)], float) + at
    return P, np.array([(0, 1, 2), (0, 2, 3), (0, 3, 4), (0, 4, 1)])


def made_up():
    (P, T), (Q, U) = spike((0, 0, 0), 2), spike((9, 0, 0), 5)
    both, tri = np.vstack([P, Q]), np.vstack([T, U + 5])
    assert [len(p) for p in shapes.pieces(both, tri)] == [4, 4]                                  # two things, not one
    row = shapes.Row('x', (), {}, '', 0, '', light=0.4)
    colours = np.linspace(0, 1, 5)[:, None].repeat(4, 1)
    N, F = spike((0, 7, 0), 1)
    F = F[:, ::-1]                                                                               # wound the other way round
    x, c, t = shapes.fit(row, (Q, colours, U), (N, np.zeros((5, 2)), np.ones(5), F))
    assert np.allclose(x.min(0), Q.min(0)) and np.allclose(x.max(0), Q.max(0)), x                # in the old one's place, as high and as thick
    assert shapes.outward(x, t, 1) == shapes.outward(Q, U, 1) and (c >= 0).all() and (c <= 1).all()
    assert abs(c[0, 3] - colours[0, 3]) < 1e-6 and abs(c[1:, 3].mean() - colours[1:, 3].mean()) < 1e-6    # colours by height
    x, c, _ = shapes.fit(shapes.Row('x', (), {}, '', 0, '', own=True), (Q, colours, U), (N, np.zeros((5, 2)), np.ones(5), F))
    assert np.allclose(np.ptp(x, 0) / np.ptp(N, 0), np.cbrt(5)) and np.allclose(x.max(0) + x.min(0), Q.max(0) + Q.min(0)) and (c[:, :3] == .5).all(), x      # its own proportions, as much room, the picture's colours
    lean = Q + (Q[:, 1:2] / 5) * [3, 0, 0]                                         # its tip 3 to the side
    x = shapes.fit(shapes.Row('x', (), {}, '', 0, '', outline=True), (lean, colours, U), (N, np.zeros((5, 2)), np.ones(5), F))[0]
    assert np.allclose(x.mean(0), lean.mean(0), atol=.2) and x[0, 0] > 11.8, x
    picture = np.random.default_rng(1).random((16, 16, 4)).round()
    q = fep.Tex(shapes.tex(picture, 0x98000001))
    seen = np.frombuffer(q.to_rgba(), np.uint8).reshape(16, 16, 4) / 255
    assert np.array_equal(seen[..., 3], picture[..., 3]) and np.array_equal(seen[seen[..., 3] > 0], picture[seen[..., 3] > 0])      # (the colour of an unseen dot is free)

    fade = np.linspace(0, .04, 256).reshape(16, 16, 1) * np.ones(4)                 # dark and thin: what is nothing stays nothing
    fade[..., 3] = np.linspace(1, 0, 256).reshape(16, 16)
    fade[-2:, :, 3] = 0
    seen = np.frombuffer(fep.Tex(shapes.tex(fade, 0x98000001)).to_rgba(), np.uint8).reshape(16, 16, 4)
    assert not seen[0, :8, :3].any() and not seen[-2:, :, 3].any() and seen[8, 8, 3] > 100

    arc = lambda **k: objx.Arc([objx.Entry(t, tag, k.get(tag + str(t), b'%d' % t * 8)) for tag, t in (('p_xx', 7), ('p_xx', 8), ('p_xx', 5), ('plya', 1))]).to_bytes()
    assert not refused(arc(), arc()) and all(refused(arc(), arc(**{k: b'other'})) for k in ('p_xx7', 'p_xx8', 'p_xx5', 'plya1'))


def real(nt, disc):
    import charmod
    from ntmod.archive import NTArchive
    nt, disc = NTArchive(nt), charmod.Disc(disc)
    shared = shapes.shared_pictures(bytes(disc.read(shapes.sparks.SHARED)))
    for code in sorted({r.code for r in shapes.ROWS}):
        rows = [r for r in shapes.ROWS if r.code == code]
        old = bytes(disc.read('obj/p_%s.objx' % code))
        new = shapes.objx_with(old, rows, nt, shared)
        a, b = objx.Arc.from_bytes(old), objx.Arc.from_bytes(new)
        assert [(e.type, e.tag, e.data) for e in a.entries if e.tag != 'effe'] == [(e.type, e.tag, e.data) for e in b.entries if e.tag != 'effe']
        f, g = (fep.Fep.from_bytes(fep.Mpk.from_bytes(x.get('effe').data).get(0x40)) for x in (a, b))
        files = [{k: [(r.id, r.raw) for r in x.refs(k)] for k in ('MDL', 'TEX', 'ANM')} for x in (f, g)]
        named = {n for r in rows for n in r.effects}
        uses = [[{(k, i) for k in ('MDL', 'TEX', 'ANM') for i in e.resources()[k]} for e in x.effects()] for x in (f, g)]
        changed = {e.name.replace('_LEAF_0', '') for e, p, q in zip(f.effects(), *uses) if p != q or any(files[0][k][i] != files[1][k][i] for k, i in p)}
        assert changed == named, (code, changed ^ named)                                         # each effect of the table, and no other
        if code == 'ten200':                                                                     # the rock stands the same way as it falls and in his hands
            held, falls = (np.unique(shapes.old_shape(next(r for r in g.refs('MDL') if r.index == e.resources()['MDL'][0]).decode())[0], axis=0) for n in ('APPER', 'SAMON') for e in g.effects() if 'BLITZBALL_%s_' % n in e.name)
            up = [np.quantile((h - h.min()) / np.ptp(h), np.linspace(0, 1, 21)) for h in (held[:, 1], -falls[:, 2])]
            assert np.abs(up[0] - up[1]).max() < .02, up
        print(code, len(rows), 'rows,', len(old), '->', len(new), 'bytes: only their shapes and pictures are new')


made_up()
if len(sys.argv) == 3:
    real(*sys.argv[1:])
print('test_nt_shapes: ok' + ('' if len(sys.argv) == 3 else ' (without the game files: made-up shapes only)'))
