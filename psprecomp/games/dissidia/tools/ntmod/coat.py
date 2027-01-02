"""The skirt of a coat as cloth on a rig that has no bones for it (recipe `coat`): bones 012's fighter has for weapons the NT one has not hang from his hips instead, no motion
moves them, and the cloth (runtime/nt_cloth.cpp) does. Where it does not run (menus, assists) the skirt stands still on the hips.

    'coat': {'parts': (8, 30), 'top': 1.10}      NT's parts; the height (m) the cloth is held at: above it they keep their weights. 'gap': how far off the skin it stays at least (m), for one that lies close. 'feet': a long one, which her heels push too. 'bones': others than BONES, already on the hips (rigs.py)

One sheet from the front edge on his right round his back to the one on his left. rig() before the build, weigh() at the end of the fit, sheet() for the .cloth file, still() last."""
import struct

import numpy as np

BONES = ['wep%d' % i for i in (2, 3, 4, 6, 10, 11, 12, 13, 15, 18)]
CHAINS, ROWS, DOWN, ACROSS = 5, 10, 2, 4                         # chains of bones; points down the sheet; bones in a chain; the sheet's columns from chain to chain
HOLD = 'waist'                                                   # what holds the top
SOFT, BLEND = 0.22, 0.06                                         # how far a joint's bend is spread, in shares of the length; m under the top until all the weight is the cloth's


def rig(gmo):
    """the 012 model with those bones on the hips"""
    import charmod_gmo as Gm
    from dfx.chunks import BONE, Chunk
    from dfx.gmo import make_ref
    from .body import Character
    for sec in range(Gm.mesh_sections(gmo)):
        ch = Character.load(Gm.swap_section(gmo, sec) if sec else gmo)
        for model in {id(m): m for m in (ch.mesh_model, ch.anim_model)}.values():
            bones = model.find(BONE)
            names = [b.name for b in bones]
            for n in BONES:
                b = bones[names.index(n)]
                b.children = [c for c in b.children if c.type not in (0x8041, 0x8048, 0x804A, 0x804B, 0x804D)]
                b.children[:0] = [Chunk(0x8041, payload=struct.pack('<I', make_ref(BONE, names.index('hip')))), Chunk(0x8048, payload=struct.pack('<3f', 0, 0, 0))]
        gmo = Gm.swap_section(ch.gmo.to_bytes(), sec) if sec else ch.gmo.to_bytes()
    return still(gmo)


def still(gmo, bones=BONES):
    """no motion moves them"""
    from dataclasses import replace
    from dfx.retarget import with_motions
    from .body import Character
    ch = Character.load(gmo)
    own = {i for i, b in enumerate(ch.bones) if b.name in bones}
    if not any(b.bone in own for m in ch.motions for b in m.bindings):
        return gmo
    return with_motions(ch, [replace(m, bindings=[b for b in m.bindings if b.bone not in own]) for m in ch.motions])


class Shape:
    """a skirt open at the front: P (n, 3), its points in the model's space, metres"""

    def __init__(self, P, top):
        P = np.asarray(P, float)
        self.top, self.z = top, np.median(P[:, 2])
        a, r = self._polar(P)
        y, low = P[:, 1], P[:, 1] < top
        steps = np.linspace(np.percentile(y, 2), top, 12)
        edge = [(m, *np.percentile(a[on], [1, 99])) for m, on in ((s, abs(y - s) < 0.03) for s in steps) if on.sum() > 20]
        self.lo, self.hi = (np.polyfit([e[0] for e in edge], [e[k] for e in edge], 2) for k in (1, 2))
        u = self._u(a, y)
        bins = np.linspace(0, 1, 13)
        hem = [np.percentile(y[on], 4) if (on := low & (abs(u - b) < 0.06)).any() else np.nan for b in bins]
        self.bins, self.hem = bins, np.interp(bins, bins[~np.isnan(hem)], np.array(hem)[~np.isnan(hem)])
        self.at, self.r = np.c_[0.2 * a, y], r

    def _polar(self, P):
        x, z = P[:, 0], P[:, 2] - self.z                         # (0: his back; his left is +)
        return np.arctan2(x, -z), np.hypot(x, z)

    def _u(self, a, y):
        lo, hi = np.polyval(self.lo, y), np.polyval(self.hi, y)
        return np.clip((a - lo) / (hi - lo), 0, 1)

    def place(self, P):
        """-> how far round it is (0..1) and how far down (0: the top, 1: the hem)"""
        P = np.asarray(P, float)
        a, _ = self._polar(P)
        u = self._u(a, P[:, 1])
        return u, (self.top - P[:, 1]) / (self.top - np.interp(u, self.bins, self.hem))

    def grid(self, columns, rows):
        from scipy.spatial import cKDTree
        u, v = np.meshgrid(np.linspace(0, 1, columns), np.linspace(0, 1, rows), indexing='ij')
        y = self.top - v * (self.top - np.interp(u, self.bins, self.hem))
        lo, hi = np.polyval(self.lo, y), np.polyval(self.hi, y)
        a = lo + u * (hi - lo)
        r = np.median(self.r[cKDTree(self.at).query(np.c_[0.2 * a.ravel(), y.ravel()], k=16)[1]], 1).reshape(a.shape)
        for _ in range(2):                                       # (NT's folds are finer than the sheet)
            q = np.pad(r, 1, mode='edge')
            r = (4 * r + q[:-2, 1:-1] + q[2:, 1:-1] + q[1:-1, :-2] + q[1:-1, 2:]) / 8
        return np.stack([r * np.sin(a), y, self.z - r * np.cos(a)], -1)


def weights(u, v, under, bones=BONES):
    """-> per point {bone: weight}: between the two chains beside it, and down each; under: how far below the top it is (m)"""
    x = u * (CHAINS - 1)
    c = np.minimum(x.astype(int), CHAINS - 2)
    ease = lambda t: (lambda t: t * t * (3 - 2 * t))(np.clip(t, 0, 1))
    side, all_ = x - c, ease(under / BLEND)
    low = ease((v - 1 / DOWN) / (2 * SOFT) + 0.5)
    return [{b: w for b, w in ((bones[DOWN * (c[i] + k) + d], all_[i] * (side[i] if k else 1 - side[i]) * (low[i] if d else 1 - low[i])) for k in (0, 1) for d in (0, 1)) if w > 1e-3}
            for i in range(len(u))]


def weigh(co, W, part, spec, log=print):
    """the fitted body (co: the model's space) on them; W is changed"""
    on = np.flatnonzero(np.isin(part, spec['parts']) & (co[:, 1] < spec['top']))
    u, v = Shape(co[on], spec['top']).place(co[on])
    for i, w in zip(on, weights(u, v, spec['top'] - co[on, 1], spec.get('bones', BONES))):
        rest = 1 - sum(w.values())
        W[i] = {**w, **{b: x * rest for b, x in W[i].items() if x * rest > 1e-3}}
    log('coat: %d vertices on %d bones' % (len(on), len(BONES)))


def outward(P, N, bone, near=0.05):
    """which points of the skin (place, normal, main bone) face away from the limb they are on: a trouser's inner side would push the coat into the leg"""
    mid = np.stack([(q.min(0) + q.max(0)) / 2 for q in (P[(bone == b) & (abs(P[:, 1] - p[1]) < near)] for p, b in zip(P, bone))])
    return (((P - mid) * N)[:, [0, 2]].sum(1) > 0) | (abs(N[:, 1]) > 0.8)      # (what faces up or down has no such side)


def sheet(path, spec):
    """the .cloth of a finished model, b'' without such a skirt"""
    from types import SimpleNamespace
    from . import cloth, drape, motion
    ch, co, tri, B, W, _ = motion.load(open(path, 'rb').read())
    N = {b.name: i for i, b in enumerate(ch.bones)}
    own = [N[b] for b in spec.get('bones', BONES)]
    has = (W * np.isin(B, own)).sum(1)
    bind = np.linalg.inv(motion.bind_rest(ch))
    rest = Shape(co[has > 0.02], spec['top']).grid(ACROSS * (CHAINS - 1) + 1, ROWS)
    legs = [N[n] for n in N if n in ('hip', 'waist') or n[2:] in ('femur', 'femur_c', 'tibia') + (('foot', 'toe') if spec.get('feet') else ())]
    body = tri[((W * np.isin(B, legs)).sum(1) > 0.5)[tri].all(1) & (has < 0.02)[tri].all(1)]
    skin = drape.body_skin(co, body, B, W, np.ones(len(co), bool), size=0.03)      # (all round him: "arms" may face the front)
    most = np.argsort(-skin[3], 1, kind='stable')[:, :3]
    b, w = np.take_along_axis(skin[2], most, 1), np.take_along_axis(skin[3], most, 1)
    on = outward(*skin[:2], b[:, 0])
    skin, b, w = [x[on] for x in skin], b[on], w[on]
    from scipy.spatial import cKDTree
    d, i = cKDTree(skin[0]).query(rest.reshape(-1, 3))
    gap = np.where(d > 0.15, 0.03, np.clip(((rest.reshape(-1, 3) - skin[0][i]) * skin[1][i]).sum(1), spec.get('gap', 0.008), 0.06))      # as far as at rest: the clothes under it are tucked in by 3 cm
    at = np.linspace(0, ROWS - 1, DOWN + 1)
    s = SimpleNamespace(rest=rest, gap=gap, single=False, main=np.arange(CHAINS) * ACROSS, mix=np.arange(rest.shape[0]) / ACROSS, chain=[own[DOWN * k:DOWN * (k + 1)] for k in range(CHAINS)],
                        at=[at] * CHAINS, share=[[1.0] * DOWN] * CHAINS, pins=[(N[HOLD], np.linalg.inv(bind[N[HOLD]]) @ np.r_[rest[ACROSS * k, 0], 1]) for k in range(CHAINS)])
    return cloth.table(s, (skin[0], skin[1], b, w / w.sum(1, keepdims=True)), bind, N['hip'], [], keyed=False)
