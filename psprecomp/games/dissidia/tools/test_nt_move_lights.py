"""ntmod/move_lights.py and crystal.py: what is left out of NT's effects, and the finished package. The second half needs a fighter built by nt_fighter.py: NT_FIGHTER_OBJX=<package>/install/obj/p_<code>.objx"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
from ntmod import crystal, move_lights as L  # noqa: E402

# a picture that bends what is behind it is no colour; a blue one is
assert L.bends(np.full((4, 4, 4), (0, 128, 255, 255))) and not L.bends(np.full((4, 4, 4), (40, 90, 255, 255)))
# a closed sphere goes, an open arc stays
v = np.random.default_rng(0).normal(size=(400, 3))
v /= np.linalg.norm(v, axis=1, keepdims=True)
box = np.array([(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)], float)
assert L.ball(np.concatenate([v, np.eye(3), -np.eye(3)])) and not L.ball(np.c_[np.zeros(200), v[:200, :2]])
# the corner points that only tell a mesh's extent
assert L.clean(np.concatenate([v, box]), np.array([(0, 1, 2), (400, 401, 402)])).tolist() == [[0, 1, 2]]
# NT's table of projectiles: 32 bytes, rows of 11 here, then the texts
text = bytes(8) + b'e_abc_fly\0'
row = lambda n, a, b: struct.pack('<H', n) + b'\0' + struct.pack('<II', a, b)
assert L.launches(struct.pack('<8x6I', 2, 11, 54, 0, 0, 0) + row(7, 0xFFFFFFFF, 0) + row(9, 0, 0xFFFFFFFF) + text, 'abc') == {7: ('', 'fly'), 9: ('fly', '')}
# the outline: larger, turned over; of two sheets back to back the inner one is not in it
P = np.array([(1, 0, 0), (1, 1, 0), (1, 0, 1), (.99, 0, 0), (.99, 1, 0), (.99, 0, 1)], float)
T = crystal.outer(P, np.array([(0, 1, 2), (3, 5, 4)]), [{'b': 1.}] * 6, {'b': np.zeros(3)}, .05)
assert T.tolist() == [[0, 1, 2]]
Q, U = crystal.shell(P, T, .1)
assert np.allclose(Q[:3, 0], 1.1) and U.tolist() == [[2, 1, 0]]

# the glow of a charged weapon goes out without a jump
grey = {x: 0 for x in ('smoke', 'chip', 'glow', 'rays', 'spark')}
for p in L.aura(grey, 1., *L.AURAS['shiftjump_00_lance']):
    assert p.c[-1][1][3] == 0 and p.c[-1][0] <= p.life and all(b[0] > a[0] for ways in (p.p, p.s, p.c) for a, b in zip(ways, ways[1:]))
assert {n for n in L.LOOKS if L.LOOKS[n] == 'hit'} <= set(L.STARS) & set(L.SIZE)
assert all(x[1:] in L.LOOKS for x in L.LOOKS.values() if x[0] == '=') and not set(L.LOOKS) & L.ELSEWHERE

# the arms of the ring that fly up: only for a blow of Armiger's set (pad >> 8 == 2) whose projectile leaves royal arms
import charmod_magi as cm  # noqa: E402


class Magi:                                                     # 7 leaves 8, an arm; 20 is thrown: what it hits with is 21, which leaves 8
    left = {7: {'link_emit': 8}, 8: {'link_emit': 9}, 9: {}, 20: {'link_hit': 21}, 21: {'link_emit': 8}, 1: {'link_emit': 2}}
    find = staticmethod(lambda n: type('P', (), {**dict.fromkeys(cm.LINKS, -1), **Magi.left[n], 'effect': 30 + n}) if n in Magi.left else None)
    param = staticmethod(lambda x, name: (0, 4.))


blow = lambda pad, n: {'ranged': [{'op': 'hit_window_fire', 'pad': pad, 'projectile': n}], 'keyed': []}
throw = lambda x, n: {'ranged': [], 'keyed': [{'op': 'fire_projectile', 'x': x, 'projectile': n}]}
assert L.called({5: blow(0x200, 7), 6: blow(0x100, 7), 7: blow(0x200, 1)}, Magi, {8}).split(',')[1:] == ['5:8:4'] and L.called({6: blow(0x100, 7)}, Magi, {8}) == ''
assert L.called({89: throw(512, 20), 90: throw(256, 20)}, Magi, {8}).split(',')[1:] == ['89:8:4']       # (the dagger calls them where it has hit)
assert L.shown_by(Magi, {20}) == {50, 51, 38, 39}

assert L.dashes_of({'keyed': [{'frame': 10, 'op': '0x0B06'}, {'frame': 12, 'op': '0x1305'}]}) == [10]      # the wind goes with ground dashes

# a dodge that looks like a warp: his body is unseen only while nothing can hit him, and no other event of it changes
t = {'keyed': [{'frame': 0, 'op': 'voice'}], 'ranged': [{'start': 0, 'end': 20, 'op': 'invincible'}, {'start': 56, 'end': 65535, 'op': 'can_act_now'}]}
was = json.loads(json.dumps(t))
L.unseen(t)
assert t['keyed'] == was['keyed'] and t['ranged'][:-1] == was['ranged'] and t['ranged'][-1]['op'] == '0x0340' and t['ranged'][-1]['end'] <= 20

objx = os.environ.get('NT_FIGHTER_OBJX')
if not objx:
    print('ok; the package skipped: NT_FIGHTER_OBJX is not set')
    sys.exit()
import charmod_objx as co  # noqa: E402
import nt_fighter  # noqa: E402
from dfx import fep  # noqa: E402
from ntmod.body import Character  # noqa: E402

code = os.path.basename(objx)[2:-5]
ch = Character.load(open(objx[:-5] + '_1p.gmo', 'rb').read())
motions = [m.name for m in ch.motions]
parts = {t: b for _, t, b in co.arc_read(open(objx, 'rb').read())[1]}
pack = fep.EffectPackage.from_bytes(parts[b'effe'])
A = pack.fepa.records
assert pack.fep.n_effects <= 128
bound = [r for r in A if r[0x88] and fep._cstr(r[0xC8:0xE8]) in motions]
assert len(bound) > 60 and all(fep._cstr(r[0x88:0xA8]) == 'p_%s_1p' % code for r in bound)
assert all(motions.count(fep._cstr(r[0xC8:0xE8])) == 1 for r in bound), 'an effect goes by the name of its motion: it must be its alone'
plays = {}
for i, r in enumerate(A):
    if r[0x88] and fep._cstr(r[0xC8:0xE8]) != 'none':           # ('none': the like's, whose place is used again)
        plays.setdefault(pack.fepa.rec_effect(i), set()).add(fep._cstr(r[0xC8:0xE8]))
if code == 'nct200':                                            # (an effect in a place used again keeps the old name there: known by where it plays) wind with his swings, dust on the floor only, the lance's glow
    assert any({'nt_600A', 'nt_630A', 'nt_751A', 'nt_720C'} <= m for m in plays.values())
    assert any({'nt_600A', 'nt_620B', 'nt_650C'} <= m and not m & {'nt_630A', 'nt_640A', 'nt_751A', 'nt_900S'} for m in plays.values())      # (none with Royal Arms, which looked out of place)
    assert {'nt_710A', 'nt_711A'} in plays.values()
    assert {'NT__900A'} in plays.values()                       # his warp, the sparks and the crystals of the long banter
src = os.environ.get('NT_FIGHTER_SRC')                          # its timelines, <package source>/moveset/p_<code>/timelines
of = {x['script']: x['motion'] for x in json.load(open(os.path.join(src, '..', 'motion_map.json')))['rows']} if src else {}
for script in nt_fighter.SCENES if of else ():                  # banters, victory, defeat: nothing of the like's is seen or heard with NT's
    t = json.load(open(os.path.join(src, '%03d.json' % of[script])))
    assert not [e for e in t['keyed'] if e['op'].startswith(('effect', 'sound'))], script
bones = {b.name for b in ch.bones}
if code == 'nct200':                                            # Royal Arms: a ribbon for each arm of his ring, where roster.txt's armtrail= looks for it
    from ntmod.move_lights import ARM_TRAIL
    ring = {struct.unpack_from('<I', r, 0x44)[0]: fep._cstr(r[0xA8:0xC8]) for r in A if struct.unpack_from('<I', r, 0x24)[0] == ARM_TRAIL}
    names = [b.name for b in ch.bones]
    first = names.index('armring_00')
    assert ring == {1 << i: names[first + i] for i in range(13)}
    assert 'armtrail=%d,4,12,%d:13:0:' % (ARM_TRAIL, first) in open(os.path.join(os.path.dirname(objx), '..', 'roster.txt')).read()
assert all(fep._cstr(r[0xA8:0xC8]) in bones for r in bound)
shown = {b for r in A if r[0x48] == 1 for b in range(64) if struct.unpack_from('<Q', r, 0x3C)[0] >> b & 1}
magi = next(b for t, b in parts.items() if t.startswith(b'magi'))
flown = [x for x in cm.Magi.from_bytes(magi).records if not x.flags & cm.FLAG['NO_VISUALS'] and x.flags & cm.FLAG['FX_FOLLOW_DIR'] and 32 <= x.effect < 0xFFFF]
assert len(flown) >= 9 and all(x.effect in shown for x in flown), 'a projectile names a picture that is not there'
# an HP hit on the foe fires its burst: a projectile of its own that shows a picture and stands at the foe
tml = {i: m for i, m in enumerate(motions) if m[3:5] in ('70', '72') and m[-1] == 'C' or m[3:5] == '73'}
ids = {struct.unpack_from('<I', r, 0x24)[0] for r in A if not r[0x88] and not r[0xC8]}
if src:
    for i, m in tml.items():
        T = json.load(open(os.path.join(src, '%03d.json' % i)))['ranged']
        assert any(e['op'] == '0x0200' for e in T), m           # (its light on the foe is the hit's own contact effect)
    ways = [e for i in range(len(motions)) if os.path.exists(t := os.path.join(src, '%03d.json' % i)) for e in json.load(open(t))['keyed'] if e['op'] in ('0x0840', '0x0940')]
    assert ways and all(e['op'] == '0x0940' and e['args'][8] in ids for e in ways), 'a warp without its lightning'
    for i in (i for i, m in tml.items() if m[3:5] == '73'):
        jump = [e for e in json.load(open(os.path.join(src, '%03d.json' % i)))['keyed'] if e['op'] == '0x0242']
        assert len(jump) == 1 and jump[0]['args'][0] in ids and jump[0]['args'][1]['f'] > 1, 'Plunge without its lightning'
if code == 'nct200':                                            # the arms in the foe: effects of their own after the flying ones', gone within the projectile's life
    first, many, sets = map(int, open(os.path.join(os.path.dirname(objx), '..', 'roster.txt')).read().split(' arsenal=')[1].split()[0].split(','))
    magic = cm.Magi.from_bytes(magi)
    here = [x for x in magic.records if x.effect in range(first + many, first + 2 * many)]
    assert sets == 2 and here and all(magic.param(x, 'lifetime')[1] == L.STUCK + L.GOES for x in here)
    for b in range(first + many, first + 2 * many):
        n = next(pack.fepa.rec_effect(i) for i, r in enumerate(A) if r[0x48] == 1 and struct.unpack_from('<Q', r, 0x3C)[0] >> b & 1)
        assert L.STUCK + 14 < pack.fep.effect(n).body.duration <= L.STUCK + L.GOES + 1, pack.fep.effect(n).body.duration
part = next(b.draw_part for b in ch.bones if b.name == crystal.DRAW)
assert sum(len(np.reshape(g['tris'], (-1, 3))) for i in range(len(ch.parts[part].meshes)) for g in ch.mesh_geometry(part, i)) > 4000, 'no outline'
print('ok')
