"""python3 tools/test_nt_rinoa.py - what is new with Rinoa: two forms. The second half reads the user's own NT: DISSIDIA_NT=<NT install>"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import moves as M


def action(number, script, charge=0xFFFF):
    r = bytearray(212)
    struct.pack_into('<3H', r, 0, number, script, charge)
    return bytes(r)


# an action of the second form plays its script + 20000 where there is one; a charged one is named by what it waits in and what it lets go
rows = [action(1, 10050), action(2, 0xFFFF, 7), action(10, 10050), action(11, 0xFFFF, 7), action(12, 10060)]
scripts = [(10050, 40, 0), (10060, 41, 0), (10070, 42, 0), (10071, 43, 0), (30050, 90, 0), (30071, 91, 0)]
charge = {7: (10070, 10, [(0, 10071)])}
got = M.forms(rows, scripts, charge, (10, 12))
assert got == {1: (0, [(10050, 40)]), 2: (0, [(10070, 42), (10071, 43)]), 10: (1, [(30050, 90)]), 11: (1, [(10070, 42), (30071, 91)]), 12: (1, [(10060, 41)])}, got
assert all(f == 0 for f, _ in M.forms(rows, scripts, charge).values())      # a fighter of one form
try:
    M.forms([action(1, 10051)], scripts, charge)
    raise SystemExit('a script that is not there must stop the build')
except ValueError:
    pass

from dataclasses import dataclass  # noqa: E402
from types import SimpleNamespace as NS  # noqa: E402
from ntmod import scenes  # noqa: E402
from dfx.gmo import Binding  # noqa: E402


# the scenes are made on 012's skeleton: on a model with bones of its own in between each key goes to the bone of that name (the finger joints' turned her wings)
bones = lambda *names: [NS(name=n) for n in names]


@dataclass
class Motion:
    bindings: list


scene = Motion([Binding(0, 0x4B, 0, 0), Binding(1, 0x4B, 0, 1)])
got = scenes.renumbered([scene], bones('hand', 'finger'), bones('hand', 'wing', 'finger'))
assert [b.bone for b in got[0].bindings] == [0, 2] and [b.bone for b in scene.bindings] == [0, 1], got
try:
    scenes.renumbered([scene], bones('hand', 'finger'), bones('hand', 'wing'))
    raise SystemExit('a bone that is not there must stop the build')
except ValueError:
    pass

nt_dir = os.environ.get('DISSIDIA_NT')
if not nt_dir:
    sys.exit(print('ok; NT skipped: DISSIDIA_NT is not set') or 0)
from ntmod.archive import NTArchive
from ntmod.fighters import RINOA_FORM
nt = NTArchive(nt_dir)
m = M.Moves.of(nt, 'eht110')
table = lambda t: M.ecb(nt.read('ecb/%s.ecb' % t))
F = M.forms(table('playerattack_p_eht110'), m.scripts, M.charges(table('chargeparam')), RINOA_FORM)
shots = lambda n: [e['args'][0] for _, k in F[n][1] for e in m.timelines[k]['keyed'] if e['op'] == '0x020F' and e['args'][0] not in (8414, 8436)]     # (8414, 8436: Angelo's wait ends)
# (first action, its shots): a string's later actions follow it
COMBINE = {8200: [8400], 8201: [8401], 8202: [8402], 8203: [8404] * 3 + [8406], 8204: [8407], 8206: [8415], 8207: [8416], 8208: [8417], 8209: [8418], 8210: [8419, 8477], 8212: [8427], 8213: [8427],
           8218: [8463], 8220: [8464], 8222: [8468]}
ANGEL = {8232: [8441], 8233: [8442], 8234: [8443], 8235: [8445, 8447, 8447, 8449], 8236: [8450], 8237: [8453], 8238: [8454], 8239: [8455], 8240: [8456], 8241: [8457, 8458, 8459],
         8242: [8460], 8243: [8460], 8244: [8478], 8246: [8483], 8248: [8479]}
for form, want in enumerate((COMBINE, ANGEL)):
    for n, x in want.items():
        assert F[n][0] == form and shots(n) == x, (n, F[n], shots(n))

# her 012 skeleton (rigs.py): bones within the game's limits, in both lists, the re-hung ones where the plan says, 012's own where they were
disc_dir = os.environ.get('DISSIDIA_DISC')
if not disc_dir:
    sys.exit(print('ok; rig skipped: DISSIDIA_DISC (DISC0) is not set') or 0)
import tempfile
import numpy as np
import charmod
from dfx import spring
from dfx.chunks import BONE
from ntmod import fighters, joints, motion, poses, rigs, wings
from ntmod.body import Character
disc, R = charmod.Disc(disc_dir), fighters.RINOA
charmod.Disc.like = {'rin200': 'ten110'}
plan, old = R['rig_plan'], bytes(disc.read('obj/p_ten110_1p.gmo'))
base = rigs.rig(old, R)
with tempfile.TemporaryDirectory() as tmp:
    path = os.path.join(tmp, 'p_rin200_1p.gmo')
    open(path, 'wb').write(base)
    made = rigs.rig(old, R, wings.rest(poses.retarget(nt, disc, R, path), plan['wings']))
    open(path, 'wb').write(made)
    r = poses.retarget(nt, disc, R, path)
ch, was = Character.load(made), Character.load(old)
names = [b.name for b in ch.bones]
assert names[:len(was.bones)] == [b.name for b in was.bones] and len(names) + 30 <= joints.ALL and joints.waist_up(ch.bones) + 30 <= joints.ROOM, len(names)      # (30: the build's fingers)
at, before = (dict(zip([b.name for b in c.bones], np.linalg.inv(motion.bind_rest(c)))) for c in (ch, was))
for n, m in before.items():
    assert np.allclose(at[n][:3, 3], plan['bones'][n][1] if n in plan['bones'] else m[:3, 3], atol=1e-3), n
assert [b.name for b in ch.anim_model.find(BONE)] == names
assert len({b.draw_part for b in ch.bones if b.draw_part >= 0}) == 4 and [p.name for p in ch.parts][1:] == ['wep0', 'wep1', 'wep2']
assert len(ch.motions) == len(was.motions) and not any(ch.bones[b.bone].name in plan['bones'] for m in ch.motions for b in m.bindings)
wing = [i for i, n in enumerate(names) if n.startswith(rigs.WING)]
assert set(wing) <= set(r.jointed) and len(wing) == len(plan['wings']['bones'])
# (between the shoulder blades: as far up from chest to neck as in NT. 012's trunk is shorter, and at NT's own distance they came out of her collar)
up = lambda p, a, b: (p - a) @ (b - a) / ((b - a) @ (b - a))
nt_at, at = lambda n: r.rest[r.idx[n]][:3, 3], lambda n: r.bind[r.names[n]][:3, 3]
assert abs(up((at('wing_401') + at('wing_402')) / 2, at('chest'), at('neck')) - up((nt_at('bone_401') + nt_at('bone_402')) / 2, *(r.rest[r.map[r.names[n]][0]][:3, 3] for n in ('chest', 'neck')))) < .06, 'the wings are not where NT has them'
for x, part in plan['wings']['parts'].items():
    rec = R if x == '1p' else {**R, **R['costumes'][x][0]}
    one = wings.mesh(nt, rec, made, plan['wings'], part)
    full = Character.load(wings.add(made, one, 'wep2'))                     # (wider than the model was: the other parts stay where they were)
    P = lambda c, k: np.concatenate([g['positions'] for i in range(len(c.parts[k].meshes)) for g in c.mesh_geometry(k, i)])
    assert np.allclose(P(full, 0), P(ch, 0), atol=2e-4) and abs(np.ptp(P(full, 3)[:, 0]) - np.ptp(one.co[:, 0])) < 1e-3, x
    assert len(one.tri) == 37188 and set().union(*one.weights) <= {names[i] for i in wing} | {'chest'} and np.ptp(one.co[:, 0]) > 2, x
from ntmod.build import weapon_sets
for c, rec in weapon_sets(R):                                            # every outfit has a look of the blade of its own, and NT has the file
    assert rec['weapons']['items']['blade'] in nt.by_path and (c is None or c in rec['weapons']['items']['blade']), c
assert len(weapon_sets(R)) == 3
S = spring.parse(rigs.spring_section(spring.arc_entry(bytes(disc.read('obj/p_ten110.objx'))), names, plan))
swung = [names[spring.rec_bone(q)] for q in S['records']]
assert swung[-2:] == ['chain', 'ribon'] and not set(swung[:-2]) & set(plan['bones']), swung
from ntmod import prep
Y, X = np.mgrid[:256, :256]
pic = np.dstack([np.repeat((60 + .5 * Y + 20 * (X % 8 < 4))[..., None], 3, 2), np.full((256, 256), 255)]).astype(np.uint8)           # dark roots, light tips, fine strands
rows = lambda p: p[..., 0].astype(float).mean(1)
flat = prep.hair_tint(pic, (.5, .5, .5), even=.85)[0]
assert np.ptp(rows(flat)) < .35 * np.ptp(rows(prep.hair_tint(pic, (.5, .5, .5))[0])) and np.ptp(flat[128, :, 0].astype(float)) > 10      # (the slow change goes, the strands stay)
pic[:, :, :3] = ((120 + 20 * (X % 8 < 4)) * np.where(Y < 14, .6, 1))[..., None]                 # the first centimetre of a strand is darkest: each layer's edge showed on the one below
flat = rows(prep.hair_tint(pic, (.5, .5, .5), even=1)[0])
assert flat[:14].mean() > .93 * flat[100:150].mean(), (flat[:14].mean(), flat[100:150].mean())
# what a coat covers gets draws of its own, up to a height and without the arms; a loose thread is left out
from ntmod import build
from ntmod.mesh import Mesh
co = np.array([(0, .5, 0), (.1, .5, 0), (0, .6, 0), (.3, 1., 0), (.4, 1., 0), (.3, 1.05, 0), (0, 1.3, 0), (.1, 1.3, 0), (0, 1.4, 0), (0, .5, .1), (.1, .5, .1), (0, .6, .1)])
tri, part = np.arange(12).reshape(4, 3), np.repeat([5, 5, 5, 19], 3)
under = build._beneath(co, tri, part, (5,))
assert under.tolist() == [True, False, False, False]
m = Mesh(co, tri, np.zeros((4, 3, 2)), np.zeros(4, int), [{} for _ in co], {})
m.images, m.cutout = [np.zeros((4, 4, 4), np.uint8)], [True]
m.attrs['part'] = part
one = m.copy()
build._eyelid_material(m, under)
assert [m.slot_names.get(s) for s in m.mat] == ['under', None, None, None] and len(m.images) > m.mat.max(), m.mat
bare = one.copy(); build._eyelid_material(bare)
assert 'under' not in bare.slot_names.values() and set(bare.mat) == {1}
strip = Mesh(np.array([(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (5, 0, 0), (6, 0, 0), (5, 1, 0)], float), np.array([(0, 1, 2), (1, 3, 2), (4, 5, 6)]), np.zeros((3, 3, 2)), np.zeros(3, int), [{}] * 7, {})
strip.attrs['part'] = np.full(7, 16)
build._snip(strip, 4, log=lambda *a: None)
assert strip.tri.tolist() == [[0, 1, 2], [1, 3, 2]] and len(strip.uv) == len(strip.mat) == 2
print('ok')
