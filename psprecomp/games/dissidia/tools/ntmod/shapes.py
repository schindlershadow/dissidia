"""NT's shapes for the solid things in 012's fight effects (rocks, crystals, tornadoes, blades), where they are the same thing and look better.
Only what is drawn: in obj/p_<code>.objx nothing but the effect pack's shape and picture files changes; moves, hits, times, sizes and places stay 012's.
The file is <mod>/shapes/obj/p_<code>.objx: the game program takes any other mod's version of that file first.
An NT mesh is fitted into 012's shape and gets its colours (corner colours by height, the picture through sparks.dress)."""
import os
import struct
from dataclasses import dataclass, field

import numpy as np
from PIL import Image

from . import body                                        # noqa: F401  (puts dfx on the path)
from . import g1t, gepk, sparks

STEPS = np.linspace(.03, .97, 16)                          # heights at which outline() cuts
SIDE = 256                                                # of the new pictures


@dataclass
class Row:
    code: str
    effects: tuple           # 012's effects that get it, by name; another effect with the same shape keeps 012's
    pictures: dict           # 012's shape file (its id) -> NT's picture
    book: str                # NT's file: effect/e_<book>.gepk
    mesh: int
    why: str
    uv: tuple = (1, 1)       # the picture so many times as often
    light: float = 0         # how much light from above goes into the corner colours (solid things)
    each: bool = False       # 012's shape is a group of things: NT's in place of each
    along: int = 1           # the axis its colours go along
    outline: bool = False    # lean and taper as 012's does, not only as big
    own: bool = False        # NT's own proportions (as much room as 012's takes) and colours, not 012's
    tipped: dict = field(default_factory=dict)    # {shape file that 012 draws tipped a quarter over: degrees on the spot}: tipped back in the file, to stand as the others do


TORNADO = dict(book='cmn000', mesh=224, uv=(1, 6))
SPIKE = dict(book='fiv100', mesh=99, light=0.4, each=True, outline=True)
ROWS = [                     # each one was filmed beside 012's (docs/nt-models.md "Effect shapes", also what was left out and why)
    Row('for200', ('P0042_GRA_C_BODY', 'P0042_GRA_C_BODY2'), {0x9800a91d: 182, 0x9800a91e: 169}, 'for200', 107, light=0.45,
        why="Genesis Rock: NT's own rock of the same move, 4496 triangles for 28"),
    Row('six100', ('P0061_TATUMAKI_BULLET_SIX100', 'P0061_TATUMAKI_BODY2'),
        {0x9800f543: 229, 0x9800f544: 228, 0x9800f545: 229, 0x9800f546: 228, 0x9800f547: 229, 0x9800f548: 229}, **TORNADO,
        why="Tornado: NT's spell of the same name"),
    Row('fiv200', ('P0052_TATUMAKI_BODY_FIV200',), {0x9800d137: 229, 0x9800d138: 229}, **TORNADO, outline=True,
        why="Hurricane: NT's tornado, round where 012's has corners"),
    Row('one200', ('P0012_QUAKE_EXP',), {0x98003114 + i: 80 for i in range(17)}, **SPIKE, why="Earthquake: NT's spike of rock, grain in place of a photo on flat sides"),
    Row('thr100', ('P0031_QUAKE_EXP',), {0x98007d29 + i: 80 for i in range(3)}, **SPIKE, why="Quake: the same spikes"),
    Row('thr100', ('P0031_QUAKE_EXP_FINISH',), {0x98007d56 + i: 80 for i in range(4)}, **SPIKE, why="Quake: the last, large ones"),
    Row('gst120', ('P0121_QUAKE_BODY',), {0x9801e55f + i: 80 for i in range(5)}, **SPIKE, why="Cataclysm: the same spikes; 012's picture is mirrored on them"),
    Row('ten200', tuple('P0102_P_TEN100_BLITZBALL_' + x for x in ('APPER', 'BODY', 'SAMON')), {0x9801990a: 124, 0x98019910: 124}, 'ten200', 83, light=.6, own=True, tipped={0x98019910: 60},
        why="Ultimate Jecht Shot: NT's charred rock with its glowing cracks (Jecht Meteor)"),
    Row('sev200', ('P0072_P_SEV200_METEO_BODY',), {0x98012118: 89}, 'ele100', 103, light=0.4, why="Black Materia: a meteor with craters"),
    Row('eht200', ('P0082_LIGHT_ARROW_A',), {0x98014901: 138}, 'eht200', 21, along=2, light=0.2, why="Knight's Arrow: NT's, with a barbed head and a shaft"),
]


def tex(rgba, tid, mask=False):
    """a picture (h, w, 4) 0..1 as a TEX file of 256 colours. mask: its colour hangs on its alpha alone (one colour, or dim to bright), and it keeps every step of that (quantize leaves about 8, which show as rings in a glow)"""
    h, w = rgba.shape[:2]
    dots8 = (rgba * 255).round().astype(np.uint8)
    if mask:
        q = dots8[..., 3]
        there, n = np.unique(q, return_counts=True)
        mean = [np.interp(range(256), there, np.bincount(q.ravel(), dots8[..., i].ravel(), 256)[there] / n) for i in range(3)]
        colours = np.stack([*mean, np.arange(256)], 1).round().astype(np.uint8)
    else:
        q = Image.fromarray(dots8, 'RGBA').quantize(256, method=Image.Quantize.FASTOCTREE, dither=0)
        colours = np.frombuffer(bytes(q.getpalette('RGBA')).ljust(1024, b'\0'), np.uint8).reshape(256, 4).copy()
        colours[np.unique(np.asarray(q)[dots8[..., 3] == 0]), 3] = 0              # nothing stays nothing: a mean with its neighbours shows the card's square
        colours[np.unique(np.asarray(q)[(dots8[..., :3] == 0).all(2)]), :3] = 0
    from dfx import fep
    dots = fep.Tex.swizzle(np.asarray(q).astype(np.uint8).tobytes(), w, h)
    return (struct.pack('<4s9I', b'TEX\0', tid, 1, 0, 4, 1, 0x30 + len(dots), w, h, 0x30).ljust(0x30, b'\0') + dots
            + struct.pack('<2I8x', 256, 0) + colours.tobytes())


def welded(P):
    return np.unique(P.round(4), axis=0, return_inverse=True)[1].ravel()


def face(P, T):
    return np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])


def normals(P, T):
    k = welded(P)                                         # (points that lie together share one, whatever their place in the picture)
    a = np.zeros((k.max() + 1, 3))
    for j in range(3):
        np.add.at(a, k[T[:, j]], face(P, T))
    a = a[k]
    return a / (np.linalg.norm(a, axis=1, keepdims=True) + 1e-9)


def outward(P, T, along):
    r = P[T].mean(1) - P.mean(0)
    r[:, along] = 0
    return np.sign((face(P, T) * r).sum())


def pieces(P, T):
    """the triangles of each thing that hangs together"""
    k = welded(P)
    group = np.arange(k.max() + 1)
    while True:
        low = group[k[T]].min(1)
        new = group.copy()
        for j in range(3):
            np.minimum.at(new, k[T[:, j]], low)
        if (new == group).all():
            break
        group = new
    g = group[k[T[:, 0]]]
    return [T[g == x] for x in np.unique(g)]


def old_shape(m):
    """012's shape file -> points, corner colours, triangles"""
    from dfx import fep
    P, C, T, n = [], [], [], 0
    for g in m.groups:
        q = g['params']
        for p in g['prims']:
            v = fep.decode_vertices(m.raw, p['vtx_off'], p['nverts'], p['vtype'])
            P.append(np.array([x['pos'] for x in v], float) / 128 * q[:3] + q[3:6])
            C.append(np.array([x.get('col', (255,) * 4) for x in v], float) / 255)
            T.append(n + (np.arange(len(v) // 3 * 3).reshape(-1, 3) if p['prim'] == 3 else gepk._triangles(np.arange(len(v)))))
            n += len(v)
    P, T = np.vstack(P), np.vstack(T)
    a, b, c = welded(P)[T].T
    return P, np.vstack(C), T[(a != b) & (b != c) & (a != c)]      # (a strip's seams have no area)


def new_shape(row, meshes):
    """NT's -> points, places in the picture, how solid each is, triangles"""
    m = meshes[row.mesh]
    P, a = m.fields[gepk.POSITION][:, :3].astype(float), m.fields[gepk.COLOUR][:, 3] / 255.0
    T = m.triangles[(a[m.triangles] > 0).any(1)]          # (each mesh has a few unseen triangles)
    u = np.unique(T)
    at = np.zeros(len(a), int)
    at[u] = np.arange(len(u))
    return P[u], m.fields[gepk.UV][u].astype(float) * row.uv, a[u], at[T]


def outline(P, T, y):
    """the middle and the width of a thing at STEPS of its height"""
    side, h = [i for i in range(3) if i != y], (P[:, y] - P[T][..., y].min()) / np.ptp(P[T][..., y])
    a, b = np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]).T
    out = []
    for s in STEPS:
        cut = (h[a] - s) * (h[b] - s) < 0
        i, j = a[cut], b[cut]
        q = P[i][:, side] + (P[j] - P[i])[:, side] * ((s - h[i]) / (h[j] - h[i]))[:, None]
        out.append((*(q.min(0) + q.max(0)) / 2, np.sqrt(np.prod(np.ptp(q, 0)))))
    return np.array(out).T


def fit(row, old, new):
    """NT's points in the place of 012's thing, its colours by height -> points, colours, triangles"""
    (Q, C, To), (P, _, a, T), y = old, new, row.along
    u = np.unique(To)
    lo, hi, mn, mx = Q[u].min(0), Q[u].max(0), P.min(0), P.max(0)
    side = [i for i in range(3) if i != y]
    k = np.ones(3) * np.sqrt(np.prod((hi - lo)[side]) / np.prod((mx - mn)[side]))      # as thick as 012's, NT's own cross-section
    k[y] = (hi - lo)[y] / (mx - mn)[y]
    if row.own:
        k[:] = np.cbrt(np.prod(k))
    X = (P - (mn + mx) / 2) * k + (lo + hi) / 2
    if row.outline:
        o, w, H = outline(Q, To, y), outline(P, T, y), (P[:, y] - mn[y]) / (mx - mn)[y]
        for i, j in enumerate(side):
            X[:, j] = np.interp(H, STEPS, o[i]) + (P[:, j] - np.interp(H, STEPS, w[i])) * np.interp(H, STEPS, o[2] / w[2])
    h, H = np.round((Q[u, y] - lo[y]) / (hi - lo)[y], 2), (X[:, y] - lo[y]) / (hi - lo)[y]
    steps = np.unique(h)
    c = np.stack([np.interp(H, steps, [C[u][h == v, j].mean() for v in steps]) for j in range(4)], 1)
    if row.along == 2:                                    # a weapon: 012's fade out behind the head, NT's have handles to see
        c[:, 3] = np.maximum(c[:, 3], C[u, 3].max() / 2)
    if row.own:
        c[:, :3] = .5                                     # (drawn twice as bright: the picture as it is)
    c[:, 3] *= a
    n = normals(X, T)
    c[:, :3] = np.clip(c[:, :3] * (1 + row.light * (n @ np.array([.5, .6, .62])))[:, None], 0, 1)
    return X, c, T if outward(X, T, y) == outward(Q, To, y) else T[:, ::-1]


def mdl(old, row, new, tid, tipped=None):
    """012's shape file with NT's points: its material and winding, the picture `tid`"""
    from dfx import strips
    Q, C, To = old_shape(old)
    X, c, T, n = [], [], [], 0
    for part in pieces(Q, To) if row.each else [To]:
        x, col, t = fit(row, (Q, C, part), new)
        X.append(x), c.append(col), T.append(t + n)
        n += len(x)
    X, c, T, uv = np.vstack(X), np.vstack(c), np.vstack(T), np.tile(new[1], (n // len(new[1]), 1))
    if tipped is not None:
        s, k = np.sin(np.radians(tipped)), np.cos(np.radians(tipped))
        X = X @ np.array([(k, s, 0), (0, 0, -1), (-s, k, 0)])      # (on the spot, then a quarter over)
    half, mid, low = (X.max(0) - X.min(0)) / 2 + 1e-6, (X.max(0) + X.min(0)) / 2, np.floor(uv.min(0))
    span = uv.max(0) - low + 1e-6
    v = np.zeros(len(X), [('uv', '<u2', 2), ('c', 'u1', 4), ('p', '<i2', 3), ('_', '<u2')])
    v['uv'], v['c'], v['p'] = ((uv - low) / span * 32767).round(), (c * 255).round(), ((X - mid) / half * 32767).round()
    v, at = np.unique(v, return_inverse=True)
    line = strips.join(strips.stripify([tuple(t) for t in at.ravel()[T].tolist()]))
    v = v[line]
    material = bytearray(old.raw[old.mat_off:old.mat_off + 24])
    struct.pack_into('<I', material, 0, tid)
    prim = 0x1c + 24 + 52
    data = (prim + 24 + 15) // 16 * 16
    head = struct.pack('<4sHHIIIII', b'MDL\0', old.ver0, old.ver1, old.id, 1, 0x1c, 1, 0x1c + 24) + bytes(material)
    head += struct.pack('<3I10f', 1, prim, old.groups[0]['flag'], *half, *mid, *span, *low) + struct.pack('<6I', 4, 0x11e, 16, 0, len(v), data)
    return head.ljust(data, b'\0') + v.tobytes()


def shared_pictures(data):
    """{id: TEX file} of the pictures every fighter's effects use"""
    out, at = {}, -1
    while (at := data.find(b'TEX\0', at + 1)) >= 0:
        tid = struct.unpack_from('<I', data, at + 4)[0] if at + 40 < len(data) else 0
        if tid >> 16 == 0xf000:
            out.setdefault(tid, data[at:at + (1 << 18)])
    return out


def pack(data, rows, nt, shared):
    """one effect pack (FEP) with the rows' shapes -> the new one"""
    from dfx import fep
    f = fep.Fep.from_bytes(data)
    names = {}
    for e in f.effects():
        names.setdefault((e.name or '').replace('_LEAF_0', ''), []).append(e)
    own = {r.id: r for r in f.refs('TEX') if not r.system}
    room = next(iter(own.values())).index
    ids = {r.id: r.index for r in f.refs('MDL')}
    made, books = {}, {}
    for row in rows:
        if row.book not in books:
            d = gepk.parts(nt.read('effect/e_%s.gepk' % row.book))
            books[row.book] = gepk.meshes(d[0]), d[1]
        meshes, pictures = books[row.book]
        new = new_shape(row, meshes)
        here = [e.index for n in row.effects for e in names[n]]
        for shape, picture in row.pictures.items():
            i = ids[shape]
            old = f.refs('MDL')[i].decode()
            t = old.materials[0]['tex_id']
            if (t, row.book, picture) not in made:
                q = fep.Tex(own[t].raw if t in own else shared[t])
                q = np.frombuffer(q.to_rgba(), np.uint8).reshape(q.h, q.w, 4) / 255.0
                if row.light:                             # a solid thing: 012's colours, not the empty places beside them
                    q = q[q[..., 3] > q[..., 3].max() / 2][:, None]
                s = np.asarray(g1t.decode(pictures, picture)) / 255.0
                if row.own:
                    s = np.asarray(Image.fromarray((s[..., :3] * 255).round().astype(np.uint8)).resize((SIDE * 2, SIDE * 2), Image.BOX)) / 255.0
                    dressed = np.dstack([s, np.full(s.shape[:2], q[..., 3].max())])
                else:
                    s = sparks.strength(s)
                    s = np.asarray(Image.fromarray(s.astype(np.float32)).resize((SIDE, SIDE), Image.BOX))
                    dressed = np.clip(sparks.dress(s / max(s.max(), 1e-6), q, True), 0, 1)
                n = f.clone_resource('TEX', room)
                made[t, row.book, picture] = f.refs('TEX')[n].id
                f.set_res_bytes('TEX', n, tex(dressed, f.refs('TEX')[n].id))
            if any(i in e.resources()['MDL'] and e.index not in here for e in f.effects()):      # another effect has it too
                j = f.clone_resource('MDL', i)
                if not all([f.relink(e, 'MDL', i, j) for e in here if i in f.effect(e).resources()['MDL']]):
                    raise ValueError('%s: the shape %x is not in its place' % (row.code, shape))
                i, old = j, f.refs('MDL')[j].decode()
            f.set_res_bytes('MDL', i, mdl(old, row, new, made[t, row.book, picture], row.tipped.get(shape)))
    return f.to_bytes()


def only_drawn(old, new):
    """ValueError unless two objx differ in nothing but the shapes and pictures of the effect pack"""
    from dfx import fep, objx
    a, b = objx.Arc.from_bytes(old).entries, objx.Arc.from_bytes(new).entries
    if [(e.type, e.tag) for e in a] != [(e.type, e.tag) for e in b]:
        raise ValueError('other entries')
    for x, y in zip(a, b):
        if x.data == y.data:
            continue
        if x.tag != 'effe':
            raise ValueError('entry %s %d is not the same' % (x.tag, x.type))
        m, n = fep.Mpk.from_bytes(x.data), fep.Mpk.from_bytes(y.data)
        if [e for e in m.entries if e[0] != 0x40] != [e for e in n.entries if e[0] != 0x40]:
            raise ValueError('the places or sounds of the effects are not the same')
        f, g = fep.Fep.from_bytes(m.get(0x40)), fep.Fep.from_bytes(n.get(0x40))
        if [(e.name, e.body.duration, e.body.a, e.body.c, e.body.d) for e in f.effects()] != [(e.name, e.body.duration, e.body.a, e.body.c, e.body.d) for e in g.effects()]:
            raise ValueError('the effects are not the same')


def objx_with(raw, rows, nt, shared):
    """a fighter's objx with the rows' shapes: only the pack of its 'effe' entry is another"""
    from dfx import fep, objx
    arc = objx.Arc.from_bytes(raw)
    entry, = arc.find('effe')
    m = fep.Mpk.from_bytes(entry.data)
    m.set(0x40, pack(m.get(0x40), rows, nt, shared))
    entry.data = m.to_bytes()
    out = arc.to_bytes()
    only_drawn(raw, out)
    return out


def write(nt, disc, recipe, folder):
    """-> the effects with NT's shapes in his mod"""
    code = recipe['mod']['code']
    rows, path = [r for r in ROWS if r.code == code], os.path.join(folder, 'shapes', 'obj', 'p_%s.objx' % code)
    if os.path.exists(path):                              # removed, not written over: sets of mods share files by hard links
        os.remove(path)
    if not rows:
        return []
    data = objx_with(bytes(disc.read('obj/p_%s.objx' % code)), rows, nt, shared_pictures(bytes(disc.read(sparks.SHARED))))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)
    print("%d effects with NT's shapes" % len(rows))
    return rows
