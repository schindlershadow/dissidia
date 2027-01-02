"""A fighter as Square would have made him for 012 on the PSP, out of the finished NT model: a body of about 1800 triangles with painted 256 x 256 pictures, weapons of 130, hair of pointed locks, a face whose eyes and
mouth change by 012's own picture cells. The same skeleton and motions, so his moves, the arms of EX Mode and the cloth go on working. Two uses: his far stand-in (.lod, tools/model_lod.py),
which an added fighter cannot have from the disc, and the model of a package without NT's model (docs/nt-moves.md "The simple model").

    python3 -m ntmod.simple PACKAGE DISC [--out FOLDER]        (PACKAGE: a build of nt_fighter.py, FOLDER: a new folder for the package without NT's model)

How: points all over the NT model, the skin round them seen from outside (what lies under clothes is gone, sheets get two sides, fingers are one), fewer triangles, then flat
pieces of it laid out on the pictures and painted from the points."""
import os
import shutil
import struct

import numpy as np

STEP = .0075                                                     # m: the grid the skin is made on
BODY, HAIR, WEAPON, ARM, WINGS, CREATURE = 1060, 160, 130, 70, 420, 880        # triangles: the body, his hair, a weapon, one of the arms of the ring, a pair of wings, a dog
HEAD_PIC, FACE = 256, (128, 128)                                 # the picture of the head; the front of the face in its corner
FACE_BOX = .17, .21                                              # m: what the front of the face shows, across and down from the hair line
SHINE = np.array((.10, .10, .12))                                # the light painted on a fold, or black cloth stays one flat black
LOCKS, FRINGE = 36, 7                                            # the points of his hair, 10 triangles each
LONG, SHEET, STRIPS = .4, 220, 290                               # m: hair longer than this is a smooth solid body, its fringe and ends strips of NT's own hair picture (as Tifa's in 012); the triangles of both
PALE = .12                                                       # NT's skin and metal are as bright as they get, its shader darkens them; 012 has none
HAIR_TINT = .74, .72, .66
CROTCH = .07                                                     # m: how far under the hip joints the legs part
WORN = 4                                                         # weights a vertex


def across(T):
    """each triangle's three edges as (3 n, 2) vertices, one side after the other"""
    return np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])


def normals(P, T):
    n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def smooth_normals(P, T):
    N, f = np.zeros_like(P), np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for j in range(3):
        np.add.at(N, T[:, j], f)
    return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)


class Points:
    """points spread over triangles, `gap` apart: place P, side N, colour C (0..1, with alpha), vertex V of the source they are nearest to"""

    def __init__(self, P, T, uv, pic, gap):
        """pic: (h, w, 4) uint8, uv: a place for each vertex, v down"""
        area = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) / 2
        n = np.maximum(np.ceil(area / gap ** 2), 1).astype(int)
        t = np.repeat(np.arange(len(T)), n)
        k = np.arange(len(t)) - np.repeat(np.cumsum(n) - n, n) + 1
        a, b = (.5 + k * .7548776662) % 1, (.5 + k * .5698402910) % 1       # (evenly spread, the same each time)
        a, b = np.where(a + b > 1, 1 - a, a), np.where(a + b > 1, 1 - b, b)
        w = np.stack([1 - a - b, a, b], 1)
        self.P, self.N = (P[T[t]] * w[..., None]).sum(1), normals(P, T)[t]
        self.V = T[t, w.argmax(1)]
        q = (uv[T[t]] * w[..., None]).sum(1) % 1
        h, wide = pic.shape[:2]
        self.C = pic[(q[:, 1] * h).astype(int).clip(0, h - 1), (q[:, 0] * wide).astype(int).clip(0, wide - 1)] / 255.

    def keep(self, on):
        for k in vars(self):
            setattr(self, k, getattr(self, k)[on])
        return self


def surface(F):
    """a field on a grid (inside below 0) -> points in cells, triangles that look outside (surface nets)"""
    s = F < 0
    n = np.array(F.shape)
    cells = n - 1
    corner = [np.array(c) for c in np.ndindex(2, 2, 2)]
    cut = lambda A, c: A[tuple(slice(c[i], c[i] + cells[i]) for i in range(3))]
    much = sum(cut(s, c).astype(np.int8) for c in corner)
    at = np.argwhere((much > 0) & (much < 8))
    number = np.full(cells, -1)
    number[tuple(at.T)] = np.arange(len(at))
    total, count = np.zeros((len(at), 3)), np.zeros(len(at))
    for c in corner:
        for ax in range(3):
            if c[ax]:
                continue
            d = c.copy()
            d[ax] = 1
            a, b = F[tuple((at + c).T)], F[tuple((at + d).T)]
            on = (a < 0) != (b < 0)
            p = (at + c).astype(float)
            p[on, ax] += a[on] / (a[on] - b[on])
            total[on] += p[on]
            count += on
    out = []
    for ax in range(3):
        u, v = (ax + 1) % 3, (ax + 2) % 3
        lo, hi = [slice(1, k - 1) for k in n], [slice(1, k - 1) for k in n]
        lo[ax], hi[ax] = slice(0, -1), slice(1, None)
        a, b = s[tuple(lo)], s[tuple(hi)]
        for one, turned in ((a & ~b, False), (~a & b, True)):
            e = np.argwhere(one)
            e[:, u] += 1
            e[:, v] += 1
            q = []
            for du, dv in ((1, 1), (0, 1), (0, 0), (1, 0)):
                c = e.copy()
                c[:, u] -= du
                c[:, v] -= dv
                q.append(number[tuple(c.T)])
            q = np.stack(q, 1)
            q = q[:, ::-1] if turned else q
            out += [q[:, [0, 1, 2]], q[:, [0, 2, 3]]]
    return total / count[:, None], np.concatenate(out)


def skin(points, step, others=None, soft=6, apart=()):
    """the skin of the points as seen from outside -> (vertices on them, triangles). soft: how much small folds are smoothed (they are painted). apart: two sets of the points (bool)
    that do not grow together (his legs), and under what height. others: points of what stands with it: no skin where only those are outside"""
    from scipy import ndimage
    from scipy.spatial import cKDTree
    every = points if others is None else np.concatenate([points, others])
    lo = points.min(0) - 5 * step
    size = np.ceil((points.max(0) + 5 * step - lo) / step).astype(int)

    def field(Q):
        i = np.rint((Q - lo) / step).astype(int)
        i = i[((i >= 0) & (i < size)).all(1)]
        near = np.zeros(size, bool)
        near[tuple(i.T)] = True
        at = np.argwhere(ndimage.binary_dilation(near, np.ones((3, 3, 3)), 3))
        F = np.full(size, 9 * step)
        F[tuple(at.T)] = cKDTree(Q).query(at * step + lo, workers=-1)[0] - 1.25 * step
        return F
    F = field(points)
    G = np.full(size, 99.) if others is None else field(others)
    all_ = np.minimum(F, G)
    label, _ = ndimage.label(all_ > 0)
    out = label == label[0, 0, 0]
    F[~out & (F > 0) & (F < G)] = -.1 * step                    # what nobody can look into is full (and theirs what is nearer to them)
    if len(apart):
        a, b = (field(points[on]) for on in apart[:2])
        gap = np.where(np.maximum(a, b) < 9 * step, 1.6 * step - np.abs(a - b), -1)       # (under 1.5 the two sides touch across a corner)
        gap[:, int((apart[2] - lo[1]) / step):] = -1
        F = np.maximum(F, gap)
    P, T = surface(F)
    if others is not None:                                      # the side that lies on the others goes
        shown = ndimage.binary_dilation(out, np.ones((3, 3, 3)), 1)
        c = np.floor(P).astype(int)
        see = shown[tuple(c.T)]
        T = T[see[T].any(1)]
    P = P * step + lo
    d, i = cKDTree(points).query(P, workers=-1)
    off = P - points[i]
    P = points[i] + off * np.minimum(1, .0015 / np.maximum(d, 1e-9))[:, None]
    E = np.unique(np.sort(across(T), 1), axis=0)                # the grid's steps go
    n = np.maximum(np.bincount(E.ravel(), minlength=len(P)), 1)[:, None]
    for k in (.5, *(.6, -.62) * soft):                          # (there and back: nothing gets smaller)
        P = P + k * (np.stack([np.bincount(E.ravel(), P[E[:, ::-1].ravel(), i], len(P)) for i in range(3)], 1) / n - P)
    u, T = np.unique(T, return_inverse=True)
    return P[u], T.reshape(-1, 3)


def charts(P, T, bend=.62, least=4):
    """flat pieces: triangles that hang together and look about the same way -> the number of each triangle's piece"""
    N, area = normals(P, T), np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1)
    sides = {}
    for i, e in enumerate(np.sort(across(T), 1).tolist()):
        sides.setdefault(tuple(e), []).append(i % len(T))
    beside = [set() for _ in T]
    for g in sides.values():
        for a in g:
            beside[a] |= {b for b in g if b != a}
    own = np.full(len(T), -1)
    n = 0
    for seed in np.argsort(-area, kind='stable'):
        if own[seed] >= 0:
            continue
        todo, total = [seed], N[seed] * area[seed]
        own[seed] = n
        while todo:
            for b in beside[todo.pop(0)]:
                if own[b] < 0 and N[b] @ total > bend * np.linalg.norm(total):
                    own[b] = n
                    total = total + N[b] * area[b]
                    todo.append(b)
        n += 1
    for _ in range(3):                                          # scraps go to a neighbour that they do not lie on edge to
        count = np.bincount(own, minlength=n)
        way = np.zeros((n, 3))
        np.add.at(way, own, N * area[:, None])
        way /= np.maximum(np.linalg.norm(way, axis=1, keepdims=True), 1e-12)
        for i in np.flatnonzero(count[own] < least):
            to = [own[b] for b in beside[i] if count[own[b]] >= least and N[i] @ way[own[b]] > .15]
            if to:
                own[i] = max(to, key=lambda c: N[i] @ way[c])
    return np.unique(own, return_inverse=True)[1]


def flat(P, T, own):
    """each piece laid flat, standing as upright as it does on him -> per piece (triangles, their corners (n, 3, 2) from 0 on, v down, metres)"""
    N, out = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), []
    for c in range(own.max() + 1):
        on = np.flatnonzero(own == c)
        n = N[on].sum(0)
        n = n / max(np.linalg.norm(n), 1e-12)
        up = np.array((0, 1., 0)) if abs(n[1]) < .9 else np.array((0, 0, 1.))
        x = np.cross(up, n)
        x /= np.linalg.norm(x)
        q = P[T[on]] @ np.stack([x, -np.cross(n, x)], 1)
        out.append((on, q - q.reshape(-1, 2).min(0)))
    return out


def packed(sizes, wide, high, taken=()):
    """places for boxes (n, 2) (across, down) at the largest scale at which all fit into the picture (pixels), 2 pixels apart -> (each one's scale (n, 2), places); taken: boxes
    (x, y, w, h). One longer than the picture (a blade) is squeezed"""
    order = np.argsort(-sizes.max(1), kind='stable')
    pixels = lambda k: np.clip(sizes * k, 1, (wide - 4, high - 4))

    def put(k):
        full = np.zeros((high, wide), np.int32)
        for x, y, w, h in taken:
            full[y:y + h, x:x + w] = 1
        at = np.zeros((len(sizes), 2), int)
        for i in order:
            w, h = np.ceil(pixels(k)[i]).astype(int) + 3
            S = np.pad(full, ((1, 0), (1, 0))).cumsum(0).cumsum(1)
            free = np.argwhere(S[h:, w:] - S[:-h, w:] - S[h:, :-w] + S[:-h, :-w] == 0)
            if not len(free):
                return None
            y, x = free[0]
            full[y:y + h, x:x + w] = 1
            at[i] = x + 1, y + 1
        return at
    lo, hi, best = 0., 4000., None
    for _ in range(16):
        k = (lo + hi) / 2
        at = put(k)
        if at is None:
            hi = k
        else:
            lo, best = k, at
    if best is None:
        raise ValueError('the pieces do not fit')
    return pixels(lo) / np.maximum(sizes, 1e-6), best


def inside(tri, wide, high, grow=1.5):
    """the pixels of a triangle in pixels and a little round it -> (x, y, weights of its corners, clipped to it)"""
    lo = np.maximum(np.floor(tri.min(0) - grow), 0).astype(int)
    hi = np.minimum(np.ceil(tri.max(0) + grow), (wide - 1, high - 1)).astype(int)
    x, y = (v.ravel() for v in np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1)))
    M = np.c_[tri, np.ones(3)]
    if abs(np.linalg.det(M)) < 1e-6:
        w = np.full((len(x), 3), 1 / 3)
    else:
        w = np.c_[x + .5, y + .5, np.ones(len(x))] @ np.linalg.inv(M)
    c = np.clip(w, 0, None)
    c /= c.sum(1, keepdims=True)
    far = np.linalg.norm(c @ tri - np.c_[x + .5, y + .5], axis=1)
    on = far < grow
    return x[on], y[on], c[on], far[on]


def paint(P, T, spots, pic, points, folds=1.2):
    """the triangles' places in a picture (n, 3, 2) (pixels) -> `pic` (h, w, 3 float) painted there from the points; the folds and what looks up get light, as painted by hand"""
    from scipy.spatial import cKDTree
    high, wide = pic.shape[:2]
    best = np.full((high, wide), np.inf)
    N = smooth_normals(P, T)
    at, way = np.zeros((high, wide, 3)), np.zeros((high, wide, 3))
    for t, s in zip(T, spots):
        x, y, w, far = inside(s, wide, high)
        on = far < best[y, x]
        x, y, w = x[on], y[on], w[on]
        best[y, x], at[y, x], way[y, x] = far[on], w @ P[t], w @ N[t]
    on = np.isfinite(best)
    p, n = at[on], way[on]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    d, i = cKDTree(points.P).query(p, 24, workers=-1)
    same = np.einsum('ijk,ik->ij', points.N[i], n)
    w = np.clip(same, .02, 1) / (d + .002) ** 2
    w /= w.sum(1, keepdims=True)
    colour = np.einsum('ij,ijk->ik', w, points.C[i][..., :3])
    fold = np.einsum('ij,ij->i', w * (same > .02), points.N[i][..., 1] - n[:, None, 1])
    pic[on] = colour * (1 + folds * np.clip(fold, -.6, .6) + .25 * n[:, 1])[:, None] + SHINE * folds * (np.clip(fold + .3 * n[:, 1], 0, 1) * np.clip(1.2 - 3 * colour.mean(1), 0, 1))[:, None]
    return pic


def seen(points, box, wide, high, fine=5):
    """the points as seen from the front: box (left, top, across, down) in metres (his left is +x and right in the picture) -> (high, wide, 3), and where there is anything"""
    x0, y0, w, h = box
    X, Y = wide * fine, high * fine
    order = np.argsort(points.P[:, 2], kind='stable')                          # (the nearest last)
    x, y = ((points.P[order, 0] - x0) / w * X).astype(int), ((y0 - points.P[order, 1]) / h * Y).astype(int)
    on = (x >= 0) & (x < X) & (y >= 0) & (y < Y) & (points.C[order, 3] > .5)
    pic, has = np.zeros((Y, X, 3)), np.zeros((Y, X))
    pic[y[on], x[on]], has[y[on], x[on]] = points.C[order][on, :3], 1
    small = lambda a: a.reshape(high, fine, wide, fine, -1).sum((1, 3))
    n = small(has[..., None])
    return small(pic) / np.maximum(n, 1), n[..., 0] > 0


class Source:
    """the NT model: meshes of a part with their pictures as sharp as the package has them"""

    def __init__(self, path, textures):
        import texpack_id
        from .body import Character
        from dfx import gim
        self.data = open(path, 'rb').read()
        self.ch = Character.load(self.data)
        self.names = [b.name for b in self.ch.bones]
        self.textures, self.id, self.gim, self.pics = textures, texpack_id.gim_id, gim, {}
        self.loose = {}                                         # a joint of NT's fingers -> 012's finger bone it hangs from
        for i, b in enumerate(self.ch.bones):
            up = i
            while '_fing' in self.names[up] and self.names[up][-3] == '_':
                up = self.ch.bones[up].parent
            self.loose[i] = up

    def picture(self, t):
        from PIL import Image
        if t not in self.pics:
            g = self.ch.textures[t].gim
            g = g[4:] if g[4:8] == b'MIG.' and g[:4] != b'MIG.' else g
            path = os.path.join(self.textures or '', '%016x.png' % self.id(g)[0])
            if os.path.exists(path):
                Image.MAX_IMAGE_PIXELS = None
                self.pics[t] = np.asarray(Image.open(path).convert('RGBA'))
            else:
                self.pics[t] = np.asarray(self.gim.decode(g))
        return self.pics[t]

    def meshes(self, part):
        """-> [(name, points, triangles, places in the picture, (vertices, 8) bones, their weights, picture)]"""
        out = []
        for i, m in enumerate(self.ch.parts[part].meshes):
            for g in self.ch.mesh_geometry(part, i):
                own = self.ch.materials[m.material].textures
                pic = self.picture(own[0]) if own else np.full((4, 4, 4), 255, np.uint8)      # (a stub without a picture)
                ids = [self.loose[b] for b in g['bone_ids'] or [self.ch.part_owner(part)]]
                w = np.asarray(g['weights'], float)[:, :len(ids)] if g['weights'] is not None else np.ones((len(g['positions']), 1))
                out.append((m.name, g['positions'], np.asarray(g['tris'], int).reshape(-1, 3), g['uvs'], np.tile(ids, (len(w), 1)), w, pic))
        return out


def cloud(meshes, gap):
    """the meshes' solid points, and for each {bone: weight} rows (points, bones)"""
    sets, W = [], []
    for name, P, T, uv, ids, w, pic in meshes:
        s = Points(P, T, uv, pic, gap)
        W.append((ids[s.V], w[s.V]))
        sets.append(s)
    one = sets[0]
    for k in 'PNC':
        setattr(one, k, np.concatenate([getattr(s, k) for s in sets]))
    wide = max(i.shape[1] for i, _ in W)
    one.B = np.concatenate([np.pad(i, ((0, 0), (0, wide - i.shape[1]))) for i, _ in W])
    one.W = np.concatenate([np.pad(w, ((0, 0), (0, wide - w.shape[1]))) for _, w in W])
    one.V = np.arange(len(one.P))
    return one.keep(one.C[:, 3] > .5)


def worn(P, N, points, names, near=16):
    """-> [{bone: weight}] of the vertices, from the points beside them that look the same way"""
    from scipy.spatial import cKDTree
    d, i = cKDTree(points.P).query(P, near)
    k = np.clip(np.einsum('ijk,ik->ij', points.N[i], N), .05, 1) / (d + .004)
    out = []
    for a, b in zip(i, k):
        w = np.bincount(points.B[a].ravel(), (points.W[a] * b[:, None]).ravel(), len(names))
        top = np.argsort(-w, kind='stable')[:WORN]
        top = top[w[top] > .04 * w.sum()]
        out.append({names[j]: w[j] / w[top].sum() for j in top})
    return out


def parted(meshes, head):
    """the see-through meshes' pieces (cards) that hang on the head are his hair -> (what is not, his hair). head: the bones' numbers"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    rest, hair = [], []
    for m in meshes:
        name, P, T, uv, ids, w, pic = m
        if '-soft' not in name:
            rest.append(m)
            continue
        n = len(P)
        own = connected_components(coo_matrix((np.ones(3 * len(T)), across(T).T), (n, n)), False)[1]
        on = np.bincount(own, (w * np.isin(ids, head)).sum(1)) / np.bincount(own) > .1
        for to, some in ((hair, on[own[T[:, 0]]]), (rest, ~on[own[T[:, 0]]])):
            if some.any():
                to.append((name, P, T[some], uv, ids, w, pic))
    return rest, hair


class Face:
    """the front of the face as a picture, and what 012 changes in it: the cells of the eyes and the mouth, taken from the NT model's own (lids' sheets, copies of mouth and brows)"""

    def __init__(self, src, meshes, lids, hd):
        """hd: the NT model (charmod_gmo.Model); lids: the meshes drawn with the animated picture"""
        from . import face
        self.f, self.hd, wide, high = face, hd, *FACE
        eyes = np.concatenate([m[1] for m in lids])
        self.eye, self.depth, mid = np.median(eyes[:, 1]), np.median(eyes[:, 2]), (eyes[:, 0].min() + eyes[:, 0].max()) / 2
        across_, down = FACE_BOX
        self.box = mid - across_ / 2, self.eye + 48 / high * down, across_, down
        x0, y0 = self.box[:2]
        self.sets = {}
        for m in [*meshes, *lids]:
            P, T = m[1], m[2]
            on = ((P[T][..., 0] > x0) & (P[T][..., 0] < x0 + across_) & (P[T][..., 1] < y0) & (P[T][..., 1] > y0 - down)).all(1) & (normals(P, T)[:, 2] > 0)
            tag = m[0].rsplit('-', 1)[-1] if m[0].endswith(tuple('0123456789')) and ('mouth' in m[0] or 'brow' in m[0]) else 'lid' if '-softlid' in m[0] else ''
            if on.any():
                self.sets.setdefault(tag, []).append((P, T[on], m[3], m[6]))
        self.points = {}
        self.groups = {g['label'].lower(): g for g in face._groups(hd.mm)}

    def of(self, tag, pic=None):
        if (tag, pic is None) not in self.points or pic is not None:
            one = [Points(P, T, uv, own if pic is None else pic, FACE_BOX[0] / FACE[0] / 6) for P, T, uv, own in self.sets.get(tag, [])]
            if pic is not None:
                return one
            self.points[tag, True] = one
        return self.points[tag, True]

    def sheet(self, g):
        """the picture a group's cells are in"""
        import charmod_gim
        names = [self.f._base(self.f._tex_name(t)) for t in self.hd.texs]
        return charmod_gim.decode(self.hd.texture_image(names.index(self.f._base(g['source_name']))))

    def look(self, eyes=(), lips=None):
        """the front of the face with these cells [(group, (u, v))] of the NT model's sheets -> (high, wide, 3)"""
        g0 = next(g for g in self.groups.values() if not g['label'].lower().startswith('lip'))
        target = self.hd.texs[[self.f._base(self.f._tex_name(t)) for t in self.hd.texs].index(self.f._base(g0['tex']))]
        import charmod_gim
        lid = np.array(charmod_gim.decode(target.first(0x8013).payload))
        brow = mouth = 0
        for g, (u, v) in eyes:
            x, y, w, h = g['rect']
            cell = self.sheet(g)[v:v + h, u:u + w]
            lid[y:y + h, x:x + w] = cell
            spot = tuple(cell[self.f.BROW_SPOT[1], self.f.BROW_SPOT[0]])
            brow = max(brow, self.f.BROW_RGBA.index(spot) if spot in self.f.BROW_RGBA else 0)
        if lips:
            g, (u, v) = lips
            c = self.sheet(g)[v + 8, u + 8, :3].astype(int)
            mouth = int(np.abs(np.array(self.f.MARK_RGB) - c).sum(1).argmin())
        sets = [*self.of(''), *self.of('mouth%d' % mouth), *self.of('brow%d' % brow), *self.of('lid', lid)]
        one = Points.__new__(Points)
        for k in 'PC':
            setattr(one, k, np.concatenate([getattr(s, k) for s in sets]))
        from scipy import ndimage
        pic, has = seen(one, self.box, *FACE)
        return pic[tuple(ndimage.distance_transform_edt(~has, return_distances=False, return_indices=True))]

    def cells(self, retail):
        """retail: the animation of the 012 fighter he is like (face._groups), whose times and names stay -> (the face, the sheet of cells, {group: its place in the head's picture})"""
        x0, y0, w, h = self.box
        P = np.concatenate([s[0][s[1]].reshape(-1, 3) for s in self.sets['mouth0']])
        opened = np.concatenate([s[0][s[1]].reshape(-1, 3) for s in self.sets['mouth2']])
        low = P[:, 1].min(), P[:, 1].max()
        moved = opened[np.linalg.norm(opened - P, axis=1) > .004] if len(P) == len(opened) else P
        lip = (moved[:, 1].min() + moved[:, 1].max()) / 2 if len(moved) else sum(low) / 2
        eyes = [g for g in retail if not g['label'].lower().startswith('lip')]
        start = self.look()
        frames = lambda g: [[self.f._cells_of(x) for x in words if self.f._cells_of(x)] for _, _, words in g['pats']]
        sheet, places = np.zeros((128 * -(-max(v + g['rect'][3] for g in retail for f in frames(g) for _, v in f) // 128), 128, 3)), {}      # (Yuna's is two high)
        for i, g in enumerate(retail):
            cw, ch = g['rect'][2:]
            is_lip = g not in eyes
            x = (FACE[0] - cw) // 2 if is_lip else FACE[0] // 2 - cw * (1 - i % 2)
            y = 48 - ch // 2 if not is_lip else int(round((y0 - lip) / h * FACE[1] - ch / 2)) // 8 * 8
            places[g['label']] = x, y, cw, ch
            own = self.groups[g['label'].lower()]
            for mine, theirs in zip(frames(g), frames(own)):
                for (u, v), c in zip(mine, theirs):
                    if is_lip:
                        pic = self.look(lips=(own, c))
                    else:
                        k = [q for q in zip(*(frames(e) for e in self.groups.values() if not e['label'].lower().startswith('lip')))]
                        at = next((p, n) for p, cs in enumerate(frames(own)) for n, q in enumerate(cs) if q == c)
                        both = [e for e in self.groups.values() if not e['label'].lower().startswith('lip')]
                        pic = self.look([(e, k[at[0]][j][at[1]]) for j, e in enumerate(both)])
                    sheet[v:v + ch, u:u + cw] = pic[y:y + ch, x:x + cw]
        return start, sheet, places


def pruned(data, keep=()):
    """a model without the materials and pictures no part shows; parts on one that goes (empty ones) get the first. keep: pictures (their file names) that stay"""
    import charmod_gmo as G
    m = G.Model(data)
    from .face import _tex_name
    new = [i for i, x in enumerate(m.mats) if x.name.startswith('simple')]
    pics = [i for i, t in enumerate(m.texs) if _tex_name(t) in keep or any(i in m.mat_textures(k) for k in new)]
    for p in m.parts:
        for mesh in p.find(G.C.MESH):
            for c in mesh.find(G.SET_MATERIAL):
                v, = struct.unpack_from('<I', c.payload)
                k = v & 0xFFF
                c.payload = struct.pack('<I', (v & ~0xFFF) | (new.index(k) if k in new else 0)) + c.payload[4:]
    for k in new:
        for c in m.mats[k].walk():
            if c.type == G.SET_TEXTURE:
                v, = struct.unpack_from('<I', c.payload)
                c.payload = struct.pack('<I', (v & ~0xFFF) | pics.index(v & 0xFFF)) + c.payload[4:]
    for some, stay in ((m.mats, new), (m.texs, pics)):
        for i, x in enumerate(some):
            if i not in stay:
                m.mm.children.remove(x)
    return m.to_bytes()


def laid(spots, wide=256, high=256):
    """places in pixels -> a mesh's, v up"""
    return np.stack([spots[..., 0] / wide, 1 - spots[..., 1] / high], -1)


def spread(sets, wide, high, taken=()):
    """[(points, triangles)] onto one picture -> [(n, 3, 2) places in pixels]"""
    pieces = [(k, on, q) for k, (P, T) in enumerate(sets) for on, q in flat(P, T, charts(P, T))]
    scale, at = packed(np.array([q.reshape(-1, 2).max(0) for _, _, q in pieces]), wide, high, taken)
    out = [np.zeros((len(T), 3, 2)) for _, T in sets]
    for (k, on, q), s, a in zip(pieces, scale, at):
        out[k][on] = q * s + a
    return out


def full(pic):
    """a painted picture (0..1) as the game takes it; what nobody painted gets the colour beside it"""
    from scipy import ndimage
    has = pic.sum(-1) > 0
    pic = pic * (1 - PALE * np.clip(4 * pic.mean(-1, keepdims=True) - 1.4, 0, 1))
    pic = pic[tuple(ndimage.distance_transform_edt(~has, return_distances=False, return_indices=True))]
    return np.dstack([np.clip(pic * 255 + .5, 0, 255).astype(np.uint8), np.full(pic.shape[:2], 255, np.uint8)])


def shapes(path, textures, retail, log=print):
    """path: a model of the package, retail: the 012 model it was made from (bytes) -> what `finished` makes the simple one of. Nearly all of the time, and nothing in it asks for his motions"""
    import copy
    import charmod_gmo as G
    from dfx.encode import bind_worlds
    from . import armring, crystal, face
    from .burst import facets
    from .mesh import Mesh
    from .thin import thinned
    from scipy.spatial import cKDTree
    src = Source(path, textures)
    names, ch = src.names, src.ch
    every = src.meshes(0)
    copies = lambda m: ('-mouth' in m[0] or '-softmouth' in m[0] or '-brow' in m[0]) and not m[0].endswith(('mouth0', 'brow0'))
    lids = [m for m in every if '-softlid' in m[0]]
    rest, hair = parted([m for m in every if '-softlid' not in m[0] and not copies(m) and len(m[2]) > 1],
                        [names.index('head'), names.index('neck')])
    front = Face(src, [m for m in every if '-softlid' not in m[0] and ('-soft' not in m[0] or '-softmouth' in m[0])], lids, G.Model(src.data))
    A, H = cloud(rest, .0025), cloud(hair, .0008)
    # its colour: near black as in the game (NT's shader darkens it), and without the speckles of single hairs
    some = H.P[::7]
    soft = H.C[::7, :3][cKDTree(some).query(H.P, 40, workers=-1)[1]].mean(1)
    whole_, hangs = copy.copy(H), np.ptp(H.P[:, 1]) > LONG
    H.C[:, :3] = (.7 * soft + .3 * H.C[:, :3]) * (1 if hangs else HAIR_TINT)
    front.of('')
    x0, y0, wide, down = front.box
    fore = lambda P, x: (P[:, 2] > front.depth - .04) & (np.abs(P[:, 0] - x0 - wide / 2) < x)
    rim = lambda P: front.eye + .042 - .022 * np.abs((P[:, 0] - x0 - .006) / .019 % 2 - 1)     # the fringe ends in points over his eyes
    fringe = copy.copy(H).keep(fore(H.P, .085) & (np.abs(H.P[:, 1] - front.eye - .035) < .025) & (H.P[:, 1] > rim(H.P) - .006))      # (a little of it is painted on the face)
    H.keep(~(fore(H.P, .056) & (H.P[:, 1] < front.eye + .040)))
    if not hangs:
        front.points['', True].append(fringe)
    most = np.array([n[:2] + '-' if n[2:] in ('femur_c', 'femur', 'tibia', 'foot', 'toe') else '' for n in names])[A.B[np.arange(len(A.B)), A.W.argmax(1)]]
    hips = bind_worlds(ch)[names.index('l_femur')][:3, 3]
    P, T = skin(A.P, STEP, apart=[*(most == side for side in ('l_-', 'r_-')), hips[1] - CROTCH])
    on = (P[:, 1] > y0 - down) & (P[:, 1] < y0) & (np.abs(P[:, 0] - x0 - wide / 2) < wide / 2)
    worth = np.where(on & (smooth_normals(P, T)[:, 2] > .2), 12, np.where(on, 2, np.where(np.abs(P[:, 0]) > .42, 2, 1)))
    P, T = whole(*thinned(P, T, BODY, worth))
    if hangs:
        p, t, strips = long_hair(whole_, hair, A.P, y0 - down, lambda P: fore(P, .07) & (P[:, 1] < front.eye + .036))
        sheen(H, p, t)
        A.keep(~covered(A) | (A.P[:, 1] > y0 - down))           # a top under the vest showed through. shortcut: only for long hair, Noctis' listed files must stay as they are
        d, i = cKDTree(H.P).query(A.P)                            # the head under it has its colour (NT's is dark brown there)
        under = (d < .035) & (A.B[np.arange(len(A.B)), A.W.argmax(1)] == names.index('head')) & ~((np.abs(A.P[:, 0] - x0 - wide / 2) < .058) & (A.P[:, 2] > front.depth - .07) & (A.P[:, 1] < front.eye + .045))
        A.C[under, :3] = H.C[i[under], :3] * .8
        shell = len(t)
    else:
        strips = None
        p, t = skin(H.P, .006, A.P, soft=5)
        p, t = thinned(p, t, HAIR, tips(p, t))
        free = cKDTree(A.P).query(p)[0]
        p = p - smooth_normals(p, t) * np.clip(free - .012, 0, .016)[:, None]        # the shell lies under the points of his locks
        lines = hanging(strands(hair), lambda P: fore(P, .06) & (P[:, 1] < front.eye + .06))
        front_ = fore(lines[:, -1], .06) & (lines[:, -1, 1] < front.eye + .06)
        q, u = locks(lines[~front_], p, t, LOCKS, .024, .1)
        low = np.where(np.abs(lines[..., 0] - x0 - wide / 2) < .05, front.eye + .012, -9.)       # (none hangs over his eyes)
        fringe = [np.stack([np.interp(np.linspace(0, max((L[:, 1] > y).sum() - 1, 1), 9), np.arange(9), L[:, i]) for i in range(3)], 1) for L, y in zip(lines[front_], low[front_])]
        q2, u2 = locks(np.array(fringe), p, t, FRINGE, .017, .06)
        shell = len(t)
        p, t = np.concatenate([p, q, q2]), np.concatenate([t, u + len(p), u2 + len(p) + len(q)])
    log('body %d, hair %d' % (len(T), len(t)))

    # the pictures: the front of the face from the front, the rest of the head and the hair round it, the body on two
    start, sheet, places = front.cells(face._groups(G.Model(retail).mm))
    N, mid = normals(P, T), P[T].mean(1)
    of_face = (N[:, 2] > np.where(np.abs(mid[:, 0] - x0 - wide / 2) < .035, .05, .3)) & ((P[T][..., 0] > x0) & (P[T][..., 0] < x0 + wide) & (P[T][..., 1] < y0) & (P[T][..., 1] > y0 - down)).all(1) & (mid[:, 2] > np.median(P[:, 2]))
    skull = ~of_face & (mid[:, 1] > y0 - down) & (np.abs(mid[:, 0] - x0 - wide / 2) < .12)
    head = np.zeros((HEAD_PIC, HEAD_PIC, 3))
    put_face = np.stack([(P[T[of_face]][..., 0] - x0) / wide * FACE[0], (y0 - P[T[of_face]][..., 1]) / down * FACE[1]], -1)
    a, b = spread([(P, T[skull]), (p, t)], HEAD_PIC, HEAD_PIC, [(0, 0, *FACE)])
    paint(P, T[skull], a, head, A)
    paint(p, t, b, head, H, 0)              # (cards look both ways: no folds)
    head[:FACE[1], :FACE[0]] = start
    uv, mat = np.zeros((len(T), 3, 2)), np.zeros(len(T), int)
    uv[of_face], uv[skull] = laid(put_face), laid(a)
    others = np.flatnonzero(~of_face & ~skull)
    line = np.median(mid[others, 1])
    pics = [full(head)]
    for k, some in enumerate((others[mid[others, 1] >= line], others[mid[others, 1] < line]), 1):
        pic = np.zeros((256, 256, 3))
        spots, = spread([(P, T[some])], 256, 256)
        paint(P, T[some], spots, pic, A)
        uv[some], mat[some] = laid(spots), k
        pics.append(full(pic))
    inner = (np.arange(len(t)) < shell) & (cKDTree(A.P).query(p[t].mean(1))[0] > .01)                 # hair that hangs free is seen from within too
    Wb, Wh = worn(P, smooth_normals(P, T), A, names), worn(p, smooth_normals(p, t), H, names)
    solid = np.r_[T, t + len(P)]
    body = Mesh(np.r_[P, p], np.r_[solid, t[inner][:, ::-1] + len(P)], np.r_[uv, laid(b), laid(b)[inner][:, ::-1]], np.r_[mat, np.zeros(len(t) + inner.sum(), int)], Wb + Wh, None, pics)
    if strips:
        body = with_strips(body, *strips, whole_, names)
    parts, held = {0: body}, []
    for k, part in enumerate(ch.parts):
        kinds = {ch.materials[m.material].name.split('_')[0] for m in part.meshes}
        if k == 0 or sum(len(m[2]) for m in src.meshes(k)) < 2:
            continue
        if 'crystal' in kinds:
            Q, U = crystal.shell(np.r_[P, p], solid, crystal.THICK)
            parts[k] = Mesh(Q, U, np.full((len(U), 3, 2), .5), None, body.weights, None, [np.full((8, 8, 4), 255, np.uint8)])
        elif 'armring' in kinds:
            parts[k] = ring(src.meshes(k), names, thinned, facets, armring)
        else:
            c = cloud(src.meshes(k), .002)
            own = 'wings' in kinds
            Q, U = thinned(*skin(c.P, .012 if own else .005, soft=0), WINGS if own else WEAPON)
            held.append((own, k, c, Q, U))
    for own in (False, True):                                  # (wings have a picture of their own)
        some = [x[1:] for x in held if x[0] == own]             # (none on the world map)
        pic = np.zeros((256, 256, 3))
        spots = spread([(Q, U) for _, _, Q, U in some], 256, 256) if some else []
        for (k, c, Q, U), s in zip(some, spots):
            paint(Q, U, s, pic, c, .5)
        pic = full(pic)
        for (k, c, Q, U), s in zip(some, spots):
            parts[k] = Mesh(Q, U, laid(s), None, worn(Q, smooth_normals(Q, U), c, names), None, [pic])
    return parts, retail, sheet, places


def cards(hair):
    """NT's see-through pieces of hair -> [(points, their places in the picture)], each once (they are there for both sides)"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    out = {}
    for m in hair:
        P, k = np.unique(m[1].round(4), axis=0, return_inverse=True)
        k = k.ravel()
        T = k[m[2]]
        own = connected_components(coo_matrix((np.ones(3 * len(T)), across(T).T), (len(P),) * 2), False)[1][k]
        used = np.unique(m[2])
        for c in np.unique(own[used]):
            i = used[own[used] == c]
            out.setdefault((len(np.unique(k[i])), *m[1][i].mean(0).round(3)), (m[1][i], m[3][i]))
    return [x for x in out.values() if len(x[0]) > 60]                                    # (a hair tie is none)


def strip(P, uv, rows=4):
    """a card -> (rows, 2) points along its two edges from the root to the tip, and their places in the picture"""
    from scipy.spatial import cKDTree
    lo, size = uv.min(0), np.maximum(np.ptp(uv, axis=0), 1e-6)
    at = np.stack(np.meshgrid(np.linspace(0, 1, rows), (0, 1), indexing='ij'), -1)[..., ::-1]           # (across, down)
    d, i = cKDTree((uv - lo) / size * (1, 3)).query(at.reshape(-1, 2) * (1, 3), 4)
    w = 1 / (d + 1e-3) ** 2
    return ((P[i] * w[..., None]).sum(1) / w.sum(1)[:, None]).reshape(rows, 2, 3), (at * size + lo)


def long_hair(every, hair, body, chin, fringe):
    """-> the solid body of the hair (points, triangles), and the strips (points, triangles, places in the picture, picture): the fringe and the ends that show most"""
    from scipy.spatial import cKDTree
    from .thin import thinned
    some = cards(hair)
    deep = lambda uv: (uv[:, 1] - uv[:, 1].min()) / max(np.ptp(uv[:, 1]), 1e-6)
    ends = cKDTree(np.concatenate([P[deep(uv) > .7] for P, uv in some]))
    roots = cKDTree(np.concatenate([P[deep(uv) <= .7] for P, uv in some]))
    low = (every.P[:, 1] < chin) & (ends.query(every.P)[0] < roots.query(every.P)[0])
    p, t = skin(every.P[~low & ~fringe(every.P)], .008, body, soft=9)
    near = cKDTree(p)
    p, t = thinned(p, t, SHEET, np.where(p[:, 1] > chin, 4, 1))                                  # (round on the head)
    of_front = every.P[fringe(every.P)]
    cells = lambda P: set(map(tuple, np.unique(np.floor(P / .012).astype(int), axis=0)))
    front, seen_, sets, parts_ = cells(of_front), set(), [], []
    for P, uv in some:
        hangs = P[:, 1].min() < chin
        at_face = len(cells(P) & front) > 3
        on = deep(uv) > (.5 if hangs and not at_face else -1)
        parts_.append((P[on], uv[on], hangs, 3 if hangs and not at_face else 5 if hangs else 4))
        far = np.ptp(uv[:, 0]) < 1e-3 or (near.query(P[P[:, 1] > chin])[0] > .05).mean() > .4 if (P[:, 1] > chin).any() else False      # single hairs that stand off
        own = P[on]
        sets.append(set() if far else (cells(own) & front) | cells(own[near.query(own)[0] > .012]))             # (on the body of the hair nobody sees them)
    middle = every.P[every.P[:, 1] > chin].mean(0) * (1, 0, 1)
    co, tri, uv, left, todo = [], [], [], STRIPS, list(range(len(some)))
    while todo:
        k = max(todo, key=lambda c: (sum(8 if x in front else 1 for x in sets[c] - seen_), -c))
        todo.remove(k)
        P, at, hangs, rows = parts_[k]
        q, at = strip(P, at, rows)
        new = np.array([x for r in range(len(q) - 1) for x in ((2 * r, 2 * r + 1, 2 * r + 2), (2 * r + 1, 2 * r + 3, 2 * r + 2))])
        q, at = q.reshape(-1, 3), at.reshape(-1, 2)
        away = q[new].mean(1) * (1, 0, 1) - middle
        if (np.cross(q[new[:, 1]] - q[new[:, 0]], q[new[:, 2]] - q[new[:, 0]]) * away).sum() < 0:
            new = new[:, ::-1]
        if hangs:                                               # what hangs free is seen from within too
            new = np.concatenate([new[:, ::-1], new])
        if len(new) > left or not sets[k] - seen_:
            break
        left -= len(new)
        seen_ |= sets[k]
        co.append(q), tri.append(new), uv.append(at)
    order = sorted(range(len(co)), key=lambda k: np.linalg.norm((co[k].mean(0) - middle) * (1, 0, 1)))      # the outer ones are drawn last
    first = np.cumsum([0] + [len(co[k]) for k in order])
    return p, t, (np.concatenate([co[k] for k in order]), np.concatenate([tri[k] + f for k, f in zip(order, first)]), np.concatenate([uv[k] for k in order]), hair[0][6])


def covered(points, near=.008):
    """which points lie under another layer of cloth"""
    from scipy.spatial import cKDTree
    out = np.zeros(len(points.P), bool)
    tree = cKDTree(points.P)
    for at in range(0, len(out), 50000):
        p, n = points.P[at:at + 50000], points.N[at:at + 50000]
        d, i = tree.query(p, 48, distance_upper_bound=near, workers=-1)
        has, i = np.isfinite(d), np.minimum(i, len(out) - 1)
        up = np.einsum('ijk,ik->ij', points.P[i] - p[:, None], n)
        side = np.sqrt(np.maximum(np.where(has, d, 0) ** 2 - up ** 2, 0))
        out[at:at + 50000] = (has & (up > .0008) & (side < .002) & (np.einsum('ijk,ik->ij', points.N[i], n) > .5)).any(1)
    return out


def sheen(points, P, T):
    """012 paints a band of light round long hair: into the colours of its points, where the body of the hair (P, T) turns up"""
    from scipy.spatial import cKDTree
    up = smooth_normals(P, T)[cKDTree(P).query(points.P)[1]][:, 1]
    strand = points.C[:, :3].mean(1, keepdims=True)
    strand = np.clip(strand / max(np.median(strand), 1e-3), .4, 1.8)
    points.C[:, :3] += np.exp(-((up - .5) / .3) ** 2)[:, None] * strand * (.035 + .12 * points.C[:, :3])


def with_strips(body, co, tri, at, picture, H, names):
    """the simple body with the strips of its hair: the part of the picture they show, as a fourth picture with see-through edges"""
    from PIL import Image
    from scipy import ndimage
    from .mesh import Mesh
    high, wide = picture.shape[:2]
    lo, hi = at.min(0), at.max(0)
    x0, x1, y0, y1 = int(lo[0] * wide), int(np.ceil(hi[0] * wide)), int(lo[1] * high), int(np.ceil(hi[1] * high))
    pic = picture[y0:y1, x0:x1].astype(np.float32) / 255
    small = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((256, 256), Image.BOX))
    a = small(pic[..., 3])
    c = np.stack([small(pic[..., i] * pic[..., 3]) for i in range(3)], -1) / np.maximum(a, 1e-3)[..., None]
    c = full(np.where(a[..., None] > .15, c, 0))
    solid = ndimage.grey_closing(ndimage.uniform_filter(a, (5, 1)), (1, 15))                     # 012's locks are solid, only their ends are cut out
    c[..., 3] = (np.clip(solid * 2.5, 0, 1) * 255 + .5).astype(np.uint8)
    at = (at * (wide, high) - (x0, y0)) / (x1 - x0, y1 - y0)
    first, slot = len(body.co), len(body.images)
    out = Mesh(np.r_[body.co, co], np.r_[body.tri, tri + first], np.r_[body.uv, (at * (1, -1) + (0, 1))[tri]], np.r_[body.mat, np.full(len(tri), slot)], body.weights + worn(co, normals_at(co, H), H, names), None, [*body.images, c])
    out.slot_names = {slot: 'soft'}
    return out


def normals_at(co, points):
    from scipy.spatial import cKDTree
    return points.N[cKDTree(points.P).query(co)[1]]


def hanging(lines, before):
    """the strands with their root up where one starts before the face (`before` of its points): strands() takes what lies farther out for the tip, and short fringes came out upside down"""
    wrong = before(lines[:, 0]) & (lines[:, 0, 1] < lines[:, -1, 1])
    return np.where(wrong[:, None, None], lines[:, ::-1], lines)


def tips(P, T):
    """a number for each point of the hair: high at the points of the strands"""
    E, Q = np.unique(np.sort(across(T), 1), axis=0), P
    n = np.maximum(np.bincount(E.ravel(), minlength=len(P)), 1)[:, None]
    for _ in range(25):
        Q = np.stack([np.bincount(E.ravel(), Q[E[:, ::-1].ravel(), i], len(P)) for i in range(3)], 1) / n
    return 1 + 4 * np.clip(((P - Q) * smooth_normals(P, T)).sum(1) / .012, 0, 2)


def strands(hair):
    """the cards of his hair -> of each its middle line from the root to the tip (9, 3)"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    out = []
    for m in hair:
        P, k = np.unique(m[1].round(4), axis=0, return_inverse=True)
        T = k.ravel()[m[2]]
        own = connected_components(coo_matrix((np.ones(3 * len(T)), across(T).T), (len(P),) * 2), False)[1]
        for c in np.unique(own[T[:, 0]]):
            q = P[own == c]
            x = (q - q.mean(0)) @ np.linalg.svd(q - q.mean(0), full_matrices=False)[2][0]
            at = np.linspace(x.min(), x.max(), 9)
            w = np.exp(-((x[:, None] - at) / (np.ptp(x) / 16 + 1e-6)) ** 2)
            out.append((w.T @ q) / w.sum(0)[:, None])
    out = np.array(out)
    middle, crown = np.percentile(out[:, 4], 50, 0), out.reshape(-1, 3).max(0) * (0, 1, 0) + np.percentile(out[:, 4], 50, 0) * (1, 0, 1)
    far = lambda p: np.linalg.norm(p - middle, axis=1) + .5 * np.linalg.norm(p - crown, axis=1)
    back = far(out[:, 0]) > far(out[:, -1])
    out[back] = out[back, ::-1]
    return out


def locks(lines, P, T, many, apart, long=.075):
    """012's way with such hair: pointed locks on the shell (P, T), three sides, a bend and a foot each, along the strands that stand out most -> (points, triangles)"""
    from scipy.spatial import cKDTree
    N, tree = smooth_normals(P, T), cKDTree(P)
    i = tree.query(lines[:, -1])[1]
    out = ((lines[:, -1] - P[i]) * N[i]).sum(1)
    chosen = []
    for k in np.argsort(-out, kind='stable'):
        if len(chosen) < many and all(np.linalg.norm(lines[k, -1] - lines[c, -1]) > apart for c in chosen):
            chosen.append(k)
    co, tri = [], []
    for k in chosen:
        L = lines[k]
        rest = np.r_[np.cumsum(np.linalg.norm(np.diff(L, axis=0), axis=1)[::-1])[::-1], 0]       # to the tip
        at = lambda d: np.stack([np.interp(-d, -rest, L[:, i]) for i in range(3)])
        size = min(rest[0], long)
        tip, bend, foot = at(0) + (at(0) - at(size * .2)) * .2, at(size * .5), at(size)
        n = N[tree.query(foot)[1]]
        foot = foot - n * .006
        ring = []
        for q, way, wide in ((foot, bend - foot, .30), (bend, tip - foot, .20)):
            side = np.cross(way, n)
            side *= size * wide / max(np.linalg.norm(side), 1e-9)
            up = np.cross(side, way)
            up *= size * wide * .7 / max(np.linalg.norm(up), 1e-9)
            ring += [q - side, q + up, q + side]
        first = 7 * len(tri)
        co.append(np.array(ring + [tip]))
        new = [t for a in range(3) for b in [(a + 1) % 3] for t in ((a, b, a + 3), (b, b + 3, a + 3), (a + 3, b + 3, 6))]
        new = np.array([*new, (2, 1, 0)])
        if (normals(co[-1], new)[2] * (co[-1][new[2]].mean(0) - np.mean(ring[3:], 0))).sum() < 0:
            new = new[:, ::-1]
        tri.append(new + first)
    return np.concatenate(co), np.concatenate(tri)


def whole(P, T, least=10):
    """without loose scraps (what is left of a cord)"""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    own = connected_components(coo_matrix((np.ones(3 * len(T)), across(T).T), (len(P),) * 2), False)[1][T[:, 0]]
    u, T = np.unique(T[np.bincount(own)[own] >= least], return_inverse=True)
    return P[u], T.reshape(-1, 3)


def blade(points, thinned, want):
    """a weapon standing in x and y as its outline, both sides rising to the middle: for the arms of the ring, of which the outline is all that is seen -> (points, triangles)"""
    from scipy import ndimage
    lo, high = points.min(0), np.ptp(points[:, 1])
    step = high / 170
    size = np.ceil(np.ptp(points[:, :2], axis=0) / step).astype(int) + 5
    on = np.zeros(size, bool)
    on[tuple(((points[:, :2] - lo[:2]) / step + 2).astype(int).T)] = True
    on = ndimage.binary_closing(np.pad(on, 5), np.ones((3, 9)))[5:-5, 5:-5]
    label, n = ndimage.label(~on)
    on |= np.isin(label, np.flatnonzero(np.bincount(label.ravel()) < 30))                  # (small holes are not worth their triangles)
    cells = np.argwhere(on)
    corner = np.stack([cells, cells + (1, 0), cells + (1, 1), cells + (0, 1)], 1)
    P, k = np.unique(corner.reshape(-1, 2), axis=0, return_inverse=True)
    k = k.reshape(-1, 4)
    T = np.concatenate([k[:, [0, 1, 2]], k[:, [0, 2, 3]]])
    deep = ndimage.distance_transform_edt(np.pad(on, 1))
    rise = np.min([deep[tuple((P + d).T)] for d in ((0, 0), (0, 1), (1, 0), (1, 1))], 0) * step * .8
    E, count = np.unique(np.sort(across(T), 1), axis=0, return_counts=True)
    E, P = E[count == 1], P * 1.
    n = np.maximum(np.bincount(E.ravel(), minlength=len(P)), 1)[:, None]
    rim = np.bincount(E.ravel(), minlength=len(P)) > 0
    for f in (.5, .5, -.52, .5, -.52):                                                     # the outline without the grid's steps
        P[rim] += f * (np.stack([np.bincount(E.ravel(), P[E[:, ::-1].ravel(), i], len(P)) for i in range(2)], 1) / n - P)[rim]
    P = np.c_[(P - 2) * step + lo[:2], np.minimum(rise, np.ptp(points[:, 2]) / 2)]
    P, T = whole(*thinned(P, T, want // 2), 3)
    middle = (points[:, 2].min() + points[:, 2].max()) / 2
    return np.concatenate([P + (0, 0, middle), P * (1, 1, -1) + (0, 0, middle)]), np.concatenate([T, T[:, ::-1] + len(P)])


def ring(meshes, names, thinned, facets, armring):
    """the arms of EX Mode, each on its bone"""
    from .mesh import Mesh
    main = [m[4][np.arange(len(m[4])), m[5].argmax(1)] for m in meshes]
    co, tri, uv, weights = [], [], [], []
    for b in np.unique(np.concatenate(main)):
        its = [(*m[:2], m[2][own[m[2][:, 0]] == b], *m[3:]) for m, own in zip(meshes, main)]
        its = [m for m in its if len(m[2])]
        Q, U = blade(cloud(its, .008).P, thinned, ARM)
        light = facets(Q, U)[0]
        k = np.abs(light[:, None] / light.max() * armring.LIGHTS[-1] - armring.LIGHTS).argmin(1)
        tri.append(U + sum(map(len, co)))
        co.append(Q), weights.extend([{names[b]: 1.}] * len(Q))
        uv.append(np.repeat(((k + .5) / 4)[:, None, None] * (1, 0) + (0, .5), 3, 1))
    pic = np.zeros((8, 16, 4), np.uint8)
    for i, k in enumerate(armring.LIGHTS):
        pic[:, 4 * i:4 * i + 4] = (*np.clip(armring.ICE * k * 255, 0, 255), 255)
    return Mesh(np.concatenate(co), np.concatenate(tri), np.concatenate(uv), None, weights, None, [pic])


def creature(path, textures):
    """the simple one of a model that is all one body and has no face to move (Angelo, ntmod/companion.py)"""
    from .mesh import Mesh
    from .thin import thinned
    src = Source(path, textures)
    A = cloud(src.meshes(0), .0025)
    P, T = skin(A.P, .006, soft=3)
    P, T = whole(*thinned(P, T, CREATURE, np.where(P[:, 2] > P[:, 2].max() - .2 * np.ptp(P[:, 2]), 5, 1)))          # (the head)
    spots, = spread([(P, T)], 256, 256)
    pic = full(paint(P, T, spots, np.zeros((256, 256, 3)), A))
    body = Mesh(P, T, laid(spots), None, worn(P, smooth_normals(P, T), A, src.names), None, [pic])
    return pruned(rewritten(src.data, {0: body}).to_bytes())


def rewritten(data, parts):
    """-> the NT model `data` with these parts (charmod_gmo.Model)"""
    import charmod_gmo as G
    from dfx.chunks import BONE
    from . import armring
    from .body import write_parts
    was = G.Model(data)
    glow = {k: was.mats[was.part_materials(k)[0]].first(0x8085).payload for k in parts}
    out = G.Model(write_parts(data, parts, 'simple'))
    for m in out.mats:
        if m.name.startswith('simple'):
            m.first(0x8085).payload = glow[int(m.name.split('_')[1])]
    offsets = lambda m: next((c for b in m.mm.children if b.type == BONE and b.name == armring.DRAW for c in b.children if c.type == 0x8045), None)
    if offsets(was):
        size, off = offsets(was).payload[4:68], offsets(out)     # the ring's arms are stored smaller than they are (armring.add), alike for all
        off.payload = off.payload[:4] + size * ((len(off.payload) - 4) // 64)
    return out


def finished(data, parts, retail, sheet, places):
    """the NT model `data` with these parts, its own meshes and pictures gone, and 012's animation of the face"""
    import copy
    import charmod_gim as gim
    import charmod_gmo as G
    from . import face
    out = rewritten(data, parts)
    own = G.Model(retail)
    groups = face._groups(own.mm)
    target, source = face._base(groups[0]['tex']), groups[0]['source_name']
    names = [face._base(face._tex_name(t)) for t in out.texs]
    s = names.index(face._base(source))
    h = next(i for i, t in enumerate(out.texs) if face._tex_name(t).startswith('simple_0_0'))
    for i, t in enumerate(out.texs):                            # (no other one may have the name the animation looks for)
        if names[i] == target:
            t.children[0].payload = face._str_leaf('old.tga')
    out.texs[h].children[0].payload = face._str_leaf(target + '.tga')
    # the game copies cells by their colour numbers: both pictures on one palette
    head = parts[0].images[0]
    cells = full(sheet)
    both = np.concatenate([head, np.tile(cells, (1, head.shape[1] // cells.shape[1], 1))])
    idx, pal = gim._quantize(both)
    out.set_texture_image(h, gim.wrap_for_gmo(gim.encode_indexed(np.ascontiguousarray(idx[:head.shape[0]]), pal)))
    out.set_texture_image(s, gim.wrap_for_gmo(gim.encode_indexed(np.ascontiguousarray(idx[head.shape[0]:, :cells.shape[1]]), pal)))
    for g in groups:
        g['target'].payload = face._str_leaf('target:' + g['tex'], struct.pack('<4I', *places[g['label']]) + g['target_rest'])
    anm = lambda mm: next(c for c in mm.children if c.type == 0x0F and c.name == 'TexAnm')
    out.mm.children[out.mm.children.index(anm(out.mm))] = copy.deepcopy(anm(own.mm))
    return pruned(out.to_bytes(), (face._tex_name(out.texs[s]),))


def begin(pool, built, disc, code, world=False):
    """the shapes of the simple model of each outfit of the package `built`, each in a process of `pool` (None: here) -> {file name: what waits for them}. world: that of the world map too"""
    import re
    from . import side
    obj = os.path.join(built, 'install', 'obj')
    names = [n for n in sorted(os.listdir(obj)) if re.fullmatch(r'p_%s_\dp%s\.gmo' % (code, '(_w)?' if world else ''), n)]
    return {n: side.start(pool, shapes, os.path.join(obj, n), os.path.join(built, 'install', 'textures'), bytes(disc.read('obj/p_%s_1p%s.gmo' % (code, '_w' * n.endswith('_w.gmo'))))) for n in names}


def write(built, begun, models):
    """begun: begin()'s -> the simple models in the folder `models`, with the motions those of the package have now"""
    os.makedirs(models, exist_ok=True)
    for n, wait in begun.items():
        data = finished(open(os.path.join(built, 'install', 'obj', n), 'rb').read(), *wait())
        with open(os.path.join(models, n), 'wb') as f:
            f.write(data)
    obj = os.path.join(built, 'install', 'obj')
    others = [n for n in sorted(os.listdir(obj)) if n.startswith('w_') and n.endswith('.gmo')]
    for n in others:                                            # his companion
        with open(os.path.join(models, n), 'wb') as f:
            f.write(creature(os.path.join(obj, n), os.path.join(built, 'install', 'textures')))
    return [*begun, *others]


def stand_ins(built, begun, code):
    """nt_fighter.py's last step, for the models as they are now (begun: begin()'s, the world map's too): his far stand-ins (.lod), and share/, what the game sends for a match to a player who does not have him"""
    import tempfile
    import model_lod
    import netpack
    with tempfile.TemporaryDirectory(dir=built) as models:
        names = write(built, begun, models)
        netpack.share(built, models, code)
        for n in names:
            if n.endswith('_w.gmo'):
                continue
            hd, simple = os.path.join(built, 'install', 'obj', n), os.path.join(models, n)
            with open(hd[:-4] + '.lod', 'wb') as f:
                f.write(model_lod.build(hd, simple)[0])


def package(built, disc, code, out, pool=None):
    """the fighter for a player without the NT mod: his moves, sounds and menu pictures as they are, the simple models, and nothing only NT's model needs. It is made of NT's data all the same:
    whether it may go to another player is the user's to say (docs/nt-moves.md)"""
    from . import colours
    from .body import Character
    import texpack_id
    shutil.copytree(built, out, ignore=lambda folder, names: [n for n in names if n in ('scenes', 'fx_shaders', 'share') or n.endswith(('.face', '.lod'))])
    colours.remove(out)
    obj = os.path.join(out, 'install', 'obj')
    for n in write(built, begin(pool, built, disc, code, True), obj):
        for t in Character.load(open(os.path.join(built, 'install', 'obj', n), 'rb').read()).textures:     # the sharp pictures of NT's model
            g = t.gim[4:] if t.gim[4:8] == b'MIG.' and t.gim[:4] != b'MIG.' else t.gim
            path = os.path.join(out, 'install', 'textures', '%016x.png' % texpack_id.gim_id(g)[0])
            if os.path.exists(path):
                os.remove(path)
        if os.path.exists(a := os.path.join(obj, n[:-4] + '_a.gmo')):
            shutil.copy(os.path.join(obj, n), a)


def main():
    import argparse
    import re
    import charmod
    from concurrent.futures import ProcessPoolExecutor
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('package')
    a.add_argument('disc')
    a.add_argument('--out', help='make the package without NT\'s model here (default: write the stand-ins into PACKAGE)')
    a = a.parse_args()
    code = re.search(r'"code": "(\w+)"', open(os.path.join(a.package, 'mod.json')).read())[1]
    from . import fighters
    charmod.Disc.like = {f['code']: f['like'][0] for f in fighters.FIGHTERS.values()}
    disc = charmod.Disc(a.disc)
    with ProcessPoolExecutor(3) as pool:
        if a.out:
            package(a.package, disc, code, a.out, pool)
        else:
            stand_ins(a.package, begin(pool, a.package, disc, code, True), code)


if __name__ == '__main__':
    main()
