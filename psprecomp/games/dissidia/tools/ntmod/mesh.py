"""A triangle mesh as numpy arrays: what the build steps pass between them.

Coordinates are Blender's world frame (Z up, front = -Y, the character's left = +X), the frame the add-on's fitting
works in: a G1M (Y up) and a GMO (Y up) both map into it by (x, y, z) -> (x, -z, y) (to_world / from_world).

  co       (n, 3) float   vertex positions
  tri      (m, 3) int     vertex indices per triangle (counter-clockwise from the front)
  uv       (m, 3, 2)      per-corner UVs, Blender orientation (v up)
  mat      (m,) int       material slot per triangle
  weights  [n] {bone name: weight}
  attrs    {name: (n, ...) array}  per-vertex tags (part, lid, lash, ...)
  images   [slot] RGBA uint8 array (h, w, 4), row 0 = top; None = flat white
  cutout   [slot] bool: the picture's alpha is opacity
"""
import numpy as np


def to_world(p):
    p = np.asarray(p, np.float64)
    return np.stack([p[..., 0], -p[..., 2], p[..., 1]], -1)


def from_world(p):
    p = np.asarray(p, np.float64)
    return np.stack([p[..., 0], p[..., 2], -p[..., 1]], -1)


class Mesh:
    def __init__(self, co, tri, uv, mat=None, weights=None, attrs=None, images=None, cutout=None):
        self.co = np.asarray(co, np.float64)
        self.tri = np.asarray(tri, np.int64).reshape(-1, 3)
        self.uv = np.asarray(uv, np.float64).reshape(-1, 3, 2)
        self.mat = np.zeros(len(self.tri), np.int64) if mat is None else np.asarray(mat, np.int64)
        self.weights = weights if weights is not None else [dict() for _ in range(len(self.co))]
        self.attrs = dict(attrs or {})
        self.images = list(images or [None])
        self.cutout = list(cutout or [False] * len(self.images))

    def __len__(self):
        return len(self.co)

    def copy(self):
        m = Mesh(self.co.copy(), self.tri.copy(), self.uv.copy(), self.mat.copy(), [dict(w) for w in self.weights],
                 {k: v.copy() for k, v in self.attrs.items()}, list(self.images), list(self.cutout))
        if hasattr(self, 'slot_names'):
            m.slot_names = dict(self.slot_names)
        return m

    def attr(self, name, default=0, shape=()):
        if name not in self.attrs:
            self.attrs[name] = np.full((len(self.co),) + tuple(shape), default,
                                       np.float64 if isinstance(default, float) else np.int64)
        return self.attrs[name]

    def vertex_uv(self):
        """one UV per vertex (the mean of its corners)"""
        acc = np.zeros((len(self.co), 2)); cnt = np.zeros(len(self.co))
        np.add.at(acc, self.tri.reshape(-1), self.uv.reshape(-1, 2))
        np.add.at(cnt, self.tri.reshape(-1), 1)
        return acc / np.maximum(cnt, 1)[:, None]

    def boundary_vertices(self):
        """vertices on an edge only one triangle uses"""
        e = np.sort(np.concatenate([self.tri[:, [0, 1]], self.tri[:, [1, 2]], self.tri[:, [2, 0]]]), 1)
        u, c = np.unique(e, axis=0, return_counts=True)
        out = np.zeros(len(self.co), bool)
        out[u[c == 1].ravel()] = True
        return out

    def vertex_normals(self):
        a, b, c = (self.co[self.tri[:, k]] for k in range(3))
        fn = np.cross(b - a, c - a)
        n = np.zeros_like(self.co)
        for k in range(3):
            np.add.at(n, self.tri[:, k], fn)
        return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)

    def has_back(self):
        """per triangle: the mesh also has it with the same corners (positions and UVs), turned the other way"""
        key = np.concatenate([self.co[self.tri], self.uv], 2).round(5) + 0.0          # (+ 0.0: no -0)
        ids = np.unique(key.reshape(-1, 5), axis=0, return_inverse=True)[1].reshape(-1, 3)
        turn = lambda t: t[np.arange(len(t))[:, None], (t.argmin(1)[:, None] + np.arange(3)) % 3]
        have = set(map(tuple, turn(ids).tolist()))
        return np.fromiter((t in have for t in map(tuple, turn(ids[:, ::-1]).tolist())), bool, len(ids))

    def drop_repeats(self, solid):
        """triangles (of the bool mask `solid`: opaque ones) that are there twice go: same corners, UVs, weights and slot, same
        way round. A see-through one stays: drawn twice it is denser. -> how many"""
        ws = {}
        wid = np.array([ws.setdefault(tuple(sorted((b, round(x, 2)) for b, x in w.items() if x >= 0.005)), len(ws)) for w in self.weights])
        key = np.concatenate([self.co[self.tri], self.uv, wid[self.tri][..., None], np.broadcast_to(self.mat[:, None, None], (len(self.tri), 3, 1))], 2)
        ids = np.unique(key.round(5).reshape(-1, 7) + 0.0, axis=0, return_inverse=True)[1].reshape(-1, 3)
        ids = ids[np.arange(len(ids))[:, None], (ids.argmin(1)[:, None] + np.arange(3)) % 3]
        keep = ~solid
        keep[np.unique(ids, axis=0, return_index=True)[1]] = True
        self.tri, self.uv, self.mat = self.tri[keep], self.uv[keep], self.mat[keep]
        return int((~keep).sum())

    def double_sided(self, verts, tag=None, skip=None):
        """every triangle whose corners are all in `verts` (bool mask) gets a reversed copy (the game culls back
        faces). tag None: the copy shares the vertices (thin cards: lashes). tag 'name': the copy gets its own vertices,
        marked 1 in attrs[name], so a later step can draw the copies apart (build._eyelid_material: after the rest).
        skip: triangles (bool mask) that get no copy"""
        sel = verts[self.tri].all(1)
        if skip is not None:
            sel &= ~skip
        if tag is not None and sel.any():
            used = np.unique(self.tri[sel])
            remap = np.full(len(self.co), -1, np.int64)
            remap[used] = len(self.co) + np.arange(len(used))
            self.attr(tag)
            self.co = np.concatenate([self.co, self.co[used]])
            self.weights = self.weights + [dict(self.weights[i]) for i in used]
            for k, v in list(self.attrs.items()):
                self.attrs[k] = np.concatenate([v, v[used]])
            self.attrs[tag][len(self.co) - len(used):] = 1
            back = remap[self.tri[sel]][:, ::-1]
            self.tri = np.concatenate([self.tri, back])
        else:
            self.tri = np.concatenate([self.tri, self.tri[sel][:, ::-1]])
        self.uv = np.concatenate([self.uv, self.uv[sel][:, ::-1]])
        self.mat = np.concatenate([self.mat, self.mat[sel]])
        return int(sel.sum())

    @staticmethod
    def join(meshes):
        """one mesh; material slots are concatenated in order (slot k of the i-th mesh -> its own slot)"""
        co, tri, uv, mat, wts, imgs, cut = [], [], [], [], [], [], []
        keys = set().union(*(m.attrs for m in meshes))
        attrs = {k: [] for k in keys}
        off = slot = 0
        for m in meshes:
            co.append(m.co); tri.append(m.tri + off); uv.append(m.uv); mat.append(m.mat + slot)
            wts += m.weights; imgs += m.images; cut += m.cutout
            for k in keys:
                if k in m.attrs:
                    attrs[k].append(m.attrs[k])
                else:
                    ref = next(x.attrs[k] for x in meshes if k in x.attrs)
                    attrs[k].append(np.zeros((len(m.co),) + ref.shape[1:], ref.dtype))
            off += len(m.co); slot += len(m.images)
        return Mesh(np.concatenate(co), np.concatenate(tri), np.concatenate(uv), np.concatenate(mat), wts,
                    {k: np.concatenate(v) for k, v in attrs.items()}, imgs, cut)
