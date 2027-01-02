"""NT's effects in 012's moves, where both games have the same move. Only what is drawn: shapes.only_drawn holds, so moves, hits, times, sounds and the names, lengths and places
of the effects stay 012's. What shows how far a move reaches, or warns of it, is 012's own and stays (`stay`).
NT's meshes, pictures, colours and sizes; HOW IT MOVES is made by hand: NT's own program for that cannot be read.
The file is the one of shapes.py, <mod>/shapes/obj/p_<code>.objx, with its shapes in it too.

    python3 -m ntmod.move_effects NT_FOLDER DISC_FOLDER MOD_FOLDER CODE [..]"""
import os
import sys
from functools import partial

import numpy as np
from PIL import Image

from . import effect_maker, g1t, gepk, shapes, sparks
from .effect_maker import ADD, ALPHA, Piece

SIDE = 256                                                  # of a picture, at most
SOLID = 'solid'                                             # ALPHA with the picture's own colours (ALPHA: only how solid it is)


class Book:
    """what one of NT's effect packages draws, put into the effects of `m` (a Maker): each picture and each mesh once"""
    open = {}

    def __init__(self, m, nt, name):
        if name not in self.open:
            data = nt.read('effect/e_%s.gepk' % name)
            p = gepk.parts(data)
            self.open[name] = gepk.meshes(p[0]), p[1], dict(zip(gepk.names(data), p[2:]))
        self.m, (self.meshes, self.book, self.effects), self.made, self.name = m, self.open[name], {}, name

    def draws(self, name):
        return gepk.draws(self.effects['e_%s_%s' % (self.name, name)])

    def bent(self, n):
        """a picture that is not light but which way the air is bent: all of it near (.5, .5, 1)"""
        im = np.asarray(g1t.decode(self.book, n))[..., :3] / 255.
        return abs(np.median(im.reshape(-1, 3), 0) - (.5, .5, 1)).max() < .08

    def picture(self, n, blend=ADD, side=SIDE):
        if (n, blend) not in self.made:
            im = Image.fromarray(np.asarray(g1t.decode(self.book, n))).convert('RGBA')
            im = np.asarray(im.resize([min(x, side) for x in im.size], Image.LANCZOS)) / 255.
            rgb, a = im[..., :3], im[..., 3:]
            if blend == SOLID:
                im = np.dstack([rgb, a])
            elif blend == ADD:                              # how much light is in the colour
                im = np.dstack([rgb * a, np.ones(im.shape[:2])])
            else:                                           # how solid it is: how bright NT's picture is
                im = np.dstack([np.ones_like(rgb), (rgb.max(2) if rgb.max() > .1 else 1) * a[..., 0]])     # a black one: its alpha alone
            self.made[n, blend] = self.m.picture(im)
        return self.made[n, blend]

    def points(self, k):
        """-> its points (m for a mesh of 100 cm) and the triangles one sees"""
        q = self.meshes[k]
        T = q.triangles[(q.fields[gepk.COLOUR][:, 3][q.triangles] > 0).any(1)]
        return q.fields[gepk.POSITION][:, :3].astype(float), T

    def mesh(self, k, n, colour, size=1., blend=ADD, middle=(0, 0, 0), side=SIDE, axes=(0, 1, 2), facing=0., cell=None):
        """NT's mesh `k` with picture `n`: colour (r, g, b) 0..255 of NT's node, size in m (a number, or one an axis), `middle` (of the mesh) goes to 0, 0, 0; then `axes` of the
        mesh become x, y, z. facing: without the triangles that turn less than this much (0..1) of themselves to z: for a piece that looks at the camera, where they are but dotted lines.
        cell: (which, of how many) pictures side by side in NT's, of which NT shows one at a time"""
        key = k, n, tuple(colour), tuple(np.ravel(size)), blend, tuple(middle), axes, facing, cell
        if key not in self.made:
            P, T = self.points(k)
            if facing:
                x = (P * size)[:, axes][T]
                way = np.cross(x[:, 1] - x[:, 0], x[:, 2] - x[:, 0])
                T = T[abs(way[:, 2]) > facing * np.linalg.norm(way, axis=1)]
            q = self.meshes[k]
            c = q.fields[gepk.COLOUR] / 255. * [*(x / 255. for x in colour), 1.]
            uv = q.fields[gepk.UV].astype(float)[:, :2]
            if cell:
                uv = (uv + (cell[0], 0)) / (cell[1], 1)
            self.made[key] = self.m.mesh(((P - middle) * size)[:, axes], T, uv[T], np.clip(c[T], 0, 1), self.picture(n, blend, side), ALPHA if blend == SOLID else blend, pieces=1 + len(T) // 400)
        return self.made[key]


def ways(life, size, light, colour=(1, 1, 1)):
    """keys of a piece from two lists [(part of its life 0..1, value)]"""
    return dict(s=[(t * life, v) for t, v in size], c=[(t * life, (*colour, v)) for t, v in light])


def held(grow, fade, size=1., light=1.):
    """a piece of an effect that plays until it is stopped: it grows, stays, and goes out when stopped"""
    end = grow + 2
    return dict(life=end + fade, hold=(grow, end), s=[(0, size * .3), (grow * .6, size * 1.08), (grow, size), (end, size), (end + fade, size * 1.15)],
                c=[(0, (1, 1, 1, 0)), (grow * .6, (1, 1, 1, light)), (grow, (1, 1, 1, light)), (end, (1, 1, 1, light)), (end + fade, (1, 1, 1, 0))])


def taken(b, name, wide, scale=1., life=None, held=None, light=1., spin=0, skip=(), only=None, start=0, face=None, blend=None):
    """every piece of NT's effect `name` as NT has it: mesh, picture, colour, and size to one another; the widest is `wide` m, where 012 shows the effect at `scale`. NT's motion is not read, so: `held` (grow, fade) for what plays until it is stopped, or
    a burst of `life` ticks. Flat pieces look at the camera (`face` 0: none does) and turn, each second one the other way, `spin` degrees (held: a tick, burst: in all).
    skip, only: numbers of its pieces. Bent air and light that takes light away are left out, 012 cannot draw them"""
    draws = [d for i, d in enumerate(b.draws(name)) if i not in skip and (only is None or i in only) and d.blend < 3 and not b.bent(d.picture)]
    out, box = [], [np.ptp((lambda P, T: P[np.unique(T)])(*b.points(d.meshes[0])), axis=0) * d.size / 100 for d in draws]
    k = wide / scale / max(x.max() for x in box)
    for n, (d, x) in enumerate(zip(draws, box)):
        mesh, colour, flat = d.meshes[0], d.colour[2::-1], x[2] < .1 * x[:2].max()          # NT keeps blue, green, red
        kind = blend or (ADD if d.blend else ALPHA if max(colour) < 64 else SOLID)
        q = b.mesh(mesh, d.picture, colour, tuple(k * x / 100 for x in d.size), kind, side=128 if n > 7 else SIDE)
        turn, look = spin * (1 if n % 2 else -.7), int(flat if face is None else face)
        if held:
            way = globals()['held'](*held, light=light)
            out.append(Piece(q, start, face=look, r=[(0, (0, 0, 0)), (way['life'], (0, 0, turn * way['life']) if look else (0, turn * way['life'], 0))], **way))
        else:
            t = max(life - 3 * (n % 4), 8)
            out.append(Piece(q, start + n % 4, t, face=look, r=[(0, (0, 0, 0)), (t, (0, 0, turn) if look else (0, turn, 0))],
                             **ways(t, [(0, .15), (.25, .8), (1, 1.15)], [(0, 0), (.1, light * 1.2), (.45, light * .8), (1, 0)])))
    return out


def moved(name, *a, book=None, **more):
    """a row's drawing: all of it is taken() of one NT effect of the same fighter (or of `book`)"""
    return lambda m, nt, length: taken(Book(m, nt, book or m.code), name, *a, **more)


def both(*draw):
    """a row's drawing made of several"""
    return lambda *a: [piece for d in draw for piece in d(*a)]


def hp_burst(m, nt, length, scale=1., seed=1):
    """NT's burst of an HP hit (e_cmn000_hit_hp and hit_cut, which 26 of its fighters share): a blue ring that runs out, white flames and rays thrown out of the middle, dark
    smoke turning behind, and the line of the cut. NT bends the air too (pictures 292 and 335): 012 cannot. scale: what 012 shows the effect at, taken out"""
    b, rng, out, k = Book(m, nt, 'cmn000'), np.random.default_rng(seed), [], 1 / scale

    def add(mesh, start, life, size, light, **more):
        life = min(life, length - 1 - start)
        out.append(Piece(mesh, start, life, **ways(life, [(t, v * k) for t, v in size], light), **more))

    def around(n):
        """n turns (x, y) that point all ways, evenly"""
        i = np.arange(n) + .5
        y, a = 1 - 2 * i / n, np.pi * (1 + 5 ** .5) * i + rng.uniform(0, 6)
        return [(np.degrees(np.arcsin(v)), np.degrees(w) % 360, 0) for v, w in zip(y, a)]
    smoke = b.mesh(213, 219, (20, 10, 10), 2., ALPHA, side=128)
    add(smoke, 0, 34, [(0, .2), (.25, .9), (1, 1.25)], [(0, 0), (.12, .55), (.5, .35), (1, 0)], r=[(0, (0, 0, 0)), (34, (0, 0, 140))], face=1)
    ring = b.mesh(89, 216, (50, 100, 255), 5.)
    add(ring, 0, 22, [(0, .1), (.35, .7), (1, 1.05)], [(0, 1.6), (.4, 1.2), (1, 0)], face=1)
    add(ring, 4, 26, [(0, .1), (.35, .5), (1, .8)], [(0, 1.2), (.4, .8), (1, 0)], r=[(0, (0, 0, 90))], face=1)
    glow = m.card(b.picture(5), 1.6, 1.6)
    add(glow, 0, 14, [(0, .4), (.3, 1.25), (1, .7)], [(0, 1.5), (.35, 1.2), (1, 0)], face=1, near=.4)
    line = m.card(b.picture(4), 4., .5, colour=[(150 / 255, 200 / 255, 1, .55)] * 4)
    add(line, 0, 12, [(0, .5), (.3, 1.2), (1, 1.4)], [(0, 1.6), (.4, 1.3), (1, 0)], r=[(0, (0, 0, 35))], face=1, near=.5)
    flame, ray, wisp = b.mesh(40, 219, (255, 220, 200), 5., side=128), b.mesh(103, 203, (255, 200, 200), (4., 4., 3.), side=128), b.mesh(111, 124, (255, 255, 255), (2., 3., 1.))
    for turn in around(9):
        add(flame, rng.integers(0, 3), rng.integers(18, 28), [(0, .15), (.3, .6), (1, .85)], [(0, .7), (.3, .5), (1, 0)], r=[(0, turn)], run=(0, .02))
    for turn in around(8):
        add(ray, 0, rng.integers(12, 20), [(0, .2), (.35, .8), (1, 1.05)], [(0, .9), (.4, .6), (1, 0)], r=[(0, turn)])
    for turn in around(8):
        add(wisp, rng.integers(2, 6), rng.integers(26, 38), [(0, .3), (.3, 1.2), (1, 1.7)], [(0, 0), (.15, 1.1), (.5, .7), (1, 0)], r=[(0, turn)], run=(0, .012))
    return out


def shield_of_light(m, nt, length, scale=(.5, .5, .6)):
    """e_one100_solshield_00_nomal: a tall shield of golden light. It springs open, holds with a slow pulse, goes out"""
    b, out, scale = Book(m, nt, 'one100'), [], np.asarray(scale)
    P, _ = b.points(138)
    middle, last = (P.max(0) + P.min(0)) / 2, length - 1
    size = [(0, .25), (.05, 1.12), (.09, .97), (.12, 1.), (.47, 1.02), (.81, 1.), (.91, 1.04), (1, 1.15)]
    light = [(0, 0.), (.03, 1.6), (.08, 1.3), (.16, 1.), (.35, .85), (.54, 1.), (.7, .85), (.8, .4), (.91, 0.), (1, 0.)]       # 012 stops it at about .93
    for k, n, colour, strength, run in (
            (136, 10, (255, 128, 64), .10, 0),               # the glow behind
            (136, 5, (255, 235, 160), .10, 0),               # the bright middle
            (138, 0, (255, 190, 110), .035, 0),              # the body
            (138, 110, (255, 225, 150), .12, 3),             # a band of light over it
            (140, 56, (254, 157, 100), .20, 1),              # streaks along the rim
            (141, 74, (150, 135, 118), .42, 1),              # the glitter in it
            (139, 54, (128, 128, 64), .8, 1),
            (137, 5, (255, 160, 80), 1.3, 0),                # the edge, twice as NT has it
            (137, 5, (255, 200, 120), .9, 0)):
        mesh = b.mesh(k, n, colour, tuple(2. / scale), middle=tuple(middle))
        out.append(Piece(mesh, 0, last, **ways(last, size, [(t, v * strength) for t, v in light]), run=(0, -run / last) if run else None))
    spark, rng, t = m.card(b.picture(5), .22, .22, colour=[(1, .8, .35, 1)] * 4), np.random.default_rng(1), .64 * last     # it breaks up into golden sparks
    for x, y, z in rng.uniform((-.5, -.8, -.2), (.5, .8, .2), (30, 3)):
        a, life = np.array([x, y, z]) / scale, .27 * last
        out.append(Piece(spark, t, life, face=1, near=.2, p=[(0, tuple(a)), (life, tuple(a * 1.35 + [0, .5 / scale[1], .4 / scale[2]]))],
                         **ways(life, [(0, .4), (.3, 1.4), (1, .5)], [(0, 0), (.2, 1.8), (.7, 1.2), (1, 0)])))
    return out


def blade_beam(m, nt, length, k=.55):
    """e_sev100_hakougeki_bullet: a crescent of blue light that runs along the floor. NT's is 3.5 m high: `k` of it, near to 012's own"""
    b, out = Book(m, nt, 'sev100'), []
    for mesh, n, colour, size, blend, light, run in (
            (54, 6, (0, 3, 4), (7.5, 6, 5), ALPHA, .55, None),              # dark behind it: it shows on a bright floor
            (53, 49, (40, 190, 255), (7.5, 6, 5), ADD, 1.6, None),
            (53, 49, (130, 190, 255), (6, 6, 5), ADD, 1.6, None),
            (55, 87, (40, 190, 255), (6, 6.4, 6), ADD, 1.3, (.03, .02)),    # what streams off behind
            (55, 73, (40, 190, 255), (6, 6, 6), ADD, 1.3, (.05, 0)),
            (56, 166, (40, 190, 255), (6, 6.4, 6), ADD, .8, (.04, 0)),
            (57, 15, (40, 190, 255), (3.25, 7.5, 12.5), ADD, .4, None)):
        out.append(Piece(b.mesh(mesh, n, colour, tuple(k * x for x in size), blend), 0, run=run, **held(6, 10, light=light)))
    return out


def blade_beam_hit(m, nt, length, k=.8, seed=3):
    """e_sev100_hakougeki_hit: a column of blue light and flames thrown up round it"""
    b, rng, out = Book(m, nt, 'sev100'), np.random.default_rng(seed), []
    for n, colour, size, life, light in ((54, (0, 128, 255), (2, 2.5, 2), 26, 1.6), (69, (0, 128, 255), (3.5, 4, 3.5), 20, 1.4)):
        out.append(Piece(b.mesh(42, n, colour, tuple(k * x for x in size)), 0, life, **ways(life, [(0, .4), (.25, 1.), (1, 1.1)], [(0, light), (.4, light * .8), (1, 0)])))
    flame = b.mesh(47, 164, (64, 128, 160), (2.5 * k, 2.5 * k, 4 * k), side=128)
    for i in range(7):
        life = int(rng.integers(18, 28))
        out.append(Piece(flame, int(rng.integers(0, 3)), life, r=[(0, (-rng.uniform(15, 75), i * 360 / 7 + rng.uniform(-15, 15), 0))], run=(0, .02),
                         **ways(life, [(0, .15), (.3, .6), (1, .8)], [(0, .9), (.4, .7), (1, 0)])))
    return out


def cross_slash(m, nt, length, k=1 / .7):
    """e_sev100_crossslash_00_slash: the arc of a stroke, gold and fiery. NT's stand upright, 012 turns lying ones"""
    b, out = Book(m, nt, 'sev100'), []
    for mesh, n, colour, size, light, run in (
            (103, 142, (200, 130, 64), (6, 4.5, 4.5), .8, (.02, 0)),
            (102, 162, (200, 120, 64), (6, 4, 4), .9, None),
            (101, 150, (255, 150, 110), (10, 4, 4), .35, (.06, 0)),
            (100, 45, (255, 170, 110), (10, 4, 4), 1.3, None)):
        life = 18
        out.append(Piece(b.mesh(mesh, n, colour, tuple(k * x for x in size), axes=(1, 0, 2)), 0, life, r=[(0, (0, 50, 0)), (5, (0, 0, 0)), (life, (0, -12, 0))], run=run,
                         **ways(life, [(0, .8), (.3, 1.), (1, 1.2)], [(0, 0), (.12, light), (.45, light * .9), (1, 0)])))
    return out


def flare(m, nt, length, colour='blue', k=1 / 1.5):
    """e_two200_flareblue_01_bullet, flarered_01_bullet (NT's Blue Soul, Red Soul): a ball of fire in a bright rim. As large as 012's. The body is solid: light alone turns white on a
    pale floor, and the colour tells which of the two it is"""
    b, blue = Book(m, nt, 'two200'), colour == 'blue'
    out = [Piece(b.mesh(2, 9, c, w * k, ALPHA), 0, face=1, near=near, **held(4, 14, light=light)) for c, w, light, near in (
        ((10, 80, 235) if blue else (215, 20, 0), 3.3, 1., 0), ((70, 190, 255) if blue else (255, 90, 10), 2., .8, .1), ((225, 250, 255) if blue else (255, 215, 90), 1., .8, .2))]
    return out + taken(b, 'flare%s_01_bullet' % colour, 2.7, 1 / k, held=(4, 14), light=.45, only=(2, 5, 7, 8, 9), spin=4)


def flare_burst(m, nt, length, colour='blue', k=1 / 1.5):
    """e_two200_flareblue_02_exp, flarered_02_exp: the ball goes up in its own fire"""
    return taken(Book(m, nt, 'two200'), 'flare%s_02_exp' % colour, 9., 1 / k, life=min(44, length - 2), light=.8, spin=60, skip=(5,) if colour == 'blue' else ())


def trine_burst(m, nt, length, k=1 / 1.4):
    """e_six200_trine_02_exp: golden light, and triangles that fly apart"""
    b = Book(m, nt, 'six200')
    star = m.card(b.picture(7), 4.5 * k, 4.5 * k, colour=[(1, .72, .3, .55)] * 4)
    out = [Piece(star, t, 30, face=1, near=.3, r=[(0, (0, 0, 40 * t))], **ways(30, [(0, .2), (.2, 1.), (1, 1.3)], [(0, 1.4), (.4, 1.), (1, 0)])) for t in (0, 5)]
    out += taken(b, 'trine_01_sign', 7., 1 / k, life=50, light=.9, only=(0, 1, 6))
    shard = b.mesh(110, 54, (255, 200, 105), .9 * k)
    for i in range(10):
        a, up = np.radians(36 * i), .5 + i % 3
        out.append(Piece(shard, i % 3, 44, p=[(0, (0, 0, 0)), (12, (2.2 * k * np.cos(a), up * k, 2.2 * k * np.sin(a))), (44, (3.4 * k * np.cos(a), (up - .6) * k, 3.4 * k * np.sin(a)))],
                         r=[(0, (0, 36 * i, 0)), (44, (200, 36 * i + 260, 90))], **ways(44, [(0, .5), (.3, 1), (1, .6)], [(0, 1.2), (.6, .9), (1, 0)])))
    return out


def light_crest(m, nt, length, k=1.15 / 2.25):
    """e_two200_lightcrest_00_sign: rings of golden script and violet signs that turn against each other. As wide as 012's, which shows where the trap is"""
    b, out = Book(m, nt, 'two200'), []
    gold, violet = (254, 205, 120), (128, 90, 230)
    out.append(Piece(m.card(b.picture(5), 1.4, 1.4, colour=[(.35, .25, 1, .5)] * 4), 0, face=1, **held(16, 30, light=.45)))
    for mesh, n, colour, size, light, spin in (
            (33, 22, violet, 4.5, .9, 0), (29, 85, gold, 4.1, .8, 1.), (30, 22, gold, 3.9, .7, -1.), (31, 22, gold, 3.7, .7, 1.), (32, 22, violet, 3.7, .6, 1.),
            (27, 87, violet, 4.2, .5, -.6), (26, 87, violet, 3.3 * .6, .6, .8), (28, 87, violet, 2.8 * .6, .6, -1.2), (25, 22, gold, 1.5, .8, 0)):
        way = held(16, 30, light=light)
        out.append(Piece(b.mesh(mesh, n, colour, size * k), 2, r=[(0, (0, 0, 0)), (way['life'], (0, 0, spin * way['life']))], **way))
    return out


# 012's fighter -> [(his effect, what NT draws, the numbers of 012's pieces that stay)]
MOVES = {
    'one100': [('P0010_SHIELD_B', shield_of_light, (1, 2, *range(11, 20))),       # all but the white glow in the middle and 012's own small shield: the ring is the reach, the rays are the blow
               ('P0010_SHIELD_HIT', lambda m, nt, n: hp_burst(m, nt, n, 1.2), (6,))],      # 6: the blur of the picture
    'sev100': [('P0071_P_SEV100_HAKOU_BODY', blade_beam, (0,)),                  # 0: the sparks
               ('P0071_P_SEV100_HAKOU_HIT', blade_beam_hit, ()),
               ('P0071_P_SEV100_KYOUGIRI_KENATSU', cross_slash, ())],
    'nin200': [('P0092_P_NIN200_BIG_HOLLY_BALL', moved('holystar_00_bullet', 1.6, .5, held=(4, 14), light=.7, spin=5, skip=(8, 9, 10)), ()),
               ('P0092_P_NIN200_HOLLYSTAR_BOM', moved('holystar_02_exp', 9., .35, life=60, light=.5, spin=40), ())],
    'fiv200': [('P0052_GRAVIGA_BODY_FIV200', moved('blackhole_02_hole', 7., held=(10, 20), light=.9, spin=3, only=(2, 3, 5, 6, 8)), ())],
    'six200': [('P0062_ALTIMA_BODY_SIX200', moved('ultima_00_sing', 2., held=(4, 14), light=.7, spin=4), ()),
               ('P0062_ALTIMA_EXP_SIX200', moved('ultima_01_exp', 6., life=54, light=.7, spin=40), ()),
               ('P0062_TRYN_APP_SIX200', moved('trine_01_sign', 5., .6, life=100, light=.8, only=(0, 1, 3, 4, 6, 7)), ()),
               ('P0062_TRYN_BODY_SIX200', moved('trine_01_sign', 2., .5, held=(6, 16), light=.8, only=(0, 1, 4)), ()),
               ('P0062_TRYN_HIT_SIX200', trine_burst, ())],
    'eht200': [('P0082_LIGHT_AX_A', both(moved('ax_02_lv0', 3., held=(3, 8), light=.8, spin=14, only=(0, 1, 2)), moved('ax_00_weapon', 2.4, held=(3, 8), spin=20)), ()),
               ('P0082_LIGHT_ARROW_A', both(moved('arrow_03_lv0', 2.6, held=(3, 8), only=(0, 1), face=0), moved('arrow_00_weapon', 1.9, held=(3, 8), only=(0,))), ()),
               ('P0082_LIGHT_SPEAR_A', both(moved('javelin_02_lv0', 5., .8, held=(3, 8), light=.8, only=(0, 1, 2)), moved('javelin_00_weapon', 4.4, .8, held=(3, 8), only=(0,))), ()),
               ('P0082_LIGHT_SWORD_A', both(moved('blade_02_lv0', 3., held=(3, 8), light=.8, only=(0, 2, 3), face=0), moved('blade_00_weapon', 2.4, held=(3, 8), only=(0,))), ())],
    'sev200': [('P0072_P_SEV200_SHADOW_F_BALL', both(moved('shadowflare_02_aura', 2.6, held=(6, 14), light=.9, spin=4, only=(2, 4, 5)), moved('shadowflare_00_sign', 3.2, held=(6, 14), light=.5, spin=-3, only=(2,))), ()),
               ('P0072_P_SEV200_SHADOW_F_HIT', both(moved('shadowflare_01_exp', 7., life=50, light=.8, spin=50, only=(1, 0, 2)), moved('shadowflare_00_sign', 8., life=56, light=.8, spin=60, only=(2,))), ())],
    'two200': [('P0022_%sFLARE_%s' % (air, part), partial(draw, colour=colour), ()) for air, colour in (('', 'blue'), ('AIR_', 'red')) for part, draw in (  # 012's: on the ground blue,
        ('BODY', flare), ('EXP', flare_burst), ('BG_HIT', flare_burst))]                                                                                     # it follows; in the air red
              + [('P0022_%sFLARE_HIT' % air, lambda m, nt, n: hp_burst(m, nt, n, 1.5), (5, 6)) for air in ('', 'AIR_')]
              + [('P0022_GUN_TRAP_BODY', light_crest, ())],
}


def pack(data, code, nt):
    m = effect_maker.Maker(data)
    m.code = code
    for name, draw, stay in MOVES[code]:
        length, = [e.body.duration for e in m.fep.effects() if e.name == name + '_LEAF_0']
        m.effect(name + '_LEAF_0', draw(m, nt, length), instead=True, stay=stay)
    return m.to_bytes()


def write(nt, disc, code, folder):
    from dfx import objx
    raw = bytes(disc.read('obj/p_%s.objx' % code))
    rows = [r for r in shapes.ROWS if r.code == code]
    arc = objx.Arc.from_bytes(shapes.objx_with(raw, rows, nt, shapes.shared_pictures(bytes(disc.read(sparks.SHARED)))) if rows else raw)
    entry, = arc.find('effe')
    entry.data = pack(entry.data, code, nt)
    new = arc.to_bytes()
    shapes.only_drawn(raw, new)
    path = os.path.join(folder, 'shapes', 'obj', 'p_%s.objx' % code)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):                               # (sets of mods share files by hard links)
        os.remove(path)
    with open(path, 'wb') as f:
        f.write(new)
    return len(raw), len(new)


if __name__ == '__main__':
    import charmod
    from .archive import NTArchive
    for c in sys.argv[4:]:
        print('%s: %d bytes -> %d' % (c, *write(NTArchive(sys.argv[1]), charmod.Disc(sys.argv[2]), c, sys.argv[3])))
