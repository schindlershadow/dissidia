"""Layers that lie on each other in NT's own model (skin under a vest, a shirt under a belt, an arm under its band) stay in
that order on 012's skeleton: `cover` finds who covers whom in NT's shape, `settle` gives both the same weights there."""
import numpy as np

from . import gpu
from .motion import bind_rest, places, worlds

REACH = 0.03      # m: layers further apart than this move on their own


def _seams(co):
    """vertices at one place (texture seams, part borders) as one: -> (first of each, place of each vertex)"""
    _, first, inv = np.unique(np.round(co / (1e-6 * np.ptp(co, axis=0).max())).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    return first, inv.ravel()


def _normals(co, tri, inv, n):
    f = np.cross(co[tri[:, 1]] - co[tri[:, 0]], co[tri[:, 2]] - co[tri[:, 0]])
    s = np.stack([sum(np.bincount(inv[tri[:, k]], f[:, x], n) for k in range(3)) for x in range(3)], 1)
    return (s / np.maximum(np.linalg.norm(s, axis=1, keepdims=True), 1e-30))[inv], f


def _solid(mesh, ti, sh):
    """is the picture opaque where triangle ti is met (corner shares sh)"""
    uv = (mesh.uv[ti] * sh[..., None]).sum(1) % 1
    out = np.ones(len(ti), bool)
    for s in np.unique(mesh.mat[ti]):
        im = mesh.images[s]
        if mesh.cutout[s] and im is not None and im.shape[-1] == 4:
            q = mesh.mat[ti] == s
            h, w = im.shape[:2]
            out[q] = im[np.minimum(((1 - uv[q, 1]) * h).astype(int), h - 1), np.minimum((uv[q, 0] * w).astype(int), w - 1), 3] > 127
    return out


def _nearest(co, tri, fn, n, p, sg, t, has, r):
    """from p along sg * n: the nearest of the triangles t (where has) that faces as n does -> distance, triangle, corner shares"""
    A = co[tri[t]]; N = sg * n[:, None]
    e1, e2 = A[:, :, 1] - A[:, :, 0], A[:, :, 2] - A[:, :, 0]
    h = np.cross(np.broadcast_to(N, e2.shape), e2); a = (e1 * h).sum(-1); a = np.where(np.abs(a) < 1e-30, np.nan, a)
    s = p[:, None] - A[:, :, 0]; q = np.cross(s, e1)
    u, v, g = (s * h).sum(-1) / a, (N * q).sum(-1) / a, (e2 * q).sum(-1) / a
    g = np.where(has & (u > -.01) & (v > -.01) & (u + v < 1.01) & (g > 1e-3 * r) & (g < r) & ((fn[t] * n[:, None]).sum(-1) > 0), g, np.inf)
    x = g.argmin(1); R = np.arange(len(p))
    return g[R, x], t[R, x], np.stack([1 - u - v, u, v], -1)[R, x]


def cover(mesh, skip, height=1.75, apart=()):
    """in NT's own shape: from each vertex along its normal, out and in, the first solid triangle of another part that faces the
    same way within REACH. skip: vertices that take no part (face, hair, lids).
    apart: parts whose big pieces count as parts of their own (Noctis' coat and the shirt under it are one). -> dict(v, tri, sh (corner shares), gap (share
    of REACH), out (True: the triangle covers the vertex))"""
    from scipy.spatial import cKDTree
    co, tri, part = mesh.co, mesh.tri, np.asarray(mesh.attrs['part'])
    H = np.ptp(co[:, 2]); r = REACH * H / height
    first, inv = _seams(co)
    n, fn = _normals(co, tri, inv, len(first))
    skip = skip | (mesh.attrs['back'] > 0) if 'back' in mesh.attrs else skip
    if len(apart):
        from .build import _islands
        t = tri[np.isin(part[tri[:, 0]], list(apart))]
        lab, part = _islands(inv[t], len(first)), part.copy()
        for k, q in enumerate(q for q in np.unique(lab) if (lab == q).sum() > 1000):
            part[t[lab == q]] = 1000 + k
    ok_t = ~skip[tri].any(1) & (np.linalg.norm(fn, axis=1) > 0)
    use = np.unique(tri[ok_t])
    mid = co.mean(0); corners = co[tri] - mid if gpu.device() else None
    best = np.full((2, len(co)), np.inf); bt = np.full((2, len(co)), -1); bs = np.zeros((2, len(co), 3))
    for b in np.unique(part[tri[ok_t, 0]]):
        ts = np.flatnonzero(ok_t & (part[tri[:, 0]] == b))
        lo, hi = co[tri[ts]].min((0, 1)) - r, co[tri[ts]].max((0, 1)) + r
        vs = use[(part[use] != b) & ((co[use] > lo) & (co[use] < hi)).all(1)]
        if not len(vs):
            continue
        e = np.linalg.norm(co[tri[ts]] - np.roll(co[tri[ts]], 1, 1), axis=2).max(1)       # big triangles: several points each
        k = np.ceil(e / (0.5 * r)).clip(1, 24).astype(int); P, own = [], []
        for q in np.unique(k):
            i, j = [x.ravel() for x in np.meshgrid(np.arange(q), np.arange(q))]
            i, j = i[i + j < q], j[i + j < q]
            s = np.stack([i + 1 / 3, j + 1 / 3, q - i - j - 2 / 3], 1) / q
            P.append(np.einsum('sk,nkj->nsj', s, co[tri[ts[k == q]]]).reshape(-1, 3)); own.append(np.repeat(ts[k == q], len(s)))
        tree, own = cKDTree(np.concatenate(P)), np.concatenate(own)
        m = min(32, len(own))
        for z in np.array_split(vs, len(vs) // 8000 + 1):
            for side, sg in ((0, 1.0), (1, -1.0)):
                d, j = tree.query(co[z] + sg * n[z] * r * 0.5, k=m, distance_upper_bound=r)
                j = j.reshape(len(z), m); has = j < len(own); t = own[np.where(has, j, 0)]
                got = gpu.hits(co[z] - mid, sg * n[z], sg, np.where(has, t, -1), corners, r)
                if got:
                    g, x, u, v = got; tt, sh = t[np.arange(len(z)), x], np.stack([1 - u - v, u, v], -1)
                else:
                    g, tt, sh = _nearest(co, tri, fn, n[z], co[z], sg, t, has, r)
                new = np.flatnonzero(g < best[side, z])
                if len(new):
                    tt, sh = tt[new], sh[new]
                    good = _solid(mesh, tt, sh); new, tt, sh = new[good], tt[good], sh[good]
                    best[side, z[new]], bt[side, z[new]], bs[side, z[new]] = g[new], tt, sh
    s, v = np.nonzero(bt >= 0)
    return dict(v=v, tri=bt[s, v], sh=bs[s, v], gap=best[s, v] / r, out=s == 0)


def _poses(ch, most=60):
    """the motions' frames to look at: a few of each, evenly over all of them; the first is the idle"""
    ps = [(x, f) for x in ch.motions for f in ([x.frame_start] if x.frame_end - x.frame_start < 8 else np.linspace(x.frame_start, x.frame_end, 4))]
    return ps if len(ps) <= most else [ps[i] for i in np.unique(np.linspace(0, len(ps) - 1, most).astype(int))]


def through(ch, co, tri, M, c, inv, n, poses=None):
    """per contact of `cover`: how deep (m) the inner layer stands out of the outer one, in the worst pose. co: GMO space, M: (n,
    bones) weights per place"""
    rest = bind_rest(ch); first = np.zeros(n, int); first[inv] = np.arange(len(inv)); sg = np.where(c['out'], 1.0, -1.0)
    tu, ti = np.unique(c['tri'], return_inverse=True); t = inv[tri[tu]]
    use, x = np.unique(np.r_[inv[c['v']], t.ravel()], return_inverse=True)            # only the places the contacts need
    vi, t = x[:len(c['v'])], x[len(c['v']):].reshape(-1, 3); ct = t[ti]
    D = M[use].astype(np.float32); h = np.c_[co[first[use]], np.ones(len(use))].astype(np.float32); deep = np.full(len(vi), -1.0)
    X = np.stack([(worlds(ch, mo, f) @ rest)[:, :3] for mo, f in poses or _poses(ch)]).astype(np.float32)
    got = gpu.depth(D, h, X, vi, ct, c['sh'], sg)
    if got is not None:
        return got
    for X in X.reshape(len(X), len(ch.bones), 12):
        p = np.einsum('nij,nj->ni', (D @ X).reshape(-1, 3, 4), h)
        nf = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])[ti]
        nf = nf / np.maximum(np.linalg.norm(nf, axis=1, keepdims=True), 1e-12)
        o = (p[ct] * c['sh'][..., None]).sum(1); deep = np.maximum(deep, -sg * ((o - p[vi]) * nf).sum(1))
    return deep


def settle(ch, co, tri, W, c, still, loose, log=print, radius=0.06, hold=40.0, keep=8):
    """W ([{bone: weight}]) and co (GMO space) changed in place. NT moves helper bones 012 does not have, so the skin and the
    clothes on it, folded onto 012's bones each by itself, parted in motion: skin stood out of vests, bands sank into arms.
    Both sides of a contact are pulled to one set of weights, the change spread `radius` m over each part. still: vertices
    that keep theirs (face, hands); loose(bone): one the game swings (a skirt over the legs is no contact)."""
    import scipy.sparse as sp
    from scipy.sparse.linalg import splu
    names = [b.name for b in ch.bones]; idx = {b: i for i, b in enumerate(names)}
    first, inv = places(co, W); n = len(first)
    M = np.zeros((n, len(names)))
    for i, w in enumerate(W):
        for b, x in w.items():
            if b in idx:
                M[inv[i], idx[b]] += x
    M /= np.maximum(M.sum(1, keepdims=True), 1e-12)
    t = inv[tri]; P = co[first]
    swing = M[:, [i for i, b in enumerate(names) if loose(b)]].sum(1)
    hand = M[:, [i for i, b in enumerate(names) if '_fing' in b or b.endswith('_hand')]].sum(1)
    head = M[:, [i for i, b in enumerate(names) if b == 'head']].sum(1)
    fix = (hand > .5) | (head > .9); fix[inv[still]] = True   # (helmets and crests bent towards the collars they touch)
    vi, ct = inv[c['v']], t[c['tri']]
    side = M @ np.array([1.0 if b.startswith('l_') else -1.0 if b.startswith('r_') else 0.0 for b in names])
    on = ~(fix[vi] & fix[ct].all(1)) & (np.abs(side[vi] - side[ct].mean(1)) < .6)   # (legs that touch at rest are no layers: the trousers tore)
    on &= np.abs(head[vi] - head[ct].mean(1)) < .6           # (nor is a turban's tail on the neckerchief)
    alike = np.minimum(M[vi], (M[ct] * c['sh'][..., None]).sum(1)).sum(1)
    s0, s1 = swing[vi] > .3, swing[ct].max(1) > .3
    both = s0 & s1 & (c['gap'] < .4) & (alike > .4)          # a cape and its own lining; other cloth that swings hangs free
    on &= both | ~(s0 | s1)
    free = np.zeros(n, bool); free[vi[on & both]] = True; free[ct[on & both].ravel()] = True
    fix |= (swing > .3) & ~free
    c = {k: v[on] for k, v in c.items()}; vi, ct = vi[on], ct[on]
    if not len(vi):
        return
    before = through(ch, co, tri, M, c, inv, n)
    # areas, edges (each part spreads by itself: places shared by two parts join them)
    g = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 2] != t[:, 0])]
    A = np.linalg.norm(np.cross(P[g[:, 1]] - P[g[:, 0]], P[g[:, 2]] - P[g[:, 0]]), axis=1) / 6
    area = np.bincount(g.ravel(), np.repeat(A, 3), n) + 1e-7
    e = np.sort(np.concatenate([g[:, [0, 1]], g[:, [1, 2]], g[:, [2, 0]]]), 1); ea = np.tile(A, 3)
    e, q = np.unique(e, axis=0, return_inverse=True); ea = np.bincount(q.ravel(), ea)
    w = radius ** 2 * ea / np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1).clip(1e-3) ** 2
    L = sp.coo_matrix((np.r_[-w, -w], (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(n, n)).tocsr()
    L = L - sp.diags(np.asarray(L.sum(1)).ravel())
    m = len(vi); R = np.arange(m)
    C = sp.coo_matrix((np.r_[np.ones(m), -c['sh'].T.ravel()], (np.r_[R, R, R, R], np.r_[vi, ct.T.ravel()])), shape=(m, n)).tocsr()
    k = sp.diags(hold * area[vi] * np.clip(2 * (1 - c['gap']), .1, 1))
    K = (sp.diags(area) + L + C.T @ k @ C).tocsr()
    I = np.flatnonzero(~fix); use = np.flatnonzero(M.sum(0) > 1e-6)
    X = splu(K[I][:, I].tocsc()).solve(-(C.T @ (k @ (C @ M[:, use])))[I])
    ch_ = np.abs(X).sum(1) > .01; J = I[ch_]; X = np.maximum(M[np.ix_(J, use)] + X[ch_], 0)
    if keep < X.shape[1]:
        X = np.maximum(X - np.maximum(np.sort(X, 1)[:, -keep - 1, None], 0), 0)
    X[X < .005] = 0; X /= X.sum(1, keepdims=True)
    M[np.ix_(J, use)] = X; M[np.ix_(J, np.setdiff1d(np.arange(len(names)), use))] = 0
    after = through(ch, co, tri, M, c, inv, n)
    new = {j: {names[use[b]]: float(r[b]) for b in np.flatnonzero(r)} for j, r in zip(J, X)}
    for i, v in enumerate(inv):
        if v in new:
            W[i] = dict(new[v])
    log('layers: %d contacts; through another in motion (over 2 mm): %d -> %d; weights of %d vertices matched' % (len(vi), (before > .002).sum(), (after > .002).sum(), len(J)))
    return dict(c=c, before=before, after=after, M=M, inv=inv)
