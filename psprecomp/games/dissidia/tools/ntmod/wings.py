"""Wings NT has as a part of the body, on bones of their own in 012's model and a part of their own to show them by (recipe `rig_plan`):

    'wings': {'draw': 'wep2', 'bones': (400, 401, ...), 'parts': {'1p': 18, ...}, 'on': 'chest', 'gain': (r, g, b), 'in': 0.015,
              'glow': {'draw': 'wep3', 'gain': (r, g, b)}}
    bones: NT's numbers, parents first; one left out goes with its parent. in: metres further into the back (012's body is flatter there: at NT's place they floated behind it).
    glow: the same wings once more in another colour, for EX Mode (`formparts`, runtime/nt_form.cpp)"""
import re
import struct

import numpy as np

from .rigs import WING


def _skeleton(nt, recipe):
    from . import g1m
    from .build import gmpk_split
    g = [b for k, b in gmpk_split(nt.read(recipe['package'])) if k == 'g1m']
    return g, g1m.Skeleton.from_g1m(g[recipe['g1m']['skeleton']])


def _heirs(sk, numbers):
    """{NT bone in the wings: the one that stands for it}, and [(name, parent's or None)] of those that stay"""
    names, keep = [b.name for b in sk.bones], ['bone_%d' % n for n in numbers]
    up = lambda n: names[sk.bones[names.index(n)].parent]

    def heir(n):
        while n not in keep and re.fullmatch(r'bone_4[0-4]\d', n):
            n = up(n)
        return n if n in keep else None
    return heir, [(n, heir(up(n))) for n in keep]


def rest(r, plan):
    """the bones for rigs.bones. r: scenes.Retarget on the model without them"""
    _, kept = _heirs(r.sk, plan['bones'])
    chest = r.names[plan['on']]
    j, R = r.map[chest]
    a, b = r.rest[j][:3, 3], r.bind[chest][:3, 3]                # rigid and in the body's own size: a limb's fit may be stretched
    # the trunk is fitted to 012's length, the wings are not: their root goes as far up from the chest to the neck as in NT
    neck = r.names['neck']
    root = r.rest[r.idx[kept[0][0]]][:3, 3] - a
    n0, n1 = r.rest[r.map[neck][0]][:3, 3] - a, r.bind[neck][:3, 3] - b
    share = root @ n0 / (n0 @ n0)
    b = b + share * (n1 - R @ n0 * r.k) + (0, 0, plan.get('in', 0.))
    out = []
    for n, parent in kept:
        W = np.eye(4)
        W[:3, :3], W[:3, 3] = r.bind[chest][:3, :3], R @ (r.rest[r.idx[n]][:3, 3] - a) * r.k + b
        out.append((WING + n[5:], WING + parent[5:] if parent else plan['on'], W))
    return out


def jointed(r):
    """for scenes.Retarget.jointed: {012 bone: (NT bone, the turn of its rest, None)}"""
    on = [(i, r.idx['bone_' + n[len(WING):]]) for n, i in r.names.items() if n.startswith(WING)]
    return {i: (j, r.map[r.names['chest']][1], None) for i, j in on}


def mesh(nt, recipe, body, plan, part):
    """NT's wings in the place the model's wing bones have"""
    from . import g1m, g1t, motion, prep
    from .build import gmpk_split
    from .body import Character
    from .mesh import from_world
    g, sk = _skeleton(nt, recipe)
    heir, kept = _heirs(sk, plan['bones'])
    m = next(x for k in (recipe['g1m']['body'], *recipe['g1m'].get('extra', ())) for x in prep.part_meshes(g1m.Model(g[k], sk), None, 0, ()) if x.attrs['part'][0] == part)
    ch = Character.load(body)
    bind = dict(zip([b.name for b in ch.bones], np.linalg.inv(motion.bind_rest(ch))))
    at = {b.name: np.asarray(b.abs_pos, float) for b in sk.bones}
    A, B = np.array([at[n] for n, _ in kept]), np.array([bind[WING + n[5:]][:3, 3] for n, _ in kept])
    a, b = A.mean(0), B.mean(0)
    u, s, v = np.linalg.svd((A - a).T @ (B - b))
    d = np.diag([1, 1, np.sign(np.linalg.det(u @ v))])
    R, k = (u @ d @ v).T, np.trace(np.diag(s) @ d) / ((A - a) ** 2).sum()
    if (far := np.linalg.norm((A - a) @ R.T * k + b - B, axis=1).max()) > 2e-3:
        raise ValueError('the wing bones lie %.1f mm off NT\'s' % (far * 1e3))
    m.co = (from_world(np.asarray(m.co, float)) - a) @ R.T * k + b
    W = []
    for w in m.weights:
        out = {}
        for n, x in w.items():
            n = heir(n)
            n = WING + n[5:] if n else plan['on']
            out[n] = out.get(n, 0.) + x
        W.append(out)
    m.weights = W
    tex = next(b for k, b in gmpk_split(nt.read(recipe['package'])) if k == 'g1t')
    pic = g1t.decode(tex, m.images[0]).copy()
    pic = prep.dye(pic, plan['gain'])                            # (NT's light makes them white)
    pic[..., 3] = np.where(pic[..., 3] >= 128, 255, 0)
    m.images, m.cutout = [pic], [True]
    return m


def add(body, one, draw):
    """a finished model -> with the wings in the part that bone shows"""
    from .body import Character, add_part
    ch = Character.load(body)
    return add_part(body, next(b.draw_part for b in ch.bones if b.name == draw), one, 'wings')


def prepared(nt, disc, recipe, data):
    """a model of the 012 fighter he is made after, with all of `rig_plan`"""
    import os
    import tempfile
    from . import poses, rigs
    if not recipe['rig_plan'].get('wings'):
        return rigs.rig(data, recipe)
    with tempfile.TemporaryDirectory() as tmp:                   # (where NT's bones lie on 012's depends on the re-hung ones)
        path = os.path.join(tmp, os.path.basename(recipe['rig']))
        with open(path, 'wb') as f:
            f.write(rigs.rig(data, recipe))
        r = poses.retarget(nt, disc, recipe, path)
    return rigs.rig(data, recipe, rest(r, recipe['rig_plan']['wings']))


def write(nt, recipe, built):
    """the wings in every outfit of a built package, their picture at full size"""
    import os
    from . import build
    from .armring import put
    from .body import Character
    from .summon import write_pictures
    plan, obj = recipe['rig_plan']['wings'], os.path.join(built, 'install', 'obj')
    for x, part in plan['parts'].items():
        path = os.path.join(obj, 'p_%s_%s.gmo' % (recipe['mod']['code'], x))
        with open(path, 'rb') as f:
            body = f.read()
        made = [(p['draw'], mesh(nt, recipe if x == '1p' else {**recipe, **recipe['costumes'][x][0]}, body, p, part)) for p in [plan] + ([{**plan, **plan['glow']}] if 'glow' in plan else [])]
        for draw, one in made:
            body = add(body, one, draw)
        put(path, body)
        for draw, one in made:
            write_pictures(body, next(b.draw_part for b in Character.load(body).bones if b.name == draw), one.images, os.path.join(built, 'install', 'textures'))
    build.write_faces(obj)                                       # (as after armring.add)
