"""python3 tools/test_nt_rinoa_effects.py - Rinoa's effects (ntmod/move_lights.py): nothing NT shows is without a look. NT's names come from the user's own NT: DISSIDIA_NT=<NT install>.
The package half needs her effect section and projectiles as move_lights.write leaves them: NT_RINOA_SRC=<package source>/moveset/p_rin200"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
from ntmod import move_lights as L  # noqa: E402

his = L.OF['eht110']
looks = his['looks']
name_of = lambda n: looks[n][1:] if isinstance(looks[n], str) and looks[n][0] == '=' else n
assert all(name_of(n) in looks and not str(looks[name_of(n)]).startswith('=') for n in looks)
assert set(his['loose']) | his['lasts'] | his['born'] | set(his['sizes']) <= set(looks) and his['still'] <= set(his['flying'])
assert not set(his['flying']) & his['born'] and not set(his['flying']) & set(looks)
assert L.OF['fit100']['looks'] is L.LOOKS and 'born' not in L.OF['fit100']                   # (Noctis goes the way he went)
# a shot born away from her has the look it starts with, one she fires the look that flies: its start is at her hand
assert L.own_look(his, ('rush_01_tornado', '')) == 'rush_01_tornado' and L.own_look(his, ('apocalypse_01_shoot', 'apocalypse_02_bullet')) == 'apocalypse_02_bullet'
assert L.own_look(his, ('missile_00_shoot', '')) == '' and L.own_look(L.OF['fit100'], ('greatsword_06_exp', '')) == ''
# the trail of what flies has no jump: each of its pieces is unseen where it begins again
for p in L.wake([0], 6, 24, 3., .1, (1, 1, 1), 1):
    assert p.hold == (0, 24) and p.c[0][1][3] == p.c[-1][1][3] == 0 and p.c[-1][0] == 24 and p.start + p.life == 600

nt_dir = os.environ.get('DISSIDIA_NT')
if not nt_dir:
    sys.exit(print('ok; NT skipped: DISSIDIA_NT is not set') or 0)
from ntmod import moves  # noqa: E402
from ntmod.archive import NTArchive  # noqa: E402

nt = NTArchive(nt_dir)
M, magc = moves.Moves.of(nt, 'eht110'), bytes(nt.read('ecb/magc_p_eht110.ecb'))
mine = lambda n: (n or '').startswith('e_eht110_')
short = lambda n: n[len('e_eht110_'):]
shown = {short(e['name']) for t in M.timelines.values() for e in moves.shown(t, M.effects) if mine(e['name'])}
assert shown <= set(looks), sorted(shown - set(looks))
rows = {struct.unpack_from('<H', r)[0]: struct.unpack_from('<h', r, 157)[0] for r in moves.ecb(magc)}
for n, (start, flies) in L.launches(magc, 'eht110').items():
    assert not flies or flies in his['flying'], (n, flies)
    if start and not flies and rows[n]:                                                     # (origin 0: fired from where she stands)
        assert start in his['born'], (n, start)
    if start and start not in his['born'] and not rows[n]:
        assert callable(looks[start]), (n, start)


class Maker:                                                    # takes what a look makes, as effect_maker.Maker
    meshes = pictures = 0

    def picture(self, rgba):
        assert np.ndim(rgba) == 3
        self.pictures += 1
        return self.pictures

    def mesh(self, P, T, uv, colour, picture, blend=0, pieces=1, solid=False):
        assert len(T) and np.shape(uv) == (len(T), 3, 2) and np.shape(colour) == (len(T), 3, 4)
        self.meshes += 1
        return self.meshes

    def card(self, picture, *args, **kw):
        self.meshes += 1
        return self.meshes


m = Maker()
shop, B = L.Shop(m, nt, 'eht110'), L.basics(m)
for table in {n: f for n, f in looks.items() if callable(f)}, his['flying'], his['struck']:
    for name, make in table.items():
        p = make(shop, B, 1.)
        assert 1 <= len(p) <= 60 and all(1 <= q.mesh <= m.meshes and q.life >= 1 for q in p), (name, len(p))
        assert all(np.isfinite(np.concatenate([np.ravel(v) for _, v in (*q.p, *q.r, *q.s, *q.c)])).all() for q in p), name
        assert all(q.hold is None or q.hold[1] <= q.life for q in p), name

# EX Mode's light: one effect, its start, what lasts and its end in one. Only the numbers of EX_LIGHT change how strong it is
for look in L.EX_LIGHTS.values():
    p = L.ex_light(shop, B, 1., **look)
    held = [q for q in p if q.hold]
    assert len(p) <= 64 and len(held) == 3 * (look['star'] > 0) + 3 * look['rays'] + look['sparks'] + 2 * (look['bloom'] > 0), len(p)
    for q in held:                                              # no jump where it begins again, and nothing is left of it at the end
        at = lambda keys, t, n=3: [np.interp(t, [a for a, _ in keys], [np.broadcast_to(v, n)[i] for _, v in keys]) for i in range(n)]
        shown = [np.array(at(q.c, t, 4)) * at(q.c, t, 4)[3] for t in q.hold]
        assert np.allclose(*shown, atol=.02) and q.c[-1][1][3] == 0 and q.hold[1] < q.life, q
        if q.hold[0]:
            assert all(np.allclose(at(v, q.hold[0]), at(v, q.hold[1]), atol=.06) for v in (q.p, q.r, q.s)), q
        else:
            assert q.c[0][1][3] == 0, q                         # (it goes back unseen)
    assert all(q.near < 0 and q.face == 1 for q in held if q.hold[0])              # behind her from wherever one looks
# her feathers: out of the wings (or from behind her shoulders), then down to the floor; each number's effect is over before its next turn
ids = [n for form in L.EX_FEATHERS for n in form]
assert len(set(ids)) == len(ids) == 4
for form in (0, 1):
    for seed in (1, 2):
        p = L.ex_feathers(shop, B, 1., form, seed)
        assert len(p) == (12 if form else 4) and max(q.start + q.life for q in p) <= 2 * L.EX_EVERY, max(q.start + q.life for q in p)
        for q in p:
            (x, y, z), low = q.p[0][1], q.p[-1][1]
            assert (.25 if form else .1) <= abs(x) <= (1.3 if form else .4) and 1.1 < y < 1.9 and -.7 < z < -.1 and .05 < low[1] < .2 and q.c[0][1][3] == q.c[-1][1][3] == 0 and not q.hold, q
assert L.EX_LIGHT in L.EX_LIGHTS.values() and his['ex'] is L.ex_light
# the aura that 012 draws round her: a record for each of her two forms, numbers of our own, rose and white
aura = L.ex_aura(his['aura'])
version, count = struct.unpack_from('<2I', aura)
assert (version, count, len(aura)) == (2, 2, 8 + 2 * 80)
for form in (0, 1):
    rec = aura[8 + 80 * form:][:80]
    assert struct.unpack_from('<HB', rec) == (his['aura']['number'] + form, form) and rec[4] >= rec[6] > rec[5] and rec[7] == 255 and rec[4:] == aura[12:88], rec.hex()
if os.environ.get('DISSIDIA_DISC'):                             # (none of it is a file of the disc)
    import charmod  # noqa: E402
    disc = charmod.Disc(os.environ['DISSIDIA_DISC'])
    for c in ('ten110', 'gst130', 'one100', 'eht100', 'eht110'):
        for x in '123':
            old = bytes(disc.read('obj/p_%s_%sp.exex' % (c, x)))
            assert not {old[i:i + 76] for i in range(12, len(old), 80)} & {aura[12:88]}, c

src = os.environ.get('NT_RINOA_SRC')
if not src:
    sys.exit(print('ok; the package skipped: NT_RINOA_SRC is not set') or 0)
import charmod_magi as cm  # noqa: E402
from dfx import fep  # noqa: E402

section = os.path.join(src, 'sections', next(x for x in os.listdir(os.path.join(src, 'sections')) if '_effe_' in x))
data = open(section, 'rb').read()
pack = fep.EffectPackage.from_bytes(data)
A = pack.fepa.records
assert pack.fep.n_effects <= 128 - 14, pack.fep.n_effects        # (14 are the EX Burst's)
of = {b: pack.fepa.rec_effect(i) for i, r in enumerate(A) if r[0x48] == 1 for b in range(64) if struct.unpack_from('<Q', r, 0x3C)[0] >> b & 1}
magi = cm.Magi.from_dict(json.load(open(os.path.join(src, 'projectiles.json'))))
table, seen = L.launches(magc, 'eht110'), set()
for new, old in json.load(open(os.path.join(src, '..', '..', 'nt_projectiles.json'))).items():
    name, x = L.own_look(his, table.get(old, ('', ''))), magi.find(int(new))
    if name:
        seen.add(name)
        assert not x.flags & cm.FLAG['NO_VISUALS'] and 32 <= x.effect < 64 and pack.fep.effect(of[x.effect]).body.duration >= magi.param(x, 'lifetime')[1], (new, old, name)
        assert bool(x.flags & cm.FLAG['FX_FOLLOW_DIR']) == (name in his['flying'] and name not in his['still']), name
assert seen
loose = json.load(open(os.path.join(src, '..', '..', 'nt_lights.json')))['loose']
ids = {struct.unpack_from('<I', r, 0x24)[0] for r in A if not r[0x88] and not r[0xC8]}
assert {n for form in L.EX_FEATHERS for n in form} <= ids
assert set(loose) == set(his['loose']) and set(loose.values()) <= ids
ex = [i for i, r in enumerate(A) if struct.unpack_from('<I', r, 0x34)[0] == 2 and not r[0x64]]
assert len(ex) == 1 and pack.fep.effect(pack.fepa.rec_effect(ex[0])).body.a == 2, ex
print('ok: %d effects, %d KB, %d looks of shots' % (pack.fep.n_effects, len(data) >> 10, len(seen)))
