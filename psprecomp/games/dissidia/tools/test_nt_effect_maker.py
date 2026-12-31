#!/usr/bin/env python3
"""python3 test_nt_effect_maker.py: new effects in a package (ntmod/effect_maker.py) read back as they were asked for. The package is the fighter's own; needs --objx FILE or $NT_FIGHTER_OBJX, else it is skipped"""
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ntmod.effect_maker import NONE, WHITE, Maker, Piece, thin                       # noqa: E402
from dfx import fep                                                                 # noqa: E402

t = np.arange(21)
k = thin(t, np.c_[np.minimum(t, 10), t * 0], 1e-6)
assert [x for x, _ in k] == [0, 10, 20], k

path = os.environ.get('NT_FIGHTER_OBJX')
if not path or not os.path.exists(path):
    sys.exit(print('SKIP: no NT_FIGHTER_OBJX') or 0)
import charmod_objx as co                                                           # noqa: E402
data = next(x for t, tag, x in co.arc_read(open(path, 'rb').read())[1] if tag == b'effe')
m = Maker(data)
old = m.fep.n_effects, len(m.pack.fepa.records)
pic = m.picture(np.ones((32, 32, 4)) * .5)
card = m.card(pic, .5, 2.)
e = m.effect('TEST', [Piece(card, 4, 20, p=[(0, (1, 2, 3)), (10, (1, 4, 3))], r=[(0, (10, 20, 30))], s=[(0, 1.), (20, 3.)], c=[(0, WHITE), (20, NONE)], face=1), Piece(card, 0, 8)])
m.bind(e, '_TEST', 'trans_include', delay=3)
back = fep.EffectPackage.from_bytes(m.to_bytes())
assert back.to_bytes() == m.to_bytes() and back.fep.n_effects == old[0] + 1 and len(back.fepa.records) == old[1] + 1
b = back.fep.effect(old[0]).body
assert b.spawns() == [(0, [0]), (4, [1])] and b.duration == 25, (b.spawns(), b.duration)
n = b.nodes[1]
place = [(q[3], struct.unpack('<3f4x3f', q[4][0].data[q[4][1]:q[4][1] + 28])) for s in n.segments for q in s.entries() if q[1] == 2]
assert place == [((0, 10), (1, -2, -3, 0, -.20000000298023224, 0)), ((10, 10), (1, -4, -3, 0, 0, 0))], place     # (y and z turned round, a rate a tick)
i = back.fepa.info(old[1])
assert i['motion'] == '_TEST' and i['bone'] == 'trans_include' and i['effect'] == e
P = [x['pos'] for x in fep.Mdl(back.fep.refs('MDL')[card].raw).vertices(0, 0)]
assert max(abs(x) for x, _, _ in P) == 127, P
print('ok')
