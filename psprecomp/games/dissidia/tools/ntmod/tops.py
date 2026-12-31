"""Where hanging cloth (a cape, a tabard) is held: a piece of its own whose top lies under a hood, a mantle or a collar. NT's cloth simulation pins that edge
to what covers it. On 012's bones its top swung with the cape, by up to 28 cm on Terra's third outfit, and the body showed between the two.
python3 -m ntmod.tops MODEL.gmo... : how far each piece's top comes off what holds it as the fighter moves; ends with 1 where that is over LEAST"""
import re

import numpy as np

NOT_CLOTH = re.compile(r'hair|wep|fing|_c$|toe|include|^nt_|^p_|lip|brow|eye|jaw|face|turban|tail|tentacle|help|shoulder|tibia|femur|foot|breath|wing|orb|fur|acc|case')
TORSO = re.compile(r'chest|waist|hip|clavicle|root|neck')
TOUCH, TALL, HIGH, FADE = 0.08, 0.25, 0.35, 0.25              # m from what holds it; m, a smaller piece is an ornament; the top is in this share of a piece; it swings freely from this share of its height on
OFF = 0.1                                                     # share of the top's weights that is on other bones than what holds it
UNDER = 0.03                                                  # m: what covers the top holds it, not the body under it, up to this much farther off
OVER = 0.02                                                   # m
LEAST = 0.05                                                  # m: a gap one sees


def _groups(pairs, n):
    import scipy.sparse as sp
    from scipy.sparse.csgraph import connected_components
    return connected_components(sp.coo_matrix((np.ones(len(pairs)), (pairs[:, 0], pairs[:, 1])), shape=(n, n)), directed=False)[1]


def pieces(co, tri):
    """-> (first vertex of each place, place of each vertex, the piece each place is of)"""
    from scipy.spatial import cKDTree
    _, first, inv = np.unique(np.round(co / 1e-5).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    lab = _groups(cKDTree(co[first]).query_pairs(3e-4, output_type='ndarray'), len(first))
    _, f2, i2 = np.unique(lab, return_index=True, return_inverse=True)
    first, inv = first[f2], i2.ravel()[inv.ravel()]
    t = inv[tri]
    return first, inv, _groups(np.concatenate([t[:, :2], t[:, 1:]]), len(first))


def tops(co, tri, M, names):
    """co: places in GMO space; tri; M (vertices, bones) weights -> [(the piece's places, places of its top, the triangle of the body each lies on
    (vertices), its corners' shares, how far off that is)], (first, inv, lab), how much of each place swings as cloth"""
    from scipy.spatial import cKDTree
    from .build import _closest, _loose_bone
    first, inv, lab = pieces(co, tri)
    P, M, t = co[first], M[first], inv[tri]
    swing = M[:, [i for i, b in enumerate(names) if _loose_bone(b) and not NOT_CLOTH.search(b)]].sum(1)
    body = M[:, [i for i, b in enumerate(names) if TORSO.search(b)]].sum(1)
    held = t[((swing < 0.1) & (body > 0.5))[t].all(1)]
    out = []
    if not len(held):
        return out, (first, inv, lab), swing
    out_ = lambda p: np.hypot(p[..., 0] - mid[0], p[..., 2] - mid[2])
    tree, mid = cKDTree(P[held].mean(1)), P[held].reshape(-1, 3).mean(0)
    for l in np.unique(lab[swing > 0.3]):
        k = np.flatnonzero(lab == l)
        y = P[k, 1]
        if np.ptp(y) < TALL or np.median(swing[k]) < 0.3:
            continue
        turn = np.floor(np.degrees(np.arctan2(P[k, 0] - mid[0], P[k, 2] - mid[2])) / 5).astype(int) + 40      # 5 degrees each
        high = np.full(90, -np.inf)
        np.maximum.at(high, turn, y)                             # (its upper edge as seen all round him, whether it is a sheet or has a thickness)
        high = np.max([high[(np.arange(90) + q) % 90] - 0.02 * abs(q) for q in range(-8, 9)], axis=0)      # (not its sides, which flare out below that edge)
        top = k[(y > high[turn] - 0.015) & (y > y.max() - HIGH * np.ptp(y))]
        got = []
        for i, js in zip(top, tree.query(P[top], k=min(64, len(held)))[1].reshape(len(top), -1)):
            js = js[lab[held[js, 0]] != l]
            if len(js):
                sh, d = _closest(P[i], P[held[js]])
                q = int((d + UNDER * (out_(P[held[js]].mean(1)) < out_(P[i]))).argmin())      # (what covers it before what is under it: Gabranth's hood, not his back)
                if d[q] < TOUCH:
                    got.append((i, held[js[q]], sh[q], d[q]))
        if len(got) > 2:
            out.append((k, *(np.array(x) for x in zip(*got))))
    return out, (first, inv, lab), swing


def _matrix(W, names):
    at = {b: i for i, b in enumerate(names)}
    M = np.zeros((len(W), len(names)))
    for i, w in enumerate(W):
        for b, x in w.items():
            if b in at:
                M[i, at[b]] += x
    return M / np.maximum(M.sum(1, keepdims=True), 1e-12)


def join(co, tri, W, names, still, log=print, keep=8):
    """W ([{bone: weight}]) changed in place: each piece's top goes with what it lies on, and fades into the cloth's own swing below. What lies above that
    line on the cloth (clasps, feathers, a collar) goes with it as well. still: vertices that keep theirs. -> how far up each vertex has to go, so that a
    cape's top is OVER under the hem of what covers it (Gabranth's ended 1 cm below his hood's, and his back showed)"""
    from scipy.spatial import cKDTree
    from .build import _loose_bone
    M = _matrix(W, names)
    found, (first, inv, lab), swing = tops(co, tri, M, names)
    P, out, lift = co[first], M[first].copy(), np.zeros(len(first))
    mid = P.mean(0)
    out_ = lambda p: np.hypot(p[0] - mid[0], p[2] - mid[2])
    loose = np.array([_loose_bone(b) for b in names])
    size = {l: np.ptp(P[lab == l], axis=0).max() for l in np.unique(lab[swing > 0.3])}
    for k, v, a, sh, _ in found:
        there = (out[a] * sh[..., None]).sum(1)                  # what holds it, at each point of its top
        off = np.abs(M[first[v]] - there).sum(1) / 2
        if np.median(off) < OFF:                                 # (it goes with that already)
            continue
        cape = 'mant' in names[int(M[first[k]].sum(0).argmax())]
        fade = max(FADE * np.ptp(P[k, 1]), 0.05)
        near, tree = cKDTree(P[v]).query(P)[0] < 2 * TOUCH + fade, cKDTree(P[k])
        on = [np.flatnonzero((lab == lab[k[0]]) & (swing > 0.05))]
        for l in np.unique(lab[near & (swing > 0.05)]):          # (an ornament as a whole or not at all: Onion Knight's bow lies on his cape beside his belt)
            o = np.flatnonzero(lab == l)
            if size.get(l, 9) < TALL and (tree.query(P[o])[0] < TOUCH / 2).all():
                on.append(o)
        on = np.concatenate(on)
        d, j = cKDTree(P[v][:, [0, 2]]).query(P[on][:, [0, 2]], k=min(6, len(v)))
        f = 1 / (d + 0.01)
        f /= f.sum(1, keepdims=True)
        up = np.zeros(len(v))
        for q, i in enumerate(v if cape else ()):
            hem = P[(lab == lab[a[q, 0]]) & (np.hypot(P[:, 0] - P[i, 0], P[:, 2] - P[i, 2]) < 0.04)]
            if len(hem) and hem[:, 1].min() > P[i, 1] and out_(P[a[q]].mean(0)) > out_(P[i]):
                up[q] = np.clip(hem[:, 1].min() + OVER - P[i, 1], 0, 2 * OVER)
        x = np.clip(((P[v, 1][j] * f).sum(1) - P[on, 1]) / fade, 0, 1)[:, None]
        x = x * x * (3 - 2 * x)
        out[on] = x * out[on] + (1 - x) * (there[j] * f[..., None]).sum(1)
        lift[on] = (1 - x[:, 0]) * (up[j] * f).sum(1)
        mine, edge, rode = M[first[k]].sum(0) * loose, P[v, 1].max(), 0
        mine = mine > 0.05 * mine.sum()
        small = [np.flatnonzero(lab == l) for l in size if cape and size[l] < TALL and l != lab[k[0]]]
        small = [o for o in small if M[first[o]][:, mine].sum(1).mean() > 0.3]
        if small:                                                # what stands above that edge and swung with it (Terra's collar wings) stays with what holds it, as one
            on, one = np.concatenate(small), np.repeat(np.arange(len(small)), [len(o) for o in small])
            one = _groups(one[cKDTree(P[on]).query_pairs(0.005, output_type='ndarray')], len(small))[one]      # (her feathers with their beads)
            for g in np.unique(one):
                if P[on[one == g], 1].min() > edge - TOUCH:
                    out[on[one == g]] = there.mean(0)
                    rode += (one == g).sum()
        log('top: a piece of %d vertices (%.2f m, on %s) held where it lies on %s, up to %.1f cm higher%s' % (len(k), np.ptp(P[k, 1]), names[int(M[first[k]].sum(0).argmax())], names[int(there.sum(0).argmax())], 100 * up.max(), ', and %d above it' % rode if rode else ''))
    for i in np.flatnonzero((np.abs(out - M[first]).sum(1) > 1e-3)[inv] & ~still):
        w = out[inv[i]]
        top = np.argsort(-w)[:keep]
        W[i] = {names[b]: float(w[b] / w[top].sum()) for b in top if w[b] > 1e-4}
    return np.where(still, 0, lift[inv])


def slip(ch, co, tri, M, names, turn=30.0):
    """[(what swings it, vertices, m)]: how far each piece's top comes off what holds it when all that hangs swings by `turn` degrees about its own first joints"""
    from .build import _loose_bone
    from .motion import bind_rest
    found, (first, _, _), _ = tops(co, tri, M, names)
    P, M, bind, T = co[first], M[first], np.linalg.inv(bind_rest(ch)), np.tile(np.eye(4), (len(names), 1, 1))
    c, s = np.cos(np.radians(turn)), np.sin(np.radians(turn))
    R = np.array([[1, 0, 0], [0, c, -s], [0, s, c]])
    for i, b in enumerate(ch.bones):                             # (parents come first)
        if b.parent >= 0:
            T[i] = T[b.parent]
            if _loose_bone(b.name) and not _loose_bone(ch.bones[b.parent].name):
                x = bind[i][:3, 3]
                T[i] = T[i] @ np.r_[np.c_[R, x - R @ x], [[0, 0, 0, 1]]]
    Q = np.einsum('nb,bij,nj->ni', M, T, np.c_[P, np.ones(len(P))])[:, :3]
    return [(names[int(M[k].sum(0).argmax())], len(k), float(np.median(np.linalg.norm(Q[v] - P[v] - ((Q[a] - P[a]) * sh[..., None]).sum(1), axis=1)))) for k, v, a, sh, _ in found]


def main():
    import os
    import sys
    from . import body, capes, drape, motion  # noqa: F401
    bad = 0
    for path in sys.argv[1:]:
        name = os.path.basename(path)[2:-4]
        with open(path, 'rb') as f:
            ch, co, tri, B, W, part = motion.load(f.read())
        names, M = [b.name for b in ch.bones], np.zeros((len(co), len(ch.bones)))
        np.add.at(M, (np.arange(len(co))[:, None], B), W)
        k = np.array([not str(p[0]).startswith(('wep', 'nt_fx')) for p in part])
        said = ['%s: the top of %d vertices comes off by %.1f cm' % (b, n, 100 * d) for b, n, d in slip(ch, co, tri[k], M, names) if d > LEAST]
        rest = capes.REST.get(name, {})                          # is the sheet its cape is moved by hung where the cape is?
        own = [i for i, b in enumerate(ch.bones) if drape.CAPE.search(b.name) and not b.name.endswith('_c')]      # (those have no springs)
        now = drape.shape(co, B, W, np.linalg.inv(motion.bind_rest(ch)), drape.chains(ch, own), names, tri if name in drape.SHEET else None) if rest else {}
        far = {b: now[b][0][0][1] - rest[b][0][0][1] for b in now if b in rest}
        said += ['%s: capes.py hangs it %.1f cm below its top' % (b, 100 * d) for b, d in far.items() if d > LEAST]
        print(name, '; '.join(said) or 'ok')
        bad |= bool(said)
    return bad


if __name__ == '__main__':
    raise SystemExit(main())
