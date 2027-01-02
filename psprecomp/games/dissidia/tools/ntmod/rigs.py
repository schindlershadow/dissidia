"""What an NT fighter needs of 012's skeleton and the fighter he is made after does not have (recipe `rig_plan`), put in before the build:

    'bones': {bone: (parent, place, way)}      a bone of the model he has no use for, hung somewhere else: place in metres in the model's space, way it points (012's bones point along their x, y to the back)
    'springs': [(bone, metres long, limits)]   of those, the ones the game swings (docs/spring-bones.md): they hit what `hits` names
    'hits': [(bone, x, y, z, radius)]          spheres on bones
    'slots': (name, ...)                       more weapon parts beside wep0, each with a draw bone to show it by
    'wings': {NT part...}                      wings.py"""
import copy
import struct

import numpy as np

from .joints import ALL, fits

WING, CHEST = 'wing_', 'chest'                                   # + NT's bone number


def _turn(way):
    """a bone that points `way` with its y to the back"""
    x = np.asarray(way, float) / np.linalg.norm(way)
    y = np.array([0, 0, -1.]) - x * (x @ [0, 0, -1.])
    y /= np.linalg.norm(y)
    return np.stack([x, y, np.cross(x, y)], 1)


def _local(parent, name, W, up, length=None):
    """a bone's chunks from its place W in the model and its parent's"""
    from scipy.spatial.transform import Rotation
    from dfx.chunks import BONE, Chunk
    from dfx.gmo import make_ref
    L = np.linalg.inv(up) @ W
    out = [Chunk(0x8041, payload=struct.pack('<I', make_ref(BONE, parent))), Chunk(0x8048, payload=struct.pack('<3f', *L[:3, 3])),
           Chunk(0x804B, payload=struct.pack('<4f', *Rotation.from_matrix(L[:3, :3]).as_quat()))]
    return out + ([Chunk(0x80F1, payload=b'DISTANCE\0\0\0\0' + struct.pack('<f', length))] if length else [])


def _models(ch):
    return {id(m): m for m in (ch.mesh_model, ch.anim_model)}.values()


def rehome(gmo, bones, springs=()):
    """the model with `bones` (see above) hung somewhere else; no motion moves them"""
    from dfx.chunks import BONE
    from . import coat, motion
    from .body import Character
    ch = Character.load(gmo)
    names, long = [b.name for b in ch.bones], {s[0]: s[1] for s in springs}
    at = {n: np.linalg.inv(m) for n, m in zip(names, motion.bind_rest(ch))}
    for n, (parent, place, way) in bones.items():
        if names.index(parent) > names.index(n):
            raise ValueError('%s comes before its parent %s' % (n, parent))
        at[n] = np.eye(4)
        at[n][:3, :3], at[n][:3, 3] = _turn(way), place
    for model in _models(ch):
        kids = model.find(BONE)
        for n, (parent, *_) in bones.items():
            b = kids[names.index(n)]
            b.children[:] = [c for c in b.children if c.type not in (0x8041, 0x8048, 0x804A, 0x804B, 0x804D, 0x80F1)]
            b.children[:0] = _local(names.index(parent), n, at[n], at[parent], long.get(n))
        for b in kids:                                           # (the skin of the old model says where its bones rest: it would win)
            own = next((c for c in b.children if c.type == 0x8044), None)
            off = next((c for c in b.children if c.type == 0x8045), None)
            if own is None or off is None:
                continue
            ids = [x & 0xFFF for x in struct.unpack('<%dI' % struct.unpack_from('<I', own.payload)[0], own.payload[4:])]
            raw = bytearray(off.payload)
            for i, x in enumerate(ids):
                if names[x] in bones:
                    raw[4 + 64 * i:68 + 64 * i] = np.linalg.inv(at[names[x]]).T.astype('<f4').tobytes()
            off.payload = bytes(raw)
    return coat.still(ch.gmo.to_bytes(), bones)


def slots(gmo, new, like='wep0'):
    """more weapon parts, copies of `like` with a draw bone each, behind all the others: the numbers of bones and parts stay"""
    from dfx.chunks import BONE, PART
    from dfx.gmo import make_ref
    from .body import Character
    ch = Character.load(gmo)
    at = next(i for i, b in enumerate(ch.bones) if b.name == like)
    parts = ch.mesh_model.find(PART)
    for model in _models(ch):
        add = []
        for i, n in enumerate(new):
            b = copy.deepcopy(model.find(BONE)[at])
            b.name = n
            for c in b.children:
                if c.type == 0x804E and model is ch.mesh_model:
                    c.payload = struct.pack('<I', make_ref(PART, len(parts) + i, struct.unpack('<I', c.payload)[0] >> 28))
            add.append(b)
        _behind(model, BONE, add)
    made = []
    for n in new:
        p = copy.deepcopy(parts[ch.bones[at].draw_part])
        p.name = n
        made.append(p)
    _behind(ch.mesh_model, PART, made)
    return ch.gmo.to_bytes()


def _behind(model, kind, chunks):
    at = max(i for i, x in enumerate(model.children) if x.type == kind) + 1
    model.children[at:at] = chunks


def bones(gmo, rest):
    """the model with the bones `rest`, [(name, parent, 4x4 place in the model)], behind the others"""
    from dfx.chunks import BONE
    from . import motion
    from .body import Character
    ch = Character.load(gmo)
    names = [b.name for b in ch.bones]
    at = {n: np.linalg.inv(m) for n, m in zip(names, motion.bind_rest(ch))}
    at.update((n, W) for n, _, W in rest)
    order = names + [n for n, *_ in rest]
    if len(order) > ALL:
        raise ValueError('%d bones: more than %d' % (len(order), ALL))
    for model in _models(ch):
        new = []
        for n, parent, W in rest:
            b = copy.deepcopy(model.find(BONE)[names.index(CHEST)])
            b.name, b.children = n, _local(order.index(parent), n, W, at[parent])
            new.append(b)
        _behind(model, BONE, new)
    return fits(ch.gmo.to_bytes())


def spring_section(old, names, plan):
    """section 6 of the moveset (docs/spring-bones.md): the re-hung bones' records go, those of `springs` come"""
    from dfx import spring
    d = spring._remove(spring.parse(old), {names.index(b) for b in plan['bones']})
    if plan.get('springs'):
        group = 1 + max([0, *(s[0] for s in d['spheres']), *(g for r in d['records'] for g in spring.rec_groups(r))])
        d['spheres'] = d['spheres'] + [[group, names.index(b), *x] for b, *x in plan.get('hits', ())]
        d['sets'] = d['sets'] + [[0., 0., .1, .1, .1, 0., 0.]]
        d['records'] = d['records'] + [spring.make_record(names.index(b), (group if plan.get('hits') else 0, 0), len(d['sets']) - 1, np.radians(lim)) for b, _, lim in plan['springs']]
    return spring.build(d)


def rig(gmo, recipe, wings=()):
    """all of it. wings: [(name, parent, place)] (wings.rest)"""
    plan = recipe['rig_plan']
    gmo = slots(rehome(gmo, plan['bones'], plan.get('springs', ())), plan.get('slots', ()))
    return bones(gmo, wings) if wings else gmo
