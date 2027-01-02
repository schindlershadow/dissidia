#!/usr/bin/env python3
"""python3 test_nt_effect_maker.py: new effects in a package (ntmod/effect_maker.py) read back as they were asked for. The package is the fighter's own; needs --objx FILE or $NT_FIGHTER_OBJX, else it is skipped"""
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from ntmod.effect_maker import ADD, ALPHA, NONE, WHITE, Maker, Piece, thin                       # noqa: E402
from dfx import fep                                                                 # noqa: E402

t = np.arange(21)
k = thin(t, np.c_[np.minimum(t, 10), t * 0], 1e-6)
assert [x for x, _ in k] == [0, 10, 20], k

# a button's letter in the fight texts; black cloth keeps its light, loses its brown
import nt_fighter                                                                   # noqa: E402
from ntmod import prep                                                       # noqa: E402
assert b'\x1e\0\1\x2e' in nt_fighter.glyphs('\u25b3').encode('utf-16-le')
cloth = prep.black_cloth(np.array([[[60, 40, 20, 255], [200, 150, 100, 255]]], np.uint8), [1., 1., 1.])[0]
assert np.ptp(cloth[0, :3].astype(int)) <= 13 and abs(int(cloth[0, :3].sum()) - 120) <= 3 and tuple(cloth[1]) == (200, 150, 100, 255), cloth

# strips (ntmod/slim.py) draw the sides of a list, each once and turned the same way: a closed grid, loose sides, one with a side without area
from ntmod.slim import sides, stripped                                              # noqa: E402
quads = [(i, j) for i in range(9) for j in range(9)]
grid = [x for i, j in quads for x in (i * 10 + j, i * 10 + j + 1, i * 10 + j + 11, i * 10 + j, i * 10 + j + 11, i * 10 + j + 10)]
for corners in (grid, [0, 1, 2, 10, 11, 12, 20, 21, 22], grid[::-1] + [5, 5, 6]):
    rows = b''.join(struct.pack('<2B H 3b x', 0, 0, 0, c % 100, 0, 0) for c in corners)
    raw = struct.pack('<4s2H5I', b'MDL\0', 1, 8, 1, 1, 0x1C, 1, 52) + bytes(24) + struct.pack('<3I10f', 1, 104, 1, *[1.] * 10) + struct.pack('<6I', 3, 0x99, 8, 0, len(corners), 128) + rows
    out = stripped(raw)
    read = lambda d: (lambda p: sides([d[p['vtx_off'] + 8 * i + 4] for i in range(p['nverts'])], p['prim']))(fep.Mdl(d).groups[0]['prims'][0])
    assert read(out) == read(raw) and len(out) <= len(raw), (read(out), read(raw))
assert len(stripped(raw)) < .6 * len(raw), len(stripped(raw))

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
m.belong('p_test_1p')                             # an effect of another fighter's name is never played (an added fighter came with Bartz's)
assert {fep._cstr(r[0x88:0xA8]) for r in m.pack.fepa.records if r[0x88]} == {'p_test_1p'}
m.contact(e, 60, [(18000, 130), (18000, 131)])
r = m.pack.fepa.records[-1]
assert struct.unpack_from('<Q', r, 0x3C)[0] == 1 << 60 and not r[0x48] and not r[0xC8] and [c[:2] for c in m.pack.fxse.cues(e)] == [(1800000, 130), (1800000, 131)]
P = [x['pos'] for x in fep.Mdl(back.fep.refs('MDL')[back.fep.effect(old[0]).resources()['MDL'][0]].raw).vertices(0, 0)]
assert max(abs(x) for x, _, _ in P) == 127, P
# what is there for all of EX Mode: the record 012's own switch for EX parts looks for (+0x34 = 2, +0x64 = 0), tied to where the fighter stands, to no motion, no projectile, no hit
m.while_ex(e)
r = m.pack.fepa.records[-1]
assert struct.unpack_from('<I', r, 0x34)[0] == 2 and not any(r[0x38:0x70]) and struct.unpack_from('<6I', r, 0x70) == (1, 0, 0, 0, 0, 0) and r[0x88] and not r[0xC8], r.hex()
assert m.pack.fepa.rec_effect(len(m.pack.fepa.records) - 1) == e
# started by number: a free one, or one of ours
free, mine = m.loose(e), m.loose(e, 9811)
r = [x for x in m.pack.fepa.records if struct.unpack_from('<I', x, 0x24)[0] in (free, mine)]
assert mine == 9811 != free and [struct.unpack_from('<6I', x, 0x70) for x in r] == [(0,) * 6] * 2 and not any(x[0x88] or x[0xC8] for x in r)
# a blade's band: started by event 0x042A, so it needs a record 9999 with a bit of its own; alpha or added light is byte 81; pictures are stored 16 wide
strips = m.picture(np.ones((64, 8, 4)))
assert m.sides[strips] == (16, 64)
bands = [m.trail('BAND%d' % j, (1, 0, 0), (0, 0, 0), (1, 1, 1, 1), (0, 0, 1, 0), 12, strips, blend=x) for j, x in enumerate((ALPHA, ADD))]
bits = [m.swing(x, 'r_wep') for x in bands]
rows = [(j, r) for j, r in enumerate(m.pack.fepa.records) if struct.unpack_from('<I', r, 0x24)[0] == 9999]
for x, bit, blend in zip(bands, bits, (0, 1)):
    mine = [j for j, r in rows if struct.unpack_from('<I', r, 0x44)[0] >> bit & 1]
    assert len(mine) == 1 and m.pack.fepa.rec_effect(mine[0]) == x
    at = next(e.index for e in m.fep.effects() if e.name_index == x)
    assert {q[4][0].data[q[4][1] + 81] for n in m.fep.effect(at).body.nodes for s in n.param_sets() for q in s.entries() if q[1] == 105} == {blend}
back.fep.rebase(77 << 18)                         # nothing is left of a resource that went: its key would stay the old one
assert not [1 for q in ('TEX', 'MDL', 'ANM') for b in back.fep.blocks if 'res%d.data' % fep.KINDS.index(q) in b.kinds and struct.unpack_from('<I', b.data, 8 if q == 'MDL' else 4)[0] >> 10 != back.fep.local_id(0) >> 10]
print('ok')
