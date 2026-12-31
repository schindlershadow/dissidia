"""The recipe's `effects`: what NT shows around a fighter in the scenes (Exdeath's rift, the light in Terra's hand), as flat cards in the model
on bones of their own, whose size at rest is 0 (as a `summon`, summon.py). NT's particle programs aren't read, only where and when each one is
(records in Event_<scene>.bin) and its pictures (the scene's .gepk); how a kind looks and moves is written here."""
import re
import struct
from types import SimpleNamespace

import numpy as np

from . import g1m, g1t
from .scenes import camera, hangs, nt_worlds, pack, shots
from .summon import Summon

DOTS = 8
SIZE = {'rift': (111.0, 150.0), 'flash': (170.0, 170.0), 'dot': (9.0, 9.0), 'puff': (75.0, 75.0)}      # cm, half a card (the rift measured in NT's intro)
LAYERS = {'flash': 4, 'dot': 3, 'puff': 1}      # the runtime draws alpha of 128 and more as solid, which gave these hard edges: each layer stays below
GROW = ((0, 3, 7, 13, 19, 25), (0.05, 0.15, 0.36, 0.80, 0.96, 1.0))                                      # the rift opens (frames, size)


# the other pictures: half a card (cm), pixels, where its shape is from ((picture, columns, rows, cell[, power: below 1 wider]) of the scene's .gepk, (picture, 'round'): bent round the
# middle, its foot inside; a picture (event, number) is another scene's; 'glow', 'orb', 'flake', 'specks', 'star', 'burst' or 'rim': made here),
# the colours of its thin and its thick parts, the most it covers, layers
SPRITES = {'ice': (30, 128, 'glow', (70, 130, 255), (240, 248, 255), 0.95, 3), 'mist': (27, 256, (6, 6, 4, 1), (110, 165, 255), (235, 245, 255), 0.75, 2),
           'fire': (20, 256, 'orb', (120, 25, 0), (255, 200, 90), 0.97, 4), 'frost': (16, 256, 'orb', (120, 170, 225), (250, 253, 255), 0.97, 4),
           'glint': (34, 128, 'star', (90, 235, 240), (250, 255, 255), 0.97, 3), 'speck': (34, 256, 'specks', (70, 230, 230), (235, 255, 255), 0.80, 2),
           'spark': (30, 256, (6, 2, 4, 3), (255, 95, 15), (255, 225, 140), 0.97, 3), 'dust': (48, 256, (16, 2, 2, 0), (150, 145, 150), (225, 222, 225), 0.75, 2),
           'blue': (42, 128, 'glow', (20, 80, 255), (170, 220, 255), 0.90, 2), 'gust': (30, 128, 'glow', (170, 190, 215), (230, 238, 250), 0.35, 1),
           'flare': (60, 256, 'star', (80, 140, 255), (245, 250, 255), 0.97, 3),
           'flake': (95, 512, 'flake', (14, 6, 24), (14, 6, 24), 1.0, 1),
           'ray': (270, 512, (3, 1, 1, 0, 0.5), (50, 225, 235), (240, 255, 255), 0.60, 2), 'violet': (520, 512, 'burst', (145, 28, 212), (255, 225, 255), 0.95, 4),
           'streaks': (420, 512, (('p_thr200_50000', 7), 'round'), (225, 25, 60), (255, 120, 170), 0.40, 1), 'shell': (330, 512, 'rim', (255, 120, 200), (255, 220, 245), 0.22, 1),
           'rose': (400, 512, (3, 1, 1, 0, 0.45), (235, 90, 200), (255, 240, 252), 0.60, 2), 'star': (230, 512, (3, 1, 1, 0, 0.7), (225, 40, 225), (255, 245, 255), 0.95, 4),
           'kick': (280, 512, (3, 1, 1, 0, 0.7), (60, 120, 255), (245, 250, 255), 0.72, 3), 'wave': (310, 512, 'rim', (70, 125, 255), (190, 220, 255), 0.50, 1),
           'bolt': (230, 512, (13, 4, 4, 4), (255, 120, 40), (255, 235, 200), 0.95, 3)}
# {kind: its cards, each (picture, how many, None: on its place all the time, a number: a flash of so many frames, or a stream: each card lives `life` frames
# where its place was when it began, up to `wide` cm beside it, and goes the way `to`; or (frames, size at first, at last): it opens, and its cards go out one by one:
# a card has no brightness of its own, so that is how it fades)}
KINDS = {'aura': (('ice', 1, None), ('mist', 16, dict(life=46, wide=14, to=(0, -22, 0), still=0.3))), 'fire orb': (('fire', 1, None),), 'ice orb': (('frost', 1, None),),
         'holy': (('ice', 1, None),), 'flare': (('flare', 1, 18),), 'glint': (('glint', 1, 22), ('speck', 2, dict(life=20, wide=22, to=(0, 12, 0)))),
         'sparks': (('spark', 10, dict(life=22, wide=65, to=(0, 45, 0))),), 'dust': (('dust', 12, dict(life=50, wide=80, to=(0, 45, 0))),),
         'shot': (('blue', 1, None), ('blue', 9, dict(life=14, wide=3, to=(0, 0, 0)))), 'gust': (('gust', 4, dict(life=14, wide=25, to=(0, 18, 0))),),
         'flakes': (('flake', 1, dict(life=54, wide=40, to=(0, 40, 0))),),
         'surge': (('ray', 4, (14, 0.6, 1)),), 'violet': (('violet', 1, 21),), 'blaze': (('rose', 3, (10, 0.8, 1)), ('star', 1, 48)), 'polar': (('streaks', 4, (24, 0.45, 1)), ('shell', 2, (8, 0.8, 1))),
         'kick': (('kick', 3, (14, 0.5, 1)), ('wave', 3, (11, 0.25, 1.1)), ('bolt', 1, 9))}


def records(data):
    """an Event_<scene>.bin -> [(effect, place (4, 4) cm, the NT bone it is on or None, first frame, frames, frames it has run before,
    if the bone is one of the item's in the scene)]"""
    out = []
    for m in re.finditer(rb'EV_([A-Za-z0-9_]+)\0', data):
        i = m.start()
        if i < 0x30 or i + 0x78 > len(data):
            continue
        lead, _, bone, thing = struct.unpack_from('<4i', data, i + 0x50)
        if lead < 0:                                         # a shorter record: when it ends, not where it is
            continue
        x, y, z, w = struct.unpack_from('<4f', data, i - 0x20)
        n = x * x + y * y + z * z + w * w
        M = np.eye(4)
        if n > 0.5:
            s = 2 / n
            M[:3, :3] = [[1 - s * (y * y + z * z), s * (x * y - z * w), s * (x * z + y * w)], [s * (x * y + z * w), 1 - s * (x * x + z * z), s * (y * z - x * w)],
                         [s * (x * z - y * w), s * (y * z + x * w), 1 - s * (x * x + y * y)]]
        M[:3, 3] = struct.unpack_from('<3f', data, i - 0x30)
        at, long = struct.unpack_from('<2f', data, i + 0x70)
        out.append((m[1].decode(), M, bone if bone > 0 else None, int(at), int(long), lead, bone > 0 and thing == 3))
    return out


def _sprite(name, tex):
    """RGBA of one of SPRITES"""
    from PIL import Image
    _, n, src, edge, core, most, layers = SPRITES[name]
    y, x = (np.mgrid[:n, :n] + 0.5) / n * 2 - 1
    r, hot = np.hypot(x, y), None                            # (hot: where its colour is the thick parts', if not where it covers most)
    if src == 'glow':
        a = np.exp(-(r / 0.42) ** 2)
    elif src == 'star':
        a = np.exp(-(r / 0.25) ** 2) + 0.9 * np.exp(-np.abs(x) / 0.35 - (y / 0.035) ** 2) + 0.9 * np.exp(-np.abs(y) / 0.35 - (x / 0.035) ** 2)
    elif src == 'burst':                                     # fills the picture, brighter rays in it
        q = np.arctan2(y, x)
        ray = sum(np.cos(m * q + f) for m, f in ((5, 1.0), (9, 4.0), (14, 2.5), (23, 0.6))) / 4
        a = np.exp(-(r / 0.68) ** 4) * 0.92
        hot = 0.3 + (0.12 + 0.3 * ray) * np.clip(1.1 - r / 0.6, 0, 1) + 0.7 * np.exp(-(r / 0.16) ** 2)
    elif src == 'rim':
        a = 0.6 * np.exp(-((r - 0.84) / 0.012) ** 2) + 0.4 * np.exp(-np.abs(r - 0.84) / 0.05) + 0.1 * (r < 0.84) * (r / 0.84) ** 3
    elif src == 'orb':                                       # a ball with veins, half the card wide, and its light around it
        rng, v = np.random.default_rng(11), np.zeros((n, n))
        for q in range(1, 6):
            g = rng.uniform(0, 6.3, 3)
            v += np.sin(q * 5 * (x * np.cos(g[0]) + y * np.sin(g[0])) + g[1] + 2.2 * np.sin(q * 3.1 * (y - x) + g[2])) / q
        ball, vein = np.clip((0.5 - r) / 0.03, 0, 1), np.clip(1 - np.abs(v) / 0.55, 0, 1)
        light = np.clip(vein + 0.9 * np.exp(-((x + 0.15) ** 2 + (y + 0.18) ** 2) / 0.012) + 0.5 * np.clip((r - 0.36) / 0.14, 0, 1), 0, 1)
        halo = 0.55 * np.exp(-np.clip(r - 0.48, 0, 9) / 0.13) * np.clip((1 - r) / 0.12, 0, 1)
        edge, core = np.array(edge, float), np.array(core, float)
        rgb = ball[..., None] * (edge + (core - edge) * light[..., None]) + (1 - ball[..., None]) * (0.45 * edge + 0.55 * core)
        a = np.minimum(1 - (1 - np.minimum(np.maximum(ball * most, halo), 0.97)) ** (1 / layers), 0.49)
        return np.clip(np.dstack([rgb, a * 255]), 0, 255).round().astype(np.uint8)
    elif src == 'flake':                                     # many hard ones on a card: a bone each would be too many
        rng, a = np.random.default_rng(3), np.zeros((n, n))
        for _ in range(70):
            cx, cy, w, h, t = *rng.uniform(-0.8, 0.8, 2), rng.uniform(0.012, 0.042), rng.uniform(0.009, 0.025), rng.uniform(0, 3)
            u, v = (x - cx) * np.cos(t) + (y - cy) * np.sin(t), (y - cy) * np.cos(t) - (x - cx) * np.sin(t)
            a = np.maximum(a, np.abs(u) / w + np.abs(v) / h < 1)
    elif src == 'specks':                                    # a few loose ones on a card, for the same reason
        rng, a = np.random.default_rng(4), np.zeros((n, n))
        for _ in range(12):
            q, d, size = rng.uniform(0, 6.3), rng.uniform(0.05, 0.85), rng.uniform(0.015, 0.05)
            a = np.maximum(a, np.exp(-((x - d * np.cos(q)) ** 2 + (y - d * np.sin(q)) ** 2) / size ** 2))
    elif src[1] == 'round':
        p = tex[src[0]].astype(float)
        a = p[..., 3] / 255 * p[..., :3].max(-1) / 255
        h, w = a.shape
        v = np.clip(0.95 - (r - 0.3) / 0.7 * 0.95, 0, 0.999)
        a = a[(v * h).astype(int), ((np.arctan2(y, x) / (2 * np.pi)) * 3 % 1 * w).astype(int) % w] * np.clip((r - 0.25) / 0.45, 0, 1) ** 2 * np.clip((1 - r) / 0.5, 0, 1)
        a = (a / max(a.max(), 1e-6)) ** 0.8
    else:
        i, cols, rows, cell, *power = src
        p = tex[i].astype(float)
        h, w = p.shape[0] // rows, p.shape[1] // cols
        p = p[cell // cols * h:, cell % cols * w:][:h, :w]
        a = p[..., 3] / 255 * p[..., :3].max(-1) / 255       # (some lie on black, some are see-through)
        a = np.array(Image.fromarray((a / max(a.max(), 1e-6) * 255).astype(np.uint8)).resize((n, n), Image.LANCZOS)) / 255
        a = a ** power[0] * np.clip((1 - r) / 0.75, 0, 1) if power else a
    a = np.clip(a, 0, 1) * (np.clip((1 - r) / 0.12, 0, 1) if src != 'flake' else 1)
    rgb = np.array(edge, float) + (np.array(core, float) - edge) * np.clip((a if hot is None else hot) * 1.6 - 0.5, 0, 1)[..., None]
    if src != 'flake':
        a = np.minimum(1 - (1 - np.minimum(a * most, 0.97)) ** (1 / layers), 0.49)
    return np.clip(np.dstack([rgb, a * 255]), 0, 255).round().astype(np.uint8)


def _picture(kind, tex):
    """RGBA; tex: the scene's pictures by number"""
    if kind in SPRITES:
        return _sprite(kind, tex)
    from PIL import Image
    n = {'rift': 512, 'flash': 256, 'dot': 64, 'puff': 128}[kind]
    y, x = (np.mgrid[:n, :n] + 0.5) / n * 2 - 1
    r, a = np.hypot(x, y), np.arctan2(y, x)
    fit = lambda i: np.array(Image.fromarray(tex[i]).resize((n, n), Image.LANCZOS)).astype(float)
    if kind == 'rift':
        sky = np.clip(fit(50)[..., :3] * [1.5, 0.9, 1.9] * (0.5 + 1.2 * np.clip(y + 0.3, 0, 1))[..., None], 0, 255)
        d = r - 0.83 - 0.007 * np.sin(7 * a + 1) - 0.005 * np.sin(13 * a)              # (the rim is electric: uneven)
        core = np.exp(-(d / (0.032 + 0.022 * np.sin(5 * a) ** 2)) ** 2)
        glow = np.exp(-np.abs(d) / 0.075)
        rgb = np.where((d > 0)[..., None], [150., 110, 255], sky + ([150., 110, 255] - sky) * glow[..., None])
        rgb = rgb * (1 - core[..., None]) + np.array([248., 242, 255]) * core[..., None]
        alpha = np.where(d < 0, 1.0, np.maximum(glow, core)) * np.clip((1 - r) / 0.06, 0, 1)
    else:
        if kind == 'puff':
            alpha = np.clip(1.15 - r, 0, 1) ** 1.5 * np.clip(fit(30)[..., 3] / 110 + 0.35, 0, 1)
            rgb = np.tile([22., 14, 30], (n, n, 1))
        else:
            alpha = fit({'flash': 3, 'dot': 2}[kind])[..., 3] / 255 * np.clip((1 - r) / 0.1, 0, 1)
            rgb = np.array([120., 85, 255]) + (np.array([255., 250, 255]) - [120., 85, 255]) * np.clip(alpha * 1.6 - 0.5, 0, 1)[..., None]
        alpha = np.minimum(1 - (1 - np.minimum(alpha, 0.97)) ** (1 / LAYERS[kind]), 0.49)
    return np.clip(np.dstack([rgb, alpha * 255]), 0, 255).round().astype(np.uint8)


class Effects(Summon):
    soft, item = True, 'nt_fx'

    def __init__(self, nt, recipe, code):
        self.nt, self.code, self.recipe, self.light = nt, code, recipe, True
        self.kinds = recipe['effects']                       # {NT's effect: 'rift', 'flash', 'dots', 'smoke' or one of KINDS}
        self.size = recipe.get('effect_size', {})            # {NT's event: how much larger all of it is there}
        old = {'rift': (('rift', 1),), 'flash': (('flash', 1),), 'dots': (('dot', DOTS),), 'smoke': (('puff', DOTS),)}
        # each card: (its picture, its kind, which layer of the kind, which set: as many as there are of the kind at once, the recipe's `effect_sets`)
        self.slots = [(c[0], kind, layer, n) for kind in dict.fromkeys([*[o for o in old if o in self.kinds.values()], *self.kinds.values()])
                      for n in range(recipe.get('effect_sets', {}).get(kind, 1)) for layer, c in enumerate(old.get(kind) or KINDS[kind]) for _ in range(c[1])]
        self.cards = [c[0] for c in self.slots]
        self.names = [self.item] + ['%s_%02d' % (self.item, i) for i in range(1, len(self.cards))]
        self.to = {i: i for i in range(len(self.cards))}
        look = list(dict.fromkeys(self.cards))
        need = {'rift': [50], 'flash': [3], 'dot': [2], 'puff': [30]}
        need.update({k: [v[2][0]] if isinstance(v[2], tuple) else [] for k, v in SPRITES.items()})
        tex = {i: None for k in look for i in need[k]}
        if tex:
            for i in tex:
                path, number = (recipe['effect_pictures'], i) if isinstance(i, int) else ('rtm/%s/Event_%s.gepk' % (i[0], i[0]), i[1])
                d = nt.read(path)
                tex[i] = g1t.decode(d[d.index(b'GT1G'):], number)
        self.pics = [_picture(k, tex) for k in look]
        self.subs, self.col = [], {}
        for i, k in enumerate(self.cards):                    # (both sides: the game leaves out what faces away)
            w, h = SIZE.get(k) or SPRITES[k][:1] * 2
            layers = SPRITES[k][6] if k in SPRITES else LAYERS.get(k, 1)
            P = np.array([[-w, -h, 0], [w, -h, 0], [w, h, 0], [-w, h, 0]])
            s = SimpleNamespace(positions=np.concatenate([P, P]), triangles=np.tile([[0, 1, 2], [0, 2, 3], [4, 6, 5], [4, 7, 6]], (layers, 1)), uvs=np.tile([[0., 1], [1, 1], [1, 0], [0, 0]], (2, 1)),
                                joints=np.full((8, 1), i), weights=np.ones((8, 1)))
            self.subs.append(s)
            self.col[id(s)] = look.index(k)

    def note(self):
        return '%s, %d cards' % (', '.join(sorted(self.kinds)), len(self.cards))

    def track(self, script, events, k, sk=None):
        """-> {bone name: its way through the scene (n, 4, 4)}, None where the scene has none"""
        out, start, any_ = np.tile(np.diag([0., 0, 0, 1]), (len(self.cards), sum(n for _, n in events), 1, 1)), 0, False
        for e, n in events:
            q = '%sp_%s_%s' % ('' if e.isdigit() else 'charaselect_', self.code, e)
            path = 'rtm/%s/Event_%s' % (q, q)
            if path + '.bin' in self.nt.by_path:
                cams, bodies = shots(pack(self.nt.read(path + '_Motion.motpack')))
                R = camera(cams, 1.0)[1]
                w = np.concatenate([nt_worlds(sk, b, c.frames) for b, c in zip(bodies, cams)])
                bone = {int(b.name[5:]): i for i, b in enumerate(sk.bones)}
                things = None
                for name, M, on, at, long, lead, thing in records(self.nt.read(path + '.bin')):
                    if name not in self.kinds:
                        continue
                    f = np.arange(at, min(at + long, n))
                    if thing:
                        things = things or self._thing(path, bone, w)
                        P = things[0][f, things[1][on]] @ M
                    else:
                        P = np.tile(M, (len(f), 1, 1)) if on is None else w[f, bone[on]] @ M
                    any_ = True
                    self._lay(self.kinds[name], out[:, start:start + n], f, P, f - at + lead, at + long - f, R[f], at + long < n, self.size.get(e, 1.0))
            start += n
        if not any_:
            return None
        out[..., :3, 3] *= k
        return dict(zip(self.names, out))

    def _thing(self, path, bone, w):
        """the item of a scene (Golbez's dragon, Jecht's ball, Garland's sword): the ways of its bones (n, bones, 4, 4) and {NT's number: index}"""
        from .build import gmpk_split
        there = hangs(self.nt.read(path + '.bin'))
        paths = [self.recipe[k]['path'] for k in ('summon', 'item') if self.recipe.get(k)] + list((self.recipe.get('weapons') or {}).get('items', {}).values())
        item = next(p for p in paths if re.match(r'item/(w_[a-z]{3}\d{3}_\d+)', p)[1] in there)
        sk = g1m.Skeleton.from_g1m(next(b for t, b in gmpk_split(self.nt.read(item)) if t == 'g1m'))
        at = {int(b.name[5:]): i for i, b in enumerate(sk.bones)}
        clips = [c for c in pack(self.nt.read(path + '_Motion.motpack')) if 0.6 * len(at) < len(c.bones) and set(c.bones) <= set(at)]
        clips = [c for c in clips if len(c.bones) == max(len(x.bones) for x in clips)]      # (as Summon: not the fighter's own)
        if sum(c.frames for c in clips) == len(w):
            return np.concatenate([nt_worlds(sk, c, c.frames) for c in clips]), at
        hand = there[re.match(r'item/(w_[a-z]{3}\d{3}_\d+)', item)[1]]                      # no motion of its own: as it is, on its bone
        return w[:, bone[22 if hand is None else hand]][:, None] @ np.stack([b.matrix() for b in sk.bones]), at

    def _lay(self, kind, out, f, P, age, left, R, ends, by=1.0):
        """one effect: out[card, frame] for the frames f; P its places, age and left frames, the camera's turn"""
        def put(i, at, size, turn):
            M = np.tile(np.eye(4), (len(f), 1, 1))
            M[:, :3, :3] = turn * np.asarray(size)[:, None, None] * by
            M[:, :3, 3] = at
            out[i, f] = M
            if f[0] and not out[i, f[0] - 1, :3, :3].any():  # (the picture between two frames is a blend of them: it grows on its place)
                out[i, f[0] - 1, :3, 3] = M[0, :3, 3]
        sets = sorted({c[3] for c in self.slots if c[1] == kind})
        free = [n for n in sets if not any(out[i, f, :3, :3].any() for i, c in enumerate(self.slots) if c[1] == kind and c[3] == n)]
        mine = [(i, c) for i, c in enumerate(self.slots) if c[1] == kind and c[3] == (free or sets)[0]]
        ids = lambda k: [i for i, c in mine if c[0] == k]
        if kind == 'rift':
            size = np.interp(age, *GROW) * (np.clip(left / 8, 0.02, 1) if ends else 1)
            U = P[:, :3, :3] / np.maximum(np.linalg.norm(P[:, :3, :3], axis=1, keepdims=True), 1e-6)
            put(ids('rift')[0], P[:, :3, 3], size * (1 + 0.012 * np.sin(age * 1.9)), U)
        elif kind == 'flash':
            put(ids('flash')[0], P[:, :3, 3], np.interp(age, (0, 2, 5, 14), (0.3, 1.0, 0.8, 0.0)), R)
        elif kind in KINDS:
            for layer, (card, count, how) in enumerate(KINDS[kind]):
                cards = [i for i, c in mine if c[2] == layer]
                if isinstance(how, tuple):
                    life, first, last = how
                    size = first + (last - first) * (1 - (1 - np.clip(age / life, 0, 1)) ** 2)
                    for j, i in enumerate(cards):
                        on = age < life * (len(cards) + j + 1) / (2 * len(cards))
                        put(i, P[:, :3, 3], size * on, R)
                        gone = np.flatnonzero(~on)
                        if len(gone) and gone[0]:            # its first frame away it is as large, 1 km under the floor: blended, it would be there half as large
                            out[i, f[gone[0]]] = out[i, f[gone[0]] - 1]
                            out[i, f[gone[0]], 1, 3] -= 1e5
                    continue
                if not isinstance(how, dict):                # (it flickers a little)
                    size = np.interp(age, (0, 5), (0.2, 1)) * (1 + 0.05 * np.sin(age * 1.7)) if how is None else np.interp(age, (0, 3, how), (0.2, 1, 0))
                    put(cards[0], P[:, :3, 3], size * (np.clip(left / 6, 0, 1) if ends else 1), R)
                    continue
                any_ = np.random.default_rng(7).random((len(sets), count, 16, 6))[mine[0][1][3]]
                for j, i in enumerate(cards):
                    step = age + how['life'] * (j / count + mine[0][1][3] / len(sets))      # (the sets don't come and go together)
                    t, life = step % how['life'] / how['life'], (step // how['life']).astype(int) % 16
                    u = any_[j, life]
                    way = u[:, :3] * 2 - 1
                    at = P[np.clip(np.arange(len(f)) - np.round(t * how['life']).astype(int), 0, None), :3, 3]
                    born = age - t * how['life'] >= -how['life'] / 2
                    size = (0.45 + 0.75 * t) * np.sin(np.pi * np.clip(t, 0.06, 1)) ** 0.6 * (0.7 + 0.6 * u[:, 3]) * born * (np.clip(left / 8, 0, 1) if ends else 1)
                    c, d = np.cos(u[:, 4] * 6.3 + t * 0.5), np.sin(u[:, 4] * 6.3 + t * 0.5)
                    roll = np.tile(np.eye(3), (len(f), 1, 1))
                    roll[:, 0, 0], roll[:, 0, 1], roll[:, 1, 0], roll[:, 1, 1] = c, -d, d, c
                    if 'still' in how:                       # less of it where the place doesn't move
                        go = np.linalg.norm(np.gradient(P[:, :3, 3], axis=0), axis=1) if len(f) > 1 else np.zeros(1)
                        size = size * (how['still'] + (1 - how['still']) * np.clip(go / 4, 0, 1))[np.clip(np.arange(len(f)) - np.round(t * how['life']).astype(int), 0, None)]
                    put(i, at + (way * how['wide'] * (0.4 + 0.6 * t)[:, None] + np.outer(t, how['to'])) * by, size, R @ roll)
        else:                                                # dots and smoke: each lives `life` frames over and over, from the middle outward
            rng = np.random.default_rng(5)
            card, life = ('dot', 34) if kind == 'dots' else ('puff', 48)
            for j, i in enumerate(ids(card)):
                way = rng.normal(size=3) * [1, 0.8, 1] + [0, 0.5, 0]
                way /= np.linalg.norm(way)
                t = ((age + j * life / DOTS) % life) / life
                born = age - t * life >= -life / 2           # (the first ones aren't there at once)
                far = (25 + 75 * t) if card == 'dot' else (10 + 60 * t)
                size = np.sin(np.pi * t) * (0.6 + 0.8 * rng.random()) * np.clip(left / 10, 0, 1) * born
                put(i, P[:, :3, 3] + way * far[:, None], size, R)


class Extras:
    """what a fighter's scenes have besides the body: the Summon and the Effects of the recipe, used as one"""

    def __init__(self, parts):
        self.parts, self.soft = parts, any(p.soft for p in parts)

    def note(self):
        return '; '.join(p.note() for p in self.parts)

    def track(self, *a):
        return {n: M for p in self.parts for n, M in (p.track(*a) or {}).items()} or None

    def add(self, body, k, draw):
        for p in self.parts:
            body = p.add(body, k, draw)
        return body

    def pictures(self, body, folder):
        for p in self.parts:
            p.pictures(body, folder)
