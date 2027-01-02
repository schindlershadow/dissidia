"""The light effects of an NT fighter's own moves and the weapons he throws (docs/nt-moves.md "Light effects"): NT's meshes, pictures and colours, on the frames, bones and
places NT shows them, as effects of 012 (effect_maker.py) bound to his motions; the thrown ones are the pictures of his projectiles.
A flash with rays, the lightning along the way of a warp and the splinters are made here after films of NT (`star`, `bolt`). NT's flames, smoke and dust have its pictures, colours and sizes (gepk.sprites, `flames`).
What NT's effect files say about their course in time is not read (gepk.py): how an effect grows and fades, how many flames there are and how they fly is made here, by its kind in LOOKS."""
import json
import os
import struct
from dataclasses import replace

import numpy as np

from . import effect_maker as fx
from .burst import WEAPONS
from .effect_maker import ALPHA, WHITE, Piece

CARD, STAR, CRYSTAL, DEBRIS = 10, 40, 13, 41                    # NT's meshes: a flat card, a star, the first of the crystals every effect may end with, pebbles
ARMS = 65, 86, 141, 143                                         # its weapons: sword, greatsword, lance, dagger
SECTORS, SWEEP = 6, 5                                           # a slash is cut into so many parts, which light up one after the other in so many ticks, as the blade passes
# NT's effect -> how it goes. Those not here are left out. (sword_01, dagger_02 and dagger_03 are sword_00 with other thicknesses)
LOOKS = {
    'sword_00_slash': 'slash', 'sword_01_slash': '=sword_00_slash', 'dagger_02_slash': '=sword_00_slash', 'dagger_03_slash': '=sword_00_slash', 'greatsword_00_slash': 'slash',
    'shiftbreak_03_slash': 'slash', 'shiftcharge_05_slash': 'slash', 'shiftassault_05_slash': 'slash',
    'lance_00_thrust': 'thrust', 'lance_01_thrust': 'thrust', 'shiftbreak_05_thrust': 'thrust',
    'lance_02_wind': 'wind', 'shiftassault_07_wind': 'wind', 'shiftjump_04_wind': '=lance_02_wind', 'lance_03_backflip': '=lance_02_wind',
    'wind_weapon': 'gust', 'dust_grass_m': 'dust', 'dust_grass_s': '=dust_grass_m', 'dust_grass_l': '=dust_grass_m', 'shiftjump_00_lance': 'aura', 'shiftassault_00_dagger': 'aura',
    'greatsword_02_shock': 'burst', 'greatsword_03_shock': '=greatsword_02_shock', 'hpatk_00_start': 'burst', 'shiftjump_02_sign': 'sign', 'shiftjump_03_exp': 'burst', 'greatsword_06_exp': 'burst',
    'shift_02_flash': 'flash', 'shift_04_shoot': '=shift_02_flash', 'shift_05_shoot2': '=shift_02_flash', 'dagger_00_shoot': '=shift_02_flash', 'shiftbreak_00_shoot': 'flash', 'shiftcharge_02_flash': 'flash',
    'shift_01_charge': 'charge', 'shiftcharge_01_charge': 'charge',
    'shiftbreak_06_hit': 'hit', 'shiftbreak_07_hit_l': 'hit', 'shiftcharge_07_hit': 'hit', 'shiftassault_08_hit': 'hit',          # (on the foe: the hit table names them, not a timeline)
    **{'flash_0%d_%s' % x: 'glow' for x in enumerate(('blue', 'red', 'white', 'yellow', 'purple'))},
    **{'appear_0%d_%s' % x: 'appear' for x in enumerate(('sword', 'greatsword', 'lance', 'dagger'))}}
# NT's points of light where he comes out of a warp and along the lance: `arrived`, `aura` have them. The glow of its own EX skills: Armiger has another
ELSEWHERE = {'shift_03_particle', 'shiftbreak_04_particle', 'shiftjump_05_particle', 'shiftcharge_06_particle', 'shiftassault_06_particle', 'shiftjump_01_lanceparticle', 'buff', 'debuff'}
DUST = {'s': .6, 'm': 1., 'l': 1.6}                              # NT's dust at his feet is three effects with the same pieces, each larger
AURAS = {'shiftjump_00_lance': ((.7, .78, 1.), .8), 'shiftassault_00_dagger': ((.55, .2, 1.), .4)}      # the light on a weapon before a warp: its colour, size (m)
# what flies: NT's effect -> (the mesh of the weapon, its picture, how it turns: None the point ahead, a number: degrees a tick about its broad side; the light round it)
FLIGHTS = {'dagger_01_bullet': (55, 152, None, (.1, .5, 1.)), 'shift_00_sword': (65, 143, None, (.1, .5, 1.)), 'shiftbreak_01_sword': (65, 143, None, (1., .12, .08)),
           'shiftcharge_00_greatsword': (86, 146, 24., (1., .6, .12)), 'phantom_03_bullet': ((128, 134, 116, 124, 126, 132), 125, None, (.3, .6, 1.))}       # (six of the 13 royal arms, those told apart best: the package has room for no more; NT picks one each time)
SIZE = {'wind_weapon': .6, 'shiftbreak_00_shoot': .6, 'shift_02_flash': .5, 'shiftjump_03_exp': .7, 'shiftjump_02_sign': .6, 'greatsword_06_exp': .7, 'hpatk_00_start': .7, 'shiftbreak_06_hit': .5, 'shiftbreak_07_hit_l': .6, 'shiftcharge_07_hit': .6, 'shiftassault_08_hit': .6}               # NT's own hide the fight on 012's screen: made smaller
AZURE, PEARL, GOLD = (.12, .45, 1.), (.7, .82, 1.), (1., .6, .14)
WARPS = {'flash_00_blue': AZURE, 'flash_01_red': (1., .14, .1), 'flash_02_white': PEARL, 'flash_03_yellow': GOLD, 'flash_04_purple': (.55, .2, 1.)}       # where he comes out of a warp: its colour
# a star with rays and a wide streak on top of what NT's effect has: (its colour, how large, ticks, how many splinters of glass hang round it)
STARS = {'shiftbreak_06_hit': ((1., .14, .1), .8, 18, 4), 'shiftbreak_07_hit_l': ((1., .14, .1), 1.5, 30, 6), 'shiftcharge_07_hit': (GOLD, 1.5, 30, 6), 'shiftassault_08_hit': ((.55, .2, 1.), 1.5, 30, 6),
         'shift_02_flash': (AZURE, .35, 16, 0), 'shiftbreak_00_shoot': ((1., .14, .1), .5, 18, 0), 'shiftcharge_02_flash': (GOLD, .5, 18, 0),
         'hpatk_00_start': (AZURE, 1., 26, 14), 'shiftjump_03_exp': (PEARL, 1.7, 34, 18), 'greatsword_06_exp': (AZURE, .8, 24, 0), **{n: (c, .75, 24, 12) for n, c in WARPS.items()}}
CRYSTAL_IN = 57, 85                                             # NT's motions he is crystal in (HP attacks, the warp); the last one of each move only so many ticks
CRYSTAL_END = {'C': 60, '7': 100}
# the lightning along the way he came: a warp (0x0840) draws it itself from end to end, in the colour of its moves
WAYS = {'70': 'flash_01_red', '71': 'flash_02_white', '72': 'flash_03_yellow', '73': 'flash_04_purple', '85': 'flash_00_blue'}
GONE = 12, 20                                                    # the ticks of 73xA in which he is unseen; on the last one his clip carries him where he faces (0x0242), then he turns to the foe
ARRIVES = {'0x0940': 14, '0x0242': 2}                           # ticks after the event of a warp at which he is there
DASH = '0x0B06'                                                   # NT's ground dash to the foe
DODGES = {16: 'floor', 17: 'floor', 18: 'air', 19: 'floor'}         # 012's dodges look like a warp: motion -> whose ghost
UNSEEN = 2, 20                                                     # the ticks of a dodge in which only the ghosts are seen; nothing can hit him then anyway
TRACES = 0, 5, 10, 16                                              # the ticks of a dodge at which a ghost stays behind on his way
BANTER = 'NT__900A'                                                # his long banter's
VICTORY = 'NT__910A'                                               # his victory motion (scenes.py)
STUCK = 34                                                       # ticks a royal arm stays in the foe it dived at (NT: about half a second)
GOES = 46                                                        # ticks it takes to go after that (`stuck`: its last chips)
STEEP = 60.                                                      # degrees: how steeply it stands in him
WEAPON = (('shiftbreak', 'sword'), ('shiftjump', 'lance'), ('shiftcharge', 'great'), ('shiftassault', 'dagger'), ('greatsword', 'great'), ('sword', 'sword'), ('lance', 'lance'), ('dagger', 'dagger'))
TRAIL = {'sword': 12, 'great': 14, 'lance': 10, 'dagger': 10}   # ticks a blade's band is long
ECHOES = 0, 2, 4, 6, 9, 12                                      # ticks after a weapon comes at which a copy of it in glass stays behind
DOUBLES, DOUBLE_SIDES = (1, 6, 11), 2400                        # ticks after a warp at which a double of him comes; triangles of one


def tint(draw):
    """(stored blue, green, red)"""
    b, g, r, a = draw.colour
    return np.array((r, g, b), float) / 255, a / 255


def shown_parts(draws):
    """the draws of an effect that are its own light: not the crystals it ends with, no pebbles, not what only darkens"""
    out = []
    for d in draws:
        if d.meshes[0] == CRYSTAL:
            break
        if d.blend == 1 and d.meshes[0] not in (DEBRIS, DEBRIS + 4) and max(tint(d)[0]) * tint(d)[1] > .1:
            out.append(d)
    return out


def bends(a):
    """a picture (h, w, 4) 0..255 that says how far NT moves what is behind it, not a colour: full blue, green half"""
    a = np.asarray(a)[..., :3].astype(int)
    return a[..., 2].min() >= 245 and np.abs(a[..., 1] - 128).max() <= 32 or np.abs(np.median(a.reshape(-1, 3), 0) - (0, 128, 255)).max() <= 8


def ball(P):
    """a closed sphere: NT fades it towards the middle as the eye sees it, 012 can only draw all of it, a white dome"""
    P = P - (P.max(0) + P.min(0)) / 2
    r = np.linalg.norm(P / np.maximum(np.abs(P).max(0), 1e-6), axis=1)
    return len(P) > 100 and np.ptp(P, axis=0).min() > .1 and r.min() > .97 and r.max() < 1.03


def clean(P, T):
    """without the points at the corners of a box that NT's meshes have only to tell their extent"""
    q = np.abs(P)
    corner = (np.ptp(q, axis=1) < 1e-6) & (q[:, 0] > .4)
    return T[~corner[T].any(1)]


def euler(R):
    from scipy.spatial.transform import Rotation
    return Rotation.from_matrix(R).as_euler('XYZ', degrees=True)


class Shop:
    """NT's meshes and pictures in the effect package, each once"""

    def __init__(self, maker, nt, code):
        from . import g1t, gepk
        data = nt.read('effect/e_%s.gepk' % code)
        self.m, self.part, self.g1t, self.F = maker, gepk.parts(data), g1t, gepk
        self.archive, self.nt = nt, gepk.meshes(self.part[0])
        self.draws = {n[len('e_%s_' % code):]: gepk.draws(p) for n, p in zip(gepk.names(data), self.part[2:])}
        self.sprites = {n[len('e_%s_' % code):]: p for n, p in zip(gepk.names(data), self.part[2:])}
        self.pics, self.meshes = {}, {}

    def film(self, s):
        """four pictures of NT's sprite `s` as cards a metre wide: NT plays them as a film, here each flame has one of them, it is gone too soon to tell"""
        key = 'film', s.picture, s.blend
        if key not in self.meshes:
            from PIL import Image
            im, soft = Image.fromarray(np.asarray(self.g1t.decode(self.part[1], s.picture)).astype(np.uint8)).convert('RGBA'), np.clip((1 - np.abs(np.arange(64) - 31.5) / 32) * 5, 0, 1)
            sheet, ends = np.zeros((128, 128, 4)), [(x, y) for y in (0, 1) for x in (0, 1)]
            for (x, y), cell in zip(ends, np.linspace(0, len(s.cells) - 1, 6).round().astype(int)[1:5]):
                (l, r), (t, b) = (sorted(s.cells[cell][j::2]) for j in (0, 1))
                q = np.asarray(im.crop([round(v) for v in (l * im.width, t * im.height, r * im.width, b * im.height)]).resize((64, 64), Image.LANCZOS)) / 255.
                a = (q[..., 3] * np.minimum.outer(soft, soft))[..., None]                                          # (no straight edges)
                sheet[64 * y:64 * y + 64, 64 * x:64 * x + 64] = np.dstack([q[..., :3] * a, np.ones((64, 64))]) if s.blend else np.dstack([q[..., :3], a])
            pic = self.m.picture(sheet)
            self.meshes[key] = [self.m.card(pic, .5, .5, uv=(.5 * x + .004, .5 * y + .004, .5 * x + .496, .5 * y + .496), blend=fx.ADD if s.blend else fx.ALPHA) for x, y in ends]
        return self.meshes[key]

    def picture(self, n, solid=False):
        from .burst import small
        if (n, solid) not in self.pics:
            a = np.asarray(self.g1t.decode(self.part[1], n))
            h, w = (min(x, 128) for x in a.shape[:2])
            a = small(a, w, h)
            if not solid:                                       # light is added: what it lets through is dark
                a = np.dstack([a[..., :3] * a[..., 3:], np.ones(a.shape[:2])])
            self.pics[n, solid] = self.m.picture(a)
        return self.pics[n, solid]

    def _read(self, n):
        m, F = self.nt[n], self.F
        P = m.fields[F.POSITION][:, :3].astype(float)
        c = m.fields.get(F.COLOUR)
        return P, clean(P, m.triangles), m.fields[F.UV][:, :2].astype(float), np.full((len(P), 4), 1.) if c is None else c.astype(float) / 255

    def white(self):
        if 'white' not in self.pics:
            self.pics['white'] = self.m.picture(np.ones((8, 8, 4)))
        return self.pics['white']

    def points(self, n):
        P, T, *_ = self._read(n)
        return P[np.unique(T)]

    def mesh(self, n, pic, part=None, blend=fx.ADD):
        """part: one of the SECTORS parts of a slash, the first is where the blade comes from (NT's arcs lie in the y-z plane, from up to down)"""
        key = n, pic, part, blend
        if key not in self.meshes:
            P, T, uv, c = self._read(n)
            if part is not None:
                mid = P[T].mean(1)
                at = (90 - np.degrees(np.arctan2(mid[:, 1], mid[:, 2]))) / 180 * SECTORS
                T = T[np.clip(at.astype(int), 0, SECTORS - 1) == part]
            w = uv[T]
            w = w - np.floor(w.reshape(-1, 2).min(0)) if len(T) else w
            self.meshes[key] = self.m.mesh(P, T, w, c[T] * 8 / 15, self.picture(pic, blend == fx.ALPHA), blend) if len(T) else None
        return self.meshes[key]

    def weapon(self, n, pic, many=700, light=False, glass=False):
        """a weapon with fewer triangles, solid, of light or of white glass (seen on a bright floor too, where light is not); each new side has the picture of the nearest old one"""
        from scipy.spatial import cKDTree
        from .burst import unit
        from .thin import thinned
        key = n, pic, 'weapon', light, glass
        if key not in self.meshes:
            P, T, uv, _ = self._read(n)
            Q, U = thinned(P, T, many)
            near = cKDTree(P[T].mean(1)).query(Q[U].mean(1))[1]
            A, w = P[T[near]], uv[T[near]]
            e1, e2, d = A[:, 1] - A[:, 0], A[:, 2] - A[:, 0], Q[U] - A[:, :1]
            a, b, c = (e1 * e1).sum(1), (e1 * e2).sum(1), (e2 * e2).sum(1)
            k = np.maximum(a * c - b * b, 1e-12)[:, None]
            x, y = np.einsum('ijk,ik->ij', d, e1), np.einsum('ijk,ik->ij', d, e2)
            s, t = ((c[:, None] * x - b[:, None] * y) / k).clip(-1, 2), ((a[:, None] * y - b[:, None] * x) / k).clip(-1, 2)
            uv = (w[:, :1] + s[..., None] * (w[:, 1:2] - w[:, :1]) + t[..., None] * (w[:, 2:] - w[:, :1])).clip(w.min((0, 1)), w.max((0, 1)))
            face = np.cross(Q[U[:, 1]] - Q[U[:, 0]], Q[U[:, 2]] - Q[U[:, 0]])
            face /= np.maximum(np.linalg.norm(face, axis=1, keepdims=True), 1e-12)
            shade = (.42 + .3 * np.abs(face @ unit((.4, .8, .45)))) if not light else np.full(len(U), 8 / 15)
            colour = np.repeat(np.c_[shade, shade, shade, np.full(len(U), 1. if not light and not glass else 8 / 15)][:, None], 3, 1)
            if glass:
                self.meshes[key] = self.m.mesh(Q, U, np.full((len(U), 3, 2), .5), colour, self.white(), fx.ALPHA, pieces=4)
                return self.meshes[key]
            self.meshes[key] = self.m.mesh(Q, U, uv - np.floor(uv.reshape(-1, 2).min(0)), colour, self.picture(pic, not light), fx.ADD if light else fx.ALPHA, pieces=4, solid=not light)
        return self.meshes[key]


def pieces(shop, name, kind, k):
    """an NT effect as [Piece]. k: metres an NT metre"""
    out = []

    def add(d, life, size, light, start=0, part=None, turn=((0, (0, 0, 0)),), gain=1.):
        """size, light: [(tick, factor)]"""
        mesh = shop.mesh(d.meshes[0], d.picture, part)
        if mesh is None:
            return
        col, a = tint(d)
        s = np.array(d.size) / 100 * k * SIZE.get(name, 1.)
        flat = d.meshes[0] in (CARD, STAR)
        gain = gain * min(1., 4 / len(draws))                    # (all of them add up)
        out.append(Piece(mesh, start, life, r=list(turn), s=[(t, s * np.asarray(f, float)) for t, f in size], c=[(t, (*(col * gain), a * f)) for t, f in light], face=int(flat), near=.3))
    draws = [d for d in shown_parts(shop.draws[name]) if not bends(shop.g1t.decode(shop.part[1], d.picture)) and not ball(shop.points(d.meshes[0]))]
    if kind == 'hit':                                           # (the same mesh once: the package is full)
        draws = list({d.meshes[0]: d for d in reversed(draws)}.values())
    for i, d in enumerate(draws):
        if kind == 'slash':
            for j in range(SECTORS):
                add(d, 13, [(0, 1.), (13, 1.05)], [(0, .5), (2, 1.6), (5, 1.1), (13, 0)], round(j * SWEEP / SECTORS), j)
        elif kind == 'thrust':
            add(d, 16, [(0, (.45, .45, .25)), (4, (1, 1, 1)), (16, (1.2, 1.2, 1.1))], [(0, .8), (3, 1.5), (7, 1.), (16, 0)], turn=((0, (0, 0, 40 * i)), (16, (0, 0, 40 * i + 90))))
        elif kind == 'wind':
            add(d, 32, [(0, .5), (10, 1.), (32, 1.3)], [(0, 0), (6, 1.), (14, .8), (32, 0)], turn=((0, (0, 0, 70 * i)), (32, (0, 0, 70 * i + 200))))
        elif kind == 'burst':
            add(d, 26, [(0, .25), (6, .95), (26, 1.15)], [(0, 1.2), (5, 1.4), (12, .8), (26, 0)])
        elif kind == 'hit':                                     # flames and rays thrown out of the middle, each another way
            add(d, 20, [(0, .25), (5, .9), (20, 1.15)], [(0, 1.3), (5, 1.2), (20, 0)], i % 2, turn=((0, (47 * i, 75 * i, 0)),))
        elif kind == 'sign':
            add(d, 50, [(0, (.6, .1, .6)), (10, 1.), (50, 1.04)], [(0, 0), (8, 1.2), (36, .9), (50, 0)], turn=((0, (0, 60 * i, 0)), (50, (0, 60 * i + (90 if i % 2 else -90), 0))))
        elif kind == 'flash':
            add(d, 16, [(0, .3), (4, 1.), (16, 1.2)], [(0, 1.5), (4, 1.3), (16, 0)])
        elif kind == 'glow':
            add(d, 20, [(0, .4), (4, 1.), (20, 1.15)], [(0, .6), (3, 1.), (20, 0)])
        elif kind == 'charge':                                  # drawn in to him again and again while he waits
            for t in range(0, 96, 16):
                add(d, 24, [(0, 1.3), (24, .35)], [(0, 0), (10, .8), (24, 0)], t, turn=((0, (0, 0, 50 * i + 4 * t)), (24, (0, 0, 50 * i + 4 * t + 80))))
    if kind == 'appear':                                        # the weapon in light, then only itself
        d = next(d for d in shop.draws[name] if d.meshes[0] in ARMS)
        out.append(Piece(shop.weapon(d.meshes[0], d.picture, 450, True), 0, 14, s=[(0, 1.02 * k), (14, 1.1 * k)], c=[(0, (1.2, 1.35, 1.5, 1.8)), (6, (.95, 1.1, 1.3, 1.4)), (14, (.5, .7, 1., 0))], near=.05))
    return out


def flames(shop, L, name, kind, k):
    """the flames, smoke and points of light NT's effect throws off: along the way of the blade for a slash, out of the middle for the rest"""
    S = shop.F.sprites(shop.sprites[name])
    g, out, fit, many = np.random.default_rng(29), [], SIZE.get(name, 1.), {'slash': 7, 'hit': 4}.get(kind, 5)
    way = None
    if kind == 'slash':
        d = next(d for d in shop.draws[name] if d.blend == 1 and d.meshes[0] not in (CARD, STAR))
        P = shop.points(d.meshes[0]) * np.array(d.size) / 100 * k
        P = P[np.linalg.norm(P[:, 1:], axis=1) > .75 * np.linalg.norm(P[:, 1:], axis=1).max()]                    # (where the point of the blade goes)
        P = P[np.argsort(-np.arctan2(P[:, 1], P[:, 2]))]
        way = lambda x: P[min(int(x * len(P)), len(P) - 1)]
    for s in [s for s in S if len(s.cells) > 7 and 40 <= max(s.size) < (600 if kind == 'hit' else 400) and not s.streak and s.blend < 2][:2]:
        cards, col, a = shop.film(s), np.array(s.colour[2::-1]) / 255, s.colour[3] / 255
        for i in range(many):
            x, n, size = (i + g.uniform(.2, .8)) / many, int(g.integers(12, 20) if s.blend else g.integers(30, 44)), g.uniform(.8, 1.2) * max(s.size) / 100 * k * fit
            v = g.normal(size=3) * (1, .6, 1)
            v *= (.35 if way else .9) * k * fit / np.linalg.norm(v)
            at = way(x) if way else .25 * v
            light = (1.5 if s.blend else .8) * a
            out.append(Piece(cards[i % 4], round(x * SWEEP) + int(g.integers(0, 3)) if way else int(g.integers(0, 5)), n, p=[(0, at), (n // 3, at + .6 * v), (n, at + v + (0, (.15 if s.blend else .5) * k * fit, 0))],
                             r=[(0, (0, 0, 90 * i)), (n, (0, 0, 90 * i + g.uniform(-50, 50)))], s=[(0, .45 * size), (n // 3, size), (n, 1.35 * size)], c=[(0, (*col, .3 * light)), (3, (*col, light)), (n // 2, (*col, .7 * light)), (n, (*col, 0))], face=1, near=.25))
    dots = [s for s in S if len(s.cells) == 1 and max(s.size) <= 6]
    if dots:
        b = sorted(dots[0].colour[2::-1])
        return out + sparkles(L, k, 6, 61, (lambda: way(g.uniform(0, 1))) if way else (lambda: np.zeros(3)), .5 * fit, 26, np.array(dots[0].colour[2::-1]) / max(b[-1], 1), 6)
    return out


def crystals(L, k, length):
    """what falls off a weapon that comes out of nothing"""
    g, out = np.random.default_rng(3), []
    for i in range(9):
        x, v = length * (.1 + .85 * i / 8), g.normal(size=3) * .012
        n, a, w = int(g.integers(14, 24)), g.uniform(0, 360, 3), g.uniform(-9, 9, 3)
        size = g.uniform(.035, .08) * k
        out.append(Piece(L['shard'], int(g.integers(0, 5)), n, p=[(0, (x, 0, 0)), (n, (x + v[0] * n, v[1] * n, v[2] * n))], r=[(0, a), (n, a + w * n)], s=[(0, size), (n, .3 * size)],
                         c=[(0, (1.8, 1.9, 2., 1.5)), (n // 2, (1.4, 1.5, 1.7, 1.1)), (n, (.9, 1.1, 1.3, 0))]))
    out.append(Piece(L['glow'], 0, 14, p=[(0, (length * .45, 0, 0))], s=[(0, .25 * length), (4, .6 * length), (14, .7 * length)], c=[(0, (.5, .8, 1., 1.3)), (4, (.35, .65, 1., .8)), (14, (.2, .5, 1., 0))], face=1, near=.2))
    return out


def chips(L, k, length, many, seed, life=34):
    """white chips and points of light that fly off along a blade (x), and stay where it was"""
    g, out = np.random.default_rng(seed), []
    for i in range(many):
        at = np.array((length * g.uniform(.05, 1.), 0, 0)) + g.normal(size=3) * .05 * k
        v, n = g.normal(size=3) * .55 * k, int(life * g.uniform(.6, 1.2))
        a, w, size = g.uniform(0, 360, 3), g.uniform(-9, 9, 3), g.uniform(.04, .1) * k
        out.append(Piece(L['chip'], int(g.integers(0, 4)), n, p=[(0, at), (n // 3, at + .6 * v), (n, at + v)], r=[(0, a), (n, a + w * n)], s=[(0, size), (n, .35 * size)],
                         c=[(0, (1.7, 1.8, 1.9, 1.9)), (2 * n // 3, (1.5, 1.7, 1.9, 1.6)), (n, (1.2, 1.5, 1.9, 0))]))
    return out + sparkles(L, k, many, seed + 1, lambda: np.array((length * g.uniform(0, 1.05), 0, 0)), .4, life)


def sparkles(L, k, many, seed, place, spread, life, colour=PEARL, start=10):
    """points that light up, twinkle and go out. place: -> where one begins; spread: how far they drift, m"""
    g, out, col = np.random.default_rng(seed), [], np.array(colour)
    for _ in range(many):
        at, v, n = place() + g.normal(size=3) * .08 * k, g.normal(size=3) * spread * k * .6, int(life * g.uniform(.6, 1.3))
        size, t = g.uniform(.025, .07) * k, np.linspace(0, n, 7).astype(int)
        out.append(Piece(L['spark'], int(g.integers(0, start)), n, p=[(0, at), (n // 3, at + .7 * v), (n, at + v + (0, -.08 * k, 0))], r=[(0, (0, 0, g.uniform(0, 90)))],
                         s=[(x, size * y) for x, y in zip(t, (.2, 1.3, .5, 1.1, .4, .9, .1))], c=[(0, (*(.5 + .7 * col), 1.8)), (2 * n // 3, (*(.3 + .8 * col), 1.4)), (n, (*col, 0))], face=1, near=.1))
    return out


def leaving(L, k, length, glass, size, many=16):
    """a weapon goes back to nothing: a white flash along it, a last look of it in glass, chips"""
    mid, out = np.array((.5 * length, 0, 0)), []
    for wide, much, tint_, n in ((.16, 2., (1., 1., 1.), 12), (.42, 1.4, AZURE, 18)):
        out.append(Piece(L['beam'], 0, n, p=[(0, mid)], s=[(0, (.5 * length, .4 * wide * k, .4 * wide * k)), (3, (.8 * length, wide * k, wide * k)), (n, (1.05 * length, .2 * wide * k, .2 * wide * k))],
                         c=[(0, (*tint_, much)), (n // 2, (*tint_, .8 * much)), (n, (*tint_, 0))], near=.1))
    out.append(Piece(glass, 0, 14, s=[(0, size), (14, 1.08 * size)], c=[(0, (1.7, 1.8, 1.9, 1.7)), (6, (1.4, 1.6, 1.9, 1.1)), (14, (.8, 1.2, 1.9, 0))]))
    return out + chips(L, k, length, many, 21)


class Doubles:
    """his body in light, in the pose he has at a tick of a clip"""

    def __init__(self, maker, S, built, code, white):
        from dfx.encode import bind_worlds
        from scipy.spatial import cKDTree
        from . import crystal
        from .body import Character
        from .thin import thinned
        ch = Character.load(open(os.path.join(built, 'install', 'obj', 'p_%s_1p.gmo' % code), 'rb').read())
        P, T, W = crystal.body(ch, ch.bones[white].draw_part)               # (his outline: without linings, its sides turned over)
        self.P, T = thinned(P, T, DOUBLE_SIDES)
        self.T, self.S, self.m, self.pic = T[:, ::-1], S, maker, maker.picture(veins())
        rows = [W[i] for i in cKDTree(P).query(self.P)[1]]
        self.W = np.array([[w.get(b.name, 0.) for b in ch.bones] for w in rows])
        self.W /= self.W.sum(1, keepdims=True)
        self.back = np.array([np.linalg.inv(m) for m in bind_worlds(ch)])

    def mesh(self, clip, tick):
        M = np.asarray(self.S.poses(clip, np.array([tick / 2.]))[0]) @ self.back
        P = np.einsum('ij,jkl,il->ik', self.W, M[:, :3], np.c_[self.P, np.ones(len(self.P))])
        N, face = np.zeros_like(P), np.cross(P[self.T[:, 1]] - P[self.T[:, 0]], P[self.T[:, 2]] - P[self.T[:, 0]])
        for i in range(3):
            np.add.at(N, self.T[:, i], face)
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        # hardly there but for the veins of light in it and its rims (seen from behind or before him); the head is white
        rim, head = (1 - np.abs(N[:, 2])) ** 1.5, np.clip((self.P[:, 1] / np.ptp(self.P[:, 1]) - .84) / .08, 0, 1)
        c = np.c_[np.repeat((.53 + .4 * head)[:, None], 3, 1), np.clip(.24 + .7 * rim + .4 * head, 0, 1)]
        uv = np.c_[np.arctan2(self.P[:, 0], self.P[:, 2]) / np.pi, 1.2 * self.P[:, 1] / np.ptp(self.P[:, 1])][self.T]
        uv[..., 0] -= np.rint(uv[..., 0] - uv[:, :1, 0])                    # (no side of him runs back across the whole picture)
        return self.m.mesh(P, self.T, uv - np.floor(uv.reshape(-1, 2).min(0)), c[self.T], self.pic, fx.ALPHA, pieces=6, solid=True)


def veins(n=128):
    """a picture that repeats: threads of light, white in the middle, violet blue around, on next to nothing"""
    g, (y, x), a, b = np.random.default_rng(12), np.mgrid[:n, :n] * 2 * np.pi / n, 0, 0
    for f in (1, 2, 3, 4, 5, 6):
        for _ in range(3):
            i, j, u, v = *g.integers(-f, f + 1, 2), *g.uniform(0, 2 * np.pi, 2)
            a, b = a + np.sin(max(abs(i), 1) * x + (j // 2) * y + u) / f, b + np.sin(i * x + j * y + v) / f
    line = np.exp(-(a / a.std() / .16) ** 2) + .8 * np.exp(-(b / b.std() / .12) ** 2)
    glow = np.exp(-(a / a.std() / .55) ** 2) + .7 * np.exp(-(b / b.std() / .45) ** 2)
    line, glow = line.clip(0, 1)[..., None], glow.clip(0, 1)[..., None]
    return np.concatenate([(1 - line) * (.24, .3, 1.) + line * (.85, .9, 1.), .05 + .33 * glow + .6 * line], 2)


def dashes(L, k, many, seed, start, life, way):
    """short dashes of light his body breaks up into; they fly along `way` (m)"""
    g, out = np.random.default_rng(seed), []
    for i in range(many):
        at, n = np.array((g.normal() * .22, g.uniform(.1, 1.75), g.normal() * .2)) * k, int(life * g.uniform(.6, 1.2))
        to, long = at + np.array(way) * k * g.uniform(.4, 1.3) + g.normal(size=3) * .18 * k, g.uniform(.03, .09) * k
        c = (1.5, 1.8, 1.9) if i % 3 else (.5, .6, 1.9)
        out.append(Piece(L['chip'], int(g.integers(0, start)), n, p=[(0, at), (n, to)], r=[(0, (0, 90 if abs(way[2]) > abs(way[1]) else 0, 0 if abs(way[2]) > abs(way[1]) else 90))],
                         s=[(0, (long, .012 * k, .012 * k)), (n // 2, (1.6 * long, .012 * k, .012 * k)), (n, (.4 * long, .004 * k, .004 * k))], c=[(0, (*c, 1.9)), (2 * n // 3, (*c, 1.6)), (n, (*c, 0))]))
    return out


def left(L, k, mesh, colour):
    """where he was before a warp: a ghost of him in threads of light that is drawn out upwards and breaks up"""
    return [Piece(mesh, 0, 28, s=[(0, (1, 1, 1)), (14, (1, 1.03, 1)), (28, (.9, 1.2, .9))], c=[(0, (1.7, 1.7, 1.7, 1.8)), (5, (1, 1, 1, 1.4)), (16, (1, 1, 1, 1.)), (28, (.8, .8, 1, 0))])] + \
        dashes(L, k, 44, 32, 12, 30, (0, .9, 0)) + sparkles(L, k, 12, 31, lambda: np.array((0, 1., 0)) * k, .7, 40, colour, 14)


def trace(L, k, mesh):
    """a ghost of him on the way of a dodge: thinner than `left`, soon gone, several of them are seen at once"""
    return [Piece(mesh, 0, 24, s=[(0, (1, 1, 1)), (24, (.94, 1.06, .94))], c=[(0, (1.5, 1.6, 1.8, 1.3)), (6, (.9, 1., 1.2, 1.)), (24, (.5, .7, 1.2, 0))])] + \
        dashes(L, k, 16, 35, 8, 20, (0, .5, 0)) + sparkles(L, k, 5, 36, lambda: np.array((0, 1., 0)) * k, .6, 28, AZURE, 8)


def unseen(t):
    """our timeline t of a dodge: his body goes and comes back. Only for the eye: every other event stays"""
    t.setdefault('ranged', []).append({'start': UNSEEN[0], 'end': UNSEEN[1], 'op': '0x0340', 'args': [2, 4, 0]})


def arrived(L, k, meshes, colour):
    """in a warp and after it: ghosts of him hang behind him in the poses he had and fall back (the effect goes with him); streaks, dashes, points of light. meshes: [(tick, mesh)]"""
    out, g = [], np.random.default_rng(43)
    for i, (t, mesh) in enumerate(meshes):
        n, side, back = 26 - 2 * i, (-1, 1)[i % 2], .45 + .5 * i
        out.append(Piece(mesh, t, n, p=[(0, np.array((.1 * side, 0, -.4 * back)) * k), (8, np.array((.2 * side, .02, -back)) * k), (n, np.array((.3 * side, .05, -1.7 * back)) * k)],
                         c=[(0, (1.7, 1.7, 1.7, 1.)), (6, (1, 1, 1, 1.5)), (n // 2, (1, 1, 1, .9)), (n, (.8, .8, 1, 0))]))
    for _ in range(9):
        at, n = np.array((g.uniform(-.7, .7), g.uniform(.2, 1.9), g.uniform(-.8, .2))) * k, int(g.integers(12, 26))
        long, thick = g.uniform(.7, 1.6) * k, g.uniform(.012, .03) * k
        out.append(Piece(L['beam'], int(g.integers(2, 12)), n, p=[(0, at)], s=[(0, (.3 * long, thick, thick)), (5, (long, thick, thick)), (n, (1.3 * long, .2 * thick, .2 * thick))],
                         c=[(0, (.8, .9, 1.9, 1.6)), (n // 2, (.6, .7, 1.9, 1.2)), (n, (.4, .4, 1.6, 0))]))
    return out + dashes(L, k, 44, 44, 18, 30, (0, 0, -1.4)) + sparkles(L, k, 16, 41, lambda: np.array((0, 1., 0)) * k, 1.1, 64, colour, 20)


def gust(shop, k):
    """NT's e_cmn000_wind_weapon, the air a swing throws round him: rings of torn cloud and thin light that turn once and widen"""
    out = []
    for i, d in enumerate(shop.draws['wind_weapon']):
        col, a = tint(d)
        s, way = np.array(d.size) / 100 * k * SIZE['wind_weapon'], (1, -1)[i == 2]
        out.append(Piece(shop.mesh(d.meshes[0], d.picture, blend=fx.ADD if d.blend == 1 else fx.ALPHA), i, 18, r=[(0, (0, 90 * i, 0)), (18, (0, 90 * i - way * 170, 0))], s=[(0, .55 * s), (6, .95 * s), (18, 1.2 * s)],
                         c=[(0, (*col, 0)), (4, (*col, 1.5 * a)), (9, (*col, a)), (18, (*col, 0))], near=.1))
    return out


def dust(shop, L, k):
    """what his feet throw up, NT's e_cmn000_dust_grass_*: its clouds of pale brown dust and its chips. Its blades of grass are left out: 012's floors are stone, water and crystal"""
    g, out = np.random.default_rng(23), []
    clouds = [s for s in shop.F.sprites(shop.sprites['dust_grass_m']) if max(s.size) > 20]
    for i in range(7):
        s, a, n = clouds[i % len(clouds)], 2 * np.pi * (i + g.uniform(0, .6)) / 7, int(g.integers(24, 36))
        way, size = np.array((np.sin(a), 0, np.cos(a))) * k, g.uniform(.9, 1.3) * s.size[0] / 100 * k
        col = .45 + .6 * np.array(s.colour[2::-1]) / 255                                                    # (paler than NT's own, which is a dark stain on 012's floors)
        out.append(Piece(shop.film(s)[i % 4], i % 3, n, p=[(0, .1 * way + (0, .12 * k, 0)), (8, .4 * way + (0, .2 * k, 0)), (n, .65 * way + (0, .36 * k, 0))], r=[(0, (0, 0, 70 * i)), (n, (0, 0, 70 * i + 40))], s=[(0, .5 * size), (8, size), (n, 1.7 * size)],
                         c=[(0, (*col, 0)), (3, (*col, .55)), (n // 2, (*col, .3)), (n, (*col, 0))], face=1, near=.25))
    for i in range(5):
        a, n = g.uniform(0, 2 * np.pi), int(g.integers(16, 26))
        to, size, turn = np.array((np.sin(a), 0, np.cos(a))) * g.uniform(.5, 1.) * k, g.uniform(.02, .04) * k, g.uniform(0, 360, 3)
        out.append(Piece(L['chip'], 0, n, p=[(0, .2 * to), (n // 2, .7 * to + (0, g.uniform(.25, .6) * k, 0)), (n, to + (0, .03 * k, 0))], r=[(0, turn), (n, turn + g.uniform(-400, 400, 3))], s=[(0, size)],
                         c=[(0, (.7, .66, .58, 1.2)), (2 * n // 3, (.6, .56, .5, 1.)), (n, (.5, .5, .45, 0))]))
    return out


def aura(L, k, colour, size):
    """the light on a weapon before a warp, until the move ends or the weapon goes: a glow that beats, rays that turn, points that rise off it"""
    col, n, out = np.array(colour), 60, []
    pale = .4 + .6 * col
    for pic, s, c, a in (('glow', size, col, 1.1), ('glow', .35 * size, pale, 1.3), ('rays', .9 * size, pale, .8)):
        out.append(Piece(L[pic], 0, n, r=[(0, (0, 0, 0)), (n, (0, 0, 130 if pic == 'rays' else 0))], s=[(0, .3 * s * k), (8, s * k), (20, .8 * s * k), (32, 1.05 * s * k), (44, .8 * s * k), (n, 1.1 * s * k)],
                         c=[(0, (*c, 0)), (6, (*c, a)), (48, (*c, a)), (n, (*c, 0))], face=1, near=.15))
    return out + sparkles(L, k, 12, 57, lambda: np.zeros(3), .35, 30, colour, 24)


def dashes_of(t):
    """the ticks an NT timeline dashes to the foe at"""
    return [e['frame'] for e in t['keyed'] if e['op'] == DASH]


def step(L, k):
    """wind and dust of a dash to the foe, or it looks like a teleport. After NT's e_cmn000_wind_step_trail, which it has on dodges only: streaks of wind along the way he takes (z), dust at the floor where he pushed off"""
    g, out = np.random.default_rng(17), []
    for i in range(16):
        a, far, n = g.uniform(0, 2 * np.pi), g.uniform(.25, .75), int(g.integers(10, 20))
        at, long, thick = np.array((far * np.cos(a), 1. + far * np.sin(a) * 1.1, g.uniform(-1., .2))) * k, g.uniform(.5, 1.2) * k, g.uniform(.012, .028) * k
        out.append(Piece(L['beam'], int(g.integers(0, 5)), n, p=[(0, at), (n, at + (0, 0, .9 * k))], r=[(0, (0, 90, 0))], s=[(0, (.3 * long, thick, thick)), (4, (long, thick, thick)), (n, (1.2 * long, .2 * thick, .2 * thick))],
                         c=[(0, (.9, 1.1, 1.4, 1.5)), (n // 2, (.8, 1., 1.3, 1.)), (n, (.6, .8, 1.2, 0))], near=.1))
    for i in range(9):
        n, side, size = int(g.integers(26, 40)), g.normal() * .22 * k, g.uniform(.45, .8) * k
        at = np.array((side, .12 * k, g.uniform(-.7, .1) * k))
        out.append(Piece(L['smoke'], int(g.integers(0, 4)), n, p=[(0, at), (n, at + (1.5 * side, .3 * k, -.5 * k))], s=[(0, .35 * size), (8, size), (n, 1.6 * size)],
                         c=[(0, (.75, .74, .72, 0)), (4, (.75, .74, .72, .4)), (n // 2, (.7, .69, .68, .2)), (n, (.6, .6, .6, 0))], face=1, near=.2))
    return out


def ring_goes(L, k, arms=13):
    """each arm of the ring round him (armring.py) breaks into light and splinters where it stands"""
    from .armring import HEIGHT, RADIUS
    g, out = np.random.default_rng(21), []
    for i in range(arms):
        a = 2 * np.pi * i / arms
        side = np.array((np.sin(a), 0, np.cos(a)))
        at = (RADIUS * side + (0, HEIGHT, 0)) * k
        out.append(Piece(L['glow'], i % 5, 22, p=[(0, at)], s=[(0, np.array((.12, .7, 1)) * k), (5, np.array((.3, 1.1, 1)) * k), (22, np.array((.05, 1.3, 1)) * k)],
                         c=[(0, (*PEARL, .3)), (5, (*PEARL, 1.)), (22, (*AZURE, 0))], face=1, near=.1))
        for _ in range(5):
            p = at + np.array((0, g.uniform(-.45, .45), 0)) * k
            v, n = (.35 * side + g.normal(size=3) * .22 + (0, .25, 0)) * k, int(g.integers(30, 60))
            r, w, size = g.uniform(0, 360, 3), g.uniform(-7, 7, 3), g.uniform(.04, .1) * k
            out.append(Piece(L['shard'], int(g.integers(0, 5)), n, p=[(0, p), (n // 3, p + .6 * v), (n, p + v)], r=[(0, r), (n, r + w * n)], s=[(0, size), (n, .4 * size)],
                             c=[(0, (1.7, 1.8, 2., 1.5)), (n // 2, (1.4, 1.5, 1.8, 1.1)), (n, (.9, 1.1, 1.4, 0))]))
    return out


def shower(L, k, many, seed, spread, life):
    """NT's crystals of a banter: clear splinters that hang in the air round a place and slowly sink, with streaks of light on some"""
    g, out = np.random.default_rng(seed), []
    for i in range(many):
        v, n = unit3(g) * spread * k * g.uniform(.25, 1.) ** .7 * (1, .8, 1), int(life * g.uniform(.5, 1.))
        a, w, size = g.uniform(0, 360, 3), g.uniform(-2.5, 2.5, 3), g.uniform(.015, .05) * k
        out.append(Piece(L['shard'], 0, n, p=[(0, .2 * v), (8, .8 * v), (n, 1.1 * v + (0, -.25 * k, 0))], r=[(0, a), (n, a + w * n)], s=[(0, size), (2 * n // 3, size), (n, .2 * size)],
                         c=[(0, (1.5, 1.6, 1.8, 1.4)), (12, (.75, .85, 1., 1.1)), (2 * n // 3, (.7, .8, .95, 1.)), (n, (.6, .75, 1., 0))]))
        if i % 3 == 0:
            t, m = int(g.integers(8, max(9, n // 2))), .5 * size
            out.append(Piece(L['glow'], t, 24, p=[(0, .85 * v)], s=[(0, (m, .02 * k, 1)), (8, (9 * m, .02 * k, 1)), (24, (2 * m, .01 * k, 1))], c=[(0, (1.4, 1.6, 1.9, 0)), (8, (1.4, 1.6, 1.9, 1.6)), (24, (.6, .9, 1.9, 0))], face=1, near=.15))
    return out


def star(L, k, colour, large, life, glass):
    """the flash NT marks an HP attack and a warp with: light round it, rays, a streak across the picture, splinters of glass that hang in the air"""
    g, out, col = np.random.default_rng(7), [], np.array(colour)
    pale, m = .45 + .55 * col, large * k

    def card(pic, size, light, near, start=0):
        n = life - start
        out.append(Piece(L[pic], start, n, s=[(0, .3 * np.array(size) * m), (4, np.array(size, float) * m), (n, 1.12 * np.array(size) * m)], c=[(0, (*light, 1.1)), (4, (*light, 1.3)), (n // 2, (*light, .8)), (n, (*light, 0))], face=1, near=near))
    card('glow', (3., 3., 1), .7 * col, 1.2)
    card('glow', (.55, .55, 1), 1.5 * pale, 1.3)
    card('rays', (2.2, 2.2, 1), 1.1 * col, 1.25)
    card('rays', (-1.5, 1.7, 1), pale, 1.3, 2)
    card('glow', (6., .05, 1), 1.8 * pale, 1.35)
    card('glow', (4., .22, 1), 1. * col, 1.35)
    for i in range(glass):
        v, a, w = unit3(g), g.uniform(0, 360, 3), g.uniform(-3, 3, 3)
        far, size, n = g.uniform(.5, 1.5) * m, g.uniform(.08, .2) * m, int(life * g.uniform(1.2, 1.8))
        out.append(Piece(L['shard'], 1, n, p=[(0, .3 * far * v), (5, far * v), (n, 1.15 * far * v)], r=[(0, a), (n, a + w * n)], s=[(0, size), (n, .7 * size)],
                         c=[(0, (1.7, 1.8, 2., 1.3)), (n // 2, (1.2, 1.3, 1.5, 1.)), (n, (.8, 1., 1.3, 0))]))
    return out


def column(L, k):
    """upright lines of light round the way he falls, seen from where he starts it"""
    out = []
    for i in range(9):
        a, far, n = 2 * np.pi * i / 9 + .3 * (i % 2), (1.5 + .5 * (i % 3)) * k, 44 - 2 * (i % 4)
        at, size = (far * np.sin(a), -8 * k, far * np.cos(a)), np.array((.09 + .05 * (i % 3), 9., 1)) * k
        out.append(Piece(L['glow'], i % 5, n, p=[(0, at)], s=[(0, size * (1, .2, 1)), (8, size), (n, size * (.5, 1.1, 1))], c=[(0, (*PEARL, 0)), (6, (.95, 1., 1.1, 1.)), (n // 2, (*PEARL, .7)), (n, (*PEARL, 0))], face=1, near=.1))
    return out


def smoke(L, k):
    """what stays where he came down"""
    g, out = np.random.default_rng(9), []
    for i in range(12):
        a, far, n = 2 * np.pi * i / 12, g.uniform(.4, 1.1) * k, int(g.integers(46, 64))
        way = np.array((np.sin(a), 0, np.cos(a)))
        size, up = g.uniform(.7, 1.1) * k, g.uniform(.3, 1.2) * k
        out.append(Piece(L['smoke'], 6 + i % 4, n, p=[(0, way * far + (0, .3 * k, 0)), (14, way * 1.9 * far + (0, .5 * k, 0)), (n, way * 2.4 * far + (0, .5 * k + up, 0))], s=[(0, .4 * size), (14, size), (n, 1.7 * size)],
                         c=[(0, (.8, .82, .88, 0)), (6, (.8, .82, .88, .42)), (n // 2, (.7, .72, .78, .25)), (n, (.6, .62, .68, 0))], face=1, near=.2))
    return out


def swirl(L, k):
    """golden petals that turn round him and draw in while he holds the greatsword back"""
    g, out = np.random.default_rng(4), []
    for i in range(22):
        start, n, a, up = i * 4, 34, g.uniform(0, 2 * np.pi), g.uniform(-.7, .9) * k
        turn = a + np.linspace(0, 1.5 * np.pi, 9)
        far = np.linspace(1.5, .35, 9) * k
        t = np.linspace(0, n, 9)
        size = np.array((.16, .16, .5)) * g.uniform(.7, 1.2) * k
        out.append(Piece(L['tail'], start, n, p=[(x, (f * np.sin(b), up * f / far[0], f * np.cos(b))) for x, f, b in zip(t, far, turn)], r=[(x, (0, np.degrees(b) + 90, 0)) for x, b in zip(t, turn)],
                         s=[(0, .4 * size), (12, size), (n, .5 * size)], c=[(0, (*GOLD, 0)), (8, (1.3, .85, .3, 1.5)), (24, (*GOLD, 1.2)), (n, (*GOLD, 0))]))
    return out


def unit3(g):
    v = g.normal(size=3)
    return v / np.linalg.norm(v)


def lightning():
    """the picture of the lightning a warp leaves, along x: two jagged threads with a glow"""
    g, (y, x) = np.random.default_rng(5), np.mgrid[:64, :512].astype(float)
    out = np.zeros(x.shape)
    for wide, much in ((15., 1.), (21., .5)):
        Y = np.zeros(2)
        while len(Y) < 65:                                      # (halved again and again, the middle moved less each time)
            mid = (Y[1:] + Y[:-1]) / 2 + g.choice((-1, 1), len(Y) - 1) * g.uniform(.4, 1., len(Y) - 1) * wide
            Y, wide = np.insert(Y, range(1, len(Y)), mid), wide * .62
        X, Y = np.linspace(0, 512, len(Y)), 31.5 + Y * min(1., 27 / np.abs(Y).max())
        d = np.full(x.shape, 99.)
        for x0, y0, x1, y1 in zip(X, Y, X[1:], Y[1:]):
            t = (((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2)).clip(0, 1)
            d = np.minimum(d, np.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0)))
        out += much * (np.exp(-(d / 1.4) ** 2) + .35 * np.exp(-(d / 5) ** 2))
    return np.dstack([out.clip(0, 1)] * 4)


def bolt(L, k, colour, long):
    """the lightning along z, strokes one after the other"""
    col, out = np.array(colour), []
    for start, life, turn, wide, much in ((0, 28, 25, .8, 1.), (0, 9, 115, -.5, .7), (6, 14, 70, -.9, .6), (14, 18, 130, .6, .5)):
        out.append(Piece(L['bolt'], start, life, r=[(0, (0, 0, turn))], s=[(0, (wide * k, k, long))],
                         c=[(0, (*(.45 + .7 * col), 1.8 * much)), (life // 2, (*(.2 + .8 * col), 1.2 * much)), (life, (*col, 0))], near=.1))
    return out


def flight(shop, L, name, k, which=0, light=None, long=600):
    """what a projectile looks like for as long as it is there: its weapon, point ahead (z), and the light it draws behind it"""
    mesh, pic, spin, own = FLIGHTS[name]
    light = light or own
    royal = isinstance(mesh, tuple)
    n, light = mesh[which] if royal else mesh, np.array(light)
    P = shop.points(n)
    axis = int(np.ptp(P, axis=0).argmax())                      # (NT's weapons in effects lie along x, y or z)
    lay = {0: (0, -90, 0), 1: (90, 0, 0), 2: (0, 0, 0)}[axis]
    size = k * (2.5 if name.startswith('dagger') else 2. if royal else 1.)          # (012's camera stands further off than NT's)
    tall = np.ptp(P[:, axis]) * size
    turn = [(0, lay)] if not spin else [(0, lay), (long, (lay[0] + spin * long, *lay[1:]))]
    out = [Piece(shop.weapon(n, pic, 700), 0, long, p=[(0, (0, 0, -.2 * tall * royal))], r=turn, s=[(0, size if not royal else tuple(size * (1. if i == axis else 1.5) for i in range(3)))], c=[(0, WHITE if not royal else (.7, 1.1, 1.6, 1.))])]                    # (ice: solid, an arm of light alone is not seen on a bright floor)
    halo = lambda a: (*light, a)
    out.append(Piece(L['glow'], 0, long, s=[(0, .55 * tall)], c=[(0, halo(.9))] if not royal else [(0, halo(.35)), (10, halo(.35)), (20, halo(.1))], face=1, near=0))   # (its glow goes, so that the blade is seen)
    out.append(Piece(L['glow'], 0, long, p=[(0, (0, 0, -.55 * tall))], s=[(0, (.07 * tall, .07 * tall, .9 * tall) if not spin else .8 * tall)], c=[(0, halo(.7 if spin else .4 if not royal else .15))], face=1 if spin else 0, near=0))
    gone = 14 if royal else long                                # (a royal arm's streak is seen as it comes and as it strikes; the arm that stays in the foe has none)
    out.append(Piece(L['tail'], 0, gone, p=[(0, (0, 0, -.9 * tall))], s=[(0, (.09, .09, 1.3 * tall))], c=[(0, halo(1.2))] + ([(6, halo(1.)), (gone, halo(0.))] if royal else [])))
    return out


def stuck(shop, L, name, k, which):
    """a royal arm in the foe: there for STUCK ticks, then it goes as the weapons of his attacks do (`leaving`, which lies along x: here along the arm, z)"""
    n, pic = FLIGHTS[name][0][which], FLIGHTS[name][1]
    out = flight(shop, L, name, k, which, long=STUCK)
    P, arm, glass = shop.points(n), out[0], shop.weapon(n, pic, 450, glass=True)
    axis, size = int(np.ptp(P, axis=0).argmax()), np.array(arm.s[0][1])
    low, tall = arm.p[0][1][2] + P[:, axis].min() * size[axis], np.ptp(P[:, axis]) * size[axis]
    for q in leaving(L, k, tall, glass, 1., 10):
        if q.mesh == glass:
            goes = STUCK - 2                                                     # (there unseen from the start: a mesh that first shows in the middle of an effect flies in from elsewhere, drawn between two steps of the game)
            out.append(replace(q, life=goes + q.life, p=arm.p, r=arm.r, s=[(0, size), (goes, size), (goes + 14, 1.08 * size)],
                               c=[(0, (.9, 1.25, 1.8, 0)), (goes - 1, (.9, 1.25, 1.8, 0)), (goes, (.9, 1.25, 1.8, 1.)), (goes + 6, (.75, 1.1, 1.8, .6)), (goes + 14, (.5, .9, 1.7, 0))]))
            continue
        q = replace(q, p=[(t, (-v[2], v[1], v[0] + low)) for t, v in q.p], r=[(0, (0, 90, 0))] if q.mesh == L['beam'] else q.r)
        out.append(replace(q, start=q.start + STUCK - 2))
    return out


def thrown(shop, L, k, way, colour):
    """the dagger of Plunge on its way out of his hand to where he comes out of his warp. NT has no projectile there: the weapon's own bone flies off in the clip, and only his body is unseen meanwhile;
    012 hides his weapons with him. way: [(tick, place)], the last one where he is then"""
    end = way[-1][0]
    return [replace(q, life=end + 2, p=[(t, np.asarray(q.p[0][1], float) + at) for t, at in way], c=[q.c[0], (end, q.c[0][1]), (end + 2, (*q.c[0][1][:3], 0))]) for q in flight(shop, L, 'dagger_01_bullet', k, light=colour)]


def basics(maker):
    """the plain lights the rest uses: a round glow, a tail of two crossed bands along z that is bright where the weapon is, a splinter"""
    y, x = np.mgrid[-1:1:64j, -1:1:64j]
    d = np.hypot(x, y)
    grey = lambda v: np.dstack([np.clip(v, 0, 1)] * 3 + [np.ones(v.shape)])
    glow = maker.picture(grey(np.exp(-5 * d ** 2) * np.clip(1.15 - d, 0, 1) * .9))
    band = maker.picture(grey(np.exp(-(y / .35) ** 2) * np.clip((x + 1) / 2, 0, 1) ** 1.6 * np.clip(1 - y ** 2, 0, 1)))
    turn, g = np.arctan2(y, x), np.random.default_rng(11)
    rays = sum(much * np.exp(-(np.angle(np.exp(1j * (turn - a))) / wide) ** 2) for a, wide, much in zip(g.uniform(-np.pi, np.pi, 22), g.uniform(.02, .09, 22), g.uniform(.3, 1., 22)))
    rays = maker.picture(grey(rays * np.clip(1 - d, 0, 1) ** 1.3))
    P = np.array([(-1, 0, -1), (1, 0, -1), (1, 0, 1), (-1, 0, 1), (0, -1, -1), (0, 1, -1), (0, 1, 1), (0, -1, 1)], float)
    T = np.array([(0, 1, 2), (0, 2, 3), (4, 5, 6), (4, 6, 7)])
    U = np.array([(0, 0), (0, 1), (1, 1), (1, 0)] * 2, float)
    fade = np.full((2, 3, 4), 8 / 15) * (1 - .9 * U[T[:2]][..., :1])
    s = np.array([(0, 1, 0), (.16, 0, .06), (-.1, -.05, .14), (-.06, .02, -.15), (.02, -.7, 0)], float)
    S = np.array([(0, 1, 2), (0, 2, 3), (0, 3, 1), (4, 2, 1), (4, 3, 2), (4, 1, 3)])
    lit = np.repeat(np.linspace(.35, .8, 6)[:, None, None], 3, 1) * np.ones((1, 1, 4))
    lit[..., 3] = 8 / 15
    white = maker.picture(np.ones((8, 8, 4)))
    cross = maker.picture(grey(np.exp(-(x * y / .012) ** 2) * np.exp(-7 * d) * np.clip(1.05 - d, 0, 1) * 1.5 + np.exp(-(d / .13) ** 2)))
    grey_ = np.exp(-4 * d ** 2) * np.clip(1.1 - d, 0, 1)
    smoke_ = maker.card(maker.picture(np.dstack([np.ones((64, 64, 3)), grey_])), blend=fx.ALPHA)
    return {'chip': maker.mesh(s, S, np.full((6, 3, 2), .5), lit, white, blend=fx.ALPHA), 'spark': maker.card(cross), 'beam': maker.mesh(np.array([(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0), (-1, 0, -1), (1, 0, -1), (1, 0, 1), (-1, 0, 1)], float), T, np.array([(0, 0), (1, 0), (1, 1), (0, 1)] * 2, float)[T], np.full((4, 3, 4), 8 / 15), glow),
            'smoke': smoke_, 'glow': maker.card(glow), 'rays': maker.card(rays), 'tail': maker.mesh(P, T, U[T], np.full((4, 3, 4), 8 / 15), band), 'bolt': maker.mesh(P * (1, 1, .5) + (0, 0, .5), T[:2], U[T[:2]], fade, maker.picture(lightning())), 'shard': maker.mesh(s, S, np.full((6, 3, 2), .5), lit, white)}


def brave_hit(m, nt, size, seed=2):
    """e_cmn000_hit_brave_s, _m, _l with hit_cut: white-blue flames and rays thrown out of the middle, a little dark smoke, the line of the cut. NT's _s and _m have the same pieces,
    fewer or more of them; _l has them twice as large"""
    from . import move_effects as E
    b, rng = E.Book(m, nt, 'cmn000'), np.random.default_rng(seed)
    many, k = {'s': (3, 1.), 'm': (5, 1.), 'l': (7, 1.7)}[size]
    out = [fx.Piece(b.mesh(213, 219, (10, 15, 20), k, fx.ALPHA, side=128), 0, 24, face=1, **E.ways(24, [(0, .2), (.3, .9), (1, 1.2)], [(0, 0), (.15, .4), (.5, .25), (1, 0)])),
           fx.Piece(m.card(b.picture(5), .8 * k, .8 * k, colour=[(.6, .8, 1, .8)] * 4), 0, 10, face=1, near=.4, **E.ways(10, [(0, .5), (.3, 1.2), (1, .6)], [(0, 1.4), (.4, 1.), (1, 0)])),
           fx.Piece(m.card(b.picture(4), 1.4 + k, .22, colour=[(.6, .8, 1, .8)] * 4), 0, 9, face=1, near=.5, r=[(0, (0, 0, 35))], **E.ways(9, [(0, .5), (.3, 1.2), (1, 1.4)], [(0, 1.5), (.4, 1.2), (1, 0)]))]
    flame, ray = b.mesh(40, 219, (200, 220, 255), 2. * k, side=128), b.mesh(103, 203, (150, 200, 255), 2. * k, side=128)
    for mesh, light, n in (flame, .7, many), (ray, 1., many + 1):
        i = np.arange(n) + .5
        for y, a in zip(1 - 2 * i / n, np.pi * (1 + 5 ** .5) * i + rng.uniform(0, 6)):                       # all ways, evenly
            life = int(rng.integers(12, 19))
            out.append(fx.Piece(mesh, int(rng.integers(0, 2)), life, r=[(0, (np.degrees(np.arcsin(y)), np.degrees(a) % 360, 0))], **E.ways(life, [(0, .2), (.35, .8), (1, 1.05)], [(0, light), (.4, light * .7), (1, 0)])))
    return out


def launches(data, code):
    """NT's table of projectiles (magc) -> {number: (the effect at its start, the one that flies), '' for none}"""
    count, width, text = (int.from_bytes(data[at:at + 4], 'little') for at in (8, 12, 16))
    out = {}
    for i in range(count):
        r = data[32 + width * i:32 + width * (i + 1)]
        said = []
        for at in (3, 7):
            o = int.from_bytes(r[at:at + 4], 'little')
            q = data[text + o + 8:].split(b'\0', 1)[0] if o < len(data) else b''          # (8 bytes before each text are not read)
            said.append(q.decode('latin1')[len('e_%s_' % code):] if q.startswith(b'e_%s_' % code.encode()) else '')
        out[int.from_bytes(r[:2], 'little')] = tuple(said)
    return out


def named(folder, code, names):
    """the motions of every outfit get the names {number: name}: effects go by them, and the build gives all of his moves the name of the one they were made after -> the first outfit"""
    from dfx.retarget import with_motions
    from .armring import put
    from .body import Character
    for x in ('4p', '3p', '2p', '1p'):
        path = os.path.join(folder, 'p_%s_%s.gmo' % (code, x))
        if os.path.exists(path):
            ch = Character.load(open(path, 'rb').read())
            Q = list(ch.motions)
            for i, name in names.items():
                Q[i].name, Q[i].header = name, b''                              # (the header holds the name too)
            put(path, with_motions(ch, Q))
    return path


ARM_TRAIL = 9998                                                               # the record of the ring's trails (armring.py puts it in roster.txt)


def leaves(magi, first):
    """the records of these projectiles and of all they leave in turn: {number: record}"""
    import charmod_magi as cm
    todo, out = list(first), {}
    while todo:
        if (n := todo.pop()) not in out and n not in (None, -1) and (x := magi.find(n)) is not None:
            out[n] = x
            todo += [getattr(x, k) for k in cm.LINKS]
    return out


def shown_by(magi, first):
    """what is seen of them (effect numbers of projectiles)"""
    return {x.effect for x in leaves(magi, first).values()}


def called(timelines, magi, sets):
    """the arms of the ring that fly up as a move of Armiger's begins: those it calls down on the foe -> roster.txt `armsup=`: the ring's arm of each weapon of `arsenal=`, then
    MOTION:PROJECTILE:HOW MANY of each move. timelines: {motion: timeline}, sets: {projectile that looks like one of these weapons}. What only his second set does (mode 2 of a blow with a
    projectile, 512 of a throw) calls them, by what it leaves in turn as it flies, ends or hits (the thrown dagger: when it has hit)"""
    out = []
    for motion, t in sorted(timelines.items()):
        first = [e['projectile'] if 'projectile' in e else e['args'][2] for e in t['ranged'] if e['op'] in ('0x0743', 'hit_window_fire') and e.get('pad', 0) >> 8 == 2]
        first += [e['projectile'] if 'projectile' in e else e['args'][0] for e in t['keyed'] if e['op'] in ('0x0204', '0x0241', 'fire_projectile') and e.get('x') == 512]
        out += ['%d:%d:%d' % (motion, x.link_emit, round(magi.param(x, 'emit_count')[1])) for n, x in sorted(leaves(magi, first).items()) if x.link_emit in sets and n not in sets]
    arms = FLIGHTS['phantom_03_bullet'][0]
    return 'armsup=' + ','.join([':'.join(str((m - 111) // 2) for m in arms)] + out) if out else ''      # (NT has two meshes an arm from 111 on, burst.ARMS)


# ---- Rinoa ----
REFRACTS = 158, 161, 174, 187                                     # pictures of hers that bend what is behind them, as `bends`, in more than blue


def part(mesh, n, size, colour, a=1., start=0, at=(0, 0, 0), to=None, grow=(.3, 1., 1.15), fade=(1.2, 1., 0.), peak=.2, turn=(0, 0, 0), spin=(0, 0, 0), face=1, near=.3, **kw):
    """one piece that opens up to `size` in the first `peak` of its `n` ticks, then goes out; on its way from `at` to `to` it slows down"""
    m, size, at, turn = max(1, round(peak * n)), np.array(size, float) * np.ones(3), np.array(at, float), np.array(turn, float)
    way = [(0, at)] if to is None else [(0, at), (n // 3, at + .6 * (np.array(to) - at)), (n, np.array(to, float))]
    return Piece(mesh, start, n, p=way, r=[(0, turn), (n, turn + spin)] if np.any(spin) else [(0, turn)], s=[(t, x * size) for t, x in zip((0, m, n), grow)],
                 c=[(t, (*colour, a * x)) for t, x in zip((0, m, n), fade)], face=face, near=near, **kw)


def puff(L, *a, **kw):
    """a `part` of white smoke, never quite opaque: 012 writes the depth of an opaque one, its whole square then hides the lights behind it"""
    p = part(L['smoke'], *a, **kw)
    return replace(p, c=[(t, (*c[:3], min(c[3], .95))) for t, c in p.c])


STAYS = dict(grow=(.5, 1., 1.), fade=(.6, 1., 1.), peak=.01)      # a piece of something that flies: soon there, then as it is


def own(shop, name, k, n, size=1., a=1., only=None, drop=(), spin=0, **kw):
    """the meshes of NT's effect `name` itself, all alike. only, drop: their pictures; spin: degrees they turn about z in `n` ticks, each the other way"""
    draws = [d for d in shown_parts(shop.draws[name]) if d.picture not in REFRACTS + tuple(drop) and (only is None or d.picture in only)
             and not bends(shop.g1t.decode(shop.part[1], d.picture)) and not ball(shop.points(d.meshes[0]))]
    out = []
    for i, d in enumerate({(d.meshes[0], d.picture, d.size): d for d in draws}.values()):
        col, much = tint(d)
        out.append(part(shop.mesh(d.meshes[0], d.picture), n, np.array(d.size) / 100 * k * size, col, a * much, face=int(d.meshes[0] in (CARD, STAR)), spin=(0, 0, spin * (-1) ** i), **kw))
    return out


def film(shop, name, picture):
    """four cards of the sprite NT's effect `name` has with this picture"""
    return shop.film(next(s for s in shop.F.sprites(shop.sprites[name]) if s.picture == picture))


def fling(cards, many, n, size, far, colour, seed, a=1., flat=1., up=0., at=(0, 0, 0), start=4, turns=120, face=1, **kw):
    """things thrown out of a middle: clouds, flames, splinters, rocks, feathers. flat: how much of it goes up and down; up: how much higher they end"""
    g, out = np.random.default_rng(seed), []
    for i in range(many):
        v = unit3(g) * (1, flat, 1) * far * g.uniform(.45, 1.)
        r = np.array((0, 0, 90. * i)) if face else g.uniform(0, 360, 3)
        out.append(part(cards[i % len(cards)], int(n * g.uniform(.7, 1.1)), size * g.uniform(.7, 1.3), colour, a, int(g.integers(0, start)), np.array(at) + .2 * v, np.array(at) + v + (0, up, 0), turn=r,
                        spin=np.array((0, 0, 1) if face else (1, 1, .5)) * g.uniform(-turns, turns), face=face, **kw))
    return out


def wake(cards, many, n, back, size, colour, seed, a=1., wide=.15, end=1.6, face=1, long=600):
    """what something that flies leaves behind it (-z), again and again"""
    g, out = np.random.default_rng(seed), []
    for i in range(many):
        x, y, start = *g.normal(size=2) * wide, i * n // many
        s = size * g.uniform(.7, 1.3)
        out.append(Piece(cards[i % len(cards)], start, long - start, p=[(0, (.3 * x, .3 * y, 0)), (n, (x, y, -back * g.uniform(.8, 1.1)))], r=[(0, (0, 0, 90 * i)), (n, (0, 0, 90 * i + 80))], s=[(0, .5 * s), (n, end * s)],
                         c=[(0, (*colour, 0)), (2, (*colour, a)), (n // 2, (*colour, .7 * a)), (n, (*colour, 0))], face=face, near=.1, hold=(0, n)))
    return out


def flare(L, k, colour, large, life):
    """`star` without its rays: a round glare and the streak across the picture"""
    return [q for q in star(L, k, colour, large, life, 0) if q.mesh != L['rays']]


def round_(L, shop, k, colour, size, n, a=1., **kw):
    """a bubble of light: NT's picture of a clear ball with a bright rim"""
    return [part(film(shop, 'landing_00_smoke', 210)[0], n, 1.2 * size * k, colour, a, **kw)]


def clouds(shop, k, many, size, far, seed, n=34, a=.9, colour=(1., 1., 1.), **kw):
    """NT's round white clouds: drawn over what is behind them, seen on a bright floor too"""
    return fling(film(shop, 'rush_00_tackle', 212)[:2], many, n, size * k, far * k, 1.5 * np.array(colour), seed, 1.5 * a, **kw)


def comet(L, k, colour, size, long, pale=None):
    """a light that flies: its core, the light round it, its tail"""
    col, t = np.array(colour), dict(STAYS, near=0)
    pale = .5 + .6 * col if pale is None else pale
    return [part(L['glow'], 600, 1.6 * size * k, col, 1., **t), part(L['glow'], 600, .6 * size * k, pale, 1.6, **t),
            part(L['tail'], 600, (.5 * size * k, .5 * size * k, .5 * long * k), col, 1.3, at=(0, 0, -.45 * long * k), face=0, **t),
            part(L['tail'], 600, (.18 * size * k, .18 * size * k, .4 * long * k), pale, 1.5, at=(0, 0, -.35 * long * k), face=0, **t)]


def edge(shop, k, size, spin):
    """the blade that flies off her launcher, flat side up"""
    return [part(shop.weapon(2, 200, 500), 600, size * k, (1., 1., 1.), face=0, near=0, spin=(0, spin * 600, 0), **STAYS)]


def halo(shop, L, k, colour):
    """the ring of light round her as she begins a spell"""
    col = np.array(colour)
    return round_(L, shop, k, .15 + .85 * col, 1.45, 28, .7, grow=(.6, 1., 1.2)) + [part(L['glow'], 28, 2.3 * k, col, .45, near=0)]


def feathers(shop, k, many, far, seed, n=90, at=(0, .3, 0)):
    return fling(film(shop, 'feather_01_m', 179), many, n, .42 * k, far * k, (1., 1., .97), seed, 1., up=-.5 * k, at=np.array(at) * k, start=16, turns=200, grow=(.8, 1., .9), fade=(0., 1., .0), peak=.12)


def pillars(L, k, many, far, tall, colour, n, wide=.12, a=1., start=12, seed=3):
    """upright shafts of light round a place"""
    g, out = np.random.default_rng(seed), []
    for i in range(many):
        t = 2 * np.pi * (i + g.uniform(-.2, .2)) / many
        at, h = np.array((far * np.sin(t), 0, far * np.cos(t))) * k, tall * g.uniform(.7, 1.1) * k
        out.append(part(L['glow'], n, (wide * g.uniform(.6, 1.4) * k, h, 1), colour, a, int(g.integers(0, start)), at + (0, .5 * h, 0), grow=(.3, 1., 1.05), fade=(0, 1., 0), near=.1))
    return out


def holy_sign(s, L, k):
    """tall faint shafts and a ring of white balls on the floor"""
    out = own(s, 'holy_00_sign', k, 74, .8, 1.3, only=(69, 13, 39), fade=(0, 1.1, 0), grow=(.8, 1., 1.), turn=(0, 0, 0)) + pillars(L, k, 8, 1.9, 6., (.75, .72, 1.), 70, .1, .8)
    for i in range(10):
        a = 2 * np.pi * i / 10
        at = np.array((1.9 * np.sin(a), .3, 1.9 * np.cos(a))) * k
        out += [puff(L, 68, .5 * k, (1., .97, 1.), 1., i % 4, at, grow=(.2, 1., .8), fade=(0, 1., 0), near=.1), part(L['glow'], 68, .75 * k, (.75, .6, 1.), .9, i % 4, at, grow=(.2, 1., 1.), fade=(0, 1., 0), near=.15)]
    return out


def strokes(L, k, colour, long, many, n, seed, at=(0, 0, 0)):
    """lightning along z, each stroke another way and at another time"""
    g, out, col = np.random.default_rng(seed), [], np.array(colour)
    for i in range(many):
        t = int(g.integers(0, max(1, n - 10)))
        out.append(part(L['bolt'], int(g.integers(7, 13)), (g.choice((-1, 1)) * .9 * k, k, long * g.uniform(.6, 1.) * k), col if i % 3 else .6 + .4 * col, 1.7, t, at, turn=(g.uniform(-22, 22), g.uniform(-28, 28), g.uniform(0, 360)),
                        grow=(1., 1., 1.), face=0, near=.1))
    return out


# EX Mode: the light of her limit Angel Wing in FF VIII, behind her, of NT's own pieces. How strong it is: NT's star of light, its cones of light in a fan, how many sparks (every third is a glint) and how wide the soft light is, m (0: none)
EX_LIGHTS = {'quiet': dict(star=0, rays=0, sparks=10, bloom=0.), 'star': dict(star=3.4, rays=0, sparks=14, bloom=2.6), 'rays': dict(star=0, rays=9, sparks=14, bloom=2.2), 'both': dict(star=3.6, rays=11, sparks=18, bloom=3.)}
EX_LIGHT = EX_LIGHTS['both']
EX_FEATHERS = (9811, 9812), (9813, 9814)                           # the numbers of her feathers' effects by form, each form's in turn (`formfeathers`, runtime/nt_form.cpp)
EX_EVERY = 75                                                      # a new one every so many ticks of battle time; one lasts two of these at most, so two are there at a time
ROSE, GOLD = (1., .8, .85), (1., .72, .36)


def ex_aura(p):
    """the .exex file: the light 012 draws round a fighter in EX Mode, a record for each form. number: a running number the game's own stop short of. colours r, g, b, a"""
    rec = struct.pack('<4B6f', *p['main'], *p['size']) + bytes(p['inner'][0] + p['inner'][1]) + struct.pack('<3f4BI4BIf4BI', *p['beat'], *p['far'], 1, *p['ring'], 1, p['ring_beat'], *p['spark'], 1)
    return struct.pack('<2I', 2, 2) + b''.join(struct.pack('<2H', p['number'] + form, form) + rec for form in (0, 1))


def ex_light(shop, L, k, star, rays, sparks, bloom):
    """One effect for its start, for as long as EX Mode is on (`hold`) and for its end: what is held plays on to its last key then. The light comes from one place between her shoulder blades, and all of it lies behind her"""
    from PIL import Image
    from .move_effects import Book
    g, back, n = np.random.default_rng(150), np.array((0, 1.3, 0)) * k, 264
    moon, sun, far = (Book(shop.m, shop.archive, x) for x in ('eht200', 'nin200', 'for200'))
    half = lambda c: tuple(8 / 15 * x for x in c)              # (the game draws a corner's colour twice as bright)
    def soft(n, steep, colour, side=256):
        """NT's round light as a card 1 m wide, with a grain against steps in it. steep: how fast it gets thin outwards, or its wide faint rim lies over the foe as a disc with an edge"""
        im = np.asarray(Image.fromarray(np.asarray(shop.g1t.decode(sun.book, n))).convert('RGBA').resize((side, side), Image.LANCZOS)) / 255.
        im = im[..., :3].max(2) * im[..., 3]
        y, x = (np.mgrid[:side, :side] + .5) / side * 2 - 1
        return shop.m.card(shop.m.picture(np.dstack([np.ones((side, side, 3)), np.clip(im ** steep * np.clip((1 - np.hypot(x, y)) * 3, 0, 1) + (im > .01) * g.uniform(-.02, .02, im.shape), 0, 1)])), .5, .5, colour=[(*(v / 255 for v in half(colour)), 1.)] * 4, blend=ALPHA)
    card = lambda picture: shop.m.card(far.picture(picture, ALPHA), .5, .5, colour=[(*(x / 255 for x in half(white)), 1.)] * 4, blend=ALPHA)
    white, rose, warm = (255, 252, 248), (255, 200, 210), (255, 232, 205)

    def lasts(mesh, size, much, turn=0., sway=0., born=0, phase=0., deep=.45, breath=.25):
        """a piece that is held: it opens, its light comes and goes and it turns to and fro, once in what is played again and again, and it closes"""
        t = [round(40 + n * j / 8) for j in range(9)]
        wave = [np.sin(2 * np.pi * (j / 8 + phase)) for j in range(9)]
        return Piece(mesh, born, t[-1] + 32, p=[(0, back)], r=[(0, (0, 0, turn + sway * wave[0]))] + [(u, (0, 0, turn + sway * w)) for u, w in zip(t, wave)], s=[(0, .25 * size), (26, 1.08 * size), (40, size), (t[-1], size), (t[-1] + 31, .7 * size)],
                     c=[(0, (1, 1, 1, 0)), (22, (1, 1, 1, much))] + [(u, (1, 1, 1, much * (1 + breath * w))) for u, w in zip(t, wave)] + [(t[-1] + 31, (1, 1, 1, 0))], face=1, near=-deep, hold=(40, t[-1]))
    out = []
    if bloom:
        out += [lasts(soft(7, 1.1, rose, 128), bloom * k, .7, deep=.6), lasts(soft(7, 1.4, warm, 128), .7 * bloom * k, .8, phase=.5, deep=.55)]
    for size, colour, much, sway, phase, steep in ((1., rose, .8, 9, 0., 1.8), (.72, white, 1., -7, .4, 1.5)) if star else ():
        out.append(lasts(soft(15, steep, colour), star * size * k, much, 20 * sway, sway, 14, phase, .5))
    if star:                                                    # NT's long level line through it
        out.append(lasts(card(24), 1.15 * star * k, .7, 0, 2, 18, .25, .48))
    for i in range(rays):                                       # a fan, no two alike, none down to the floor: the coloured edge, lighter inside, a thin white core
        a = -112 + 224 * (i + .5) / rays + g.uniform(-7, 7)
        long, wide, sway, phase = g.uniform(1.7, 2.9) * (1 - .25 * abs(a) / 112), g.uniform(3., 6.), (-1) ** i * g.uniform(4, 8), g.uniform(0, 1)
        for w, colour, much, cell in ((wide, rose, .55, 1), (.62 * wide, warm, .75, 0), (.25 * wide, white, .9, 0)):
            out.append(lasts(moon.mesh(103, 34, half(colour), (round(w) / 6. or .15, round(w) / 6. or .15, 1.), ALPHA, axes=(0, 2, 1), facing=.25, cell=(cell, 2)), long * k, much * g.uniform(.8, 1.), -a, sway, 6 + 3 * (i * 5 % rays), phase, .45, .4))
    around = lambda least, most: (lambda a, r: np.array((r * np.sin(a), 0, r * np.cos(a))) * k)(g.uniform(0, 2 * np.pi), g.uniform(least, most))
    needle = card(11) if star or rays else None
    for i in range(sparks):
        m, at, size = int(g.integers(70, 110)), around(.3, 1.3) + (0, g.uniform(.5, 2.1) * k, 0), g.uniform(.03, .065) * k
        t, glint = [round(m * j / 6) for j in range(7)], needle is not None and i % 3 == 0
        colour = ((1., .97, .92),) * 2 if glint else ((1., .9, .75), (1., .8, .7))
        out.append(Piece(needle if glint else L['spark'], 20 + 7 * i, m + 1, p=[(0, at), (m, at + around(.1, .3) + (0, .5 * k, 0))], r=[(0, (0, 0, 15 * i)), (m, (0, 0, 15 * i + 40))], s=[(u, size * (7 if glint else 1) * b) for u, b in zip(t, (.3, 1.3, .6, 1.2, .5, 1., .3))],
                         c=[(0, (*colour[0], 0)), (t[1], (*colour[0], 1.7)), (t[4], (*colour[1], 1.5)), (m, (*colour[1], 0))], face=1, near=-.3 if glint else 0, hold=(0, m)))
    # the start: the flash of a limit, a thin ring on the floor
    y, x = np.mgrid[0:1:64j, -1:1:64j]
    ring = shop.m.card(shop.m.picture(np.dstack([np.clip(np.exp(-((np.hypot(2 * y - 1, x) - .88) / .035) ** 2), 0, 1)] * 3 + [np.ones(x.shape)])), flat=True)
    return out + [part(L['glow'], 34, (z * k, h * k, 1), GOLD, a, at=(0, .5 * h * k, 0), near=-.3, grow=(.3, 1., 1.1)) for z, h, a in ((.9, 2.6, .9), (.35, 3.4, 1.1))] \
        + [part(ring, 44, 2.6 * k, (1., .95, .92), 1., 8, (0, .04 * k, 0), face=0, near=.05, grow=(.15, .6, 1.), fade=(0, 1.1, 0), peak=.4)]


def ex_feathers(shop, L, k, form, seed):
    """feathers that come out of her wings (form 0: a few from behind her shoulders), sway and sink to the floor. The runtime sets the effect down where she stands, turned as she is, and it stays there: what has come loose does not follow her"""
    g, out, cards = np.random.default_rng(seed), [], film(shop, 'feather_01_m', 179)
    for i in range(6 if form else 2):
        side = (-1) ** i
        x = g.uniform(.3, 1.25) if form else g.uniform(.15, .35)
        at = np.array((side * x, 1.28 + .42 * x - g.uniform(0, .25), -.12 - .4 * x)) * k       # (on the wings as they stand: their bones lie on this line)
        n, a, size = int(g.integers(92, 2 * EX_EVERY - 46)), g.uniform(0, 360), g.uniform(.46, .64) * k
        sway, fall = np.array((side * g.uniform(.12, .22), 0, g.uniform(-.2, .05))) * k, at[1] - .12 * k
        t = [round(n * j / 6) for j in range(7)]
        way = [(u, at + side * 0 + sway * (j / 3 + .8 * np.sin(np.pi * j / 2)) - (0, fall * (j / 6) ** 1.35, 0)) for j, u in enumerate(t)]
        for mesh, z, c, turn, near in ((L['glow'], .42 * size, (*ROSE, .3), 0, -.02), (cards[i % len(cards)], size, (1.7, 1.55, 1.5, 1.), 38, 0)):       # (a white one alone is lost on a bright floor)
            out.append(Piece(mesh, int(g.integers(0, 44)) if mesh == L['glow'] else out[-1].start, n + 1, p=way, r=[(u, (0, 0, a + turn * np.cos(np.pi * j / 2))) for j, u in enumerate(t)], s=[(0, .5 * z), (t[1], z)],
                             c=[(0, (*c[:3], 0)), (10, c), (t[5], c), (n, (*c[:3], 0))], face=1, near=near))
    return out


# hers that are the same but for a little: one effect for all
SAME = {'hpatk_00_start': 'hpatk_01_start', 'melt_03_hand': 'hand_00_firaga hand_05_flare', 'hand_01_water': 'hand_03_blizzaga', 'hand_04_thundaga': 'hand_06_tornado', 'cast_00_firaga': 'cast_05_flare', 'cast_01_water': 'cast_03_blizzaga',
        'cast_04_thundaga': 'cast_06_tornado', 'wishingstar_02_tackle': 'wishingstar_03_tackle', 'feather_01_m': 'feather_00_s feather_02_l', 'varyaura_00_body': 'varyaura_01_hips', 'appear_00_flash': 'disappear_00_flash'}
ORANGE, SKY, VIOLET, FLAME, ICE, LEAF, CREAM, BOLT = (1., .5, .14), (.2, .55, 1.), (.5, .2, 1.), (1., .33, .1), (.55, .68, 1.), (.3, 1., .45), (1., .93, .66), (1., .9, .35)
dot = lambda: np.zeros(3)
EDGES = 59, 60, 61, 62                                             # NT's bones of the four blades that hang round her before Angelic Shot, beside her hips


def edges(shop, L, k, ways):
    """the four blades with their violet light on their ways [[(tick, place)]], until she shoots them"""
    out = []
    for i, way in enumerate(ways):
        n = way[-1][0]
        for mesh, size, c, a, kw in ((shop.weapon(2, 200, 500), 2.6, (1., .9, 1.2), 1., dict(face=0, turn=(0, 90, 0), spin=(0, 0, 90 + 12 * n))), (L['glow'], .8, VIOLET, 1., {}), (L['glow'], .25, (.9, .75, 1.), 1.2, {}), (L['rays'], .6, (.8, .5, 1.), .8, dict(spin=(0, 0, 5 * n)))):
            out.append(replace(part(mesh, n, size * k, c, a, near=.1 * (mesh in L.values()), grow=(.1, 1., 1.), fade=(0, 1., 1.), **kw), p=way))
    return out
# what she shows: NT's effect -> (its meshes and pictures, the plain lights, metres an NT metre) -> pieces, after the contact sheets of the film
HERS = {
    'set_00_spark': lambda s, L, k: star(L, k, ORANGE, .24, 16, 0) + sparkles(L, k, 7, 71, dot, .7, 24, ORANGE, 3),
    'shotgun_03_glow': lambda s, L, k: aura(L, k, VIOLET, .55),
    'appear_00_flash': lambda s, L, k: clouds(s, k, 9, .7, 1.1, 72, at=(0, .8 * k, 0)) + [replace(q, p=[(t, np.asarray(v) + (0, .8 * k, 0)) for t, v in q.p]) for q in flare(L, k, (1., .95, .85), .7, 22)]
        + sparkles(L, k * 2, 10, 73, lambda: np.array((0, .4 * k, 0)), .6, 34, (1., .8, .15), 6),
    'cannon_03_set': lambda s, L, k: [part(L['glow'], 22, .8 * k, (.7, .5, 1.), .8, grow=(1.4, .8, .5), fade=(0, 1., 1.1), peak=.5)] + sparkles(L, 1.6 * k, 14, 74, lambda: np.random.default_rng(1).normal(size=3) * .1, .5, 26, (1., .95, .6), 10),
    'remote_02_yubifue': lambda s, L, k: sparkles(L, 1.3 * k, 6, 75, dot, .35, 18, (.8, .85, 1.), 3),
    'landing_00_smoke': lambda s, L, k: clouds(s, k, 10, .7, 1.3, 76, 36, .8, (.97, .98, 1.), flat=.1, at=(0, .25 * k, 0), up=.25 * k),
    'hpatk_00_start': lambda s, L, k: star(L, k, (.72, .6, 1.), .9, 38, 0) + [part(L['glow'], 38, (11 * k, .5 * k, 1), (.55, .45, 1.), 1., near=1., grow=(.4, 1., 1.1)), part(L['glow'], 34, (8 * k, .1 * k, 1), (1., .97, 1.), 1.5, near=1.1, grow=(.4, 1., 1.1))],
    'melt_00_charge': lambda s, L, k: [q for t in range(0, 100, 20) for q in own(s, 'melt_00_charge', k, 30, .62, .8, only=(65, 15, 139), spin=60, start=t, grow=(1.25, .9, .5), fade=(0, 1., 0), peak=.4)]
        + [part(L[x], 120, z * k, c, a, start=2, grow=(.3, .8, 1.15), fade=(0, .8, 1.), peak=.15, spin=(0, 0, w)) for x, z, c, a, w in (('glow', 2., (1., .4, .15), .9, 0), ('rays', 1.5, (1., .55, .25), .9, 200), ('rays', -1.1, (1., .8, .6), .9, -260), ('glow', .5, (1., .85, .7), 1.3, 0))],
    'melt_03_hand': lambda s, L, k: [replace(q, start=q.start + t) for t in (0, 46) for q in aura(L, k, (1., .22, .07), .42)],      # (Meltdown can be held for 88 ticks)
    'hand_01_water': lambda s, L, k: aura(L, k, (.35, .65, 1.), .42),
    'hand_02_holy': lambda s, L, k: aura(L, k, (1., .6, .9), .4),
    'hand_04_thundaga': lambda s, L, k: aura(L, k, (1., .95, .5), .42),
    'meteor_01_hand': lambda s, L, k: aura(L, k, (.5, .3, 1.), .5) + sparkles(L, 1.3 * k, 8, 77, dot, .5, 40, (1., 1., .4), 24),
    'apocalypse_05_hand': lambda s, L, k: aura(L, k, (.55, 1., .25), .5),
    'apocalypse_04_cast': lambda s, L, k: own(s, 'apocalypse_04_cast', k, 40, .8, .9) + flare(L, k, LEAF, .8, 40),
    'wishingstar_02_tackle': lambda s, L, k: own(s, 'wishingstar_03_tackle', k, 20, .85, 1.1, only=(69, 77), spin=120, grow=(.7, 1., 1.1)) + [part(L['glow'], 20, 2. * k, SKY, .8), part(L['glow'], 16, .7 * k, (.8, .9, 1.), 1.)],
    'wishingstar_04_wind': lambda s, L, k: own(s, 'wishingstar_04_wind', k, 26, .55, 1.1, spin=70, fade=(.8, 1.2, 0)) + star(L, k, (.3, .5, 1.), 1.2, 24, 8) + [part(L['rays'], 26, 3.2 * k, (.4, .45, 1.), 1.1, spin=(0, 0, 40))],
    'wishingstar_05_sphere': lambda s, L, k: round_(L, s, k, (.55, .4, 1.), 2.2, 64, .9, fade=(0, 1., 0)) + [part(L['glow'], 64, 3. * k, (.4, .3, 1.), .5, fade=(0, 1., 0))],
    'cast_00_firaga': lambda s, L, k: halo(s, L, k, (1., .3, .14)),
    'cast_01_water': lambda s, L, k: halo(s, L, k, (.45, .62, 1.)),
    'cast_02_holy': lambda s, L, k: halo(s, L, k, (1., .6, .88)),
    'cast_04_thundaga': lambda s, L, k: halo(s, L, k, (1., .9, .45)),
    'feather_01_m': lambda s, L, k: feathers(s, k, 12, 1.5, 78),
    'tornado_00_shoot': lambda s, L, k: own(s, 'rush_01_tornado', k, 34, .55, .9, only=(72,), spin=200, fade=(.3, 1.2, 0)) + clouds(s, k, 7, .9, 1.5, 79, 30, .45, (.95, .95, .9)) + [part(L['glow'], 20, 2.2 * k, CREAM, .6)],
    'vary_00_start': lambda s, L, k: star(L, k, (1., .95, .78), 1.3, 64, 0) + [part(L['rays'], 70, z * k, (1., .97, .85), .7, spin=(0, 0, w), near=1.) for z, w in ((3.6, 25), (-2.6, -30))] + clouds(s, k, 8, 1.3, 1.8, 80, 60, .35) + feathers(s, k, 30, 2.7, 81, 130),
    'vary_01_end': lambda s, L, k: star(L, k, (.95, .93, .85), .9, 34, 0) + feathers(s, k, 14, 1.8, 82, 100),
    # out of her hand, or where a shot of hers begins
    'rifle_00_shoot': lambda s, L, k: star(L, k, (1., .42, .12), .55, 16, 0) + sparkles(L, k, 6, 83, dot, .9, 20, ORANGE, 3),
    'missile_00_shoot': lambda s, L, k: flare(L, k, SKY, 1., 24) + round_(L, s, k, (.35, .65, 1.), 1.3, 20) + [puff(L, 14, .7 * k, (.85, .95, 1.), .8)] + sparkles(L, 1.3 * k, 8, 84, dot, 1.2, 28, SKY, 4),
    'shotgun_00_shoot': lambda s, L, k: star(L, k, VIOLET, 1.1, 24, 0) + [part(L['spark'], 22, z * k, c, 1.4, turn=(0, 0, r)) for z, c, r in ((3., (.9, .6, 1.), 0), (2.2, (1., .45, .8), 45))] + sparkles(L, 1.4 * k, 8, 85, dot, 1.3, 28, (.8, .4, 1.), 4),
    'cannon_00_shoot': lambda s, L, k: flare(L, k, (.72, .45, 1.), 1.5, 30) + [puff(L, 18, 1.2 * k, (1., .97, 1.), 1., grow=(.5, 1., .8))] + own(s, 'cannon_00_shoot', k, 28, .8, 1.2) + round_(L, s, k, (.85, .7, 1.), 2., 30, 1.1)
        + clouds(s, k, 7, .6, 1.9, 86) + sparkles(L, 1.8 * k, 10, 87, dot, 1.3, 36, (1., .9, .5), 6),
    'cannon_02_exp': lambda s, L, k: own(s, 'cannon_02_exp', k, 40, .6, 1., drop=(102, 155), spin=40) + flare(L, k, (1., .3, .15), 1.1, 34) + fling(film(s, 'meteor_00_bullet', 103), 8, 34, 1.5 * k, 1.5 * k, (1., .55, .4), 88, 1.2) + round_(L, s, k, (.85, .85, 1.), 2.4, 44, .8, grow=(.3, .9, 1.3))
        + fling([L['chip']], 10, 40, .12 * k, 2.2 * k, (.5, .25, .2), 89, 1.5, face=0, up=-.4 * k, turns=700),
    'rush_01_tornado': lambda s, L, k: [q for t in (0, 14, 28) for q in own(s, 'rush_01_tornado', k, 30, .42, .8, spin=260, start=t, fade=(0, 1.1, 0), peak=.4)] + clouds(s, k, 8, 1.1, 1.5, 90, 44, .5, (.9, 1., .95), start=12) + [part(L['glow'], 50, 2.6 * k, (.5, 1., .8), .6, fade=(0, 1., 0))],
    'firaga_00_shoot': lambda s, L, k: flare(L, k, (1., .4, .12), 1.3, 26) + [part(L['glow'], 26, (7 * k, .45 * k, 1), (.55, .25, 1.), 1., near=1.2), puff(L, 12, .8 * k, (1., .95, .8), 1.)] + fling(film(s, 'firaga_01_bullet', 105), 9, 26, 1.5 * k, 1.5 * k, (1., .7, .5), 91, 1.4),
    'water_00_shoot': lambda s, L, k: flare(L, k, (.4, .68, 1.), 1., 26) + round_(L, s, k, (.45, .72, 1.), 1.9, 30, 1.2) + round_(L, s, k, (.3, .6, 1.), 1.2, 24, .9, start=3) + own(s, 'water_02_hit', k, 24, .4, .9, only=(132,), spin=30) + sparkles(L, 1.3 * k, 10, 92, dot, 1.3, 32, (.5, .8, 1.), 5),
    'holy_00_sign': holy_sign,
    'blizzaga_00_shoot': lambda s, L, k: flare(L, k, ICE, 1.1, 26) + [puff(L, 20, 1.2 * k, (.95, .97, 1.), .9)] + clouds(s, k, 7, 1.2, 1.5, 93, 34, .6, (.93, .96, 1.)) + fling(film(s, 'blizzaga_00_shoot', 178), 12, 34, .3 * k, 2.1 * k, (1., 1.05, 1.2), 94, 1.3, turns=300),
    'thundaga_00_shoot': lambda s, L, k: flare(L, k, (1., .85, .3), 1.4, 26) + own(s, 'thundaga_00_shoot', k, 24, .6, 1.3, drop=(65,), grow=(.5, 1., 1.1)) + [replace(q, r=[(0, (g * 67, i * 95, 30 * i))]) for g in (0, 1, 2) for i, q in enumerate(strokes(L, k, ((.2, 1., .7), (1., .85, .3), (.2, 1., .7))[g], 4., 3, 24, 95 + g))] + [puff(L, 10, .8 * k, (1., 1., .8), .9)],
    'flare_00_shoot': lambda s, L, k: flare(L, k, (1., .3, .42), 1.3, 30) + [puff(L, 16, 1. * k, (1., .93, .95), .9), part(L['glow'], 26, (5 * k, .7 * k, 1), (1., .35, .55), 1., near=1.)] + sparkles(L, 1.5 * k, 10, 96, dot, 1.3, 34, (.8, .3, 1.), 6),
    'melt_01_shoot': lambda s, L, k: own(s, 'melt_01_shoot', k, 30, .75, 1.1, spin=40) + star(L, k, (1., .5, .2), 1.3, 30, 0) + fling(film(s, 'meteor_00_bullet', 103), 6, 28, 1.5 * k, 1.6 * k, (1., .75, .5), 97, 1.1),
    'apocalypse_00_sign': lambda s, L, k: [replace(q, r=[(0, (0, 40 * i, 0)), (66, (0, 40 * i + (70 if i % 2 else -70), 0))]) for i, q in enumerate(own(s, 'apocalypse_00_sign', k, 66, .8, .8, grow=((.6, .3, .6), 1., 1.), fade=(0, 1.1, 0), peak=.15))] + pillars(L, k, 7, 1.8, 7., (.35, 1., .55), 62, .3, .9),
    'apocalypse_03_exp': lambda s, L, k: flare(L, k, (.65, 1., .5), 1.2, 30) + [puff(L, 14, 1. * k, (1., 1., .85), .9), part(L['glow'], 30, (4. * k, .8 * k, 1), (1., .9, .4), 1.)] + pillars(L, k, 6, .9, 4., (.5, 1., .6), 30, .25, 1.1, 4) + sparkles(L, 1.6 * k, 8, 98, dot, 1.3, 34, (.6, 1., .4), 6),
    # for the runtime and Angelo's own code
    'angelo_00_blue': lambda s, L, k: [replace(part(L['glow'], 120, np.array(z) * k, c, a, at=(0, y * k, 0), near=.1), s=[(0, np.array(z) * k * (.2, .2, 1)), (15, np.array(z) * k), (60, np.array(z) * k * (1.1, 1.04, 1)), (105, np.array(z) * k), (120, np.array(z) * k * (.3, 1.1, 1))],
                                               c=[(0, (*c, 0)), (15, (*c, a)), (60, (*c, .8 * a)), (105, (*c, a)), (120, (*c, 0))], hold=(15, 105)) for z, y, c, a in (((1.5, 5., 1), 2.2, (.06, .24, 1.), .9), ((.6, 3.6, 1), 1.6, (.15, .45, 1.), .8), ((1.8, .5, 1), .15, (.2, .5, 1.), .9))]
        + [replace(part(L['spark'], 120, .07 * k, (.5, .75, 1.), 1.6), start=3 * i, p=[(0, (.9 * np.sin(i * 2.4) * k, .1 * k, .9 * np.cos(i * 2.4) * k)), (45, (.8 * np.sin(i * 2.4) * k, 1.6 * k, .8 * np.cos(i * 2.4) * k))], c=[(0, (.5, .75, 1., 0)), (10, (.5, .75, 1., 1.6)), (45, (.3, .5, 1., 0))], s=[(0, .07 * k)], hold=(0, 46)) for i in range(10)],
    'recovery_01_flash': lambda s, L, k: [part(L['glow'], 50, (2.6 * k, .7 * k, 1), (.1, 1., .4), 1.1, at=(0, .2 * k, 0), fade=(0, 1., 0)), part(L['glow'], 46, (1.2 * k, 2.4 * k, 1), (.15, .8, .4), .7, at=(0, 1. * k, 0), fade=(0, 1., 0))] + pillars(L, k, 6, .9, 2.4, (.3, 1., .5), 46, .07, .9)
        + sparkles(L, 1.6 * k, 18, 99, lambda: np.array((0, .5 * k, 0)), .8, 50, (.5, 1., .5), 14),
    'varyaura_00_body': lambda s, L, k: [replace(part(L['glow'], 110, .9 * k, c, 1.), s=[(0, z * k), (40, 1.15 * z * k), (80, z * k), (110, z * k)], c=[(0, (*c, 0)), (20, (*c, a)), (60, (*c, .7 * a)), (100, (*c, a)), (110, (*c, 0))], hold=(20, 100)) for z, c, a in ((1.3, (1., .95, .8), .35), (.7, (1., .8, 1.), .35))],
}
# what flies, or is there as long as a shot: the same, and it must last (`lasting`)
FLYING = {
    'rifle_01_bullet': lambda s, L, k: edge(s, k, 2.6, 24) + comet(L, k, (.75, .95, .25), .36, 2.6) + [part(L['rays'], 600, .6 * k, (.9, 1., .5), .7, spin=(0, 0, 7200), **STAYS)],
    'missile_01_bullet': lambda s, L, k: edge(s, k, 1.7, 24) + comet(L, k, (.15, .5, 1.), .42, 4.2) + wake([L['spark']], 6, 24, 3. * k, .12 * k, (.5, .75, 1.), 101, 1.4, .25 * k, .4),
    'shotgun_01_bullet': lambda s, L, k: own(s, 'shotgun_01_bullet', k, 600, .9, 1., drop=(200,), spin=3000, **STAYS) + [q for x in (-.9, -.3, .3, .9) for q in [replace(q, p=[(0, np.asarray(q.p[0][1]) + (x * k, 0, -abs(x) * k))]) for q in comet(L, k, (.55, .25, 1.) if abs(x) < .5 else (.9, .35, .9), .45, 3.4)[1:3]]],
    'remote_00_wind': lambda s, L, k: lowered(own(s, 'remote_00_wind', k, 34, .6, 1.1, spin=40) + pillars(L, k, 9, .9, 5., (.85, .9, 1.), 34, .1, 1.1, 6, 102) + clouds(s, k, 9, .7, 1.3, 103, 36, .9, up=1.4 * k) + sparkles(L, 2. * k, 12, 104, dot, 1., 36, (1., .8, .25), 8), 0, .22 * k),
    'remote_01_tackle': lambda s, L, k: own(s, 'remote_01_tackle', k, 600, .5, .6, only=(77, 72, 102), spin=3600, **STAYS) + comet(L, k, (1., .62, .25), .8, 4.5) + wake(film(s, 'rush_00_tackle', 212)[:2], 9, 36, 4. * k, .5 * k, (1.6, 1.55, 1.5), 105, 1.4, .35 * k) + wake([L['spark']], 5, 30, 3. * k, .16 * k, (1., .8, .3), 106, 1.4, .4 * k, .5),
    'cannon_01_tackle': lambda s, L, k: own(s, 'cannon_01_tackle', k, 600, .6, .5, only=(138, 77, 102), spin=3600, **STAYS) + comet(L, k, (.75, .4, 1.), 1.2, 7.) + wake(film(s, 'rush_00_tackle', 212)[:2], 8, 30, 5. * k, .5 * k, (1.6, 1.5, 1.6), 107, 1.4, .4 * k) + wake([L['spark']], 6, 26, 4. * k, .18 * k, (1., .6, .8), 108, 1.5, .5 * k, .5),
    'rush_00_tackle': lambda s, L, k: own(s, 'rush_00_tackle', k, 600, .5, .45, only=(79, 77, 41), spin=3600, **STAYS) + [part(L['glow'], 600, 1.1 * k, (.6, 1., .7), .8, **STAYS)] + wake(film(s, 'rush_00_tackle', 212)[:2], 11, 44, 5. * k, .5 * k, (1.7, 1.7, 1.7), 109, 1.5, .35 * k)
        + [q for c, x in (((.3, 1., .4), 110), ((1., .4, .8), 111), ((1., .85, .3), 112)) for q in wake([L['spark']], 3, 40, 4.5 * k, .17 * k, c, x, 1.6, .45 * k, .5)],
    'recovery_00_light': lambda s, L, k: comet(L, k, (.5, .6, 1.), .45, 1.2, (1., 1., 1.)) + [part(L['rays'], 600, .7 * k, (.7, .75, 1.), .9, spin=(0, 0, 1800), **STAYS)] + wake([L['spark']], 6, 26, 1.2 * k, .09 * k, (.7, .8, 1.), 113, 1.5, .2 * k, .4),
    'firaga_01_bullet': lambda s, L, k: own(s, 'firaga_01_bullet', k, 600, .9, 1.1, spin=7200, **STAYS) + comet(L, k, (1., .33, .08), .9, 3.4, (1., .85, .55)) + wake(film(s, 'firaga_01_bullet', 105), 8, 20, 2.6 * k, .8 * k, (1., .6, .4), 114, 1.3, .2 * k, .6),
    'water_01_bullet': lambda s, L, k: own(s, 'water_01_bullet', k, 600, .7, .9, only=(13, 82, 127), turn=(0, 0, 0), spin=5400, **STAYS) + comet(L, k, (.2, .5, 1.), .7, 6., (.8, .95, 1.)) + wake([L['spark']], 8, 28, 4. * k, .13 * k, (.6, .85, 1.), 115, 1.5, .35 * k, .4),
    'holy_01_bullet': lambda s, L, k: own(s, 'holy_01_bullet', k, 600, .6, 1., only=(69, 79, 77, 63), spin=3000, **STAYS) + comet(L, k, (.55, .65, 1.), 1.5, 9., (1., 1., 1.)) + [puff(L, 600, .7 * k, (1., 1., 1.), 1., **STAYS)],
    'blizzaga_01_bullet': lambda s, L, k: own(s, 'blizzaga_01_bullet', k, 600, .7, .9, spin=7200, **STAYS) + [part(film(s, 'blizzaga_00_shoot', 178)[1], 600, .8 * k, (1., 1.1, 1.25), 1.2, spin=(0, 0, 9000), **STAYS)] + comet(L, k, (.4, .62, 1.), .8, 3.)
        + wake(film(s, 'rush_00_tackle', 212), 7, 26, 2.8 * k, .5 * k, (.94, .97, 1.), 116, .6, .25 * k) + wake(film(s, 'blizzaga_00_shoot', 178), 5, 24, 2.6 * k, .2 * k, (1., 1.1, 1.25), 117, 1.3, .35 * k, .6),
    'thundaga_01_bullet': lambda s, L, k: own(s, 'thundaga_01_bullet', k, 26, .6, 1.2, grow=(.5, 1., 1.05)) + comet(L, k, (1., .85, .3), 1.1, 6., (1., 1., .85)) + strokes(L, k, (1., .85, .3), 5., 5, 30, 118, (0, 0, -3. * k)) + strokes(L, k, (.15, 1., .7), 5., 5, 30, 119, (0, 0, -3. * k)),
    'flare_01_bullet': lambda s, L, k: own(s, 'flare_01_bullet', k, 600, .5, .9, spin=3600, **STAYS) + [puff(L, 600, .7 * k, (1.2, .35, .15), 1.1, **dict(STAYS, near=0))] + round_(L, s, k, (.9, .1, .9), .62, 600, .8, **STAYS) + [part(L['glow'], 600, 1.2 * k, (.6, .1, .9), .5, **dict(STAYS, near=0))] + wake([L['spark']], 6, 30, 1.6 * k, .13 * k, (.8, .4, 1.), 120, 1.5, .5 * k, .4),
    'tornado_01_bullet': lambda s, L, k: [replace(q, r=[(0, (0, 120 * i, 0)), (600, (0, 120 * i - 9000, 0))]) for i, q in enumerate(own(s, 'tornado_01_bullet', k, 600, .8, .6, **STAYS))] + [replace(q, p=[(0, (x := .7 * k * np.sin(2.4 * i), .2 * k, z := .7 * k * np.cos(2.4 * i))), (30, (-1.3 * x, 2.6 * k, -1.3 * z))], hold=(0, 30)) for i, q in enumerate(wake(film(s, 'rush_00_tackle', 212), 8, 30, 1., .7 * k, (1.1, 1.08, 1.), 121, .95))],
    'melt_02_bullet': lambda s, L, k: own(s, 'melt_01_shoot', k, 600, .6, .9, spin=3600, **STAYS) + comet(L, k, (1., .4, .12), 1.9, 7., (1., .9, .65)) + [part(L['rays'], 600, 2.4 * k, (1., .6, .25), 1., spin=(0, 0, 1500), **STAYS)] + wake(film(s, 'meteor_00_bullet', 103), 8, 22, 4. * k, 1.5 * k, (1., .7, .5), 122, 1.2, .5 * k, .8),
    'meteor_00_bullet': lambda s, L, k: flare(L, k, (1., .5, .18), 1.1, 26) + [puff(L, 12, .9 * k, (1., .95, .8), .9)] + fling(film(s, 'meteor_00_bullet', 103), 4, 28, 2.1 * k, 1.1 * k, (1., .7, .5), 123, 1.3, up=.4 * k) + fling([s.mesh(201, 198, blend=fx.ALPHA)], 5, 40, .6 * k, 2.3 * k, (.75, .62, .55), 124, 1.6, face=0, up=.5 * k, turns=500, grow=(.8, 1., .7), fade=(1., 1., 0))
        + [part(L['tail'], 12, (.35 * k, .35 * k, 2.5 * k), (.6, .8, 1.), 1.3, at=(0, 2.4 * k, 0), turn=(90, 0, 0), face=0)],
    'apocalypse_02_bullet': lambda s, L, k: own(s, 'apocalypse_02_bullet', k, 600, .6, 1., only=(15, 69), spin=1800, **STAYS) + comet(L, k, (.25, 1., .5), 1.3, 9., (.85, 1., .9)) + [puff(L, 600, .45 * k, (.9, 1., .9), 1., **STAYS)],
}
# on the foe
STRUCK = {
    'rifle_02_hit': lambda s, L, k: star(L, k, (1., .45, .12), .7, 18, 0) + [part(L['spark'], 16, 1.5 * k, (1., .8, .35), 1.5)] + sparkles(L, 1.3 * k, 6, 131, dot, 1., 22, ORANGE, 3),
    'missile_02_hit': lambda s, L, k: flare(L, k, (.15, .4, 1.), .8, 18) + round_(L, s, k, (.3, .55, 1.), .9, 16) + sparkles(L, 1.3 * k, 6, 132, dot, 1., 22, SKY, 3),
    'shotgun_02_hit': lambda s, L, k: star(L, k, VIOLET, 1., 22, 0) + [part(L['spark'], 20, z * k, c, 1.5, turn=(0, 0, r)) for z, c, r in ((2.4, (.85, .5, 1.), 0), (1.7, (1., .5, .85), 45))] + sparkles(L, 1.4 * k, 8, 133, dot, 1.3, 26, (.8, .4, 1.), 3),
    'firaga_02_hit': lambda s, L, k: flare(L, k, FLAME, 1., 22) + fling(film(s, 'firaga_01_bullet', 105), 8, 26, 1.4 * k, 1.2 * k, (1., .7, .5), 134, 1.4, up=.4 * k) + sparkles(L, 1.4 * k, 6, 135, dot, 1.3, 26, ORANGE, 3),
    'water_02_hit': lambda s, L, k: flare(L, k, (.35, .6, 1.), .7, 20) + own(s, 'water_02_hit', k, 26, .45, 1., only=(132,), spin=20) + round_(L, s, k, (.5, .75, 1.), 1.2, 24) + fling(film(s, 'rush_00_tackle', 212), 6, 28, .8 * k, 1.2 * k, (.6, .8, 1.), 136, .6, up=.3 * k) + sparkles(L, 1.4 * k, 8, 137, dot, 1.3, 28, (.6, .85, 1.), 3),
    'blizzaga_02_hit': lambda s, L, k: star(L, k, ICE, .9, 22, 0) + fling(film(s, 'blizzaga_00_shoot', 178), 12, 34, .35 * k, 1.8 * k, (1., 1.05, 1.2), 138, 1.3, turns=300, up=-.3 * k) + clouds(s, k, 5, 1., 1., 139, 30, .55, (.93, .96, 1.)),
    'thundaga_02_hit': lambda s, L, k: flare(L, k, (1., .9, .35), .7, 24) + [q for i, c in enumerate(((1., .9, .35), (.2, 1., .75), (1., .6, .2), (.2, 1., .75))) for q in [replace(q, r=[(0, (70 * i, 97 * i, 40 * i))]) for q in strokes(L, k, c, 3.2, 3, 24, 140 + i)]],
    'flare_02_hit': lambda s, L, k: flare(L, k, (1., .25, .5), 1.2, 30) + [puff(L, 14, .8 * k, (1., .9, .92), .9)] + fling(film(s, 'meteor_00_bullet', 103), 6, 28, 1.3 * k, 1.2 * k, (1., .45, .55), 145, 1.2) + round_(L, s, k, (.85, .25, 1.), 1.7, 28, 1.2) + sparkles(L, 1.5 * k, 8, 146, dot, 1.3, 30, (.8, .35, 1.), 4),
    'wishingstar_06_hit': lambda s, L, k: star(L, k, (.25, .55, 1.), .8, 18, 0) + [part(L['rays'], 18, 1.9 * k, (.3, .6, 1.), 1.2)],
    'wishingstar_07_hit': lambda s, L, k: star(L, k, (.25, .4, 1.), 1., 20, 4) + [part(L['rays'], 20, 2.3 * k, (.35, .45, 1.), 1.3), part(L['spark'], 18, 1.8 * k, (.9, .45, 1.), 1.4, turn=(0, 0, 30))],
    'wishingstar_08_hit': lambda s, L, k: star(L, k, (.45, .3, 1.), 1.7, 36, 14) + [part(L['rays'], 36, 3.6 * k, (.4, .5, 1.), 1.3, spin=(0, 0, 30)), part(L['spark'], 30, 3. * k, (1., .4, .95), 1.5, turn=(0, 0, 20))] + round_(L, s, k, (.5, .45, 1.), 2.2, 34, 1.1) + sparkles(L, 1.8 * k, 12, 147, dot, 1.6, 44, (.8, .6, 1.), 5),
}


# NT's fighter -> what is his: `tag` of his effects' names, LOOKS, ELSEWHERE, FLIGHTS and, for one who has them, the parts of `write` only he has: `weapons` and all that goes with them, `crystal`, `ways`, `dodges`.
# For a fighter of plain looks: `flying`, `struck`, `place` (NT's bone -> ours: its effects go with it, where its children begin), `sizes`, `down` (shots whose light lies on the floor below them: how far), `still` (a shot's effect that stands upright, whichever way the shot points),
# `ex` (the light of his EX Mode),
# `born` (what shots start with that begin away from her: the shot's own picture), `loose` (started by number, nt_lights.json), `lasts` (stopped by something, not by their end)
OF = {'fit100': {'tag': 'NCT_', 'looks': LOOKS, 'elsewhere': ELSEWHERE, 'flights': FLIGHTS, 'weapons': WEAPONS, 'crystal': CRYSTAL_IN, 'ways': WAYS, 'dodges': DODGES},
      'eht110': {'tag': 'RIN_', 'looks': {**HERS, 'wind_weapon': 'gust', 'dust_grass_m': 'dust', 'dust_grass_s': '=dust_grass_m', 'dust_grass_l': '=dust_grass_m',
                                         **{a: '=' + b for b, x in SAME.items() for a in x.split()}},
                 'elsewhere': {'buff', 'debuff'}, 'flights': {}, 'flying': FLYING, 'struck': STRUCK, 'down': {8409: 2.}, 'sizes': {'feather_00_s': .7, 'feather_02_l': 1.5}, 'place': {19: 'l_hand', 20: 'r_hand', 308: 'l_foarm', 21: 'l_foarm', 10: 'chest', 2: 'chest', 12: 'head'},
                 'still': {'remote_00_wind', 'tornado_01_bullet', 'meteor_00_bullet'}, 'born': {'landing_00_smoke', 'appear_00_flash', 'cannon_02_exp', 'rush_01_tornado', 'holy_00_sign', 'apocalypse_00_sign', 'apocalypse_03_exp'},
                 'ex': ex_light,
                 'aura': {'number': 200, 'main': (244, 170, 186, 255), 'size': (.32, .46, .52, .78, .5, .62), 'inner': ((184, 124, 104, 100), (184, 124, 104, 76)), 'beat': (.28, 1.25, .26),
                          'far': (148, 100, 92, 0), 'ring': (242, 212, 184, 0), 'ring_beat': .21, 'spark': (255, 242, 204, 0)},
                 'loose': ('angelo_00_blue', 'appear_00_flash', 'recovery_01_flash', 'varyaura_00_body', 'vary_01_end'),
                 'lasts': {'shotgun_03_glow', 'cannon_03_set', 'melt_00_charge', 'melt_03_hand', 'hand_01_water', 'hand_02_holy', 'hand_04_thundaga', 'meteor_01_hand', 'apocalypse_05_hand', 'angelo_00_blue', 'varyaura_00_body'}}}


def lasting(maker, name, pieces, ends=0):
    """maker.effect; one with pieces that `hold` plays on until something stops it, as the flying effects of 012's own fighters do"""
    pieces = sorted(pieces, key=lambda p: p.start)
    n = maker.effect(name, [replace(p, hold=None) for p in pieces], ends)
    if any(p.hold for p in pieces):
        body = next(e.body for e in maker.fep.effects() if e.name_index == n)
        struct.pack_into('<I', body.block.data, 0, 2)
        for p, node in zip(pieces, body.nodes):
            if p.hold:
                struct.pack_into('<H', node.block.data, 0, 2)
                struct.pack_into('<2H', node.block.data, 12, *p.hold)
    return n


def lowered(pieces, by, speed=0.):
    """pieces `by` m lower, and sinking `speed` m a tick: those of a shot that climbs while its light stays on the floor"""
    def way(p):
        keys = sorted({0., p.life, *(t for t, _ in p.p)})
        at = np.array([np.broadcast_to(v, 3) for _, v in p.p], float)
        return [(t, [np.interp(t, [u for u, _ in p.p], at[:, i]) - (i == 1) * (by + speed * (p.start + t)) for i in range(3)]) for t in keys]
    return [replace(p, p=way(p)) for p in pieces]


def own_look(his, names):
    """what a projectile looks like: the effect that flies or, for one that is born away from her and has none, the one it starts with. names: (at its start, flying), of `launches`"""
    return names[1] or (names[0] if names[0] in his.get('born', ()) else '')


def write(nt, disc, f, mod, built):
    """into the effect section and the projectiles of the fighter's moveset (mod); the burst packs it, or, for a fighter without one, this. built: the finished package, whose models have his motions and his outline (crystal.write)"""
    import charmod_magi as cm
    import charmod_objx as co
    from dfx.encode import bind_worlds
    from scipy.spatial.transform import Rotation
    from nt_fighter import FIRST_ACTION
    from . import crystal, move_effects, moves, poses
    from .burst import Stage
    code, his = f['code'], OF[f['nt']]
    tag, LOOKS, FLIGHTS, WEAPONS = his['tag'], his['looks'], his['flights'], his.get('weapons', {})
    mv = os.path.join(mod, 'moveset', 'p_' + code)
    rj, wj = lambda p: json.load(open(os.path.join(mv, p))), lambda p, v: co.wj(os.path.join(mv, p), v)
    M = moves.Moves.of(nt, f['nt'], own := f.get('own', ()))
    clips = list(moves.clips(nt, f))
    motion_of = {r['script']: r['motion'] for r in rj('motion_map.json')['rows']}
    chase = {motion_of[s]: x for s, x in f['chase'].items()}
    scripts = [a['script'] for a in rj('actions.json')['actions'] if a['action'] >= FIRST_ACTION]
    first = min(motion_of[s] for s in scripts)                                  # (motions before it are those of the 012 fighter he is like, who can have attacks of his own under NT's numbers: moves.free_script)
    motion_of = {n: m for s, n, _ in M.scripts if s >= 10000 for m in (motion_of.get(s + 10000, -1) if s < 20000 else -1, motion_of.get(s, -1)) if m >= first}       # NT's clip -> his motion
    body = named(os.path.join(built, 'install', 'obj'), code, {**{i: 'nt_' + clips[n] for n, i in motion_of.items()}, **{i: 'nt_chase_' + x[0] for i, x in chase.items()}})
    S = Stage(nt, disc, f, body)
    k = S.r.k * 100
    section = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_effe_' in x))
    maker = fx.Maker(open(section, 'rb').read())
    records = maker.pack.fepa.records
    if maker.thrown is None:                                                    # (Yuna throws nothing of this kind: a record as it is in the packs of those who do, for shot() to copy)
        maker.loose(maker.pack.fepa.rec_effect(maker.record))
        maker.thrown = len(records) - 1
        struct.pack_into('<I', records[-1], 0x48, 1)
        struct.pack_into('<4fI', records[-1], 0xE8, 0, 0, 0, 1.4, 1)
    names = [m.name for m in S.ch.motions]
    of = {r['motion'] for r in rj('motion_map.json')['rows'] if r['script'] < 8000 or 8600 <= r['script'] < 10000}
    events = [e for i in of if os.path.exists(os.path.join(mv, 'timelines/%03d.json' % i)) for t in [rj('timelines/%03d.json' % i)] for e in t['keyed'] + t['ranged']]
    strikes = {h['name']: h['hit_effect_bit'] for h in rj('hits.json')['hits']}
    maker.reuse({names[i] for i in of if i < len(names)}, {e['args'][0] for e in events if e.get('op') == '0x0219'} | {e['effect'] for e in events if 'effect' in e},
                {strikes[e['hit']] for e in events if e.get('hit') in strikes} | {0},        # (0: what a hit without one of its own has)
                shown_by(cm.Magi.from_dict(rj('projectiles.json')), {n for e in events for n in (e.get('projectile'), *(e['args'] if e.get('op') in ('0x0204', '0x0241', '0x0743') else ()))}))
    for i in list(maker.spare):                                                 # (one that an empty list of another effect points into cannot be taken out of the file)
        mine = {id(b) for b in maker.fep.effect_blocks(i)}
        if any('t1.p44.it' in b.kinds and id(b) not in mine and any(id(t) in mine for t in b.ptrs.values()) for b in maker.fep.blocks):
            maker.spare.remove(i)
    print('places for new effects: %d' % len(maker.spare))
    shop, common, L = Shop(maker, nt, f['nt']), Shop(maker, nt, 'cmn000'), basics(maker)
    made, bands, held, shapes = {}, {}, {}, {}
    draw = {n: w for w, (_, part) in WEAPONS.items() for n, b in enumerate(S.ch.bones) if b.name == part}               # the draw bone the timelines show -> the weapon

    def look(name, kind):
        """NT's effect `name` as pieces"""
        if callable(kind):
            return kind(shop, L, k)
        p = gust(common, k) if kind == 'gust' else dust(common, L, k) if kind == 'dust' else aura(L, k, *AURAS[name]) if kind == 'aura' else pieces(shop, name, kind, k)
        if kind == 'appear':
            p += crystals(L, k, S.blade(weapon(name))[0][0])
        if kind in ('slash', 'thrust', 'burst', 'flash', 'charge', 'hit'):
            p += flames(shop, L, name, kind, k)
        if name in STARS:
            p += star(L, k, *STARS[name])
        return p + {'shiftjump_03_exp': smoke, 'shiftcharge_01_charge': swirl}.get(name, lambda *_: [])(L, k)

    def effect(name):
        """the number of NT's effect `name`, made when first needed; None: left out"""
        kind = LOOKS.get(name)
        if isinstance(kind, str) and kind[0] == '=':
            name, kind = kind[1:], LOOKS[kind[1:]]
        if kind and name not in made:
            p = look(name, kind)
            made[name] = lasting(maker, tag + name.upper(), p, ends=1 if kind in ('charge', 'aura') or name in his.get('lasts', ()) else 0) if p else None
        return made.get(name)

    def flash(name, clip, tick, since):
        """the flash NT has at his hips at `tick`, as pieces of an effect at his feet that begins at `since`: a place less for each colour (a package holds 128)"""
        hip = S.poses(clip, np.array([tick / 2.]))[0][S.N['root'], :3, 3]
        return [replace(q, start=q.start + max(tick - since, 0), p=[(t, np.asarray(at, float) + hip) for t, at in q.p]) for q in pieces(shop, name, LOOKS[name], k) + star(L, k, *STARS[name])]

    table = launches(magc := bytes(nt.read('ecb/magc_p_%s.ecb' % f['nt'])), f['nt'])
    first = lambda r, name: struct.unpack_from('<f', r, moves.MAGC[name])[0]
    begins = {struct.unpack_from('<H', r)[0]: (first(r, 'off_x'), first(r, 'off_y'), first(r, 'off_z') + first(r, 'fwd_dist')) for r in moves.ecb(magc)}       # (from where she stands, if it is fired from there)
    count = {}

    def hand_to(clip, tick):
        """the way of the weapon that leaves his right hand in the clip, from `tick` on, seen from where he is then -> [(ticks since, place)]"""
        at = np.array([*range(tick, GONE[1] - 1, 2), GONE[1] + 2])                # (the last: in his hand again, where he comes out)
        walk = moves.Walked(S.nt[clip]).walk * S.r.k
        W = S.poses(clip, at / 2.)[:, S.N[WEAPONS['dagger'][0]], :3, 3]
        return [(min(t, GONE[1]) - tick, w + walk[t // 2] - walk[tick // 2]) for t, w in zip(at, W)]

    def bind(name, motion, *args, **kw):
        n = effect(name)
        if n is not None:
            maker.bind(n, motion, *args, **kw)
            count[name] = count.get(name, 0) + 1

    def band(w, t, start, end):
        """what a blade leaves while he holds it: a wide blue sweep, seen on a bright floor too, and its bright edge"""
        if w not in bands:
            tip, foot = map(np.asarray, S.blade(w))
            long = TRAIL[w.split('_')[0]]
            # one picture for both, row 0 at the tip: a bright edge, then streaks that thin out towards the hilt
            if 'streaks' not in made:
                y, g = np.linspace(0, 1, 64), np.random.default_rng(5)
                fine = np.interp(np.arange(64), np.arange(0, 64, 2), g.uniform(.4, 1., 32))
                sweep = np.exp(-1.9 * y) * fine * np.clip((1 - y) / .3, 0, 1) * np.clip(y / .04, 0, 1)
                edge = np.exp(-((y - .06) / .035) ** 2)
                made['streaks'] = [maker.picture(np.dstack([np.ones((64, 8, 3)), np.repeat(r[:, None], 8, 1)])) for r in (np.clip(1.1 * sweep + .8 * edge, 0, 1), np.clip(.6 * sweep + edge, 0, 1))]
            shape = (*np.round([*tip, *foot], 3), long)
            bent = shapes.setdefault(shape, None) or (maker.trail(tag + 'BAND_' + w.upper(), tip, foot + .25 * (tip - foot), (.24, .46, 1., 1.), (.1, .24, 1., .25), long, made['streaks'][0], blend=fx.ALPHA),
                        maker.trail(tag + 'EDGE_' + w.upper(), tip, foot + .25 * (tip - foot), (.7, .85, 1., 1.), (.15, .35, 1., .2), long, made['streaks'][1]))
            shapes[shape] = bent                                          # (blades alike have one: a package holds 128 effects)
            bands[w] = [maker.swing(x, WEAPONS[w][0]) for x in bent]
        slot = 2 * list(WEAPONS).index(w)
        t['ranged'] += [{'start': start, 'end': end, 'op': 'bone_effect', 'slot': slot + i, 'record': 9999, 'record_bit': bit, 'scale': 0} for i, bit in enumerate(bands[w])]

    def swings(t, motion):
        """the bands of the weapons a timeline of ours shows, and their going: not of one that is thrown"""
        thrown = [e['frame'] for e in t['keyed'] if e['op'] == '0x020F']
        there = max([e['frame'] + ARRIVES[e['op']] for e in t['keyed'] if e['op'] in ARRIVES], default=0)      # (a band begun before a warp would reach across the whole way)
        for e in list(t['ranged']):
            w = draw.get(e['args'][0]) if e['op'] == '0x011B' else None
            if not w:
                continue
            stays = e['end'] == 65535
            if max(e['start'], there) < e['end']:
                band(w, t, max(e['start'], there), e['end'])
            if not stays and w in held and not any(abs(x - e['end']) < 4 for x in thrown):
                at, turn, size = held[w]
                maker.bind(made[w.split('_')[0], 'goes'], motion, WEAPONS[w][0], delay=e['end'], at=at, turn=turn, size=size, follow=False)
                count['goes'] = count.get('goes', 0) + 1

    def comes(w, name, motion, tick, at, turn, size, echoes=ECHOES):
        """copies of a weapon in glass stay behind it as it comes; how it lies on its bone is kept for when it goes"""
        x = weapon(name)
        if x not in made:
            d = next(d for d in shop.draws[name] if d.meshes[0] in ARMS)
            glass, long = shop.weapon(d.meshes[0], d.picture, 450, glass=True), S.blade(x)[0]
            made[x] = maker.effect(tag + 'ECHO_' + x.upper(), [Piece(glass, 0, 12, s=[(0, 1.02 * k), (12, 1.06 * k)], c=[(0, (1.7, 1.8, 1.9, 1.3)), (5, (1.3, 1.6, 1.9, .8)), (12, (.6, 1., 1.9, 0))])])
            made[x, 'goes'] = maker.effect(tag + 'GOES_' + x.upper(), leaving(L, k, np.linalg.norm(long), glass, k))
        held[w] = at, turn, size
        for t in echoes:
            maker.bind(made[x], motion, WEAPONS[w][0], delay=tick + t, at=at, turn=turn, size=size, follow=False)

    def held_for(t, w, tick):
        """how many ticks from `tick` on a timeline of ours shows the weapon; 0: to its end"""
        end = [e['end'] for e in t['ranged'] if e['op'] == '0x011B' and draw.get(e['args'][0]) == w and e['start'] <= tick + 2 < e['end'] < 65535]
        return end[0] - tick if end else 0

    def goes_with(name, motion, clip, e, at, size, t, when):
        """an effect on a hand, the weapon or her body: on our bone for as long as the one of `lasts` is wanted (till NT ends it or she shoots)"""
        bone = his['place'][e['bone']]
        W = S.poses(clip, np.array([e['frame'] / 2.]))[0]
        if bone in ('chest', 'head'):
            bind(name, motion, 'trans_include', delay=when(e['frame']), at=W[S.N[bone], :3, 3] + at, size=size, root=True)
            return
        ends = [x['frame'] for x in moves.shown(t, M.effects) if 'begun' in x and x['name'] == e['name']] + [x['frame'] + 2 for x in t['keyed'] if x['op'] == '0x020F']
        life = next((when(x) - when(e['frame']) for x in sorted(ends) if x > e['frame']), 0) if name in LOOKS and (LOOKS[name][1:] if isinstance(LOOKS[name], str) else name) in his['lasts'] else 0
        out = np.mean([np.linalg.inv(W[S.N[bone]])[:3, :3] @ (W[i, :3, 3] - W[S.N[bone], :3, 3]) for i, b in enumerate(S.ch.bones) if b.parent == S.N[bone]], 0)
        bind(name, motion, bone, delay=when(e['frame']), at=out, size=size, life=life)

    def starts(t, motion, when=lambda tick: tick):
        """the light a shot out of her hand begins with, where NT lets it begin"""
        last = {}
        for e in t['keyed']:
            name = table.get(e['args'][0], ('', ''))[0] if e['op'] == '0x020F' else ''
            if name in LOOKS and name not in his['born'] and e['frame'] - last.get(name, -99) > 6:        # (several at once have one)
                last[name] = e['frame']
                bind(name, motion, 'trans_include', delay=when(e['frame']), at=np.array(begins[e['args'][0]]) * k, root=True, follow=False)

    def lights(t, clip, motion, ours, when=lambda tick: tick):
        """NT's effects of a timeline on his motion (ours: its timeline), and wind at each dash"""
        for tick in dashes_of(t):
            if DASH not in made:
                made[DASH] = maker.effect(tag + 'STEP', step(L, k))
            maker.bind(made[DASH], motion, 'trans_include', delay=max(when(tick) - 2, 0), follow=False, root=True)
            count['step'] = count.get('step', 0) + 1
        for e in moves.shown(t, M.effects):
            name = (e['name'] or '')[len('e_%s_' % f['nt']):]          # (or e_cmn000_, as long)
            if 'at' not in e or not name or (motion, name) in flashed:
                continue
            if name not in LOOKS and name not in his['elsewhere'] and '_trail' not in name:
                plain.add(name)
            at, R, size = np.array(e['at']) / 1000 * k, Rotation.from_quat(e['turn']).as_matrix(), np.array(e['size']) / 100
            if '_trail' in name:
                continue                                                        # (every blade has its bands as long as he holds it: `swings`)
            if name.startswith('dust'):                                         # (at the floor under his hips, or under the foot NT names)
                W = S.poses(clip, np.array([e['frame'] / 2.]))[0][S.N[{7: 'l_toe', 8: 'r_toe'}.get(e['bone'], 'root')], :3, 3]
                bind(name, motion, 'trans_include', delay=when(e['frame']), at=(W[0] + at[0], 0, W[2] + at[2]), size=size * DUST[name[-1]], follow=False, root=True)
                continue
            size = size * his.get('sizes', {}).get(name, 1.)
            if e['bone'] in EDGES and name == 'shotgun_03_glow':
                if e['bone'] == EDGES[0]:
                    end = next(x['frame'] for x in t['keyed'] if x['op'] == '0x020F' and x['frame'] > e['frame'])
                    at = np.array([*range(e['frame'], end, 4), end])
                    W, B = S.poses(clip, at / 2.)[:, S.N['root']], bind_worlds(S.ch)[S.N['root']]
                    turn = lambda M: M[:3, :3] / np.linalg.norm(M[:3, :3], axis=0)
                    place = lambda b, i: W[i][:3, 3] + turn(W[i]) @ turn(np.asarray(B)).T @ np.array([float(v) for v in S.nt[clip]._value(*S.nt[clip].bones[b]['pos'], at[i])]) / 100 * k
                    ways_ = [[(int(x - at[0]), place(b, i)) for i, x in enumerate(at)] for b in EDGES]
                    maker.bind(maker.effect(tag + 'EDGES', edges(shop, L, k, ways_)), motion, 'trans_include', delay=when(e['frame']), root=True)
            elif e['bone'] in his.get('place', {}):
                goes_with(name, motion, clip, e, at, size, t, when)
            elif e['bone'] in (21, 22):
                w = weapon(name) + ('_l' if e['bone'] == 21 and weapon(name) == 'dagger' else '')
                T = np.asarray(S.r.weapons[WEAPONS[w][0]][0])
                bind(name, motion, WEAPONS[w][0], delay=when(e['frame']), at=T @ at, turn=euler(T @ R), size=size, life=held_for(ours, w, when(e['frame'])) if LOOKS.get(name) == 'aura' else 0)
                if LOOKS.get(name) == 'appear':
                    comes(w, name, motion, when(e['frame']), T @ at, euler(T @ R), size)
            else:
                if name in merged:                                              # (a pursuit that comes out of the same warp)
                    maker.bind(made['arrived', name], motion, 'trans_include', delay=when(e['frame']), root=True)
                    continue
                W = S.poses(clip, np.array([e['frame'] / 2.]))[0]
                hip = W[S.N['root'], :3, 3]                                     # (his way over the ground is not in it: moves.motion)
                bind(name, motion, 'trans_include', delay=when(e['frame']), at=at + hip * (e['bone'] != 0), turn=euler(R), size=size, root=True)

    white, ways, ghosts, flashed, merged, plain = [b.name for b in S.ch.bones].index(crystal.DRAW) if 'crystal' in his else None, {}, None, set(), set(), set()
    own = {x['clip'] for x in own}
    for number, t in sorted(M.timelines.items(), key=lambda x: x[0] in own):       # (his own last: a ghost of a warp has the pose of the first move that needs it)
        if number not in motion_of:
            continue
        clip = clips[number]
        motion = 'nt_' + clip
        if number in range(*his.get('crystal', (0, 0))):
            where = 'timelines/%03d.json' % motion_of[number]
            T = rj(where)
            T['ranged'].append({'start': 0, 'end': CRYSTAL_END['7'] if clip.startswith('73') else CRYSTAL_END.get(clip[-1], 65535), 'op': '0x011B', 'args': [white]})
            if clip.startswith('71') and clip.endswith('B'):
                if 'column' not in made:
                    made['column'] = maker.effect(tag + 'COLUMN', column(L, k))
                maker.bind(made['column'], motion, 'trans_include', follow=False, root=True)
            wj(where, T)
        T = rj(where := 'timelines/%03d.json' % motion_of[number])
        warps = [e for e in T['keyed'] if e['op'] == '0x0840']
        if 'ways' in his and (warps or clip.startswith('73')):
            name = his['ways'].get(clip[:2], his['ways']['85'])
            if name not in ways:
                ways[name] = maker.loose(maker.effect(tag + 'WAY_' + name.upper(), bolt(L, k, WARPS[name], 1.)))
            for e in warps:
                e.update(op='0x0940', args=[*e['args'], ways[name]])           # (the op's first two digits: how many values)
            if not warps:
                walk = moves.Walked(S.nt[clip]).walk[:, 2] * S.r.k
                T['keyed'].append({'frame': GONE[1], 'op': '0x0242', 'args': [ways[name], {'f': round(float(walk[GONE[1] // 2] - walk[GONE[0] // 2]), 3)}]})
            for x, tick in (('left', max((warps[0]['frame'] if warps else GONE[0]) - 1, 0)), ('arrived', (warps[0]['frame'] if warps else GONE[1]) + 1)):
                lit = next((e['frame'] for e in moves.shown(t, M.effects) if (e['name'] or '').endswith(name) and 'at' in e), None)
                if (x, name) not in made:
                    ghosts = ghosts or Doubles(maker, S, built, code, white)
                    before = clip[:-1] + chr(ord(clip[-1]) - 1)                 # (a warp that opens its clip: he leaves in the last pose of the one before)
                    pose = (before, 9999) if tick < 6 and before in S.nt else (clip, tick)
                    made[x, name] = maker.effect(tag + '%s_%s' % (x.upper(), name.upper()), left(L, k, ghosts.mesh(*pose), WARPS[name]) + (thrown(shop, L, k, hand_to(clip, tick), WARPS[name]) if not warps else []) if x == 'left' else
                                                 arrived(L, k, [(d, ghosts.mesh(clip, tick + d)) for d in DOUBLES], WARPS[name]) + (flash(name, clip, lit, tick) if lit is not None else []))
                maker.bind(made[x, name], motion, 'trans_include', delay=tick, follow=x == 'arrived', root=True)
                if x == 'arrived' and lit is not None:
                    flashed.add((motion, name))
                    merged.add(name)
            wj(where, T)
        lights(t, clip, motion, T)
        if 'born' in his:
            starts(t, motion)
        for e in t['keyed'] if 'born' not in his else ():                       # what he throws: the light it starts with
            if e['op'] == '0x020F' and (name := table.get(e['args'][0], ('', ''))[0]):
                if name.endswith('_exp'):
                    far = 1.5 if name.startswith('greatsword') else 0.          # shortcut: NT's own place of 15001 and 15022, read it from magc for a fighter with others
                    bind(name, motion, 'trans_include', delay=e['frame'], at=(0, 0, far * k), root=True)
                else:
                    bind(name, motion, 'r_hand', delay=e['frame'], size=(.5,) * 3)
    for i, (clip, hit) in chase.items():
        ours = rj('timelines/%03d.json' % i)
        blow = next(e['start'] for e in ours['ranged'] if e['op'].startswith('hit_window'))
        when = moves.Timed(S.nt[clip], hit, blow, 0).when
        lights(M.timelines[clips.index(clip)], clip, 'nt_chase_' + clip, ours, when)
        if 'born' in his:
            starts(M.timelines[clips.index(clip)], 'nt_chase_' + clip, when)
    names_of = {**{i: 'nt_' + clips[n] for n, i in motion_of.items()}, **{i: 'nt_chase_' + x[0] for i, x in chase.items()}}
    for i, motion in sorted(names_of.items()):
        swings(t := rj('timelines/%03d.json' % i), motion)
        wj('timelines/%03d.json' % i, t)
    if own:                                                                     # the ribbon an arm of his ring leaves on its way through the foe (roster.cpp `armtrail=`): a record a bone
        y = np.abs(np.linspace(-1, 1, 32))
        soft = maker.picture(np.dstack([np.repeat((.35 + .65 * np.exp(-(y / .2) ** 2))[:, None, None] * (.5, .9, 1.) + np.exp(-(y / .12) ** 2)[:, None, None] * (.5, .1, 0.), 16, 1).clip(0, 1), np.repeat((np.exp(-(y / .16) ** 2) + .7 * (1 - y) ** .6)[:, None].clip(0, 1), 16, 1)]))
        ribbon = maker.trail('NCT_ARM_TRAIL', (.17, -.1, .12), (-.17, -.1, -.12), (1., 1., 1., 1.), (.3, .6, 1., 0.), 15, soft, blend=fx.ALPHA)      # (added light would not show on a bright floor)
        for bit, bone in enumerate(b.name for b in S.ch.bones if b.name.startswith('armring_')):
            maker.swing(ribbon, bone, ARM_TRAIL, bit)
    if 'scene_ring' in f:
        maker.bind(maker.effect('NCT_RING_GOES', ring_goes(L, k)), VICTORY, 'trans_include', delay=f['scene_ring'][1], follow=False, root=True)
    ghosts = ghosts or 'dodges' in his and Doubles(maker, S, built, code, white)
    if 'scene_warp' in f:                                                       # his long banter: he warps to his sword, later it comes back out of crystals
        here, comes_ = f['scene_warp']
        at = lambda bone, frame: S.poses('banter', np.array([float(frame)]))[0][S.N[bone], :3, 3]
        sword = WEAPONS['sword'][0]
        goes = next(x for x in range(here, comes_) if at(sword, x + 1)[1] < -5)
        back = next(x for x in range(comes_, comes_ + 20) if at(sword, x)[1] > -5)                  # (till then its bone is under the floor: light where it will be)
        move = lambda p, by, start=0: [replace(q, start=q.start + start, p=[(t, np.asarray(v, float) + by) for t, v in q.p]) for q in p]
        hips, n, t = at('root', here), 22, 2 * comes_
        flat = np.asarray(S.r.weapons[sword][0])
        M = S.poses('banter', np.array([*map(float, range(here + 1)), float(back)]))[:, S.N[sword]]
        way, turns = M[:, :3, 3], np.array([euler(x / np.linalg.norm(x, axis=0) @ flat) for x in M[:, :3, :3]])
        turns[:-1] = np.unwrap(turns[:-1], axis=0, period=360)
        d = next(d for d in shop.draws['appear_00_sword'] if d.meshes[0] in ARMS)
        alone = Piece(shop.weapon(d.meshes[0], d.picture, 700), 0, 2 * here + 1, p=[(2 * i, x) for i, x in enumerate(way[:-1])], r=[(2 * i, x) for i, x in enumerate(turns[:-1])],
                      s=[(0, k)], c=[(0, (.55, .57, .65, 1)), (2 * here - 8, (.6, .62, .75, 1)), (2 * here - 2, (1.2, 1.2, 1.6, 1))])       # (012 hides the sword with him)
        life = 2 * (back - comes_) + 4
        light = Piece(shop.weapon(d.meshes[0], d.picture, 450, glass=True), t, life, p=[(0, way[-1])], r=[(0, turns[-1])], s=[(0, 1.03 * k)], c=[(0, (3, 3, 3, 2)), (life - 5, (2.6, 2.7, 3, 2)), (life, (.8, .9, 1.6, 0))])
        maker.bind(maker.effect('NCT_BANTER', [alone, light] +                                          # (one for all: a package holds 128)
                                [Piece(ghosts.mesh('banter', 2 * x), 2 * x, 2 * here + n - 2 * x, c=[(0, (1.7, 1.7, 1.7, 1.6)), (8, (1, 1, 1, 1.)), (2 * here + n - 2 * x, (.5, .7, 1.2, 0))]) for x in (here, here + 2)] +
                                move(star(L, k, AZURE, .5, n, 0) + sparkles(L, k, 26, 51, lambda: np.zeros(3), 1.1, 90, AZURE, 24), hips, 2 * here) +
                                move(sparkles(L, k, 40, 54, lambda: np.zeros(3), 1.1, 90, AZURE, 16) + shower(L, k, 9, 52, .8, 110), at(sword, goes), 2 * goes) +
                                move([Piece(L['glow'], 0, 20, s=[(0, .25 * k), (5, .6 * k), (20, .8 * k)], c=[(0, (.9, .95, 1., .9)), (20, (.4, .6, 1., 0))], face=1, near=.1)] + shower(L, k, 30, 53, 1.3, 178), way[-1], t)),
                   BANTER, 'trans_include', follow=False, root=True)
        turn = euler(flat)
        bind('appear_00_sword', BANTER, sword, delay=2 * back, turn=turn)
        comes('sword', 'appear_00_sword', BANTER, 2 * back, (0, 0, 0), turn, (1, 1, 1), ())          # (NT's sword leaves no copies here)
        maker.bind(made['sword', 'goes'], BANTER, sword, delay=2 * goes, turn=turn, follow=False)
        number = next(r['motion'] for r in rj('motion_map.json')['rows'] if r['script'] == 1100)
        t = rj(x := 'timelines/%03d.json' % number)
        t['ranged'] += [{'start': 0, 'end': 2 * here, 'op': '0x0340', 'args': [0, 2, 0]}, {'start': 2 * here, 'end': 2 * here + 12, 'op': '0x011B', 'args': [white]}]      # (gone, then crystal)
        wj(x, t)
    for i, where in his.get('dodges', {}).items():
        if where not in made:
            S.clips['dodge'] = S.ch.motions[i]
            made[where] = maker.effect(tag + 'TRACE_' + where.upper(), trace(L, k, ghosts.mesh('dodge', TRACES[1])))
        for tick in TRACES:
            maker.bind(made[where], names[i], 'trans_include', delay=tick, follow=False, root=True)
        unseen(t := rj(x := 'timelines/%03d.json' % i))
        wj(x, t)
    P = rj('projectiles.json')
    magi = cm.Magi.from_dict(P)
    shots, flying, heard = rj('../../nt_projectiles.json'), {}, rj('../../nt_contacts.json')
    silent = lambda: [fx.Piece(L['glow'], 0, 2, s=[(0, .01)], c=[(0, (1, 1, 1, 0))])]          # an effect that is only heard
    for name, (arms, *_) in FLIGHTS.items():                                     # the arms first, one number after the other: the runtime counts through them (roster.txt `arsenal=`), so the same projectile is another arm each time
        old = next((old for old in shots.values() if table.get(old, ('', ''))[1] == name), None)
        if isinstance(arms, tuple) and old is not None:
            for which in range(len(arms)):
                n = maker.effect(tag + '%s_%d' % (name.upper(), which), flight(shop, L, name, k, which), ends=2)
                maker.sound(n, heard['shots'].get(str(old), ()))
                flying[name, which] = maker.shot(n)
            bits = [flying[name, i] for i in range(len(arms))]
            if bits != list(range(bits[0], bits[0] + len(bits))):
                raise ValueError('the flying arms have the numbers %s: not one after the other' % bits)
            path = os.path.join(built, 'install', 'roster.txt')
            line = open(path).read().rstrip('\n').split(' arsenal=')[0]
            for which in range(len(arms)):                                      # the same arms as they stick in the foe and go: the next numbers
                if maker.shot(maker.effect('NCT_STUCK_%d' % which, stuck(shop, L, name, k, which), ends=2)) != bits[0] + len(bits) + which:
                    raise ValueError('the arms that stay in the foe do not have the numbers after the flying ones')
            open(path, 'w').write(line + ' arsenal=%d,%d,2\n' % (bits[0], len(bits)))
    lasts = {}                                                                  # a projectile lives as long as its effect: how long each has to be
    for new, old in shots.items():
        name = own_look(his, table.get(old, ('', '')))
        lasts[name] = max(lasts.get(name, 0), int(np.ceil(magi.param(magi.find(int(new)), 'lifetime')[1])))
    for new, old in sorted((int(a), b) for a, b in shots.items()):
        name = own_look(his, table.get(old, ('', '')))
        if name in FLIGHTS:
            arms = FLIGHTS[name][0]
            which = new % len(arms) if isinstance(arms, tuple) else 0
            if (name, which) not in flying:
                n = maker.effect(tag + '%s_%d' % (name.upper(), which), flight(shop, L, name, k, which), ends=2)
                maker.sound(n, heard['shots'].get(str(old), ()))
                flying[name, which] = maker.shot(n)
        elif name in his.get('flying', {}) or name in his.get('born', ()):
            drop = his.get('down', {}).get(old, 0)
            if (name, drop) not in flying:
                p = his['flying'][name](shop, L, k) if name in his['flying'] else look(name, LOOKS[name])
                p = lowered(p, drop * k) if drop else p
                end = max(q.start + q.life for q in p)
                n = lasting(maker, tag + name.upper() + '_LOW' * bool(drop), p + [replace(silent()[0], life=lasts[name] + 2)] * (end < lasts[name] + 2), ends=2 if end >= 600 else 0)
                maker.sound(n, heard['shots'].get(str(old), ()))
                flying[name, drop] = maker.shot(n)
        elif name in LOOKS:
            if (name, 0) not in flying:
                flying[name, 0] = maker.shot(effect(name))
        elif str(old) in heard['shots']:
            if (name, 0) not in flying:
                n = maker.effect(tag + 'HEARD', silent())
                maker.sound(n, heard['shots'][str(old)])
                flying[name, 0] = maker.shot(n)
        else:
            continue
        x = magi.find(new)
        x.effect = flying[name, which if name in FLIGHTS else his.get('down', {}).get(old, 0)]
        x.flags = x.flags & ~cm.FLAG['NO_VISUALS'] | cm.FLAG['NO_EFFECT2'] | cm.FLAG['FX_FOLLOW_DIR'] * (name not in his.get('still', ()) and name not in his.get('born', ()))
    for new, old in shots.items():                                              # a royal arm stays in the foe it dived at: its last blow, which is at the foe, looks like it too (and turns with it, `arsenal=`)
        x, arms = magi.find(int(new)), table.get(old, ('', ''))[1]
        if isinstance(FLIGHTS.get(arms, (0,))[0], tuple) and x.flags & cm.FLAG['DEATH_EMIT'] and x.link_emit != -1:
            last = magi.find(x.link_emit)
            last.effect, last.direction = x.effect + len(FLIGHTS[arms][0]), 1
            last.flags = last.flags & ~cm.FLAG['NO_VISUALS'] | cm.FLAG['NO_EFFECT2'] | cm.FLAG['FX_FOLLOW_DIR']
            magi.set_param(last, 'hit_time', 2)
            magi.set_param(last, 'lifetime', STUCK + GOES)
            magi.set_param(last, 'launch_pitch', STEEP)
            magi.set_param(last, 'launch_yaw', lo=-70., hi=70., step=0.)
    royal = {int(new) for new, old in shots.items() if isinstance(FLIGHTS.get(table.get(old, ('', ''))[1], (0,))[0], tuple)}
    if royal and (line := called({i: rj('timelines/%03d.json' % i) for i in (*motion_of.values(), *chase)}, magi, royal)):
        path = os.path.join(built, 'install', 'roster.txt')
        was = open(path).read().rstrip('\n').split(' armsup=')[0]
        open(path, 'w').write(was + ' ' + line + '\n')
    struck = {}                                                                 # what a hit of his looks and sounds like
    for number, x, sounds in heard['contacts']:
        if x not in struck and x:
            own_ = x[len('e_%s_' % f['nt']):]
            struck[x] = brave_hit(maker, nt, x[-1]) if x.startswith('e_cmn000_hit_brave_') else move_effects.hp_burst(maker, nt, 60) if x == 'e_cmn000_hit_hp' else look(own_, 'hit') if LOOKS.get(own_) == 'hit' else look(own_, his['struck'][own_]) if own_ in his.get('struck', {}) else silent()
            if x.startswith('e_%s_' % f['nt']) and own_ not in LOOKS and own_ not in his.get('struck', {}):
                plain.add(own_)
        if x:
            maker.contact(maker.effect(tag + 'CONTACT_%d' % number, struck[x]), number, sounds)
            struct.pack_into('<I', records[-1], 0x38, 1)                        # at the blow, whatever the record it was copied from is tied to
            records[-1][0x70:0x88] = bytes(0x18)
    loose = {n: maker.loose(effect(n)) for n in his.get('loose', ())}
    if 'ex' in his:
        maker.while_ex(lasting(maker, tag + 'EX', his['ex'](shop, L, k, **EX_LIGHT), ends=3))
        for form, ids in enumerate(EX_FEATHERS):
            for i, number in enumerate(ids):
                maker.loose(maker.effect('%sEXF%d%d' % (tag, form, i), ex_feathers(shop, L, k, form, 160 + 2 * form + i)), number)
    if 'aura' in his:
        for x in f['looks']:
            with open(os.path.join(built, 'install', 'obj', 'p_%s_%s.exex' % (code, x)), 'wb') as g:
                g.write(ex_aura(his['aura']))
    json.dump({**{n: made.get(n) for n in ('wind_weapon', 'dust_grass_m')}, **({'loose': loose} if loose else {})}, open(os.path.join(mod, 'nt_lights.json'), 'w'))      # (for burst.py: 012's name of a place stays with it)
    wj('projectiles.json', {'_info': P['_info'], **magi.to_dict()})
    maker.belong('p_%s_1p' % code)
    data = maker.to_bytes()
    open(section, 'wb').write(data)
    if not f.get('ring'):                                                       # (no burst follows that packs the moveset)
        from charmod_fep import package_id, rebase
        path = os.path.join(built, 'install', 'obj', 'p_%s.objx' % code)
        number, new = package_id(open(path, 'rb').read()), co.pack(mv)          # (the package's effects have a number of their own)
        open(path, 'wb').write(new if package_id(new) == number else rebase(new, number))
    if plain:
        print('WARNING: effects NT shows that are not here: %s' % ' '.join(sorted(plain)))
    print('light effects: %s; %d bands, %d kinds of flying ones, %d effects, %d KB' % (' '.join('%s*%d' % x for x in sorted(count.items())), len(bands), len(flying), maker.fep.n_effects, len(data) >> 10))


def weapon(name):
    return next(w for start, w in WEAPON if start in name)
