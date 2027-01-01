"""Noctis turns to crystal in his HP attacks and warps: a white outline round all of him, on a draw bone the timelines show for that time (0x011B).
The outline is his body once more, a little larger, with its sides turned over: the game draws no back faces, so only its far side is seen, past his edges."""
import os
import struct

import numpy as np

DRAW, THICK, SIDES, GRID = 'wep2', .012, 9000, .006                                      # a part of the model he was made after that he has no use for; m; triangles
LIGHT = (.86, .93, 1., 1.)                                                   # the light of its own the material has


def shell(P, T, thick):
    """points, triangles -> the points moved outwards, the triangles turned over"""
    N = np.zeros_like(P)
    face = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for j in range(3):
        np.add.at(N, T[:, j], face)
    return P + thick * N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12), T[:, ::-1]


def body(ch, part=0):
    """a part of the model (0: his body) -> points, triangles, [{bone: weight}]"""
    P, T, W, n = [], [], [], 0
    names = [b.name for b in ch.bones]
    for i in range(len(ch.parts[part].meshes)):
        for g in ch.mesh_geometry(part, i):
            tri = np.asarray(g['tris']).reshape(-1, 3)
            P.append(g['positions'][:, :3]), T.append(tri + n)
            w = np.asarray(g['weights'], float)
            bones = [names[b if isinstance(b, (int, np.integer)) else b & 0xFFF] for b in g['bone_ids']]
            W += [{b: x for b, x in zip(bones, row) if x > .004} for row in w]
            n += len(P[-1])
    return np.concatenate(P), np.concatenate(T), W


def outer(P, T, W, bones, near):
    """the triangles without linings, the other side of a sheet and what lies under clothes: those with one within `near` that looks the other way and further from the bone they hang on"""
    from scipy.spatial import cKDTree
    at = np.array([bones[max(w, key=w.get)] for w in W])[T[:, 0]]
    mid, N = P[T].mean(1), np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    out = ((mid - at) * N).sum(1)
    far, i = cKDTree(mid).query(mid, 24, distance_upper_bound=near)
    i = np.where(np.isfinite(far), i, np.arange(len(T))[:, None])
    return T[~((np.einsum('ij,ikj->ik', N, N[i]) < -.5) & (out[i] > out[:, None])).any(1)]


def add(data, metre=1.):
    """a finished model -> the same with the outline. metre: the model's units a metre"""
    from dfx.chunks import MATERIAL
    from dfx.encode import bind_worlds, normalised
    from scipy.spatial import cKDTree
    from .body import Character, add_part
    from .mesh import Mesh
    from .thin import thinned
    ch = Character.load(data)
    P, T, W = body(ch)
    grid, at = np.unique(np.rint(P / (GRID * metre)), axis=0, return_inverse=True)      # (a first, coarse step: NT's body has 240,000)
    grid, T = grid * GRID * metre, at.ravel()[T]
    T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
    first = np.unique(at.ravel(), return_index=True)[1]
    worlds = [normalised(m) for m in bind_worlds(ch)]
    T = outer(grid, T, [W[i] for i in first], {b.name: worlds[i][:3, 3] for i, b in enumerate(ch.bones)}, .02 * metre)
    Q, U = thinned(grid, T, SIDES)
    near = cKDTree(P).query(Q)[1]
    Q, U = shell(Q, U, THICK * metre)
    white = np.full((8, 8, 4), 255, np.uint8)
    one = Mesh(Q, U, np.full((len(U), 3, 2), .5), None, [W[i] for i in near], None, [white])
    ch = Character.load(add_part(data, next(b.draw_part for b in ch.bones if b.name == DRAW), one, 'crystal'))
    for m in ch.mesh_model.find(MATERIAL):
        if m.name.startswith('crystal'):
            for c in m.children:
                if c.type == 0x8085:
                    c.payload = struct.pack('<4f', *LIGHT)
    return ch.gmo.to_bytes()


def write(f, built):
    """the outline in every outfit of a built package -> its draw bone"""
    from .armring import put
    from .body import Character
    for x in ('2p', '3p', '4p', '1p'):
        path = os.path.join(built, 'install', 'obj', 'p_%s_%s.gmo' % (f['code'], x))
        if os.path.exists(path):
            data = open(path, 'rb').read()
            put(path, add(data))
    return [b.name for b in Character.load(data).bones].index(DRAW)
