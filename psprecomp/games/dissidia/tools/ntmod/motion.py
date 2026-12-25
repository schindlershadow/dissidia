"""Pose a built body through every motion of its GMO and find the places that tear: triangles stretched far past their rest shape (a hem
pinned to one leg, a cape corner on an arm). Standing shots do not show them.

  python3 -m ntmod.motion file.gmo [...] [--section 1] [--like retail.gmo] [--png out.png] [--step 4]

--like: the same measure on the retail body, whose own cloth stretches too: only what exceeds it is a fault. The springs the game adds to the
cloth bones are not in the motions. mend() is the builder's step against it."""
import argparse
import os
import sys

import numpy as np

from . import gpu


def load(data, section=0):
    from .body import Character
    import charmod_gmo as Gm
    if section:
        data = Gm.swap_section(data, section)
    ch = Character.load(data)
    P, T, B, W, part = [], [], [], [], []
    n = 0
    for pi, p in enumerate(ch.parts):
        owner = ch.part_owner(pi)
        for mi in range(len(p.meshes)):
            for g in ch.mesh_geometry(pi, mi):
                co = np.asarray(g['positions'], float).reshape(-1, 3)
                ids = list(g['bone_ids'] or list(ch.bones[owner].blend_bones) or [owner])
                w = np.asarray(g['weights'], float) if g['weights'] is not None else np.ones((len(co), 1))
                w = w[:, :len(ids)]
                b = np.zeros((len(co), 8), int); x = np.zeros((len(co), 8))
                b[:, :w.shape[1]] = np.asarray(ids)[:w.shape[1]]; x[:, :w.shape[1]] = w
                tri = np.asarray(g['tris'], int).reshape(-1, 3)
                P.append(co); B.append(b); W.append(x / np.maximum(x.sum(1, keepdims=True), 1e-9)); T.append(tri + n)
                part += [(p.name, mi)] * len(tri); n += len(co)
    return ch, np.concatenate(P), np.concatenate(T), np.concatenate(B), np.concatenate(W), part


def poses(ch, mot, frames):
    """the bones' world matrices in each of the frames: (frames, bones, 4, 4)"""
    at = {}
    for b in mot.bindings:
        at.setdefault(b.bone, {})[b.command] = mot.fcurves[b.fcurve].evaluate(frames)
    n = len(frames); out = np.empty((n, len(ch.bones), 4, 4))
    for i, b in enumerate(ch.bones):
        k = at.get(i)
        if k:
            x, y, z, w = k[0x4B].T if 0x4B in k else np.asarray(b.rotate, float)[:, None]
            m = np.zeros((n, 4, 4)); m[:, 3, 3] = 1
            r = ((1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)),       # (as Bone.local_matrix)
                 (2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)),
                 (2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)))
            sc = k[0x4D].T if 0x4D in k else b.scale
            for u in range(3):
                for v in range(3):
                    m[:, u, v] = r[u][v] * sc[v]
            m[:, :3, 3] = k.get(0x48, b.translate)
        else:
            m = b.local_matrix()
        out[:, i] = out[:, b.parent] @ m if b.parent >= 0 else m
    return out


def worlds(ch, mot, frame):
    return poses(ch, mot, [frame])[0]


def skin(co, B, W, M):
    h = np.c_[co, np.ones(len(co))]
    out = np.zeros((len(co), 3))
    for k in range(B.shape[1]):
        m = W[:, k] > 0
        if m.any():
            out[m] += W[m, k, None] * np.einsum('nij,nj->ni', M[B[m, k]][:, :3], h[m])
    return out


def torn(co, tri, posed, rest_len):
    """per triangle: how much its longest-grown edge grew (metres), where it is also over 1.8x its rest length"""
    e = np.stack([np.linalg.norm(posed[tri[:, i]] - posed[tri[:, (i + 1) % 3]], axis=1) for i in range(3)], 1)
    grow = e - rest_len
    return np.where(e > 1.8 * rest_len, grow, 0).max(1)


def bind_rest(ch):
    from .body import bind_worlds, normalised
    return np.array([np.linalg.inv(normalised(m)) for m in bind_worlds(ch)])


def scan(ch, rest, co, tri, D, step=4, motions=None, sums=True):
    """every motion: D (vertices, bones) weights -> per triangle the worst growth (torn) and the pose it was in; [(sum, motion, frame)]
    (sums=False: may be empty, for the graphics card)"""
    # only edges between differently weighted corners can tear; the rest move as one piece
    ed = np.sort(np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]]), 1)
    ed, back = np.unique(ed[:, 0] * len(co) + ed[:, 1], return_inverse=True); ed = np.stack([ed // len(co), ed % len(co)], 1)
    D = D.astype(np.float32)
    live = np.flatnonzero(np.abs(D[ed[:, 0]] - D[ed[:, 1]]).max(1) > 1e-3)
    use, inv = np.unique(ed[live], return_inverse=True); le = inv.reshape(-1, 2); D = D[use]; h = np.c_[co[use], np.ones(len(use))].astype(np.float32)
    rest2 = ((h[le[:, 0], :3] - h[le[:, 1], :3]) ** 2).sum(1); rl = np.sqrt(rest2)
    es, ea = np.zeros(len(ed)), np.full(len(ed), -1); ls, la, seen = np.zeros(len(live)), np.full(len(live), -1), []
    fr = [(m, np.arange(m.frame_start, m.frame_end + .5, step)) for m in ch.motions if not motions or m.name in motions]
    if not sums and fr and len(live):
        got = gpu.stretch(D, h, np.concatenate([(poses(ch, m, f) @ rest)[:, :, :3] for m, f in fr]), le, rest2, rl)
        if got:
            (ls, la), fr = got, []
    for m, fs in fr:
        for f, M in zip(fs, (poses(ch, m, fs) @ rest)[:, :, :3].reshape(len(fs), len(ch.bones), 12).astype(np.float32)):
            p = np.einsum('nij,nj->ni', (D @ M).reshape(-1, 3, 4), h)
            d = p[le[:, 0]] - p[le[:, 1]]; e2 = (d * d).sum(1)
            t = np.where(e2 > 3.24 * rest2, np.sqrt(e2) - rl, 0)
            la[t > ls] = len(seen); ls = np.maximum(ls, t)
            seen.append((float(t[t > .04].sum()), m.name, float(f)))
    es[live], ea[live] = ls, la; back = back.reshape(3, -1)
    k = es[back].argmax(0)
    return es[back][k, np.arange(len(tri))], ea[back][k, np.arange(len(tri))], seen


def check(data, section=0, step=4, motions=None, weapons=False):
    """-> dict(ch, co, tri, B, W, score (per triangle, the worst growth in any motion), worst [(sum, motion, frame)])"""
    ch, co, tri, B, W, part = load(data, section)
    if not weapons:
        k = np.array([not p[0].startswith('wep') for p in part]); tri = tri[k]; part = [p for p, x in zip(part, k) if x]
        use, inv = np.unique(tri, return_inverse=True); co, B, W, tri = co[use], B[use], W[use], inv.reshape(-1, 3)
    rest = bind_rest(ch)
    D = np.zeros((len(co), len(ch.bones)), np.float32); np.add.at(D, (np.repeat(np.arange(len(B)), B.shape[1]), B.ravel()), W.ravel())
    score, at, poses = scan(ch, rest, co, tri, D, step, motions)
    return dict(ch=ch, co=co, tri=tri, B=B, W=W, part=part, score=score, at=at, poses=poses, rest=rest)


def _line_of(q, away):
    """the line through points seen from the side (y up, z forward): -> its end nearest to `away`, the way it runs, its length"""
    p = q[:, 1:]; c = p.mean(0)
    d = np.linalg.svd(p - c, full_matrices=False)[2][0]
    t = (p - c) @ d
    if np.linalg.norm(c + d * t.min() - away) > np.linalg.norm(c + d * t.max() - away):
        d, t = -d, -t
    lo, hi = np.percentile(t, [1, 99])
    return c + d * lo, d, hi - lo


def lean(rig_bytes, co, W, families, log, least=8):
    """Capes (and long hair) bent at their top to hang at rest as retail's do. NT models them blown back (Onion Knight's by 40
    degrees), and the game swings them from the rest pose, so they flew too high. co: GMO space, W: [{bone: weight}].
    families: a regex per cape on the bone names; each is turned as one sheet, so nothing in it tears. -> co"""
    import re
    co = np.array(co, float)
    ch, rco, tri, rB, rW, part = load(rig_bytes)
    u = np.unique(tri[[not p[0].startswith('wep') for p in part]]); rco, rB, rW = rco[u], rB[u], rW[u]
    names = [b.name for b in ch.bones]
    joints = np.linalg.inv(bind_rest(ch))[:, :3, 3]
    for fam in families:
        on = [i for i, n in enumerate(names) if re.search(fam, n) and not n.endswith('_c')]
        if not on:
            continue
        roots = [i for i in on if ch.bones[i].parent not in on]
        P = joints[roots, 1:].mean(0)
        rw = np.where(np.isin(rB, on), rW, 0).sum(1)
        ns = {names[i] for i in on}
        w = np.array([sum(x for b, x in v.items() if b in ns) for v in W])
        if (rw > 0.5).sum() < 6 or (w > 0.5).sum() < 20:
            continue
        (_, dr, _), (top, dn, size) = _line_of(rco[rw > 0.5], P), _line_of(co[w > 0.5], P)
        a = np.arctan2(dn[0] * dr[1] - dn[1] * dr[0], dn @ dr)
        if abs(np.degrees(a)) < least or abs(np.degrees(a)) > 75 or size < 0.3:
            continue
        v = co[:, 1:] - top
        s = np.clip((v @ dn) / (0.25 * size), 0, 1)
        t = a * (s * s * (3 - 2 * s)) * np.clip(w * 2, 0, 1)
        c, k = np.cos(t), np.sin(t)
        co[:, 1:] = np.where((w > 0)[:, None], top + np.stack([c * v[:, 0] - k * v[:, 1], k * v[:, 0] + c * v[:, 1]], 1), co[:, 1:])
        log('lean: %s turned %.0f deg to hang as retail\'s (%d vertices)' % (fam, np.degrees(a), (w > 0.5).sum()))
    return co


def places(co, W):
    """vertices at one place (texture seams, part borders) as one: -> (first of each, place of each vertex). Not where a left
    and a right limb only touch at rest: Zidane's boot tops got each other's weights there, and a spike hung between them.
    One place = within 0.3 mm: on a grid two such vertices could fall in two cells, and the Emperor's cape tore from its mantle"""
    import re
    import scipy.sparse as sp
    from scipy.sparse.csgraph import connected_components
    from scipy.spatial import cKDTree
    _, first, inv = np.unique(np.round(co / 1e-5).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    inv = inv.ravel(); at = co[first]; tree = cKDTree(at)

    def near(r):
        a = tree.query_pairs(r, output_type='ndarray')
        return connected_components(sp.coo_matrix((np.ones(len(a)), (a[:, 0], a[:, 1])), shape=(len(at),) * 2), directed=False)[1]
    lab = near(3e-4); n = int(lab.max()) + 1                 # (a run of points each that near the next is no one place: tiny beads, lashes;
    lo, hi = np.full((n, 3), np.inf), np.full((n, 3), -np.inf)   # there only those that lie on each other)
    np.minimum.at(lo, lab, at); np.maximum.at(hi, lab, at); run = (hi - lo).max(1) > 8e-4
    inv = np.unique(np.where(run[lab], n + near(3e-5), lab), return_inverse=True)[1].ravel()[inv]; n = int(inv.max()) + 1
    limb = re.compile(r'[lr]_(femur|tibia|foot|toe|uparm|foarm|hand|fing)')
    side = np.array([sum(x * (1 if b[0] == 'l' else -1) for b, x in w.items() if limb.match(b)) for w in W])
    l, r = (np.bincount(inv, q, n) > 0 for q in (side > .5, side < -.5))
    _, first, inv = np.unique(inv + n * ((l & r)[inv] & (side < 0)), return_index=True, return_inverse=True)
    return first, inv.ravel()


def weld(co, tri, W, hold, solid, log=print, keep=8):
    """Border points of the mesh at one place (places) get one set of weights, the mean of theirs, or that of those in `hold`
    (faces, hands): each step before works on its own parts, and a border that two of them share came open in
    motion (Kuja's second coat, Onion Knight's cape). Not those in `solid`, a stiff piece that lies on
    cloth: Tidus's thigh flap pulled his shorts along. W ([{bone: weight}]) changed in place."""
    _, inv = places(co, W)
    e = np.sort(np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]]), 1)
    e, c = np.unique(e, axis=0, return_counts=True)
    rim = np.zeros(len(co), bool); rim[e[c == 1].ravel()] = True; rim &= ~solid
    v = np.flatnonzero(rim); v = v[np.argsort(inv[v], kind='stable')]; done = 0
    for g in np.split(v, np.flatnonzero(np.diff(inv[v])) + 1):
        if len(g) < 2 or all(W[i] == W[g[0]] for i in g[1:]):
            continue
        lead = g[hold[g]] if hold[g].any() else g
        mix = {}
        for i in lead:
            for b, x in W[i].items():
                mix[b] = mix.get(b, 0.0) + x
        top = sorted(mix.items(), key=lambda kv: -kv[1])[:keep]; t = sum(x for _, x in top)
        for i in g[~hold[g]] if hold[g].any() else g:
            W[i] = {b: x / t for b, x in top}; done += 1
    log('welded: %d border vertices' % done)


def mend(ch, co, tri, W, loose, log=print, radius=0.10, reach=0.40, join=0.03, keep=8, step=12, hold=None):
    """Weights of the places the rig's own motions tear, spread over about `radius` m of the surface around them, fading
    out by `reach`: retail's few long triangles ramp from one cloth bone to the next, NT's dense mesh switched in one step
    (capes and coats broke into flat shards, a hem hung on one leg). co: GMO space; W: [{bone: weight}], changed in place;
    loose(bone): one the game swings. Cloth in separate strips or layers `join` m apart moves as one where the bones are of
    one family (mant, skirt ...). Hands, feet and head keep theirs, and the vertices in `hold` (rigid parts)."""
    import re
    import scipy.sparse as sp
    from scipy.sparse.csgraph import connected_components, dijkstra
    from scipy.sparse.linalg import splu
    from scipy.spatial import cKDTree
    names = [b.name for b in ch.bones]; idx = {n: i for i, n in enumerate(names)}
    first, inv = places(co, W); n = len(first); P = co[first]
    M = np.zeros((n, len(names)))
    for i, w in enumerate(W):
        for b, x in w.items():
            if b in idx:
                M[inv[i], idx[b]] += x
    M /= np.maximum(M.sum(1, keepdims=True), 1e-12)
    t = inv[tri]; t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 2] != t[:, 0])]
    rest = bind_rest(ch)
    score, _, _ = scan(ch, rest, P, t, M, step, sums=False)
    # a knee or elbow that bends is no tear: spread too, it went soft over 25 cm and Tidus's knee left his shorts
    limb = np.zeros(n, bool)
    for a, b in (('femur', 'tibia'), ('uparm', 'foarm')):
        for s in 'lr':
            k = [[i for i, x in enumerate(names) if x.startswith('%s_%s' % (s, y))] for y in (a, b)]
            limb |= (M[:, k[1]].sum(1) > .02) & (M[:, k[0] + k[1]].sum(1) > .9)
    torn = np.unique(t[(score > .03) & ~limb[t].all(1)])
    if not len(torn):
        return
    e = np.unique(np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1), axis=0)
    L = np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1).clip(1e-3)
    own = np.array([loose(x) for x in names]); cl = np.flatnonzero(M[:, own].sum(1) > .3)
    if len(cl) > 1:
        lab = connected_components(sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(n, n)), directed=False)[1]
        fam = np.unique([re.sub(r'^[lrbfc]_|\d.*$', '', x) for x in names], return_inverse=True)[1][(M * own).argmax(1)]
        k = min(24, len(cl)); d, j = cKDTree(P[cl]).query(P[cl], k=k, distance_upper_bound=join)
        ok = np.isfinite(d.ravel()); a = np.repeat(cl, k)[ok]; b = cl[j.ravel()[ok]]
        ok = (lab[a] != lab[b]) & (fam[a] == fam[b])
        x = np.unique(np.sort(np.stack([a[ok], b[ok]], 1), 1), axis=0)
        e = np.concatenate([e, x]); L = np.r_[L, np.linalg.norm(P[x[:, 0]] - P[x[:, 1]], axis=1).clip(5e-3)]
    sym = lambda v: sp.coo_matrix((np.r_[v, v], (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(n, n)).tocsr()
    far = dijkstra(sym(L), directed=False, indices=torn, min_only=True, limit=reach)
    still = [i for i, x in enumerate(names) if x == 'head' or re.search(r'_(hand|fing|foot|toe)', x)]
    on = (far < reach) & (M[:, still].sum(1) < .3) & ~limb
    if hold is not None:
        on[inv[hold]] = False
    if not on.any():
        return
    # u - r^2 lap(u) = u0, implicit: about `radius` m whatever the density of the mesh; the rest of the body holds its own
    G = sym(1 / L ** 2); cnt = np.bincount(e.ravel(), minlength=n).clip(1)
    soft = np.clip(2 * (1 - np.minimum(far, reach) / reach), 0, 1)
    K = (sp.diags(4 * radius ** 2 * soft / cnt) @ (sp.diags(np.asarray(G.sum(1)).ravel()) - G)).tocsr()
    I, J = np.flatnonzero(on), np.flatnonzero(~on); use = np.flatnonzero(M.sum(0) > 1e-6); KI = K[I]
    X = splu((sp.identity(len(I)) + KI[:, I]).tocsc()).solve(M[I][:, use] - KI[:, J] @ M[J][:, use])
    if keep < X.shape[1]:                                     # the next one's share off all: no step where two swap places
        X = np.maximum(X - np.maximum(np.sort(X, 1)[:, -keep - 1, None], 0), 0)
    X[X < .005] = 0; X /= X.sum(1, keepdims=True)
    M2 = M.copy(); M2[np.ix_(I, use)] = X; new = {}
    for i, r in zip(I, X):
        new[i] = {names[use[q]]: float(r[q]) for q in np.flatnonzero(r)}
    s2 = scan(ch, rest, P, t, M2, step, sums=False)[0]
    if s2[s2 > .04].sum() >= score[score > .04].sum():
        log('mend: left alone, no better spread (%d torn triangles, %d after)' % ((score > .04).sum(), (s2 > .04).sum()))
        return
    for i, v in enumerate(inv):
        if v in new:
            W[i] = dict(new[v])
    log('mended: %d torn triangles -> %d (over 4 cm; %d vertices spread)' % ((score > .04).sum(), (s2 > .04).sum(), len(I)))


def picture(r, mot, frame, size=700, yaw=0.0, heat=True):
    """a shaded picture of the pose, torn triangles red"""
    ch = r['ch']; m = next(x for x in ch.motions if x.name == mot)
    M = worlds(ch, m, frame) @ r['rest']; p = skin(r['co'], r['B'], r['W'], M)
    rl = np.stack([np.linalg.norm(r['co'][r['tri'][:, i]] - r['co'][r['tri'][:, (i + 1) % 3]], axis=1) for i in range(3)], 1)
    t = torn(r['co'], r['tri'], p, rl)
    c, s = np.cos(yaw), np.sin(yaw); p = p @ np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]).T
    v = p[r['tri']]; n = np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    lo, hi = np.percentile(p, .1, 0), np.percentile(p, 99.9, 0); k = .92 * size / max((hi - lo)[:2].max(), 1e-6); mid = (lo + hi) / 2
    q = np.stack([(v[..., 0] - mid[0]) * k + size / 2, size / 2 - (v[..., 1] - mid[1]) * k, v[..., 2]], -1)
    img = np.full((size, size, 3), 28, np.uint8); zb = np.full((size, size), -1e9)
    ext = np.ceil(np.maximum(np.ptp(q[..., 0], 1), np.ptp(q[..., 1], 1))).clip(1, 400).astype(int)
    shade = (90 + 150 * np.abs(n[:, 2])).astype(np.uint8)
    col = np.stack([shade] * 3, 1); bad = t > .04
    if heat: col[bad] = np.c_[np.full(bad.sum(), 255), (shade[bad] * .3).astype(np.uint8), (shade[bad] * .3).astype(np.uint8)]
    for e in np.unique(ext):
        ix = np.flatnonzero(ext == e); g = np.linspace(0, 1, e + 2); a, b = np.meshgrid(g, g); ok = a + b <= 1; a, b = a[ok], b[ok]
        for part in np.array_split(ix, max(1, len(ix) * len(a) // 4000000)):
            pt = (q[part, 0, None] * (1 - a - b)[None, :, None] + q[part, 1, None] * a[None, :, None] + q[part, 2, None] * b[None, :, None]).reshape(-1, 3)
            who = np.repeat(part, len(a)); xy = pt[:, :2].astype(int); k_ = ((xy >= 0) & (xy < size)).all(1); pt, who, xy = pt[k_], who[k_], xy[k_]
            o = np.argsort(pt[:, 2]); x, y = xy[o, 0], xy[o, 1]; z = pt[o, 2]; w = who[o]
            up = z > zb[y, x]; x, y, z, w = x[up], y[up], z[up], w[up]; zb[y, x] = z; img[y, x] = col[w]
    return img


def report(r, n=6):
    """the worst places: torn triangles grouped by the bones they hang between"""
    names = [b.name for b in r['ch'].bones]; bad = np.flatnonzero(r['score'] > .04); groups = {}
    top = np.array(names)[r['B'][np.arange(len(r['B'])), r['W'].argmax(1)]]
    for t in bad:
        k = '/'.join(sorted(set(top[r['tri'][t]])))
        g = groups.setdefault(k, [0, 0.0, -1]); g[0] += 1
        if r['score'][t] > g[1]: g[1], g[2] = r['score'][t], r['at'][t]
    out = sorted(groups.items(), key=lambda x: -x[1][0] * x[1][1])[:n]
    return len(bad), [(k, c, s, r['poses'][a][1:]) for k, (c, s, a) in out]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('gmo', nargs='+'); a.add_argument('--section', type=int, default=0); a.add_argument('--like'); a.add_argument('--png')
    a.add_argument('--weapons', action='store_true', help='count the wep parts too (their bones scale on purpose)')
    a.add_argument('--step', type=float, default=4); a.add_argument('--motions', help='only these, comma separated')
    o = a.parse_args()
    mots = o.motions.split(',') if o.motions else None
    base = None
    if o.like:
        base = check(open(o.like, 'rb').read(), o.section, o.step, mots, o.weapons); nb, _ = report(base)
        print('retail: %d torn triangles of %d' % (nb, len(base['tri'])))
    for f in o.gmo:
        r = check(open(f, 'rb').read(), o.section, o.step, mots, o.weapons); nb, rep = report(r)
        print('%s: %d torn triangles of %d' % (os.path.basename(f), nb, len(r['tri'])))
        for k, c, s, (m, fr) in rep: print('   %5d tris, up to %.2f m  %-10s %5.0f  %s' % (c, s, m, fr, k))
        if o.png:
            from PIL import Image
            worst = []
            for s_, m, fr in sorted(r['poses'], reverse=True):
                if m not in [w[0] for w in worst]: worst.append((m, fr))
                if len(worst) == 3: break
            ims = [np.concatenate([picture(x, m, fr, 600, y) for x in ([r, base] if base else [r]) for y in (.6, 3.6)], 0) for m, fr in worst]
            if ims: Image.fromarray(np.concatenate(ims, 1)).save(o.png)


if __name__ == '__main__':
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')); main()
