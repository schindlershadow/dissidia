"""NT's effects in 012's moves, where both games have the same move. Only what is drawn: shapes.only_drawn holds, so moves, hits, times, sounds and the names, lengths and places
of the effects stay 012's. What shows how far a move reaches, or warns of it, is 012's own and stays (`stay`).
NT's meshes, pictures, colours and sizes; HOW IT MOVES is made by hand: NT's own program for that cannot be read.
The file is the one of shapes.py, <mod>/shapes/obj/p_<code>.objx, with its shapes in it too.

    python3 -m ntmod.move_effects NT_FOLDER DISC_FOLDER MOD_FOLDER CODE [..]"""
import os
import sys
from dataclasses import replace
from functools import partial

import numpy as np
from PIL import Image

from . import effect_maker, g1t, gepk, shapes, sparks
from .effect_maker import ADD, ALPHA, Piece

SIDE = 256                                                  # of a picture, at most
SOLID = 'solid'                                             # ALPHA with the picture's own colours (ALPHA: only how solid it is)


# where a film's 16 pictures lie in their 4 x 4 (right, down). Not in rows: three equal steps are a scroll to the frames between two ticks (ip_uv_jumps, psp_ge_draw.cpp), which then show
# half of one picture and half of the next, cut off straight
FILM = [(i % 2 if i < 8 else 3 - i % 2, i // 2 % 4) for i in range(16)]


class Book:
    """what one of NT's effect packages draws, put into the effects of `m` (a Maker): each picture and each mesh once"""
    open = {}

    def __init__(self, m, nt, name):
        if name not in self.open:
            data = nt.read('effect/e_%s.gepk' % name)
            p = gepk.parts(data)
            self.open[name] = gepk.meshes(p[0]), p[1], dict(zip(gepk.names(data), p[2:]))
        self.m, self.nt, (self.meshes, self.book, self.effects), self.made, self.name = m, nt, self.open[name], {}, name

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
                    sheet[FILM[i][1] * 64:, FILM[i][0] * 64:][:64, :64] = np.asarray(q) / 255. * soft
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
            self.made[key] = mesh, [(x / 4, y / 4) for x, y in FILM] if film else None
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
CRIMSON = (150, 10, 12), (220, 28, 26), (248, 84, 66), (255, 175, 155), (255, 245, 235)
CYAN = (20, 110, 170), (45, 165, 215), (110, 210, 240), (190, 240, 252), (255, 255, 255)
DEEP = (20, 50, 190), (45, 95, 240), (100, 155, 255), (185, 215, 255), (255, 255, 255)
VIOLET = (70, 20, 150), (120, 50, 215), (170, 105, 250), (215, 180, 255), (255, 250, 255)
PINK = (120, 30, 140), (185, 70, 200), (225, 125, 240), (245, 195, 255), (255, 250, 255)
GOLD = (190, 110, 15), (235, 160, 40), (255, 205, 90), (255, 235, 165), (255, 252, 235)
ORANGE = (180, 70, 20), (230, 120, 50), (255, 175, 100), (255, 220, 170), (255, 250, 240)
GREY = (30, 20, 50), (90, 75, 130), (165, 150, 215), (220, 212, 250), (255, 255, 255)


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


def shield_of_light(m, nt, length, scale=(.5, .5, .6), blow=50, reach=3.3, up=14):
    """e_one100_solshield_00_nomal: a tall solid shield, white and gold, springs open under a golden star. At the blow (012's: tick 52) light bursts out of it and shoots forward as a long
    shield (NT: three in a fan), `up` degrees up, as far as 012's own blast went (`reach` m). It stands, then only its outline is left, in golden sparks that drift off"""
    b, scale, rng, k = Book(m, nt, 'one100'), np.asarray(scale), np.random.default_rng(1), .5
    P, _ = b.points(138)
    middle, star, glow = (P.max(0) + P.min(0)) / 2, lives(26, size=(.4, 1., .8)), lives(34, size=(.5, 1., 1.1))
    out = [one(b, 'needles', 2.6, GOLD[2], star, 1., k, near=.5), one(b, 'flare', 2.8, GOLD[2], star, 1., k, near=.5), one(b, 'haze', 1.3, GOLD[2], star, .9, k, near=.4),
           shield_solid(m, nt, P, (P - middle) * (2. / scale), 0, blow + 4, [(0, .25), (.1, 1.08), (.17, 1.), (1, 1.)], [(0, 0), (.08, .85), (.86, .85), (1, 0)], 0),
           one(b, 'haze', 2.4, GOLD[1], glow, .7, k, start=blow, near=.6), one(b, 'haze', 1.2, GOLD[3], glow, 1., k, start=blow, near=.7), one(b, 'needles', 3., GOLD[2], glow, .8, k, start=blow, near=.6)]
    ahead, right, hand = np.array([0, np.sin(np.radians(up)), np.cos(np.radians(up))]), np.array([1., 0, 0]), np.array([0, -.1, -.5])
    flat = ((middle[0], P[:, 1].max(), 0) - P) * (1, 1, -1) / np.ptp(P[:, 1])                           # its wide end at the hand, its point ahead, 1 long
    Q = (np.outer(flat[:, 1] * ((reach - hand[2]) / ahead[2] - .25) + .25, ahead) + np.outer(flat[:, 0] * 2.7, right) + np.outer(flat[:, 2], np.cross(ahead, right)) + hand) / scale
    out.append(shield_solid(m, nt, P, Q, blow + 3, 36, [(0, .12), (.18, 1.), (1, 1.)], [(0, 0), (.1, .5), (.22, .94), (.6, .94), (1, 0)], 1))
    streak = m.card(mask(b, 'flare'), 1., .5, blend=ALPHA, flat=True)
    for i in range(12):                                                                                  # the light it comes out of
        side, t, far = right * rng.uniform(-.8, .8), int(rng.integers(10, 18)), rng.uniform(.6, 1.) * reach
        out.append(Piece(streak, blow + int(rng.integers(0, 7)), t, near=.2, p=[(0, tuple((hand + side * .3 + ahead * .4) / k)), (t, tuple((hand + side + ahead * far) / k))], r=[(0, (0, 90, 0))],
                         s=[(0, (.3, 1, .3)), (.4 * t, (1.5, 1, .5)), (t, (.8, 1, .2))], c=[(0, (1, .82, .45, 0)), (.2 * t, (1, .82, .45, 1)), (t, (1, .7, .3, 0))]))
    spark, last = m.card(b.picture(5), .13, .13, colour=[(1, .8, .35, 1)] * 4), int(.93 * length)          # 012 stops it at about .93
    rim = Q[(n := outline(P[:, :2])) + n[:1]]
    along = np.r_[0, np.cumsum(np.linalg.norm(np.diff(rim * scale, axis=0), axis=1))]
    for far in np.linspace(0, along[-1], 64, endpoint=False):
        x, t = np.array([np.interp(far, along, rim[:, a]) for a in range(3)]), blow + 18 + int(rng.integers(0, 12))
        life = int((last - t) * rng.uniform(.75, 1))
        out.append(Piece(spark, t, life, face=1, near=.2, p=[(0, tuple(x)), (.4 * life, tuple(x * 1.02)), (life, tuple(x * 1.05 + (rng.uniform(-.1, .1, 3) + (0, .3, 0)) / scale))],
                         **ways(life, [(0, .5), (.25, rng.uniform(.8, 1.8)), (1, .5)], [(0, 0), (.15, 1.6), (.6, 1.2), (1, 0)])))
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


def ball_pieces(b, heat, wide, way, grown=1., close=.7):
    """the ball, its rim `wide` m from the middle; `way`: strength -> how a piece of it lives, `grown` to so many times its size"""
    out = []
    for picture, blend, light, spin, near in ball(b, heat):
        w = way(light)
        out.append(Piece(b.m.card(picture, wide / RIM, wide / RIM, blend=blend), 0, face=1, near=near + close * wide * grown, r=[(0, (0, 0, 0)), (w['life'], (0, 0, spin * w['life']))], **w))      # (nearer: the floor does not cut it)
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


def flare_burst(m, nt, length, colour='blue', k=1 / 1.5, close=.7):
    """e_two200_flareblue_02_exp, flarered_02_exp: a white flash with rays, the ball swells and breaks up into its own fire. The red one is the larger. close: how much nearer to the camera, for what hides it, than it is; more for a larger one, or the floor cuts it"""
    b, blue = Book(m, nt, 'two200'), colour == 'blue'
    heat, name, wide = BLUE if blue else RED, 'flare%s_02_exp' % colour, 1. if blue else 1.35
    t = 26
    out = flash(b, 9. * wide, heat, 18, scale=1 / k) + ball_pieces(b, heat, 1.35 * k, lambda light: dict(
        life=t, **ways(t, [(0, 1.), (.4, 1.5 * wide), (1, 1.8 * wide)], [(0, light), (.4, light), (1, 0)])), 1.8 * wide, close)
    films = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) > 7]
    rest = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) < 8 and max(s.size) <= 200]
    out += dust(b, name, .8 * wide, 1 / k, start=6, life=length - 14, flames=11, reach=4.6 * wide, up=.9, only=films, heat=heat, fire=.8, near=.3 + 5.3 * (close - .7))
    return out + dust(b, name, 1., 1 / k, start=3, life=length - 10, sparks=22, reach=4.4 * wide, up=.7, least=.22, only=rest)


def lives(life=None, hold=None, size=(.4, 1., 1.1), light=((0, 0), (.1, 1.), (.55, .9), (1, 0))):
    """-> strength -> how a piece lives: until it is stopped (`hold`: ticks to grow, to fade), or `life` ticks"""
    if hold:
        return lambda v: held(*hold, light=v)
    return lambda v: dict(life=life, **ways(life, list(zip((0, .25, 1), size)), [(t, v * x) for t, x in light]))


def mask(b, kind):
    """a white picture, solid where the thing is (its colour is the card's), from NT's mist: orb (a ball one can see through, its rim at RIM), ring, puff (a ball of smoke), haze,
    rays (broad ones), needles (thin ones), core (solid, with a soft edge), glass (a dark ball, light only at its rim), flare (a streak)"""
    if ('mask', kind) not in b.made:
        y, x = (np.mgrid[:256, :256] - 127.5) / 128
        r, a = np.hypot(x, y), np.arctan2(y, x)
        im = np.asarray(Image.fromarray(np.asarray(g1t.decode(Book(b.m, b.nt, 'two200').book, 59))).convert('L').resize((256, 256), Image.BICUBIC)) / 255.
        mist = (im - im.min()) / np.ptp(im)
        soft = np.asarray(Image.fromarray((mist * 255).astype('u1')).resize((24, 24), Image.BOX).resize((256, 256), Image.BICUBIC)) / 255.
        soft, q, end = (soft - soft.min()) / np.ptp(soft), r / RIM, np.clip((1 - r) * 6, 0, 1)
        if kind in ('orb', 'ring'):
            rim = np.exp(-((r - RIM) / (.022 if kind == 'orb' else .012)) ** 2) * (.6 + .4 * soft) + .35 * np.exp(-abs(r - RIM) / .07) * end
            v = rim if kind == 'ring' else rim + (r < RIM) * (.16 + .34 * q ** 4 + .12 * mist)
        elif kind == 'puff':
            v = np.clip((.66 + .22 * (soft - .5) + .1 * (mist - .5) - r) * 2.2, 0, 1) * (.7 + .3 * mist)
        elif kind == 'core':
            v = 1 / (1 + np.exp((r - .55 - .06 * (soft - .5)) / .075))
        elif kind == 'glass':
            v = (r < RIM) * (.5 + .3 * q ** 3 + .35 * (mist - .5)) + .3 * np.exp(-abs(r - RIM) / .02) * (r >= RIM)
        elif kind == 'flare':
            v = np.exp(-(y / .035) ** 2) * (1 - x ** 2) ** 1.5 + .35 * np.exp(-(y / .12) ** 2) * (1 - x ** 2) ** 3
        elif kind == 'haze':
            v = np.exp(-(r / .45) ** 2) * (.65 + .35 * mist)
        else:
            rng, broad, v = np.random.default_rng(4), kind == 'rays', np.zeros_like(r)
            for k in range(30 if broad else 34):
                to, wide, far = rng.uniform(-np.pi, np.pi), rng.uniform(.025, .07) if broad else rng.uniform(.012, .03), rng.uniform(.6, 1)
                off = np.abs((a - to + np.pi) % (2 * np.pi) - np.pi)
                v += np.exp(-(off / wide) ** 2) * np.clip(1 - r / far, 0, 1) ** 1.5 * rng.uniform(.8, 1.5)
        b.made['mask', kind] = b.m.picture(np.dstack([np.ones((256, 256, 3)), (v * end).clip(0, 1)]), mask=True)
    return b.made['mask', kind]


def one(b, kind, wide, colour, way, light=1., scale=1., start=0, spin=0, at=(0, 0, 0), near=None):
    """a mask() that looks at the camera, solid in `colour`, `wide` m from its middle to its rim or end; `spin` degrees a tick"""
    key, half, w = ('one', kind, wide / scale, colour), wide / scale / (RIM if kind in ('orb', 'ring', 'glass') else 1), way(light)
    if key not in b.made:
        b.made[key] = b.m.card(mask(b, kind), half, half, blend=ALPHA, more=1 + sum(k[0] == 'one' for k in b.made))                  # (dust's cards have none more)
    w['c'] = [(t, (*(x / 255 for x in colour), v[3])) for t, v in w['c']]                               # (in the piece: a corner's colour has 16 steps, too few for a dark one)
    return Piece(b.made[key], start, face=1, near=min(1.2 * wide, 3.5) if near is None else near, p=[(0, tuple(x / scale for x in at))], r=[(0, (0, 0, 0)), (w['life'], (0, 0, spin * w['life']))], **w)


def swarm(b, kind, n, size, colours, reach, life=None, hold=None, light=1., scale=1., start=0, up=0., least=.2, seed=1, near=.4, late=4):
    """n of them, about `size` m, in `colours`: thrown out to `reach` m and `up` m higher, or (hold) standing round the middle"""
    rng, out = np.random.default_rng(seed), []
    for i, to in enumerate(turns(rng, n)[1]):
        far = to * reach * rng.uniform(.55, 1)
        w = lives(life and int(life * rng.uniform(.7, 1)), hold, size=(.35, 1., .8))(light * rng.uniform(.8, 1))
        x = one(b, kind, round(size * rng.uniform(.6, 1.3), 1) or .1, colours[i % len(colours)], lambda v: w, scale=scale, start=start + (0 if hold else int(rng.integers(0, late + 1))), spin=rng.uniform(-2, 2), near=near)
        if hold:
            x.p = [(0, tuple(far / scale))]
        else:
            t = w['life']
            x.p = [(0, tuple(far * least / scale)), (.3 * t, tuple((far * .75 + (0, up * .2, 0)) / scale)), (t, tuple((far + (0, up, 0)) / scale))]
        out.append(x)
    return out


def shine(b, wide, heat, way, light=1., scale=1., start=0, spin=0):
    """a star of light: white in the middle, its colour round it, solid enough to keep that over a pale floor. For what must not turn: its haze, then the light"""
    return [one(b, 'haze', wide, heat[1], way, .8 * light, scale, start, spin), one(b, 'haze', wide * .6, heat[2], way, .9 * light, scale, start, -spin),
            one(b, 'haze', wide * .33, heat[4], way, light, scale, start, near=wide)]


def seraphic(m, nt, length, part, k):
    """Kuja's star: a small, very bright orb in a blue haze; then a white dome, long thin blue rays out of it, a ring that runs out, a violet-blue rest. k: what 012 shows it at"""
    b = Book(m, nt, 'nin200')
    if part == 'charge':
        return shine(b, .75, DEEP, lives(hold=(8, 14)), scale=k, spin=1) + dust(b, 'holystar_03_charge', .7, k, loop=40, light=.6, sparks=12, reach=1., only=small(b, 'holystar_03_charge'))
    if part == 'shoot':
        return shine(b, 1.5, DEEP, lives(26), scale=k) + [one(b, 'needles', 2.6, DEEP[2], lives(22), scale=k)] + dust(b, 'holystar_04_flash', .5, k, life=40, sparks=14, reach=2., only=small(b, 'holystar_04_flash'))
    if part == 'ball':
        return (shine(b, 1.5, DEEP, lives(hold=(4, 14)), scale=k, spin=2) + [one(b, 'needles', 1.7, DEEP[3], lives(hold=(4, 14)), .8, k, spin=3)]
                + dust(b, 'holystar_00_bullet', .6, k, loop=30, light=.7, sparks=8, reach=1.2, back=1.8, only=small(b, 'holystar_00_bullet')))
    dome, late = lives(44, size=(.35, 1., 1.12)), lives(40, size=(.5, 1., 1.5))
    return ([one(b, 'haze', 5.5, DEEP[1], lives(56), .75, k), one(b, 'needles', 7.5, DEEP[2], lives(46, size=(.3, 1., 1.2)), 1., k), one(b, 'rays', 6., DEEP[3], lives(40, size=(.3, 1., 1.25)), .8, k),
             one(b, 'orb', 2.6, DEEP[3], dome, 1., k), one(b, 'haze', 3.4, DEEP[4], lives(38), 1., k)]
            + [one(b, 'ring', 2.4, DEEP[3], late, 1., k, start=30), one(b, 'haze', 2., VIOLET[1], lives(38), .8, k, start=32), one(b, 'haze', 1., DEEP[3], lives(36), .9, k, start=32)]
            + dust(b, 'holystar_02_exp', 1., k, life=70, sparks=22, reach=5., least=.14, only=small(b, 'holystar_02_exp')))


def small(b, name):
    """the numbers of NT's sparks in its effect `name`"""
    return [i for i, s in enumerate(b.sprites(name)) if max(s.size) <= 60 and not s.streak]


def ultima(m, nt, length, part):
    """Kefka's: a blue and white star with a violet glow; then a large solid core, white and blue, a thin ring close round it, out of violet smoke with small rings and balls of light"""
    b, smoke = Book(m, nt, 'six200'), ((76, 26, 160), (116, 48, 214), (150, 84, 240))
    if part == 'body':
        w = lives(hold=(4, 14))
        return ([one(b, 'haze', 1.5, VIOLET[1], w, .85, spin=2), one(b, 'needles', 1.3, DEEP[2], w, 1., spin=3), one(b, 'haze', .7, DEEP[2], w, 1., near=1.1), one(b, 'core', .42, DEEP[4], w, 1., near=1.2)]
                + dust(b, 'ultima_00_sing', .5, loop=36, light=.6, sparks=8, reach=1.6, only=small(b, 'ultima_00_sing')))
    stays = ((0, 0), (.08, 1.), (.62, 1.), (1, 0))
    core, soft = lives(44, size=(.35, 1., .8), light=stays), lives(50, size=(.35, 1., 1.05), light=stays)
    return ([one(b, 'haze', 4., VIOLET[1], lives(60), .75)] + swarm(b, 'puff', 14, 1.1, smoke, 2.5, life=58, up=.6, light=.8, seed=3)
            + swarm(b, 'haze', 7, .8, (VIOLET[2], VIOLET[3]), 2.6, life=56, up=.8, light=.9, seed=5) + swarm(b, 'ring', 9, .22, (VIOLET[3], VIOLET[2]), 3., life=58, up=1., seed=6)
            + [one(b, 'needles', 4., DEEP[2], lives(22, size=(.3, 1., 1.2)), 1.), one(b, 'haze', 3.2, DEEP[2], soft, .9, start=4, near=3.4), one(b, 'haze', 2.6, DEEP[3], soft, 1., start=4, near=3.5),
               one(b, 'haze', 2.2, DEEP[4], core, 1., start=5, near=3.6), one(b, 'ring', 1.7, (125, 105, 240), lives(46, size=(.3, .95, 1.15)), 1., start=6, near=3.8)]
            + swarm(b, 'puff', 8, .85, (DEEP[4], DEEP[3]), 1.3, life=42, light=.9, start=4, up=.3, least=.4, seed=8, near=3.4, late=6)
            + dust(b, 'ultima_01_exp', .5, life=60, light=.8, sparks=12, reach=4., least=.14, only=small(b, 'ultima_01_exp')))


def trine_cast(m, nt, length, k=.4):
    """rings of orange light with rays run out of him, and a red glow stays"""
    b = Book(m, nt, 'six200')
    return (shine(b, 1.6, ORANGE, lives(30), scale=k) + [one(b, 'rays', 3., ORANGE[2], lives(30, size=(.3, 1., 1.2)), .75, k)]
            + [one(b, 'ring', 2.2 - .3 * i, ORANGE[3 - i % 2], lives(30, size=(.25, .9, 1.15)), .9, k, start=2 * i) for i in range(4)]
            + [one(b, 'haze', 1.7, (225, 60, 60), lives(66), .6, k, start=10)] + dust(b, 'trine_00_shoot', .4, k, life=60, sparks=14, reach=1.6, only=small(b, 'trine_00_shoot')))


def on_floor(b, wide, heat, way, light, scale, down):
    """yellow light lying `down` m under the middle"""
    mesh = b.m.card(mask(b, 'haze'), wide / scale, wide / scale, colour=[(*(8 / 15 * x / 255 for x in heat[1]), 8 / 15)] * 4, blend=ALPHA, flat=True)
    return Piece(mesh, 0, p=[(0, (0, -down / scale, 0))], near=.3, **way(light))


def trine_burst(m, nt, length, k=1.4, wide=1.):
    """a flash of gold and white, a thin gold ring, light on the floor, and triangles that fly apart"""
    b, rng = Book(m, nt, 'six200'), np.random.default_rng(2)
    t = min(length - 6, 60)
    out = [on_floor(b, 3. * wide, GOLD, lives(t), .8, k, .9), one(b, 'rays', 4.2 * wide, GOLD[2], lives(28, size=(.3, 1., 1.2)), .85, k)] + shine(b, 3.4 * wide, GOLD, lives(34), scale=k)
    out += [one(b, 'ring', 3.3 * wide, GOLD[2], lives(32, size=(.2, .9, 1.2)), 1., k, start=2)]
    shard, line = b.mesh(110, 54, (255, 200, 105), .7 / k), b.mesh(110, 54, (255, 235, 190), .45 / k)
    for i, to in enumerate(turns(rng, 16)[1]):
        a, life = to * (3.4, 2., 3.4) * wide * rng.uniform(.6, 1) / k, int(rng.uniform(.75, 1) * t)
        out.append(Piece(shard if i % 2 else line, i % 4, life, p=[(0, (0, 0, 0)), (.25 * life, tuple(a * .8 + (0, .5 / k, 0))), (life, tuple(a - (0, .7 / k, 0)))],
                         r=[(0, tuple(rng.uniform(0, 360, 3))), (life, tuple(rng.uniform(0, 720, 3)))], **ways(life, [(0, .5), (.3, 1), (1, .7)], [(0, 1.), (.7, .8), (1, 0)])))
    return out + dust(b, 'trine_02_exp', 1., k, life=t, sparks=18, reach=3.6 * wide, up=.4, least=.12, only=small(b, 'trine_02_exp'))


def trine_sign(m, nt, length, k=.6):
    """a triangle of golden wire over a yellow light on the floor"""
    b, w = Book(m, nt, 'six200'), lives(100, size=(.5, 1., 1.05))
    return ([on_floor(b, 2., GOLD, w, .8, k, .8), one(b, 'haze', 1.2, GOLD[1], w, .45, k)] + taken(b, 'trine_01_sign', 3.2, k, life=100, light=.4, only=(0, 1, 6))
            + dust(b, 'trine_01_sign', .4, k, life=90, light=.8, sparks=14, reach=1.6, up=.8, only=small(b, 'trine_01_sign')))


def orb_cast(m, nt, length, heat, wide, k, name, star=.7, life=None, body=1., far=1.35):
    """how NT's Ultimecia calls each weapon: a large ball one can see through, a star of light in it"""
    b, life = Book(m, nt, 'eht200'), life or length - 8
    plain = lives(life, size=(.3, 1., 1.06), light=((0, 0), (.08, 1.), (.75, .9), (1, 0)))
    return ([one(b, 'orb', wide, heat[1], plain, body, k), one(b, 'needles', wide * far, heat[2], lives(min(life, 34)), .8, k, spin=1)] + shine(b, wide * star, heat, plain, .9, k, spin=.5)
            + dust(b, name, .5, k, life=min(life, 60), sparks=12, reach=wide * 1.3, only=small(b, name)))


def orb_burst(m, nt, length, heat, wide, k, name, rays='needles', ring=1.):
    """and how each one bursts: a white star in its colour, rays, a ring, sparks"""
    b, t = Book(m, nt, 'eht200'), length - 8
    return ([one(b, rays, wide * 1.4, heat[2], lives(int(t * .7), size=(.3, 1., 1.2)), 1., k)] + shine(b, wide, heat, lives(int(t * .7)), scale=k) + [one(b, 'haze', wide * .55, heat[4], lives(int(t * .5)), 1., k, near=2.)]
            + [one(b, 'ring', wide * ring, heat[2], lives(int(t * .8), size=(.2, .9, 1.25)), .9, k)][:bool(ring)] + dust(b, name, .8, k, life=t, sparks=16, reach=wide * 1.5, least=.1, only=small(b, name)))


def orb_flight(m, nt, length, heat, wide, k, back=.5):
    """the coloured light round a weapon that flies"""
    b, w = Book(m, nt, 'eht200'), lives(hold=(3, 8))
    return [one(b, 'haze', wide, heat[1], w, .6, k, at=(0, 0, -back), near=0), one(b, 'haze', wide * .5, heat[2], w, .7, k, at=(0, 0, -back / 2), near=0)]


def blade_cast(m, nt, length, k=.3, wide=.72):
    """the ball at Ultimecia's hand that the blades come out of: dark glass with a red rim, smoke that turns in it, a small red star. At its own depth (near=0): she stands before it"""
    b, w = Book(m, nt, 'eht200'), lives(84, size=(.3, 1., 1.04), light=((0, 0), (.08, 1.), (.75, .9), (1, 0)))
    return [one(b, 'glass', wide, (58, 20, 26), w, .75, k, near=0), one(b, 'puff', wide * .62, (34, 8, 14), w, .55, k, spin=3, at=(0, .06, 0), near=0), one(b, 'puff', wide * .4, (120, 14, 18), w, .6, k, spin=-4, at=(-.1, 0, 0), near=.02),
            one(b, 'ring', wide, (226, 62, 48), w, .85, k, near=.02), one(b, 'haze', wide * .75, CRIMSON[1], w, .7, k, near=.04), one(b, 'flare', wide * .95, CRIMSON[2], w, .9, k, near=.06),
            one(b, 'haze', wide * .26, CRIMSON[4], w, 1., k, near=.08)]


def blade_shoot(m, nt, length, k=.3):
    """a short red flash as each blade leaves"""
    b, w = Book(m, nt, 'eht200'), lives(14)
    return [one(b, 'haze', .5, CRIMSON[1], w, .7, k, near=.05), one(b, 'needles', .6, CRIMSON[2], w, .8, k, near=.05), one(b, 'haze', .2, CRIMSON[4], w, 1., k, near=.1)]


def shadow_flare(m, nt, length, part, k=.95):
    """Sephiroth's: a violet aura; dark smoky balls with a small white light in them; a white and violet core with broad pale rays out of black and violet smoke, and what is left of it"""
    b, smoke = Book(m, nt, 'sev200'), ((22, 18, 30), (46, 39, 62), (72, 62, 100))
    if part == 'aura':
        return ([one(b, 'haze', 1.7, VIOLET[1], lives(54), .55, k)] + swarm(b, 'puff', 5, .6, (VIOLET[0], VIOLET[1]), 1., life=50, up=1., light=.45, scale=k, seed=4)
                + dust(b, 'shadowflare_00_sign', .5, k, life=56, light=.7, sparks=8, streaks=5, reach=1.6, up=1., most=3., only=[i for i, s in enumerate(b.sprites('shadowflare_00_sign')) if s.streak or max(s.size) <= 60]))
    if part == 'ball':
        w = lives(hold=(6, 14))
        return ([one(b, 'haze', 1.7, GREY[1], w, .7, spin=2), one(b, 'puff', 1.25, smoke[1], w, .95, spin=1.5), one(b, 'puff', 1., smoke[0], w, .9, spin=-2, near=1.)]
                + swarm(b, 'puff', 6, .45, smoke, 1.15, hold=(6, 14), light=.8, seed=2, near=1.) + [one(b, 'haze', .65, GREY[2], w, .8, near=1.3), one(b, 'haze', .3, GREY[4], w, 1., near=1.5)])
    core = lives(40, size=(.5, 1., .9))
    return ([one(b, 'haze', 4., smoke[0], lives(54), .8, at=(0, .7, 0))] + swarm(b, 'puff', 16, 1.7, smoke[:2] + ((44, 24, 86),), 3., life=54, light=.8, up=.8, seed=3)
            + [one(b, 'ring', 3.2, smoke[0], lives(50, size=(.4, 1., 1.05), light=((0, 0), (.4, .2), (.6, .8), (1, 0))), .8, start=4), one(b, 'rays', 5.6, GREY[3], lives(44, size=(.4, 1., 1.15)), 1., start=5, spin=.3, at=(0, .4, 0)),
               one(b, 'needles', 5., GREY[4], lives(38, size=(.5, 1., 1.1)), 1., start=5, spin=-.3, near=3.6), one(b, 'haze', 3., GREY[2], core, .7, start=5, near=3.6), one(b, 'haze', 2.2, GREY[4], core, 1., start=5, near=3.8),
               one(b, 'haze', 1.2, GREY[4], core, 1., start=5, near=4.)] + swarm(b, 'puff', 12, .3, smoke[:1], 4., life=54, seed=7, least=.5))


def shield_solid(m, nt, P, at, start, life, size, light, more):
    """NT's shield (points P) as one sees it in the game: solid, white with a touch of gold, a brighter band across it; its points go to `at`. Only its outline and middle are taken: whole
    meshes in strips of one size tear for a tick (Maker.card, `more`)"""
    y, x = np.mgrid[:128, :128] / 127
    band = np.exp(-((x + y * .6 - .8) / .13) ** 2) * .5 + np.exp(-((x + y * .6 - 1.15) / .06) ** 2) * .4
    side = np.abs(x - .5) * 2
    rgb = np.stack([np.full_like(x, .98), .94 + .06 * band - .03 * side, .87 + .13 * band - .09 * side], -1).clip(0, 1)
    uv = np.stack([(P[:, 0] - P[:, 0].min()) / np.ptp(P[:, 0]), (P[:, 1].max() - P[:, 1]) / np.ptp(P[:, 1])], 1)
    rim = np.r_[outline(P[:, :2]), np.abs(uv - .5).sum(1).argmin()]
    n = len(rim) - 1
    T = np.array([(n, k, (k + 1) % n) for k in range(n)] + [(0, 0, 0)] * more)
    mesh = m.mesh(np.asarray(at)[rim], T, uv[rim][T], np.full((len(T), 3, 4), 8 / 15), m.picture(np.dstack([rgb, np.ones_like(x)])), ALPHA)
    return Piece(mesh, start, life, **ways(life, size, light))


def outline(q):
    """the numbers of the points (n, 2) a string round all of them would touch, in order"""
    def side(order):
        out = []
        for k in order:
            while len(out) > 1 and np.linalg.det([q[out[-1]] - q[out[-2]], q[k] - q[out[-2]]]) <= 1e-9:
                out.pop()
            out.append(int(k))
        return out[:-1]
    order = np.lexsort((q[:, 1], q[:, 0]))
    return side(order) + side(order[::-1])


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
def cross(b, wide, colour, way, light=1., scale=1., start=0, near=1.2):
    """a star of two thin streaks of light, one across and one upright"""
    flat, up = one(b, 'flare', wide, colour, way, light, scale, start, near=near), one(b, 'flare', wide * .8, colour, way, light, scale, start, near=near + .05)
    up.r = [(0, (0, 0, 90))]
    return [flat, up]


def graviga(m, nt, length, part, k):
    """Terra's: a black ball with a violet rim and a white light in it, black spikes turning round it; she stands in magenta light. As large as 012's"""
    b, dark = Book(m, nt, 'cmn000'), (16, 7, 26)
    if part == 'cast':
        out = shine(b, 1.1, PINK, lives(40), .8, k) + [one(b, 'ring', 1.3 - .3 * i, PINK[2 + i], lives(44, size=(.3, 1., 1.15)), .9, k, start=4 * i) for i in range(2)]
        return out + [one(b, 'haze', 1.2, PINK[1], lives(length - 40), .5, k, start=20)] + dust(b, 'magic_graviga_a_00_shoot', .4, k, life=70, sparks=12, reach=1.5, up=.5, only=small(b, 'magic_graviga_a_00_shoot'))
    if part == 'hand':
        return shine(b, .3, PINK, lives(hold=(3, 6)), scale=k, spin=2)
    if part == 'ball':
        w = lives(hold=(60 if length > 100 else 4, 16))
        return [one(b, 'rays', 2.5, dark, w, .9, k, spin=.6), one(b, 'haze', 2.1, VIOLET[0], w, .7, k), one(b, 'core', 2.3, dark, w, 1., k, near=2.), one(b, 'puff', 1.5, VIOLET[0], w, .6, k, spin=-1, near=2.05),
                one(b, 'haze', 1.1, VIOLET[1], w, .9, k, spin=1.5, near=2.1), one(b, 'needles', 1.2, VIOLET[3], w, .8, k, spin=-1, near=2.15), one(b, 'haze', .45, VIOLET[4], w, 1., k, near=2.2),
                one(b, 'ring', 1.42, VIOLET[2], w, 1., k, near=2.25), one(b, 'ring', 1.36, VIOLET[4], w, .8, k, near=2.3)]
    wide = 1. if part == 'burst' else .7
    return ([one(b, 'haze', 2.8 * wide, VIOLET[1], lives(length - 4), .8, k), one(b, 'rays', 3.6 * wide, dark, lives(length - 8, size=(.3, 1., 1.15)), .9, k)] + shine(b, 1.9 * wide, VIOLET, lives(length - 14), scale=k)
            + [one(b, 'needles', 3. * wide, VIOLET[3], lives(length - 14, size=(.3, 1., 1.2)), 1., k, near=2.4), one(b, 'ring', 2.4 * wide, VIOLET[2], lives(length - 10, size=(.2, .9, 1.2)), 1., k, start=2)]
            + dust(b, 'magic_graviga_a_02_hit', .8, k, life=length - 6, sparks=16, reach=3. * wide, least=.1, only=small(b, 'magic_graviga_a_02_hit')))


PEARL = (110, 120, 165), (165, 175, 220), (205, 212, 245), (235, 239, 255), (255, 255, 255)


def holy(m, nt, length, part, k=1.):
    """Terra's: a pearl of white light with a thin rim, called with a star of two streaks and a pink ring round her; it breaks up in white needles and sparks"""
    b = Book(m, nt, 'cmn000')
    if part == 'cast':
        return ([one(b, 'haze', 1.2, PINK[2], lives(50), .55, k), one(b, 'ring', 1.15, PINK[3], lives(50, size=(.4, 1., 1.1)), .9, k)] + cross(b, 1.9, PEARL[3], lives(34), 1., k)
                + dust(b, 'magic_holy_a_00_shoot', .4, k, life=50, sparks=14, reach=1.5, only=small(b, 'magic_holy_a_00_shoot')))
    if part == 'shot':
        t = min(length - 4, 34)
        return shine(b, .8, PEARL, lives(t), scale=k) + cross(b, 2., PEARL[3], lives(t), 1., k) + [one(b, 'ring', 1., PEARL[2], lives(t, size=(.3, 1., 1.25)), 1., k)]
    if part == 'ball':
        w = lives(hold=(3, 8))
        return ([one(b, 'haze', .55 - .1 * i, PEARL[1], w, .6 - .12 * i, k, at=(0, 0, -.35 * (i + 1))) for i in range(4)] + [one(b, 'haze', .8, PEARL[1], w, .7, k), one(b, 'needles', .75, PEARL[2], w, .8, k, spin=3), one(b, 'orb', .38, PEARL[3], w, 1., k), one(b, 'haze', .5, PEARL[4], w, 1., k, near=.6)]
                + swarm(b, 'haze', 7, .1, PEARL[3:], .55, hold=(3, 8), scale=k))
    t = length - 6
    return ([one(b, 'haze', 2.4, PEARL[1], lives(t), .7, k), one(b, 'rays', 2.2, PEARL[2], lives(int(t * .8), size=(.3, 1., 1.15)), .8, k), one(b, 'needles', 3., PEARL[3], lives(int(t * .8), size=(.3, 1., 1.2)), 1., k, near=2.8),
             one(b, 'haze', 1.7, PEARL[4], lives(int(t * .8)), 1., k), one(b, 'needles', 2.2, PEARL[4], lives(int(t * .9), size=(.4, 1., 1.1)), 1., k, near=3.), one(b, 'ring', 1.5, PEARL[3], lives(int(t * .8), size=(.2, .9, 1.25)), .9, k)]
            + dust(b, 'magic_holy_a_02_hit', .8, k, life=t, sparks=20, reach=2.6, least=.1, only=small(b, 'magic_holy_a_02_hit')))


def meltdown_cast(m, nt, length, k=.5):
    """Terra gathers fire: a red glow with flames that well up"""
    b, w = Book(m, nt, 'two200'), lives(hold=(10, 14))
    films = [i for i, s in enumerate(b.sprites('flarered_00_shoot')) if len(s.cells) > 7]
    return ([one(b, 'haze', 1.3, RED[0], w, .7, k), one(b, 'haze', .8, RED[2], w, .7, k, spin=1), one(b, 'needles', 1.2, RED[3], w, .7, k, spin=1.5)]
            + dust(b, 'flarered_00_shoot', .5, k, loop=36, flames=6, reach=.7, up=.6, only=films, heat=RED, fire=.8) + dust(b, 'flarered_00_shoot', .5, k, loop=40, sparks=10, reach=1.4, up=.8, only=small(b, 'flarered_00_shoot')))


def lying(b, pictures, colour, way, light=1., scale=1., spin=0):
    """NT's drawn circles flat on the floor, each solid in `colour`; pictures: (number, m from its middle to its edge, (x, z) m)"""
    out = []
    for i, (n, wide, (x, z)) in enumerate(pictures):
        w = way(light)
        w['c'] = [(t, (*(c / 255 for c in colour), v[3])) for t, v in w['c']]
        out.append(Piece(b.m.card(b.picture(n, ALPHA, 256), wide / scale, wide / scale, blend=ALPHA, flat=True, more=80 + i), 0, near=.3, p=[(0, (x / scale, .05 / scale, z / scale))],
                         r=[(0, (0, 0, 0)), (w['life'], (0, spin * (1 if i % 2 else -1) * w['life'], 0))], **w))
    return out


GREEN = (20, 120, 50), (50, 190, 95), (110, 235, 150), (190, 255, 210), (250, 255, 250)


SIGNS = dict(signs=((127, 2.6, (0, 0)), (128, 1., (2.3, .9)), (131, 1., (-2.1, 1.3)), (129, 1.1, (.5, -2.5))),                 # NT's pictures: one large circle under her, small ones round it
             circle=((127, 3.6, (0, 0)), (131, 1.6, (0, 0)), (128, 1.2, (3.2, 1.6)), (130, 1.2, (-3.3, 1.)), (129, 1.3, (-.6, 3.6))))


def apocalypse(m, nt, length, part, k):
    """Ultimecia's: circles of green signs round her on the floor, a green star; then a green and white pillar in a spray of gold, green dust left behind. 012's ring on the floor stays"""
    b = Book(m, nt, 'eht200')
    if part == 'finger':
        w = lives(hold=(8, 10))
        return shine(b, .45, GREEN, w, scale=k, spin=1) + cross(b, 1.1, GREEN[3], w, 1., k)
    if part in ('circle', 'signs'):
        wide, w = (3.6, lives(hold=(12, 14))) if part == 'signs' else (7., lives(hold=(8, 14)))
        floor = b.m.card(mask(b, 'haze'), .5 * wide / k, .5 * wide / k, colour=[(*(8 / 15 * x / 255 for x in GREEN[1]), 8 / 15)] * 4, blend=ALPHA, flat=True)
        return [Piece(floor, 0, near=.2, **w(.7))] + lying(b, SIGNS[part], (70, 255, 95), w, 1., k, .8)
    t = length - 8
    if part == 'pillar':
        out, grow = [], ((0, 0), (.08, 1.), (.5, .9), (1, 0))
        for kind, wide, high, heat, light, near in (('haze', 1.7, 9., GREEN[1], .8, .4), ('haze', 1., 10., GREEN[2], .9, .6), ('haze', .8, 7., GOLD[3], .9, .7), ('haze', .4, 10., GREEN[4], 1., .8)):
            card = b.m.card(mask(b, kind), wide / k, high / k, blend=ALPHA, more=40 + len(out))
            w = ways(46, [(0, .5), (.12, 1.), (1, 1.05)], [(x, light * v) for x, v in grow])
            w['c'] = [(x, (*(q / 255 for q in heat), v[3])) for x, v in w['c']]
            out.append(Piece(card, 6, 46, face=1, near=near, p=[(0, (0, 3. / k, 0))], **w))
        return (out + shine(b, 2.4, GOLD, lives(34), scale=k, start=6) + [one(b, 'needles', 4.4, GOLD[3], lives(30, size=(.3, 1., 1.25)), 1., k, start=6), one(b, 'haze', 3., GREEN[1], lives(50), .55, k, start=6)]
                + dust(b, 'apocalypse_02_exp', .8, k, start=6, life=t - 6, sparks=22, reach=4., up=1.2, least=.12, only=small(b, 'apocalypse_02_exp')))
    return ([one(b, 'needles', 3., GOLD[3], lives(int(t * .7), size=(.3, 1., 1.2)), 1., k)] + shine(b, 1.8, GREEN, lives(int(t * .7)), scale=k) + [one(b, 'haze', 1., GOLD[4], lives(int(t * .5)), 1., k, near=2.2)]
            + dust(b, 'apocalypse_02_exp', .8, k, life=t, sparks=16, reach=3., least=.1, only=small(b, 'apocalypse_02_exp')))


def thunder_crest(m, nt, length, part, k):
    """the Emperor's trap: a small star of blue-green lightning over a circle of signs; 012's outline on the floor, which shows how wide the trap is, stays"""
    b = Book(m, nt, 'two200')
    if part == 'trap':
        w = lives(hold=(20, 20))
        floor = b.m.card(mask(b, 'haze'), 2.2 / k, 2.2 / k, colour=[(*(8 / 15 * x / 255 for x in CYAN[1]), 8 / 15)] * 4, blend=ALPHA, flat=True)
        return ([Piece(floor, 0, near=.2, **w(.65))] + [replace(x, r=[(0, (90, 0, 0))], near=.3) for x in taken(b, 'thundercrest_01_circle', 3.4, k, held=(20, 20), only=(0, 1, 2, 3), face=0, blend=ALPHA)]
                + [one(b, 'haze', 1., CYAN[1], w, .85, k, at=(0, .5, 0)), one(b, 'rays', 1., CYAN[2], w, .8, k, spin=-1.5, at=(0, .5, 0)), one(b, 'needles', 1.3, CYAN[3], w, 1., k, spin=2.5, at=(0, .5, 0)),
                   one(b, 'haze', .4, CYAN[4], w, 1., k, at=(0, .5, 0), near=1.6)] + [replace(x, p=[(0, (0, .5 / k, 0))]) for x in cross(b, 1.9, CYAN[4], w, 1., k)])
    if part == 'shock':
        w = lives(hold=(3, 6))
        return ([one(b, 'haze', 1.6, CYAN[1], w, .6, k), one(b, 'needles', 1.8, CYAN[3], w, 1., k, spin=9), one(b, 'rays', 1.4, CYAN[2], w, .8, k, spin=-7), one(b, 'haze', .5, CYAN[4], w, 1., k)]
                + swarm(b, 'needles', 6, .5, CYAN[2:], 1.2, hold=(3, 6), scale=k))
    return shine(b, 1.3, CYAN, lives(length - 4), scale=k) + [one(b, 'needles', 2.2, CYAN[3], lives(length - 4, size=(.3, 1., 1.2)), 1., k)]


def havoc_wing(m, nt, length, k=.8):
    """Kefka's: a white and rosy flash with golden rays, then violet and white feathers thrown out of the wing in a rosy light"""
    b, rng = Book(m, nt, 'six200'), np.random.default_rng(3)
    t, out = length - 6, []
    out += [one(b, 'haze', 3.6, PINK[2], lives(t), .7, k), one(b, 'rays', 4.4, ORANGE[3], lives(32, size=(.3, 1., 1.2)), .8, k)] + shine(b, 2.8, PINK, lives(36), scale=k) + [one(b, 'needles', 4.6, GOLD[4], lives(30, size=(.3, 1., 1.2)), 1., k, near=3.4)]
    out += [one(b, 'ring', 3., ORANGE[3], lives(32, size=(.2, .9, 1.2)), .8, k, start=2)]
    y, x = (np.mgrid[:128, :128] - 63.5) / 64                                                          # one feather: a leaf with a bright quill
    leaf = np.clip((1 - np.abs(x) / np.maximum(.2 * np.clip(1 - y * y, 0, 1) ** .7 * (1 - .35 * y), 1e-3)) * 5, 0, 1) * (np.abs(y) < .97)
    quill = np.exp(-(x / .03) ** 2)
    picture = m.picture(np.dstack([*(np.clip(c + .3 * quill - .12 * (y > 0) * y, 0, 1) for c in (.86, .72, .98)), leaf]), mask=True)
    for i, to in enumerate(turns(rng, 46)[1]):
        size, life = rng.uniform(.2, .48), int(rng.uniform(.7, 1) * t)
        card = m.card(picture, size * .8 / k, size / k, blend=ALPHA, more=60 + i % 6)
        far = (to * (2.8, 1.8, 2.8) * rng.uniform(.5, 1.1) + (0, .4, 0)) / k
        out.append(Piece(card, int(rng.integers(0, 5)), life, near=.4, p=[(0, tuple(far * .1)), (.25 * life, tuple(far * .8)), (life, tuple(far * 1.15 - (0, .8 / k, 0)))],
                         r=[(0, tuple(rng.uniform(0, 360, 3))), (life, tuple(rng.uniform(0, 540, 3)))], **ways(life, [(0, .5), (.2, 1), (1, .85)], [(0, 1.), (.75, .95), (1, 0)])))
    return out + dust(b, 'havocwing_00_bullet', .8, k, life=t, sparks=18, reach=3.4, up=.4, least=.1, only=small(b, 'havocwing_00_bullet'))


MOVES = {
    'one100': [('P0010_SHIELD_A', both(lambda m, nt, n: shine(Book(m, nt, 'one100'), 1.5, GOLD, lives(40), .8), dusty('shieldlight_00', .7, life=60, sparks=14, reach=1.6, up=.8, most=3., glow=.3)), (0, 1, 2)),
               ('P0010_SHIELD_B', both(shield_of_light, dusty('solshield_00_nomal', .6, .5, life=116, sparks=12, reach=1.6, up=.4, most=2., glow=0)), (2,)),       # 2: the ring, which shows how far it reaches
               ('P0010_SHIELD_HIT', lambda m, nt, n: hp_burst(m, nt, n, 1.2), (6,))],      # 6: the blur of the picture
    'sev100': [('P0071_P_SEV100_HAKOU_BODY', blade_beam, (0,)),                  # 0: the sparks
               ('P0071_P_SEV100_HAKOU_HIT', blade_beam_hit, ()),
               ('P0071_P_SEV100_KYOUGIRI_KENATSU', cross_slash, ())],
    'nin200': [('P0092_P_NIN200_HOLLYSTAR_CHAGE', partial(seraphic, part='charge', k=0.2), ()),
               ('P0092_P_NIN200_BIG_HOLLY_BALL_SHOOT', partial(seraphic, part='shoot', k=0.3), ()),
               ('P0092_P_NIN200_BIG_HOLLY_BALL', partial(seraphic, part='ball', k=0.5), ()),
               ('P0092_P_NIN200_HOLLYSTAR_BOM', partial(seraphic, part='burst', k=0.35), ())],
    'six200': [('P0062_ALTIMA_BODY_SIX200', partial(ultima, part='body'), ()),
               ('P0062_ALTIMA_EXP_SIX200', partial(ultima, part='burst'), ()),
               ('P0062_WING_HIT_SIX200', havoc_wing, ()),
               ('P0062_TRYN_EISYO_SIX200', trine_cast, ()),
               ('P0062_TRYN_APP_SIX200', trine_sign, ()),
               ('P0062_TRYN_BODY_SIX200', both(moved('trine_01_sign', 1.6, .5, held=(6, 16), light=.4, only=(0, 1)), lambda m, nt, n: [one(Book(m, nt, 'six200'), 'haze', .8, GOLD[1], lives(hold=(6, 16)), .6, .5)]), ()),
               ('P0062_TRYN_HIT_SIX200', trine_burst, ()),
               ('P0062_TRYN_HIT_MAP_SIX200', partial(trine_burst, wide=.7), ())],
    'eht200': [('P0082_P_EHT200_APC_ARIA2', partial(apocalypse, part='finger', k=1.), ()),
               ('P0082_P_EHT200_APC_ARIA', partial(apocalypse, part='signs', k=1.8), ()),
               ('P0082_APC_MAGIC_APPER', partial(apocalypse, part='circle', k=2.), ()),
               ('P0082_P_EHT200_APC_ATTACK_BODY', partial(apocalypse, part='pillar', k=2.), (1,)),       # 1: the ring on the floor, how far it reaches
               ('P0082_P_EHT200_APC_HIT', partial(apocalypse, part='burst', k=.5), ()),
               ('P0082_LIGHT_AX_A', both(partial(orb_flight, heat=DEEP, wide=1.3, k=1.0, back=0), moved('ax_02_lv0', 2.4, held=(3, 8), light=.45, spin=14, only=(0, 1)), moved('ax_00_weapon', 2.4, held=(3, 8), spin=20), dusty('ax_04_lv2', .8, loop=36, light=.6, flames=0, sparks=10, reach=1.4)), ()),
               ('P0082_P_EHT200_AX_SHOOT', partial(orb_cast, heat=CYAN, wide=1.1, k=0.55, name='ax_01_shoot', body=.75), ()),
               ('P0082_P_EHT200_AX_HIT', partial(orb_burst, heat=DEEP, wide=1.9, k=0.6, name='ax_07_exp_lv2'), ()),
               ('P0082_P_EHT200_AX_WOLL', partial(orb_burst, heat=DEEP, wide=1.3, k=0.5, name='ax_05_exp_lv0'), ()),
               ('P0082_LIGHT_ARROW_A', both(partial(orb_flight, heat=PINK, wide=0.7, k=1.0), moved('arrow_03_lv0', 2.6, held=(3, 8), light=.6, only=(0, 1), face=0), moved('arrow_00_weapon', 1.9, held=(3, 8), only=(0,)), dusty('arrow_05_lv2', .7, loop=30, light=.7, flames=0, sparks=8, reach=.5, back=1.8, glow=0)), ()),
               ('P0082_P_EHT200_ARROW_APPER', partial(orb_cast, heat=PINK, wide=0.9, k=0.45, name='arrow_02_shoot', body=.7), ()),
               ('P0082_P_EHT200_ARROW_APPER_POINT', partial(orb_cast, heat=PINK, wide=0.55, k=0.5, name='arrow_01_sign_lv2', life=64, body=.45), ()),
               ('P0082_P_EHT200_ARROW_WALL', partial(orb_burst, heat=PINK, wide=1.1, k=0.8, name='arrow_06_exp'), ()),
               ('P0082_LIGHT_SPEAR_A', both(partial(orb_flight, heat=CYAN, wide=0.9, k=0.8), moved('javelin_02_lv0', 5., .8, held=(3, 8), light=.5, only=(0, 1, 2)), moved('javelin_00_weapon', 4.4, .8, held=(3, 8), only=(0,)), dusty('javelin_04_lv2', .8, .8, loop=36, light=.6, flames=0, sparks=8, reach=.7, back=2.2, glow=0)), ()),
               ('P0082_P_EHT200_SPEAR_SHOOT', partial(orb_cast, heat=CYAN, wide=.95, k=1.0, name='javelin_01_shoot', star=.6, body=.6, life=36), ()),
               ('P0082_P_EHT200_SPEAR_HIT', partial(orb_burst, heat=CYAN, wide=1.8, k=0.5, name='spear_02_lv2'), ()),
               ('P0082_LIGHT_SWORD_A', both(partial(orb_flight, heat=CRIMSON, wide=0.7, k=1.0), moved('blade_02_lv0', 3., held=(3, 8), light=.6, only=(0, 2, 3), face=0), moved('blade_00_weapon', 2.4, held=(3, 8), only=(0,)), dusty('blade_04_lv2', .6, loop=30, light=.7, flames=0, sparks=10, reach=.5, back=1.6, glow=0)), ()),
               ('P0082_P_EHT200_SWORD_APPER', blade_shoot, ()),
               ('P0082_P_EHT200_SWORD_HANDGLOW', blade_cast, ()),
               ('P0082_P_EHT200_SWORD_WOLL', partial(orb_burst, heat=CRIMSON, wide=1.1, k=0.8, name='sword_02_sign_lv2'), ())],
    'sev200': [('P0072_P_SEV200_SHADOW_F_CHARA', partial(shadow_flare, part='aura'), ()),
               ('P0072_P_SEV200_SHADOW_F_BALL', partial(shadow_flare, part='ball'), ()),
               ('P0072_P_SEV200_SHADOW_F_HIT', partial(shadow_flare, part='burst'), ())],
    'two200': [('P0022_%sFLARE_%s' % (air, part), partial(draw, colour=colour), ()) for air, colour in (('', 'blue'), ('AIR_', 'red')) for part, draw in (  # 012's: on the ground blue,
        ('EISYO', flare_hand), ('SHOT', flare_shot), ('BODY', flare), ('EXP', flare_burst), ('BG_HIT', flare_burst))]                                                                                     # it follows; in the air red
              + [('P0022_%sFLARE_HIT' % air, lambda m, nt, n: hp_burst(m, nt, n, 1.5), (5, 6)) for air in ('', 'AIR_')]
              + [('P0022_GUN_TRAP_BODY', light_crest, ()),
                 ('P0022_CENSOR_BODY', partial(thunder_crest, part='trap', k=.6), (2, 10)),                       # 2, 10: the outline on the floor, how wide the trap is
                 ('P0022_CENSOR_ELC_BODY', partial(thunder_crest, part='shock', k=.7), ()),
                 ('P0022_CENSOR_ELC_HIT', partial(thunder_crest, part='burst', k=1.2), ())],
    'six100': [('P0061_GRAVIGA_%s' % name, partial(graviga, part=part, k=k), ()) for name, part, k in (
        ('EISYO', 'cast', 1.), ('EISYO_HAND', 'hand', 1.), ('APP', 'ball', .57), ('BODY', 'ball', .57), ('HIT', 'burst', .6), ('HIT_MAP', 'wall', .6))]
              + [('P0061_HOLLY_%s' % name, partial(holy, part=part, k=k), ()) for name, part, k in (
        ('EISYO', 'cast', .5), ('SHOT', 'shot', 1.), ('APP_SHOT_SIX100', 'shot', 1.), ('BODY', 'ball', 1.), ('HIT', 'burst', 1.), ('HIT_MAP', 'burst', 1.))]
              + [('P0061_MELTON_EISYO', meltdown_cast, ()),
                 ('P0061_MELTON_BODY', partial(flare, colour='red', k=.55), ()),
                 ('P0061_MELTON_EXP', partial(flare_burst, colour='red', k=1.05, close=2.6), ()),
                 ('P0061_MELTON_EXP_HIT', partial(flare_burst, colour='red', k=.6, close=2.6), ())],
}


# effects that start where another with the same pictures in other sizes still plays (Maker.apart): else the frames between two ticks take one's card for the other's, and it flickers
APART = {'P0061_MELTON_EXP': 1, 'P0061_MELTON_EXP_HIT': 2, 'P0061_GRAVIGA_HIT': 20, 'P0061_GRAVIGA_HIT_MAP': 20, 'P0061_HOLLY_HIT': 20, 'P0061_HOLLY_HIT_MAP': 20}


def pack(data, code, nt):
    m = effect_maker.Maker(data)
    m.code = code
    for name, draw, stay in MOVES[code]:
        length, = [e.body.duration for e in m.fep.effects() if e.name == name + '_LEAF_0']
        m.apart = APART.get(name, 0)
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
