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

    def sprites(self, name):
        return [s for s in gepk.sprites(self.effects['e_%s_%s' % (self.name, name)]) if s.blend < 3 and not self.bent(s.picture)]

    def card(self, s, wide, high, heat=None):
        """NT's sprite `s`, wide x high m -> (mesh, its cells for Piece.cells). A film: 16 of its pictures, 4 x 4 in one;
        `heat` (colours from dim to bright): solid, in these colours, for fire that must keep its colour over a pale floor"""
        colour, blend = [x / 255 for x in (*s.colour[2::-1], s.colour[3])], ADD if s.blend else ALPHA
        key = s.picture, s.cells, tuple(colour), wide, high, s.streak, heat
        if key not in self.made:
            film = len(s.cells) > 7
            if film and heat:
                colour, blend = [8 / 15] * 4, ALPHA                     # (the game draws twice as bright: this is the picture as it is)
            if film and (s.picture, 'film', heat) not in self.made:
                im = Image.fromarray(np.asarray(g1t.decode(self.book, s.picture))).convert('RGBA')
                sheet, x = np.zeros((256, 256, 4)), (np.arange(64) - 31.5) / 32
                soft = np.minimum.outer(*[np.clip((1 - abs(x)) * 5, 0, 1)] * 2)[..., None]        # NT's fire fills its picture: no straight edges, nor its neighbour's while the pictures change
                for i, k in enumerate(np.linspace(0, len(s.cells) - 1, 16).astype(int)):
                    (l, r), (t, b) = (sorted(s.cells[k][j::2]) for j in (0, 1))
                    q = im.crop([round(x) for x in (l * im.width, t * im.height, r * im.width, b * im.height)]).resize((64, 64), Image.LANCZOS)
                    sheet[i // 4 * 64:, i % 4 * 64:][:64, :64] = np.asarray(q) / 255. * soft
                if heat:
                    bright = sheet[..., :3].max(2) * sheet[..., 3]
                    sheet = np.dstack([hot(bright, heat), (bright * 1.15).clip(0, 1)])
                else:
                    sheet = np.dstack([sheet[..., :3] * sheet[..., 3:], np.ones((256, 256))])
                self.made[s.picture, 'film', heat] = self.m.picture(sheet)
            picture = self.made[s.picture, 'film', heat] if film else self.picture(s.picture, blend, 128)
            l, t, r, b = (.004, .004, .246, .246) if film else s.cells[0]
            if s.streak:                                    # two crossed cards from the middle out along z
                x, z = wide / 2, high
                P = [(-x, 0, z), (x, 0, z), (x, 0, .1 * z), (-x, 0, .1 * z), (0, -x, z), (0, x, z), (0, x, .1 * z), (0, -x, .1 * z)]
                T, uv = np.array([(0, 1, 2), (0, 2, 3), (4, 5, 6), (4, 6, 7)]), np.array([(l, t), (r, t), (r, b), (l, b)] * 2)
                mesh = self.m.mesh(P, T, uv[T], np.full((4, 3, 4), colour), picture, blend)
            else:
                mesh = self.m.card(picture, wide / 2, high / 2, uv=(l, t, r, b), colour=[colour] * 4, blend=blend)
            self.made[key] = mesh, [(i % 4 / 4, i // 4 / 4) for i in range(16)] if film else None
        return self.made[key]

    def points(self, k):
        """-> its points (m for a mesh of 100 cm) and the triangles one sees"""
        q = self.meshes[k]
        T = q.triangles[(q.fields[gepk.COLOUR][:, 3][q.triangles] > 0).any(1)]
        return q.fields[gepk.POSITION][:, :3].astype(float), T

    def mesh(self, k, n, colour, size=1., blend=ADD, middle=(0, 0, 0), side=SIDE, axes=(0, 1, 2)):
        """NT's mesh `k` with picture `n`: colour (r, g, b) 0..255 of NT's node, size in m (a number, or one an axis), `middle` (of the mesh) goes to 0, 0, 0; then `axes` of the
        mesh become x, y, z"""
        key = k, n, tuple(colour), tuple(np.ravel(size)), blend, tuple(middle), axes
        if key not in self.made:
            P, T = self.points(k)
            q = self.meshes[k]
            c = q.fields[gepk.COLOUR] / 255. * [*(x / 255. for x in colour), 1.]
            uv = q.fields[gepk.UV].astype(float)[:, :2]
            self.made[key] = self.m.mesh(((P - middle) * size)[:, axes], T, uv[T], np.clip(c[T], 0, 1), self.picture(n, blend, side), ALPHA if blend == SOLID else blend, pieces=1 + len(T) // 400)
        return self.made[key]


RED = (190, 35, 10), (235, 75, 25), (255, 130, 55), (255, 195, 110), (255, 246, 210)       # fire from dim to bright
BLUE = (55, 125, 195), (105, 180, 232), (155, 216, 250), (212, 242, 255), (255, 255, 255)


def hot(bright, heat):
    """how bright (0..1) -> its colour"""
    at = np.linspace(0, 1, len(heat))
    return np.dstack([np.interp(bright, at, [c[i] / 255 for c in heat]) for i in range(3)])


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


def turns(rng, n):
    """n turns (x, y) that point all ways, evenly, and where to"""
    i = np.arange(n) + .5
    y, a = 1 - 2 * i / n, np.pi * (1 + 5 ** .5) * i + rng.uniform(0, 6)
    return [(np.degrees(np.arcsin(v)), np.degrees(w) % 360, 0) for v, w in zip(y, a)], np.stack([np.sqrt(1 - y * y) * np.sin(a), -y, np.sqrt(1 - y * y) * np.cos(a)], 1)


def dust(b, name, metre=1., scale=1., life=None, loop=None, light=1., flames=6, sparks=12, streaks=8, reach=1.5, back=0., most=6., least=.1, glow=1., up=0., start=0, only=None, seed=1, near=.3, fire=.38, heat=None):
    """the sprites of NT's effect `name`: its flash or glow, flames, sparks and streaks, with NT's pictures, colours and sizes (`metre`: how large NT's metre is drawn; a flash `most` m at
    most, a spark `least` m at least). How many there are and how they fly is made by hand after films of NT: out from the middle to `reach` m, `up` m higher and `back` m behind; `light`
    of all, `glow` of the flash, `fire` of the flames (they lie over one another), `heat` as in Book.card. A burst of `life` ticks, or `loop` ticks again and again until it is stopped"""
    rng, out, end, more = np.random.default_rng(seed), [], loop or life, {}

    def fades(n, keys, light):
        return [(t * n, (1, 1, 1, v * light)) for t, v in keys] + ([(n + 12, (1, 1, 1, 0))] if loop else [])
    for i, s in enumerate(b.sprites(name)):
        if only is not None and i not in only or s.streak and s.size[0] > min(120, s.size[1]):      # (wide ones: shafts of light, a white cloud here)
            continue
        w, h = (x / 100 * metre for x in s.size)
        film, small = len(s.cells) > 7, max(s.size) <= 60
        if s.streak or film or small:
            n = streaks if s.streak else flames if film else sparks
            if small and not s.streak:
                w, h = (max(x, least) for x in (w, h))
            if s.streak:
                w, h = max(w, least), min(h, most)
            mesh, cells = b.card(s, w / scale, h / scale, heat if film else None)
            for turn, to in zip(*turns(rng, n)):
                a = int(rng.uniform(0, .3) * end)
                t = int((end - a) * rng.uniform(.75, 1)) if not loop else end - 14
                far = to * reach / scale * rng.uniform(.6, 1) * (.6 if film else 1)
                drop = np.array([0, up, -back]) / scale
                size = rng.uniform(.7, 1.2)
                if s.streak:
                    way = dict(r=[(0, turn)], s=[(0, .15 * size), (.35 * t, .8 * size), (t, 1.1 * size)], c=fades(t, [(0, 1.4), (.35, 1.), (1, 0)], light))
                else:
                    way = dict(p=[(0, tuple(far * .25)), (.3 * t, tuple(far * .7 + drop * .2)), (t, tuple(far + drop))], face=1,
                               s=[(0, .5 * size), (.3 * t, size), (t, (1.25 if film else .5) * size)],
                               r=[(0, (0, 0, rng.uniform(0, 360))), (t, (0, 0, rng.uniform(0, 360)))] if film else [(0, (0, 0, 0))],
                               c=fades(t, [(0, 0), (.12, 1.), (.6, .8), (1, 0)], light * (fire if film else 1)))
                if cells:
                    way['cells'] = [(k * t / 16, at) for k, at in enumerate(cells)]
                if loop:                                    # the game goes on from where a value is, not from its first key: unseen, all go back in the window's last ticks (in one tick: a game that stops or slows the effect just then throws them about)
                    way = {k: v if k == 'face' else v[:-1] + [(t, v[-1][1]), (t + 6, v[0][1])] if k in 'prs' and len(v) > 1 else v for k, v in way.items()}
                    more = dict(hold=(0, t + 6))
                out.append(Piece(mesh, start + (a if not loop else int(rng.integers(0, 12))), t + (12 if loop else 0), near=max(near, h) if film else near, **way, **more))
            continue
        k = min(1., most / max(w, h))
        close = max(near, h * k * .4)                       # the floor does not cut it
        mesh, _ = b.card(s, w * k / scale, h * k / scale)
        if loop:
            t = loop - 6
            way = dict(s=[(0, .9), (2, 1.), (t / 2, 1.1), (t, 1.)], c=[(0, (1, 1, 1, 0)), (2, (1, 1, 1, light * glow)), (t / 2, (1, 1, 1, light * glow * .8)), (t, (1, 1, 1, light * glow)), (t + 6, (1, 1, 1, 0))])
            out.append(Piece(mesh, start, t + 6, face=1, near=close, hold=(2, t), **way))
        else:
            t = max(int(life * .55) - 3 * (i % 3), 8)
            out.append(Piece(mesh, start, t, face=1, near=close, r=[(0, (0, 0, 0)), (t, (0, 0, 25 if i % 2 else -25))],
                             **ways(t, [(0, .25), (.2, 1.), (1, 1.15)], [(0, 1.3 * light * glow), (.3, light * glow), (1, 0)])))
    return out


def dusty(name, *a, book=None, **more):
    """a row's drawing: dust() of one NT effect"""
    return lambda m, nt, length: dust(Book(m, nt, book or m.code), name, *a, **more)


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


def ball(b, heat):
    """NT's Flare as one sees it in films of the game: a ball one can see through, dim, with a mist of NT's own (picture 59) that gets denser to the white middle, and a soft bright rim
    with a halo -> [(picture, how it is drawn, strength, degrees a tick, m nearer to the eye)]; the rim stands at RIM of the card"""
    key = 'ball', heat
    if key not in b.made:
        y, x = (np.mgrid[:256, :256] - 127.5) / 128
        r = np.hypot(x, y)
        q = np.minimum(r / RIM, 1)
        im = np.asarray(Image.fromarray(np.asarray(g1t.decode(b.book, 59))).convert('L').resize((256, 256), Image.BICUBIC)) / 255.
        mist = (im - im.min()) / np.ptp(im)
        soft = np.asarray(Image.fromarray((mist * 255).astype('u1')).resize((24, 24), Image.BOX).resize((256, 256), Image.BICUBIC)) / 255.
        soft = ((soft - soft.min()) / np.ptp(soft) + np.rot90(mist)) / 2
        dim, off = ((30, 92, 150), .5) if heat == BLUE else ((214, 52, 16), .62), r - RIM - .05 * (soft - .5)          # (the rim is not quite round)
        rim = np.exp(-(off / np.where(off > 0, .045, .03)) ** 2) * (.35 + .75 * soft)
        inside = np.clip((RIM + .01 - r) * 40, 0, 1)
        body = np.dstack([np.broadcast_to(np.array(dim[0]) / 255, (*r.shape, 3)), inside * dim[1] * (.7 + .3 * q ** 3)])
        cloud = (mist * .9 + soft * .45 + .8 * (1 - q) - .5).clip(0, 1) * inside
        halo = np.exp(-abs(off) / np.where(off > 0, .085, .11)) * (.1 + .7 * soft + .6 * mist) * np.clip((1 - r) * 8, 0, 1)
        ring = (.7 * rim + .75 * halo).clip(0, 1)
        core = 1.3 * np.exp(-(q / .28) ** 2) + (.3 + .7 * mist) * np.exp(-(q / .55) ** 2) * inside
        light = np.ones_like(r)
        b.made[key] = [(b.m.picture(im), how, strength, spin, near) for im, how, strength, spin, near in (
            (body, ALPHA, 1., 0, 0), (np.dstack([hot(.3 + .6 * cloud, heat), cloud * .9]), ALPHA, .9, 1.2, .05), (np.dstack([hot(.42 + .38 * rim.clip(0, 1), heat), ring]), ALPHA, 1., -.8, .1),
            (np.dstack([hot(.3 * light, heat) * halo[..., None], light]), ADD, .9, .5, .12), (np.dstack([hot(1 - .3 * (q / .45).clip(0, 1) ** 2, heat), core.clip(0, 1)]), ALPHA, 1., 0, .8))]
    return b.made[key]


RIM = .72


def ball_pieces(b, heat, wide, way, grown=1.):
    """the ball, its rim `wide` m from the middle; `way`: strength -> how a piece of it lives, `grown` to so many times its size"""
    out = []
    for picture, blend, light, spin, near in ball(b, heat):
        w = way(light)
        out.append(Piece(b.m.card(picture, wide / RIM, wide / RIM, blend=blend), 0, face=1, near=near + .7 * wide * grown, r=[(0, (0, 0, 0)), (w['life'], (0, 0, spin * w['life']))], **w))      # (nearer: the floor does not cut it)
    return out


def flare(m, nt, length, colour='blue', k=1 / 1.5):
    """e_two200_flareblue_01_bullet, flarered_01_bullet (NT's Blue Soul, Red Soul): the ball, NT's flames that well up in its middle, and those it sheds on its way. As large as 012's"""
    b, heat, name = Book(m, nt, 'two200'), BLUE if colour == 'blue' else RED, 'flare%s_01_bullet' % colour
    films = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) > 7]
    *out, middle = ball_pieces(b, heat, 1.35 * k, lambda light: held(4, 14, light=light))
    middle.near = 2.2                                       # before the flames
    out += dust(b, name, .62, 1 / k, loop=32, flames=3, reach=.35, only=films, heat=heat, fire=.75, seed=2, near=.3)
    out += dust(b, name, .75, 1 / k, loop=28, flames=7, reach=1.15, only=films, heat=heat, fire=.6, seed=5, near=.2)     # they lick over the rim
    return out + [middle] + dust(b, name, .5, 1 / k, loop=30, flames=4, sparks=9, reach=2., back=1.6, glow=.12, heat=heat, fire=.6)


def flare_hand(m, nt, length, colour='blue'):
    """the small flame in the hand before the throw"""
    return dust(Book(m, nt, 'two200'), 'flare%s_00_shoot' % colour, .28, life=length - 1, flames=5, sparks=8, reach=.35, most=1., up=.15, glow=.6, heat=BLUE if colour == 'blue' else RED, fire=.9)


def flash(b, wide, heat, life, start=0, scale=1.):
    """white light in the middle, rays round it in the fire's colour"""
    c = [x / 255 for x in heat[2]]
    out = []
    y, x = (np.mgrid[:256, :256] - 127.5) / 128
    for n in (13, 9):                                       # NT's pictures end in a dim square, seen as a disc with steps on a dark stage: fade them out
        if ('flash', n) not in b.made:
            im = np.asarray(Image.fromarray(np.asarray(g1t.decode(b.book, n))).convert('RGBA').resize((256, 256), Image.LANCZOS)) / 255.
            rgb = (im[..., :3] * im[..., 3:] - .06).clip(0, 1) / .94 * np.clip(1.6 * (1 - np.hypot(x, y)), 0, 1)[..., None]
            b.made['flash', n] = b.m.picture(np.dstack([rgb, np.ones_like(x)]))
    for n, w, tint, turn in ((13, 1., (*c, 1), 20), (13, .7, (*heat[3], 255), -30), (9, .32, (255, 255, 255, 255), 0)):
        tint = tint if max(tint) <= 1 else [x / 255 for x in tint]
        size = w * wide / 2 / scale
        out.append(Piece(b.m.card(b.made['flash', n], size, size, colour=[tuple(.6 * x for x in tint)] * 4), start, life, face=1, near=.3 * wide, r=[(0, (0, 0, 0)), (life, (0, 0, turn))],
                         **ways(life, [(0, .3), (.25, 1.), (1, .8)], [(0, 1.), (.35, .8), (1, 0)])))
    return out


def flare_shot(m, nt, length, colour='blue'):
    """the flash as it leaves the hand, and flames that stay behind"""
    b, heat = Book(m, nt, 'two200'), BLUE if colour == 'blue' else RED
    return flash(b, 3.8, heat, 14, scale=4.) + dust(b, 'flare%s_00_shoot' % colour, .55, 4., life=length - 6, flames=5, sparks=10, reach=1.5, only=range(1, 20), heat=heat, fire=.75)


def flare_burst(m, nt, length, colour='blue', k=1 / 1.5):
    """e_two200_flareblue_02_exp, flarered_02_exp: a white flash with rays, the ball swells and breaks up into its own fire. The red one is the larger"""
    b, blue = Book(m, nt, 'two200'), colour == 'blue'
    heat, name, wide = BLUE if blue else RED, 'flare%s_02_exp' % colour, 1. if blue else 1.35
    t = 26
    out = flash(b, 9. * wide, heat, 18, scale=1 / k) + ball_pieces(b, heat, 1.35 * k, lambda light: dict(
        life=t, **ways(t, [(0, 1.), (.4, 1.5 * wide), (1, 1.8 * wide)], [(0, light), (.4, light), (1, 0)])), 1.8 * wide)
    films = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) > 7]
    rest = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) < 8 and max(s.size) <= 200]
    out += dust(b, name, .8 * wide, 1 / k, start=6, life=length - 14, flames=11, reach=4.6 * wide, up=.9, only=films, heat=heat, fire=.8)
    return out + dust(b, name, 1., 1 / k, start=3, life=length - 10, sparks=22, reach=4.4 * wide, up=.7, least=.22, only=rest)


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
    'one100': [('P0010_SHIELD_A', dusty('shieldlight_00', .7, life=60, sparks=14, reach=1.6, up=.8, most=3., glow=.5), (0, 1, 2)),
               ('P0010_SHIELD_B', both(shield_of_light, dusty('solshield_00_nomal', .6, .5, life=116, sparks=12, reach=1.6, up=.4, most=2., glow=.3)), (1, 2, *range(11, 20))),       # all but the white glow in the middle and 012's own small shield: the ring is the reach, the rays are the blow
               ('P0010_SHIELD_HIT', lambda m, nt, n: hp_burst(m, nt, n, 1.2), (6,))],      # 6: the blur of the picture
    'sev100': [('P0071_P_SEV100_HAKOU_BODY', blade_beam, (0,)),                  # 0: the sparks
               ('P0071_P_SEV100_HAKOU_HIT', blade_beam_hit, ()),
               ('P0071_P_SEV100_KYOUGIRI_KENATSU', cross_slash, ())],
    'nin200': [('P0092_P_NIN200_HOLLYSTAR_CHAGE', dusty('holystar_03_charge', 1., .2, loop=40, sparks=20, reach=1.2), ()),
               ('P0092_P_NIN200_BIG_HOLLY_BALL_SHOOT', dusty('holystar_04_flash', .5, .3, life=40, sparks=14, reach=2., most=5.), ()),
               ('P0092_P_NIN200_BIG_HOLLY_BALL', both(moved('holystar_00_bullet', 1.6, .5, held=(4, 14), light=.7, spin=5, skip=(8, 9, 10)),
                                                      dusty('holystar_00_bullet', .6, .5, loop=30, light=.6, sparks=6, reach=1.2, back=1.8, glow=.5, most=3.)), ()),
               ('P0092_P_NIN200_HOLLYSTAR_BOM', both(moved('holystar_02_exp', 9., .35, life=60, light=.5, spin=40),
                                                     dusty('holystar_02_exp', 1., .35, life=70, sparks=14, streaks=8, reach=4.5, most=9., glow=.7)), ())],
    'six200': [('P0062_ALTIMA_BODY_SIX200', both(moved('ultima_00_sing', 2., held=(4, 14), light=.7, spin=4),
                                                 dusty('ultima_00_sing', .5, loop=36, light=.7, sparks=8, streaks=5, reach=1.8, most=3., glow=.5, only=(1, 2, 4, 5, 6, 7, 8, 9))), ()),
               ('P0062_ALTIMA_EXP_SIX200', both(moved('ultima_01_exp', 6., life=54, light=.7, spin=40),
                                                dusty('ultima_01_exp', 1.4, life=60, light=.6, flames=6, fire=.25, sparks=8, reach=4.5, most=7., glow=.35)), ()),
               ('P0062_TRYN_EISYO_SIX200', dusty('trine_00_shoot', .4, .4, life=60, sparks=5, streaks=6, reach=1.4, most=3., glow=.6), ()),
               ('P0062_TRYN_APP_SIX200', both(moved('trine_01_sign', 5., .6, life=100, light=.8, only=(0, 1, 3, 4, 6, 7)),
                                              dusty('trine_01_sign', .4, .6, life=90, light=.6, sparks=14, streaks=3, reach=2.5, most=3., glow=.5)), ()),
               ('P0062_TRYN_BODY_SIX200', both(moved('trine_01_sign', 2., .5, held=(6, 16), light=.8, only=(0, 1, 4)),
                                               dusty('trine_00_shoot', .3, .5, loop=36, light=.5, sparks=3, streaks=3, reach=1.2, back=1., most=2., glow=.5)), ()),
               ('P0062_TRYN_HIT_SIX200', both(trine_burst, dusty('trine_02_exp', 1., 1.4, life=70, streaks=5, reach=4., most=8., glow=.5),
                                              dusty('trine_00_shoot', 1., 1.4, life=70, sparks=4, reach=4.5, only=(5, 6, 7, 8, 9, 10))), ()),
               ('P0062_TRYN_HIT_MAP_SIX200', dusty('trine_02_exp', .7, 1.4, life=46, streaks=4, reach=3., most=5., glow=.5), ())],
    'eht200': [('P0082_LIGHT_AX_A', both(moved('ax_02_lv0', 3., held=(3, 8), light=.8, spin=14, only=(0, 1, 2)), moved('ax_00_weapon', 2.4, held=(3, 8), spin=20),
                                         dusty('ax_04_lv2', 1., loop=36, light=.8, flames=4, sparks=10, reach=1.6)), ()),
               ('P0082_P_EHT200_AX_SHOOT', dusty('ax_01_shoot', .6, .55, life=36, sparks=14, reach=2.2, most=4.), ()),
               ('P0082_P_EHT200_AX_HIT', dusty('ax_07_exp_lv2', .6, .6, life=50, flames=5, sparks=10, streaks=8, reach=3., most=5., glow=.7), ()),
               ('P0082_P_EHT200_AX_WOLL', dusty('ax_05_exp_lv0', .5, .5, life=28, sparks=8, streaks=6, reach=2.5, most=4., glow=.7), ()),
               ('P0082_LIGHT_ARROW_A', both(moved('arrow_03_lv0', 2.6, held=(3, 8), only=(0, 1), face=0), moved('arrow_00_weapon', 1.9, held=(3, 8), only=(0,)),
                                            dusty('arrow_05_lv2', .7, loop=30, light=.8, flames=3, sparks=8, reach=.6, back=1.8)), ()),
               ('P0082_P_EHT200_ARROW_APPER', dusty('arrow_02_shoot', .5, .45, life=36, reach=1.5, most=4., glow=.8), ()),
               ('P0082_P_EHT200_ARROW_APPER_POINT', dusty('arrow_01_sign_lv2', .4, .5, life=110, flames=5, sparks=10, streaks=6, reach=1.4, most=3., glow=.4), ()),
               ('P0082_P_EHT200_ARROW_WALL', dusty('arrow_06_exp', .5, .8, life=44, flames=4, sparks=8, streaks=6, reach=1.8, most=4., glow=.7), ()),
               ('P0082_LIGHT_SPEAR_A', both(moved('javelin_02_lv0', 5., .8, held=(3, 8), light=.8, only=(0, 1, 2)), moved('javelin_00_weapon', 4.4, .8, held=(3, 8), only=(0,)),
                                            dusty('javelin_04_lv2', 1., .8, loop=36, light=.8, flames=4, sparks=8, reach=.9, back=2.2)), ()),
               ('P0082_P_EHT200_SPEAR_SHOOT', dusty('javelin_01_shoot', .7, life=44, sparks=12, reach=2.2, most=2.6, glow=.15), ()),
               ('P0082_P_EHT200_SPEAR_HIT', both(dusty('javelin_05_flash', .6, .5, life=40, most=6., glow=.8), dusty('spear_02_lv2', .8, .5, life=54, flames=5, sparks=12, streaks=8, reach=2.8, only=(3, 4, 6, 7))), ()),
               ('P0082_LIGHT_SWORD_A', both(moved('blade_02_lv0', 3., held=(3, 8), light=.8, only=(0, 2, 3), face=0), moved('blade_00_weapon', 2.4, held=(3, 8), only=(0,)),
                                            dusty('blade_04_lv2', .8, loop=30, light=.8, flames=4, sparks=10, reach=.7, back=1.6)), ()),
               ('P0082_P_EHT200_SWORD_APPER', dusty('blade_01_shoot', .8, .3, life=40, sparks=12, reach=1.5, most=2.5, glow=.6), ()),
               ('P0082_P_EHT200_SWORD_HANDGLOW', dusty('sword_02_sign_lv2', .4, .3, life=120, flames=5, sparks=10, reach=.7, glow=.6), ()),
               ('P0082_P_EHT200_SWORD_WOLL', dusty('sword_02_sign_lv2', .6, .8, life=44, flames=4, sparks=12, reach=2., most=3.), ())],
    'sev200': [('P0072_P_SEV200_SHADOW_F_CHARA', dusty('shadowflare_00_sign', .5, .95, life=56, light=.5, glow=.35, sparks=8, streaks=5, reach=1.6, up=1., most=3., only=(1, 2, 3, 4, 5, 6, 7)), ()),
               ('P0072_P_SEV200_SHADOW_F_BALL', both(moved('shadowflare_02_aura', 2.6, held=(6, 14), light=.9, spin=4, only=(2, 4, 5)),
                                                     moved('shadowflare_00_sign', 3.2, held=(6, 14), light=.5, spin=-3, only=(2,)),
                                                     dusty('shadowflare_02_aura', .7, loop=40, light=.8, sparks=10, reach=1.5, up=.6, glow=.15)), ()),
               ('P0072_P_SEV200_SHADOW_F_HIT', both(moved('shadowflare_01_exp', 7., life=50, light=.8, spin=50, only=(1, 0, 2)), moved('shadowflare_00_sign', 8., life=56, light=.8, spin=60, only=(2,)),
                                                    dusty('shadowflare_01_exp', 1.6, life=56, sparks=14, streaks=6, reach=4., most=6., glow=.25)), ())],
    'two200': [('P0022_%sFLARE_%s' % (air, part), partial(draw, colour=colour), ()) for air, colour in (('', 'blue'), ('AIR_', 'red')) for part, draw in (  # 012's: on the ground blue,
        ('EISYO', flare_hand), ('SHOT', flare_shot), ('BODY', flare), ('EXP', flare_burst), ('BG_HIT', flare_burst))]                                                                                     # it follows; in the air red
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
