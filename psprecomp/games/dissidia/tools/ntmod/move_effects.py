"""NT's effects in 012's moves, where both games have the same move. Only what is drawn: shapes.only_drawn holds, so moves, hits, times, sounds and the names, lengths and places
of the effects stay 012's. What shows how far a move reaches, or warns of it, is 012's own and stays (`stay`).
NT's meshes, pictures, colours and sizes; HOW IT MOVES is made by hand: NT's own program for that cannot be read.
The file is the one of shapes.py, <mod>/shapes/obj/p_<code>.objx, with its shapes in it too.

    python3 -m ntmod.move_effects NT_FOLDER DISC_FOLDER MOD_FOLDER CODE [..]"""
import os
import struct
import sys
from dataclasses import replace
from functools import partial

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from . import effect_maker, g1t, gepk, motion as figure, shapes, sparks
from .effect_maker import ADD, ALPHA, Piece
from dfx import gim  # noqa: E402  (shapes puts it on the path)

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

    def picture(self, n, blend=ADD, side=SIDE, heat=None):
        """heat: NT's picture in these colours alone, from dim to bright; or a number below 1: its own colours, its dark parts that much lighter"""
        if (n, blend, heat) not in self.made:
            im = Image.fromarray(np.asarray(g1t.decode(self.book, n))).convert('RGBA')
            im = np.asarray(im.resize([min(x, side) for x in im.size], Image.LANCZOS)) / 255.
            rgb, a = im[..., :3], im[..., 3:]
            if isinstance(heat, float):
                rgb = rgb ** heat
            elif heat:
                grey = rgb @ (.3, .59, .11)
                low, high = np.percentile(grey[a[..., 0] > .1], (3, 97))
                rgb = hot(((grey - low) / (high - low)).clip(0, 1), heat) * (1 if blend == SOLID else rgb.max(2, keepdims=True))
            if blend == SOLID:
                im = np.dstack([rgb, a])
            elif blend == ADD:                              # how much light is in the colour
                im = np.dstack([rgb * a, np.ones(im.shape[:2])])
            else:                                           # how solid it is: how bright NT's picture is
                im = np.dstack([np.ones_like(rgb), (rgb.max(2) if rgb.max() > .1 else 1) * a[..., 0]])     # a black one: its alpha alone
            self.made[n, blend, heat] = self.m.picture(im, blend == ALPHA)          # (every step of a soft light's edge)
        return self.made[n, blend, heat]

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

    def mesh(self, k, n, colour, size=1., blend=ADD, middle=(0, 0, 0), side=SIDE, axes=(0, 1, 2), heat=None, facing=0., cell=None, **how):
        """NT's mesh `k` with picture `n`: colour (r, g, b) 0..255 of NT's node, size in m (a number, or one an axis), `middle` (of the mesh) goes to 0, 0, 0; then `axes` of the
        mesh become x, y, z. facing: without the triangles that turn less than this much (0..1) of themselves to z: for a piece that looks at the camera, where they are but dotted lines.
        cell: (which, of how many) pictures side by side in NT's, of which NT shows one at a time"""
        key = k, n, tuple(colour), tuple(np.ravel(size)), blend, tuple(middle), axes, heat, facing, cell, *how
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
            self.made[key] = self.m.mesh(((P - middle) * size)[:, axes], T, uv[T], np.clip(c[T], 0, 1), self.picture(n, blend, side, heat), ALPHA if blend == SOLID else blend, pieces=1 + len(T) // 400, **how)
        return self.made[key]


WHITE = (255, 255, 255)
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
                out.append(Piece(mesh, start + (a if not loop else int(rng.integers(0, 12))), t + (12 if loop else 0), near=near, **way, **more))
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


RIM = .72


def swirl(b, heat, size, way):
    """NT's Flare: a ball of fire that turns against itself, NT's own in red and blue, here in one hue. `way`: strength -> how a piece of it lives"""
    out = []
    for mesh, n, colour, wide, blend, light, spin in (
            (120, 102, WHITE, 2.2, SOLID, 1., 5), (124, 102, WHITE, 2.3, ADD, .12, -4), (126, 129, heat[1], 1.75, ADD, .3, 7), (126, 129, heat[0], 1.9, ADD, .5, -6),
            (9, 49, heat[1], 2.2, ADD, .6, -5), (9, 49, heat[0], 2.3, ADD, .9, 4)):
        w = way(light)
        out.append(Piece(b.mesh(mesh, n, colour, size * wide, blend, heat=heat if n == 102 else None), 0, face=1, r=[(0, (0, 0, 0)), (w['life'], (0, 0, spin * w['life']))], **w))
    return out


FLARE = {'blue': ((0, 14, 150), (10, 70, 245), (45, 145, 255), (150, 215, 255), (245, 252, 255)), 'red': ((130, 2, 0), (212, 16, 4), (250, 52, 12), (255, 118, 42), (255, 225, 175))}


def flare(m, nt, length, colour='blue', k=1 / 1.5):
    """e_two200_fire_01_bullet (NT's Flare) in one hue, for the hue tells which of 012's two it is. As large as 012's"""
    b, heat = Book(m, nt, 'two200'), FLARE[colour]
    glow = m.card(b.picture(9), 2.4 * k, 2.4 * k, blend=ADD, colour=[(*(x / 255 for x in heat[0]), .5)] * 4)
    return [Piece(glow, 0, face=1, **held(4, 14, light=.6))] + swirl(b, heat, k, lambda light: held(4, 14, light=light))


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
    out = flash(b, 9. * wide, heat, 18, scale=1 / k) + swirl(b, FLARE[colour], k, lambda light: dict(
        life=t, **ways(t, [(0, 1.), (.4, 1.5 * wide), (1, 1.8 * wide)], [(0, light), (.4, light), (1, 0)])))
    films = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) > 7]
    rest = [i for i, s in enumerate(b.sprites(name)) if len(s.cells) < 8 and max(s.size) <= 200]
    out += dust(b, name, .8 * wide, 1 / k, start=6, life=length - 14, flames=11, reach=4.6 * wide, up=.9, only=films, heat=heat, fire=.8, near=.3 + 5.3 * (close - .7))
    return out + dust(b, name, 1., 1 / k, start=3, life=length - 10, sparks=22, reach=4.4 * wide, up=.7, least=.22, only=rest)


def lives(life=None, hold=None, size=(.4, 1., 1.1), light=((0, 0), (.1, 1.), (.55, .9), (1, 0))):
    """-> strength -> how a piece lives: until it is stopped (`hold`: ticks to grow, to fade), or `life` ticks"""
    if hold:
        return lambda v: held(*hold, light=v)
    return lambda v: dict(life=life, **ways(life, list(zip((0, .25, 1), size)), [(t, v * x) for t, x in light]))


# what mask() takes from NT: kind: (package, picture, the part of it (left, top, right, bottom), quarter turns, how much of the card may be light at most)
NT_MASKS = {'needles': ('for200', 11, (.2, .2, .8, .8), 0, .04), 'spikes': ('tht100', 17, (.22, .22, .78, .78), 0, .04), 'flare': ('for200', 24, (.16, -.9, .84, 1.9), 0, .034), 'streak': ('two100', 18, (0, 0, 1, .5), 1, .25), 'puff': ('for200', 90, (0, 0, .5, .5), 0, .17),
            'ring': ('nin200', 20, (-.014, -.014, 1.014, 1.014), 0, .2), 'crescent': ('for200', 14, (.028, .028, .972, .972), 1, .2)}         # their rims at RIM


def nt_mask(b, kind):
    """NT's own picture for a kind of mask(), how solid it is 0..1. rays: NT's cones of light round a middle; 0, 1, 2: NT's lightning. Steeper where it is more light than the card should have: no fat middle that hides who stands there"""
    def grey(name, n):
        im = np.asarray(Image.fromarray(np.asarray(g1t.decode(Book(b.m, b.nt, name).book, n))).convert('RGBA')) / 255.
        return Image.fromarray((im[..., :3].max(2) * (im[..., 3] if np.ptp(im[..., 3]) > .1 else 1) * 255).astype('u1'))
    y, x = (np.mgrid[:512, :512] - 255.5) / 256
    if kind == 'rays':
        cones, v, most, rng = np.hsplit(np.asarray(grey('dlc110', 30)) / 255., 2), np.zeros((512, 512)), .075, np.random.default_rng(4)
        for i in range(13):
            to, far = 2 * np.pi * (i + rng.uniform(-.35, .35)) / 13, rng.uniform(.6, 1.05)
            out, side, c = (x * np.cos(to) + y * np.sin(to)) / far, (y * np.cos(to) - x * np.sin(to)) / far, cones[i % 2]
            h, w = c.shape
            row, col = ((.95 - .93 * out) * (h - 1)).round().astype(int), ((side * 1.7 + .5) * (w - 1)).round().astype(int)
            on = (out > 0) & (row >= 0) & (row < h) & (col >= 0) & (col < w)
            v[on] = np.maximum(v[on], c[row[on], col[on]] * (1 if i % 2 else .8))
    elif kind in (0, 1, 2):
        im = grey('for200', 153).resize((1024, 1024), Image.BICUBIC).rotate((0, 75, 130)[kind], Image.BICUBIC).crop((150, 150, 874, 874))
        v, most = np.asarray(im.resize((512, 512), Image.LANCZOS))[:, ::-1 if kind == 1 else 1] / 255., .05
    else:
        name, n, part, turn, most = NT_MASKS[kind]
        im = grey(name, n)
        im = im.crop([round(p * q) for p, q in zip(part, im.size * 2)]).transpose(Image.ROTATE_90) if turn else im.crop([round(p * q) for p, q in zip(part, im.size * 2)])
        v, most = np.asarray(im.resize((512, 512), Image.BICUBIC)) / 255., most
    v = v * np.clip((1 - np.maximum(abs(x), abs(y)) if kind == 'streak' else 1 - np.hypot(x, y)) * 4, 0, 1)
    if kind in ('needles', 'spikes'):
        v = v * np.clip(np.hypot(x, y) / .3, .35, 1)        # the rays count, not the white ball they come out of
    v = (v / v.max()).reshape(256, 2, 256, 2).mean((1, 3))
    return next((v ** p for p in (1, 1.25, 1.5, 2, 2.5, 3) if (v ** p).mean() <= most), v ** 4)


def mask(b, kind):
    """a white picture, solid where the thing is (its colour is the card's), from NT's mist or (rays, needles, spikes, flare, streak, puff, bolt, ring, crescent, shard) NT's own picture, nt_mask(): orb (a ball one can see through, its rim at RIM), ring, puff (a ball of smoke), haze,
    rays (broad ones), needles (thin ones; spikes: evenly all ways), core (solid, with a soft edge), glass (a dark ball, light only at its rim), flare (a streak; half: its right side; streak: one as wide as its card), dome (a thin shell, denser to its edge),
    thorns, claws, ribbons, well (what stands round Graviga's ring),
    crescent (a ring, bright at both sides), arcs (many thin rings one in the other), beams (a few bundles of straight ones), shard (a splinter, upright), specks
    (many small dots), square, target (flat drawings of seals). Or one of NT's own pictures: (its number, the colours for dim to bright); its card's colour is white"""
    if ('mask', kind) not in b.made:
        y, x = (np.mgrid[:256, :256] - 127.5) / 128
        r, a = np.hypot(x, y), np.arctan2(y, x)
        im = np.asarray(Image.fromarray(np.asarray(g1t.decode(Book(b.m, b.nt, 'two200').book, 59))).convert('L').resize((256, 256), Image.BICUBIC)) / 255.
        mist = (im - im.min()) / np.ptp(im)
        soft = np.asarray(Image.fromarray((mist * 255).astype('u1')).resize((24, 24), Image.BOX).resize((256, 256), Image.BICUBIC)) / 255.
        soft, q, end = (soft - soft.min()) / np.ptp(soft), r / RIM, np.clip((1 - r) * 6, 0, 1)
        if kind[0] == 'bolt':                              # NT's lightning: white in the middle, its colour round it
            line = nt_mask(b, kind[1])
            glow = np.asarray(Image.fromarray((line * 255).astype('u1')).filter(ImageFilter.GaussianBlur(5))) / 255. * 1.6
            b.made['mask', kind] = b.m.picture(np.dstack([hot((.35 * glow + 2.2 * line).clip(0, 1), kind[2]), (1.3 * line + .45 * glow).clip(0, 1)]), mask=True)
            return b.made['mask', kind]
        if kind[0] == 'static':                            # the noise of a broken picture: black with white dots, solid, frayed at its edge
            dots = np.random.default_rng(kind[1]).random((128, 128)).repeat(2, 0).repeat(2, 1)
            v = np.clip((dots - .6) * 6, 0, 1) * (.25 + .75 * mist)
            b.made['mask', kind] = b.m.picture(np.dstack([v, v, v, np.clip((.9 - r) * 5 + 2.4 * (np.roll(dots, 9, 0) - .55), 0, 1) * end]), mask=True)
            return b.made['mask', kind]
        if kind == 'shard':                                # NT's splinter of stone, upright: its light and dark sides too
            im = Image.fromarray(np.asarray(g1t.decode(Book(b.m, b.nt, 'ten100').book, 66))).convert('RGBA')
            one = im.crop([round(p * q) for p, q in zip((.51, .08, .98, .95), im.size * 2)]).resize((208, 496), Image.LANCZOS).rotate(-17, Image.BICUBIC, expand=True)      # (it leans in NT's picture)
            one, card = one.crop(one.getchannel('A').point(lambda v: 255 * (v > 20)).getbbox()).resize((40, 124), Image.LANCZOS), Image.new('RGBA', (128, 128))
            card.paste(one, (44, 2))
            v = np.asarray(card) / 255.
            b.made['mask', kind] = b.m.picture(np.dstack([(.45 + .8 * v[..., :3].max(2, keepdims=True) / v[..., :3].max()).repeat(3, 2).clip(0, 1), v[..., 3]]), mask=True)
            return b.made['mask', kind]
        if isinstance(kind, tuple):
            im = Image.fromarray(np.asarray(g1t.decode(b.book, kind[0]))).convert('RGBA').resize((256, 256), Image.LANCZOS)
            im = np.asarray(im) / 255.
            bright = im[..., :3].max(2) * im[..., 3]
            bright = ((bright - np.percentile(bright, 5)) / np.ptp(np.percentile(bright, (5, 99.5)))).clip(0, 1)
            ragged = np.clip((.8 + .3 * (soft - .5) + .25 * (mist - .5) - r) * 4, 0, 1)                      # a square of it would show
            b.made['mask', kind] = b.m.picture(np.dstack([hot(bright, kind[1]), (1.3 * bright ** (.55 if kind[2:] else 1.) * ragged).clip(0, 1)]), mask=True)
            return b.made['mask', kind]
        if kind in NT_MASKS or kind == 'rays':
            v = nt_mask(b, kind)
        elif kind == 'orb':
            v = np.exp(-((r - RIM) / .022) ** 2) * (.6 + .4 * soft) + .35 * np.exp(-abs(r - RIM) / .07) * end + (r < RIM) * (.16 + .34 * q ** 4 + .12 * mist)
        elif kind == 'core':
            v = 1 / (1 + np.exp((r - .55 - .06 * (soft - .5)) / .075))
        elif kind == 'glass':
            v = (r < RIM) * (.5 + .3 * q ** 3 + .35 * (mist - .5)) + .3 * np.exp(-abs(r - RIM) / .02) * (r >= RIM)
        elif kind == 'half':                                # of a streak: its right side
            v = np.exp(-(y / .05) ** 2) * np.clip(x * 6, 0, 1) * (1 - x ** 2) ** 1.5
        elif kind == 'dome':
            v = (r < RIM) * (.12 + .5 * q ** 5 + .25 * mist * q) + .8 * np.exp(-((r - RIM) / .012) ** 2)
        elif kind == 'arcs':
            v = sum(np.exp(-((r - c) / .006) ** 2) * np.clip(.55 + .6 * np.sin(a * n + 2 * c * n), 0, 1) for c, n in ((.95, 1), (.9, 2), (.87, 1), (.8, 2), (.74, 1), (.71, 3)))
        elif kind == 'beams':
            v = np.zeros_like(r)
            for to in np.radians((-155, -122, -58, -20, 28, 66, 118, 160)):
                far, off = x * np.cos(to) + y * np.sin(to), -x * np.sin(to) + y * np.cos(to)
                v = np.maximum(v, (far > .1) * np.clip((.075 * (.45 + far) - abs(off)) * 60, 0, 1) * (.5 + .5 * np.sin(off * 70 + to * 9)) * np.clip((1 - r) * 2.5, 0, 1))
        elif kind in ('thorns', 'claws', 'ribbons'):        # what stands round a ring (at half the card): splinters pointing away from it; thick lines, side by side, that come out of it and bend over; two bent bands across it
            im = Image.new('L', (1024, 1024))
            pen, rng = ImageDraw.Draw(im), np.random.default_rng(12)
            if kind == 'thorns':
                for i in range(30):                         # in bunches of three
                    to, near, far, wide = np.radians(i // 3 * 36 + rng.normal(0, 7)), rng.uniform(.48, .72), rng.uniform(.74, .98), rng.uniform(.006, .03)
                    out, side = np.array([np.cos(to), np.sin(to)]), np.array([-np.sin(to), np.cos(to)])
                    pen.polygon([tuple(512 + 512 * q) for q in (out * near, out * (near + .3 * (far - near)) + side * wide, out * far + side * wide * .35, out * (far - .03), out * (near + .4 * (far - near)) - side * wide)], int(rng.uniform(150, 255)))
            elif kind == 'claws':
                for to in np.cumsum(rng.uniform(.75, 1.25, 8)) * 2 * np.pi / 8:
                    long, bend = rng.uniform(.26, .5), rng.uniform(.5, .95)
                    for i in range(int(rng.integers(2, 5))):
                        near, wide, solid = rng.uniform(.46, .56), rng.uniform(15, 34), int(rng.uniform(190, 255))
                        for t in np.linspace(0, 1, 120):    # thickest near its root, a point at its end
                            far, on = near + long * (1 - .13 * i) * t, to + .11 * i + bend * t ** 1.8
                            c, half = 512 + 512 * far * np.array([np.cos(on), np.sin(on)]), wide * min(1, 5 * t + .2) * (1 - t) ** .7 + .8
                            pen.ellipse([*(c - half), *(c + half)], solid)
            else:
                for turn, bend in ((2.2, 1.7), (3.6, 1.2)):
                    for t in np.linspace(0, 1, 160):
                        far, to, wide = .16 + .72 * t, turn + bend * 1.1 * t, 17 * np.sin(np.pi * t) ** .8 + 1
                        c = 512 + 512 * far * np.array([np.cos(to), np.sin(to)])
                        pen.ellipse([*(c - wide), *(c + wide)], 230)
            v = np.asarray(im.resize((256, 256), Image.BOX)) / 255.
        elif kind == 'well':                                # smoke round a ring (at half the card), thin inside it
            v = np.where(r > .5, np.exp(-((r - .5) / .2) ** 2), .22 + .78 * np.exp(-((r - .5) / .09) ** 2)) * (.6 + .5 * mist)
        elif kind == 'square':                              # two outlines, one in the other
            d = np.maximum(abs(x), abs(y))
            v = sum(np.exp(-((d - c) / w) ** 2) for c, w in ((.68, .014), (.61, .008))) + .35 * np.exp(-abs(d - .66) / .05)
        elif kind == 'target':                              # rings round a point, thick and thin
            v = sum(k * np.exp(-((r - c) / w) ** 2) for c, w, k in ((.93, .012, .9), (.8, .006, .7), (.62, .03, .8), (.5, .008, .9), (.33, .035, .9), (.2, .01, .9))) + np.exp(-(r / .07) ** 2)
        elif kind == 'specks':
            rng, v = np.random.default_rng(6), np.zeros_like(r)
            for _ in range(80):
                far, to, wide = .95 * rng.uniform(.05, 1) ** .6, rng.uniform(0, 7), rng.uniform(.006, .016)
                v += np.exp(-((x - far * np.cos(to)) ** 2 + (y - far * np.sin(to)) ** 2) / wide ** 2) * rng.uniform(.6, 1.6)
        elif kind == 'haze':
            v = np.exp(-(r / .45) ** 2) * (.65 + .35 * mist)
        else:
            raise ValueError(kind)
        v = (v * end).clip(0, 1)
        if kind in ('haze', 'puff', 'core', 'flare', 'half', 'streak', 'beams'):                    # nothing fine in them: a quarter of the memory (each effect has its own)
            v = v.reshape(128, 2, 128, 2).mean((1, 3))
        b.made['mask', kind] = b.m.picture(np.dstack([np.ones((*v.shape, 3)), v]), mask=True)
    return b.made['mask', kind]



def one(b, kind, wide, colour, way, light=1., scale=1., start=0, spin=0, at=(0, 0, 0), near=None):
    """a mask() that looks at the camera, solid in `colour`, `wide` m from its middle to its rim or end; `spin` degrees a tick"""
    key, half, w = ('one', kind, wide / scale, colour), wide / scale / (RIM if kind in ('orb', 'ring', 'glass') else 1), way(light)
    if key not in b.made:
        b.made[key] = b.m.card(mask(b, kind), half, half, blend=ALPHA)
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


def tail(b, wide, long, heat, scale=1., light=1., film=None):
    """NT's trail of a thing that flies: one straight beam that starts in its middle, `wide` m to each side, and gets thin and faint over `long` m; `heat`: its colours from the edge to the
    core. Three sheets round the way it flies (the game turns what flies: +z ahead). film: NT's own picture of it, instead of `heat`"""
    if ('tail', heat, film) not in b.made:
        y, x = (np.mgrid[:128, :128] + .5) / 128
        off = abs(2 * y - 1) / (1 - .55 * x)                # 1 at its edge, which comes in towards the end
        v = np.exp(-(off / .5) ** 2) * np.clip((1 - off) * 5, 0, 1)
        if film is None:
            rgb = hot(v, heat)
        else:                                               # NT's lies level: how it is from edge to core
            im = np.asarray(Image.fromarray(np.asarray(g1t.decode(b.book, film))).convert('RGB')).mean(1) / 255.
            rgb = np.dstack([np.interp(off.clip(0, 1), np.linspace(0, 1, len(im) // 2), im[len(im) // 2:, i]) for i in range(3)])
            rgb = rgb / np.maximum(rgb.max(2, keepdims=True), .35)
        b.made['tail', heat, film] = b.m.picture(np.dstack([rgb, (1.5 * v).clip(0, 1) * np.clip(x * 9, 0, 1) * (1 - x) ** .6]), mask=True)
    P, T, uv = [], [], []
    for a in np.radians((0, 60, 120)):
        n, side = len(P), wide / scale * np.array([np.cos(a), np.sin(a), 0])
        P += [side, -side, -side - (0, 0, long / scale), side - (0, 0, long / scale)]
        T += [(n, n + 1, n + 2), (n, n + 2, n + 3)]
        uv += [[(0, 0), (0, 1), (1, 1)], [(0, 0), (1, 1), (1, 0)]]
    P.append((0, 0, long / scale))                          # a corner as far ahead, without an area: the mesh's middle is then where the thing is. The frames between two ticks
    T.append((len(P) - 1,) * 3)                             # know several of them apart by their middles, and those of beams that fan out are too close together
    uv.append([(0, 0)] * 3)
    way = held(6, 7, light=light)
    way['s'] = [(0, 1.)]                                    # as long from the start: the frames between two ticks take a fast thing that also changes its size for another one, and it runs ahead
    return [Piece(b.m.mesh(P, np.array(T), uv, np.full((7, 3, 4), 8 / 15), b.made['tail', heat, film], ALPHA), 0, near=.25, **way)]


def left(b, kind, n, size, colours, spread, life, every, light=1., scale=1., up=0., seed=1, near=.3, ticks=None, start=0, grow=(.5, 1., .6)):
    """what a thing that flies leaves behind: n sorts of them, of each a new one every so many ticks (for `ticks`: None: until it is stopped); they drift `spread` m apart and `up` m"""
    rng, out = np.random.default_rng(seed), []
    for i, to in enumerate(turns(rng, n)[1]):
        t = int(life * rng.uniform(.7, 1))
        x = one(b, kind, round(size * rng.uniform(.6, 1.3), 2), colours[i % len(colours)], lives(t, size=grow), light, scale, start + int(i * every / n), rng.uniform(-2, 2), near=near)
        x.p, x.shed = [(0, (0, 0, 0)), (t, tuple((to * spread * rng.uniform(.4, 1) + (0, up, 0)) / scale))], (every, ticks)
        out.append(x)
    return out


def once(pieces):
    """a burst in an effect that plays until it is stopped: what is repeated are ticks when nothing of it is left to see"""
    for x in pieces:
        end = int(x.life)
        x.c = list(x.c) + [(end + 4, (*x.c[-1][1][:3], 0))]
        x.life, x.hold = end + 5, (end + 1, end + 3)
    return pieces


def flicker(b, kinds, wide, colours, n, loop=None, life=None, light=1., scale=1., start=0, at=(0, 0, 0), reach=0., near=None, seed=1, lit=5):
    """n of them (of `kinds` in turn), each there for a few ticks at a time and turned another way: lightning. Again and again every `loop` ticks, or for `life` ticks"""
    rng, out = np.random.default_rng(seed), []
    for i in range(n * (1 if loop else max(1, life // 16))):
        a, size = int((loop - lit - 3) * (i + rng.uniform(0, .5)) / n) if loop else 0, wide * rng.uniform(.75, 1.15)
        keys = [(0, 0), (1, 1.2), (2, .5), (3, 1.), (lit, .7), (lit + 2, 0)]
        w = dict(life=lit + 3, s=[(0, .9), (lit, 1.1)], c=[(t, (1, 1, 1, v * light)) for t, v in keys])
        if loop:
            w = dict(life=loop + 4, s=[(0, 1.)], hold=(0, loop), c=[(0, (1, 1, 1, 0)), (a + .5, (1, 1, 1, 0))] + [(a + 1 + t, (1, 1, 1, v * light)) for t, v in keys])
        x = one(b, kinds[i % len(kinds)], round(size, 1), colours[i % len(colours)], lambda v: w, 1., scale, start + (0 if loop else int(i * life / (n * max(1, life // 16)))), near=near,
                at=tuple(np.add(at, rng.uniform(-1, 1, 3) * reach)))
        x.r = [(0, (0, 0, rng.uniform(0, 360)))]
        out.append(x)
    return out


def spray(b, n, long, wide, colours, life, light=1., scale=1., start=0, at=(0, 0, 0), up=None, reach=1., least=.15, seed=1, late=4, blend=ALPHA):
    """n long thin ones that shoot out of the middle all ways (`up`: degrees they keep to round straight up), each along its own way"""
    rng, out = np.random.default_rng(seed), []
    ends = [turn for turn, _ in zip(*turns(rng, n))] if up is None else [(-90 + rng.uniform(0, up), rng.uniform(0, 360), 0) for _ in range(n)]
    for i, turn in enumerate(ends):
        c = colours[i % len(colours)]
        key = 'spray', c, long, wide, scale
        if key not in b.made:
            x, z = wide / 2 / scale, long / scale
            P = [(-x, 0, 0), (x, 0, 0), (x, 0, z), (-x, 0, z), (0, -x, 0), (0, x, 0), (0, x, z), (0, -x, z)]
            uv, T = np.array([(1, 0), (1, 1), (0, 1), (0, 0)] * 2), np.array([(0, 1, 2), (0, 2, 3), (4, 5, 6), (4, 6, 7)])
            b.made[key] = b.m.mesh(P, T, uv[T], np.full((4, 3, 4), (*(8 / 15 * q / 255 for q in c), 8 / 15)), mask(b, 'streak'), blend)
        t = int(life * rng.uniform(.6, 1))
        way = np.array([np.cos(np.radians(turn[0])) * np.sin(np.radians(turn[1])), -np.sin(np.radians(turn[0])), np.cos(np.radians(turn[0])) * np.cos(np.radians(turn[1]))]) * reach / scale * rng.uniform(.5, 1)
        out.append(Piece(b.made[key], start + int(rng.integers(0, late + 1)), t, near=.3, r=[(0, turn)], p=[(0, tuple(np.asarray(at) / scale + way * least)), (.4 * t, tuple(np.asarray(at) / scale + way * .8)), (t, tuple(np.asarray(at) / scale + way))],
                         s=[(0, (1, 1, .2)), (.25 * t, (1, 1, rng.uniform(.6, 1))), (t, (.5, 1, .4))], c=[(0, (1, 1, 1, light)), (.6 * t, (1, 1, 1, light)), (t, (1, 1, 1, 0))]))
    return out


def flames(b, sprite, n, size, heat, spread, life, every, light=.8, scale=1., up=0., seed=1, near=.4):
    """fire that a thing that flies leaves behind: NT's film `sprite`, as left() does it"""
    rng, out = np.random.default_rng(seed), []
    for i, to in enumerate(turns(rng, n)[1]):
        w, t = size * rng.uniform(.7, 1.25), int(life * rng.uniform(.75, 1))
        mesh, cells = b.card(sprite, w / scale, w / scale, heat)
        out.append(Piece(mesh, int(i * every / n), t, face=1, near=near, p=[(0, (0, 0, 0)), (t, tuple((to * spread + (0, up, 0)) / scale))], cells=[(k * t / 16, at) for k, at in enumerate(cells)],
                         r=[(0, (0, 0, rng.uniform(0, 360))), (t, (0, 0, rng.uniform(0, 360)))], shed=(every, None), **ways(t, [(0, .7), (.3, 1.), (1, 1.3)], [(0, 0), (2 / t, light), (.6, light * .8), (1, 0)])))      # (born where the ball is a tick later: not seen at once)
    return out


def shine(b, wide, heat, way, light=1., scale=1., start=0, spin=0):
    """a star of light: white in the middle, its colour round it, solid enough to keep that over a pale floor. For what must not turn: its haze, then the light"""
    return [one(b, 'haze', wide, heat[1], way, .8 * light, scale, start, spin), one(b, 'haze', wide * .6, heat[2], way, .9 * light, scale, start, -spin),
            one(b, 'haze', wide * .33, heat[4], way, light, scale, start, near=wide)]


def seraphic(m, nt, length, part, k):
    """Kuja's star. Cast: a white ball in a dark halo, blue light round it. It flies as a blue star with four long points in a bubble of glass, thin white lines flying off it. It bursts white,
    with a spray of lines and broad blue beams, closes to a thick double ring round a blue star, with beams and twinkles, and leaves a violet-blue ring. k: what 012 shows it at"""
    b = Book(m, nt, 'nin200')
    if part == 'charge':
        w = lives(hold=(8, 14))
        return ([one(b, 'core', 1., (12, 14, 48), w, .5, k), one(b, 'haze', 1.5, DEEP[1], w, .7, k, near=.9), one(b, 'rays', 1.2, DEEP[2], w, .6, k, spin=1)] + shine(b, .75, DEEP, w, scale=k, spin=1)
                + [one(b, 'core', .5, DEEP[4], w, 1., k, near=1.2), one(b, 'needles', .9, DEEP[4], w, .8, k, spin=-2)] + cross(b, .9, DEEP[3], w, .8, k) + flicker(b, ('needles',), .3, (DEEP[4],), 6, loop=36, scale=k, reach=.9)
                + dust(b, 'holystar_03_charge', .7, k, loop=40, light=.6, sparks=12, reach=1., only=small(b, 'holystar_03_charge')))
    if part == 'shoot':
        return (shine(b, 1.9, DEEP, lives(26), scale=k) + [one(b, 'rays', 3., DEEP[4], lives(24, size=(.3, 1., 1.2)), .8, k), one(b, 'needles', 2.6, DEEP[2], lives(22), scale=k), one(b, 'flare', 3., DEEP[3], lives(24), .9, k)]
                + spray(b, 16, .7, .04, DEEP[3:], 28, scale=k, reach=2.6, seed=3) + dust(b, 'holystar_04_flash', .5, k, life=40, sparks=14, reach=2., only=small(b, 'holystar_04_flash')))
    if part == 'ball':
        w = lives(hold=(4, 14))
        return ([one(b, 'haze', 2.1, DEEP[0], w, .6, k)] + shine(b, 1.5, DEEP, w, scale=k, spin=2) + [one(b, 'needles', 1.9, DEEP[3], w, .9, k, spin=3), one(b, 'rays', 1.5, DEEP[2], w, .8, k, spin=-2), one(b, 'orb', .85, (205, 220, 245), w, .8, k, near=1.6),
                 one(b, 'flare', 2.4, DEEP[3], w, .8, k, near=1.6)] + cross(b, 1.7, DEEP[4], w, 1., k) + flicker(b, ('needles',), 1.7, DEEP[3:], 4, loop=24, light=.9, scale=k, near=1.6)
                + left(b, 'haze', 5, .16, DEEP[1:4], .7, 34, 8, scale=k) + left(b, 'needles', 3, .28, DEEP[3:], 1.1, 34, 11, scale=k, seed=4)
                + dust(b, 'holystar_00_bullet', .6, k, loop=30, light=.7, sparks=8, reach=1.2, back=1.8, only=small(b, 'holystar_00_bullet')))
    dome, late = lives(34, size=(.35, 1., 1.05)), lives(50, size=(1.15, 1., 1.12), light=((0, 0), (.15, 1.), (.6, .9), (1, 0)))
    rng = np.random.default_rng(8)
    stars = [replace(y, p=[(0, tuple(q / k for q in at))]) for i in range(9) for at in [(*rng.uniform(-3.6, 3.6, 2), 0)] for y in cross(b, round(rng.uniform(.4, .8), 1), DEEP[4], lives(int(rng.integers(16, 26))), 1., k, start=int(rng.integers(16, 44)))]
    out = ([one(b, 'haze', 5., DEEP[1], lives(64), .75, k), one(b, 'needles', 4.8, DEEP[2], lives(46, size=(.3, 1., 1.2)), 1., k, near=6.), one(b, 'rays', 4.6, DEEP[3], lives(60, size=(.3, 1., 1.15)), .9, k, near=6.), one(b, 'beams', 4.8, DEEP[2], lives(62, size=(.3, 1., 1.15)), .9, k, spin=.15, near=6.),
             one(b, 'core', 3., DEEP[4], dome, 1., k), one(b, 'haze', 3.4, DEEP[4], lives(38), 1., k), one(b, 'flare', 4.8, DEEP[4], lives(40), 1., k, near=3.6)]
            + spray(b, 34, 1.5, .06, DEEP[3:], 36, scale=k, reach=4.6, seed=3)
            + [one(b, 'dome', 2.3, DEEP[1], late, .7, k, start=20, near=3.), one(b, 'crescent', 2.3, DEEP[4], late, 1., k, start=20, near=3.2), one(b, 'ring', 2.3, DEEP[4], late, 1., k, start=20, near=3.2), one(b, 'ring', 1.95, DEEP[3], late, 1., k, start=20, near=3.2),
               one(b, 'needles', 1.6, DEEP[4], late, 1., k, start=20, spin=1, near=3.3), one(b, 'haze', 1., DEEP[4], late, .9, k, start=20, near=3.4)]
            + [one(b, 'ring', 2.5, DEEP[3], lives(37, size=(.5, 1., 1.1)), .9, k, start=36), one(b, 'haze', 2.4, VIOLET[1], lives(37), .8, k, start=36)] + stars
            + dust(b, 'holystar_02_exp', 1., k, life=70, sparks=22, reach=4.4, least=.14, only=small(b, 'holystar_02_exp')))
    return [replace(x, near=min(x.near, .3)) for x in sized(out, .6)]                  # 012's rings, which stay, go round all of it: no wider than they are, nor nearer to the camera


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
    meshes in strips of one size tear for a tick (Maker.mesh)"""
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


def crystals(b, k, way, turn=None, start=0):
    """dark splinters inside Graviga's ring, always at the same places: they drift while she holds the ball, 'turn' upright as she lets it go, and then stand still"""
    rng, out = np.random.default_rng(7), []
    for i, to in enumerate(turns(rng, 8)[1]):               # (all through the ball: it turns as it flies)
        far, tilt = to * rng.uniform(.6, .9), rng.choice((-1, 1)) * rng.uniform(35, 75)
        x = one(b, 'shard', round(rng.uniform(.2, .36), 2), ((16, 7, 26), (40, 16, 58))[i % 2], way, scale=k, start=start, at=tuple(far), near=2.3)
        x.r = [(t, (0, 0, a)) for t, a in {'drift': ((0, tilt * 1.8), (44, tilt), (x.life, tilt)), 'turn': ((0, tilt), (12, 0), (x.life, 0)), None: ((0, 0),)}[turn]]
        out.append(x)
    return out


def falls_in(x, ticks):
    """what plays until it is stopped then falls into the effect's middle, slowly at first, and is a point after `ticks`"""
    end = x.hold[1]
    at = lambda keys, end=end: [np.interp(end, [t for t, _ in keys], row) for row in np.array([np.atleast_1d(v) for _, v in keys], float).T]
    way = [(end + u * ticks, v) for u, v in ((0, 1.), (.2, .94), (.4, .74), (.58, .46), (.75, .22), (.9, .08), (1, 0.))]
    s, p, r, c = at(x.s), at(x.p), at(x.r), at(x.c)
    turn = np.subtract(r, at(x.r, end - 1))                 # degrees a tick, four times as fast in the end; what stands still goes on standing
    x.life = end + ticks
    x.s = [q for q in x.s if q[0] < end] + [(t, v * s[0]) for t, v in way]
    x.p = [q for q in x.p if q[0] < end] + [(t, tuple(v * a for a in p)) for t, v in way]
    x.r = [q for q in x.r if q[0] < end] + [(end, tuple(r)), (end + ticks / 2, tuple(r + turn * ticks * .75)), (x.life, tuple(r + turn * ticks * 2.75))]
    x.c = [q for q in x.c if q[0] < end] + [(end, tuple(c)), (end + .95 * ticks, tuple(c)), (x.life, (*c[:3], 0))]
    return x


def graviga(m, nt, length, part, k):
    """Terra's. Cast: a magenta dome with two rings, a wide streak, dust; the hand glows. As the ball leaves: a white flash, violet lightning in a black sphere, black beams and white
    rays. The ball: a thick bright ring, open below, with a small star and its long thin streak in the clear middle; violet smoke, thick black claws that bend over, thin splinters, two red bands and white dust round it. As large as 012's. Stopped, all of it falls
    into one point, which goes out in a long thin streak. 012 starts HIT at each of its many hits, while the ball is there: only light, or one sees several balls"""
    b, dark, two = Book(m, nt, 'cmn000'), (16, 7, 26), tuple(('bolt', i, VIOLET) for i in range(2))
    hits = small(b, 'magic_graviga_a_02_hit')
    if part == 'cast':
        w = lives(48, size=(.3, 1., 1.12))
        return ([one(b, 'dome', 1.5, PINK[1], w, .9, k), one(b, 'crescent', 1.35, PINK[2], w, 1., k, start=3), one(b, 'crescent', 1.05, PINK[3], w, .9, k, start=8, spin=1.), one(b, 'flare', 2.4, PINK[3], lives(44), 1., k, start=2, near=1.7)]
                + shine(b, .9, PINK, lives(40), .8, k) + [one(b, 'haze', 1.1, PINK[1], lives(length - 40), .55, k, start=30), one(b, 'flare', 1.3, PINK[2], lives(length - 44), .7, k, start=34, near=1.4)]
                + swarm(b, 'puff', 7, .5, ((120, 104, 96), (150, 132, 118)), 1.2, life=50, light=.4, scale=k, up=-.7, start=2, seed=5)
                + dust(b, 'magic_graviga_a_00_shoot', .4, k, life=70, sparks=16, reach=1.8, up=.6, only=small(b, 'magic_graviga_a_00_shoot')))
    if part == 'hand':
        return shine(b, .42, PINK, lives(hold=(3, 6)), scale=k, spin=2) + [one(b, 'needles', .5, PINK[3], lives(hold=(3, 6)), .9, k, spin=4), one(b, 'flare', .6, PINK[3], lives(hold=(3, 6)), .8, k, near=.7)]
    if part == 'ball':
        grow = length > 100
        w = lambda v: dict(life=8, hold=(4, 6), s=[(0, 1.)], c=[(0, (1, 1, 1, 0)), (2, (1, 1, 1, v)), (8, (1, 1, 1, v))])
        if grow:                                            # small at first, as wide as 012's when that is
            w = lambda v: dict(life=116, hold=(110, 112), s=[(0, .1), (24, .2), (52, .24), (104, 1.04), (110, 1.), (112, 1.), (116, 1.)], c=[(t, (1, 1, 1, v * x)) for t, x in ((0, 0), (20, 0), (30, 1), (112, 1), (116, 0))])  # (gone at once: the ball that flies is there)
        R = 1.32
        out = [one(b, 'well', 2 * R, (112, 62, 178), w, .55, k, spin=.6, near=1.65), one(b, 'claws', 2.15 * R, dark, w, 1., k, spin=.7, near=1.7), one(b, 'claws', 1.65 * R, (44, 18, 74), w, .7, k, spin=.35, near=1.72), one(b, 'thorns', 2 * R, (74, 34, 118), w, .7, k, spin=-.2, near=1.75), one(b, 'ribbons', 1.7 * R, (205, 38, 62), w, .7, k, spin=.4, near=1.8),
               one(b, 'haze', 1.7 * R, PINK[2], w, .35, k, near=1.85), one(b, 'crescent', R, PINK[2], w, 1., k, near=2.2), one(b, 'crescent', .985 * R, PINK[4], w, 1., k, near=2.25),
               one(b, 'haze', .7, (190, 175, 255), w, .7, k, near=2.3), one(b, 'needles', .75, PINK[4], w, .9, k, spin=-2, near=2.3), one(b, 'flare', 2.5, PINK[2], w, .9, k, near=2.35), one(b, 'flare', 1.9, PINK[4], w, 1., k, near=2.4), one(b, 'haze', .34, PINK[4], w, 1., k, near=2.45)]
        out += [one(b, 'specks', 1.7 * R, PINK[4], w, .8, k, spin=.5, near=2.3)] + crystals(b, k, lives(hold=(44 if grow else 14, 4)), 'drift' if grow else 'turn', 80 * grow) 
        if not grow:
            out = [falls_in(x, 38) for x in out]
            for i, to in enumerate(turns(np.random.default_rng(5), 12)[1]):                                   # motes it draws in
                a, t = 6 + 2 * (i % 5), 24
                x = one(b, 'needles' if i % 3 else 'haze', .16, PINK[2 + i % 3], lives(20), 1., k, near=2.3)
                x.life, x.hold, x.s = 40, (3, 5), [(0, 1.)]
                x.p = [(0, tuple(2.7 * to / k)), (a, tuple(2.7 * to / k)), (a + .6 * t, tuple(1.7 * to / k)), (a + t, (0, 0, 0))]
                x.c = [(at, (*x.c[0][1][:3], v)) for at, v in ((0, 0), (a, 0), (a + 5, 1), (a + t - 1, 1), (a + t, 0))]
                out.append(x)
            for kind, wide, colour in (('haze', .6, PINK[2]), ('flare', 3.4, PINK[3]), ('flare', 2.6, PINK[4]), ('haze', .35, PINK[4])):      # the point goes out
                x = one(b, kind, wide, colour, lives(20), 1., k, near=2.4)
                x.life, x.hold, x.s = 55, (3, 5), [(t, (v, v * (.5 if kind == 'flare' else 1), v)) for t, v in ((0, .3), (42, .3), (47, 1.), (55, .8))]
                x.c = [(at, (*x.c[0][1][:3], v)) for at, v in ((0, 0), (32, 0), (37, 1), (49, .9), (55, 0))]
                out.append(x)
        out += flicker(b, two, .9, (WHITE,), 2, loop=40 if grow else 16, light=.7, start=90 * grow, scale=k, near=2.3)
        if grow:                                            # as it is thrown
            burst = lives(26, size=(.3, 1., 1.15))
            out += sized(once([one(b, 'beams', 4.6, dark, lives(28, size=(.25, 1., 1.2)), 1., k, near=2.4), one(b, 'core', 2.6, dark, burst, .95, k, near=2.6), one(b, 'dome', 2.5, VIOLET[1], burst, 1., k, near=2.7),
                         one(b, 'needles', 3.6, PINK[4], lives(20, size=(.3, 1., 1.2)), .8, k, near=2.9)] + [one(b, kind, 2.3, WHITE, lives(24, size=(.5, 1., 1.1)), 1., k, near=2.8, spin=s) for kind, s in zip(two, (1, -2))]
                        + shine(b, 2., VIOLET, lives(18), 1., k) + [replace(x, r=[(0, (0, 0, a))]) for a in (45, -45) for x in [one(b, 'flare', 4.2, PINK[4], lives(22), 1., k, near=3.2)]]), .72)
        return out
    if part == 'wall':                                      # where the ball comes to rest and falls in
        return swarm(b, 'puff', 6, .4, (VIOLET[0], (40, 14, 60)), 1.4, life=length - 6, light=.5, scale=k, up=.4, seed=3) + dust(b, 'magic_graviga_a_02_hit', .8, k, life=length - 6, sparks=12, reach=1.8, least=.1, only=hits)
    blue = (150, 165, 255)
    return ([one(b, 'haze', 1.3, blue, lives(26), .7, k, near=2.6), one(b, 'haze', .7, PINK[4], lives(20), 1., k, near=2.7), one(b, 'needles', 1.5, PINK[4], lives(22, size=(.3, 1., 1.2)), .9, k, near=2.7), one(b, 'flare', 1.8, PINK[4], lives(24), .9, k, near=2.8)]
            + flicker(b, two, 1.1, (WHITE,), 1, life=20, scale=k, near=2.7) + dust(b, 'magic_graviga_a_02_hit', .6, k, life=length - 6, sparks=10, reach=1.8, least=.1, only=hits))


PEARL = (110, 120, 165), (165, 175, 220), (205, 212, 245), (235, 239, 255), (255, 255, 255)


def holy(m, nt, length, part, k=1.):
    """Terra's. Cast: a pink disc with a ring and a wide streak round her. Each launch: a blue-white burst with a large cross, thin lines, a thin ring and small stars. A pearl of glass,
    sparks left behind, and (BANDS) a white tail that follows the way it flew; it breaks in blue-white light, white splinters and a spray"""
    b = Book(m, nt, 'cmn000')
    if part == 'cast':
        w = lives(52, size=(.4, 1., 1.08))
        return ([one(b, 'dome', 1.3, PINK[2], w, .8, k), one(b, 'haze', 1.2, PINK[2], w, .6, k), one(b, 'ring', 1.3, PINK[3], w, 1., k), one(b, 'ring', 1.55, PINK[2], lives(44, size=(.3, 1., 1.2)), .5, k, start=6),
                 one(b, 'flare', 2.6, PINK[3], lives(50), 1., k, near=1.6), one(b, 'flare', 1.4, PINK[4], lives(46), 1., k, near=1.65)]
                + dust(b, 'magic_holy_a_00_shoot', .4, k, life=50, sparks=16, reach=1.6, only=small(b, 'magic_holy_a_00_shoot')))
    if part == 'shot':
        t, blue = min(length - 4, 30), (150, 180, 255)
        lines = [one(b, 'flare', w, PEARL[3], lives(t - 4), .9, k, start=1 + i % 3, at=at, near=1.) for i, (w, at) in enumerate(((.8, (.2, .62, 0)), (.65, (-.3, -.55, 0)), (.9, (.1, -.75, 0)), (.5, (-.2, .4, 0))))]
        stars = [x for i, at in enumerate(((.9, .5, 0), (-.8, .75, 0), (.7, -.6, 0), (-1., -.3, 0), (.2, 1.05, 0))) for x in [replace(y, p=[(0, tuple(q / k for q in at))]) for y in cross(b, .22, PEARL[4], lives(t - 6), 1., k, start=2 + i)]]
        return (shine(b, .95, (blue, blue, PEARL[2], PEARL[3], PEARL[4]), lives(t), scale=k) + cross(b, 1.9, blue, lives(t), .9, k) + cross(b, 1.5, PEARL[4], lives(t), 1., k, near=1.3) + [one(b, 'ring', 1., PEARL[4], lives(t, size=(.3, 1., 1.3)), 1., k), one(b, 'needles', .9, PEARL[4], lives(t - 8), .9, k)]
                + lines + stars)
    if part == 'ball':
        w = lives(hold=(3, 8))
        return ([one(b, 'haze', .75, PEARL[1], w, .6, k), one(b, 'dome', .4, PEARL[2], w, 1., k), one(b, 'orb', .4, PEARL[4], w, 1., k), one(b, 'haze', .34, PEARL[4], w, 1., k, near=.6), one(b, 'needles', .6, PEARL[3], w, .6, k, spin=3)]
                + left(b, 'haze', 8, .075, PEARL[2:], .55, 60, 8, scale=k) + left(b, 'needles', 2, .16, PEARL[3:], .4, 40, 14, scale=k, seed=4))
    t, blue = length - 6, (165, 195, 255)
    return ([one(b, 'haze', 2.2, blue, lives(t), .75, k), one(b, 'rays', 2.1, PEARL[2], lives(int(t * .8), size=(.3, 1., 1.15)), .8, k), one(b, 'needles', 3., PEARL[3], lives(int(t * .8), size=(.3, 1., 1.2)), 1., k, near=2.8),
             one(b, 'haze', 1.5, PEARL[4], lives(int(t * .7)), 1., k), one(b, 'dome', 1.3, blue, lives(int(t * .9), size=(.3, .95, 1.1)), .8, k, near=2.4), one(b, 'ring', 1.5, PEARL[3], lives(int(t * .8), size=(.2, .9, 1.25)), .9, k)]
            + spray(b, 26, 1.1, .11, (PEARL[4], PEARL[3], blue), t, scale=k, reach=2., seed=3) + swarm(b, 'shard', 16, .3, (PEARL[4], PEARL[3], blue), 2., life=t, scale=k, up=-.4, seed=5, least=.4) + swarm(b, 'puff', 6, .55, (PEARL[4], PEARL[2]), 1.5, life=t, light=.55, scale=k, up=.4, seed=9)
            + dust(b, 'magic_holy_a_02_hit', .8, k, life=t, sparks=24, reach=2.6, least=.1, only=small(b, 'magic_holy_a_02_hit')))


LAVA = 174, ((90, 10, 4), (215, 48, 10), (250, 100, 22), (255, 160, 45), (255, 225, 130)), 1


def sized(pieces, by):
    """the same pieces, so many times as large"""
    grow = lambda v: tuple(by * x for x in v) if isinstance(v, (tuple, list)) else by * v
    return [replace(x, s=[(t, grow(v)) for t, v in x.s or [(0, 1.)]], p=[(t, grow(v)) for t, v in x.p or [(0, (0, 0, 0))]]) for x in pieces]


def fire(b):
    """NT's film of fire: that of its Flare"""
    return next(s for s in Book(b.m, b.nt, 'two200').sprites('flarered_01_bullet') if len(s.cells) > 7)


def cooled(x):
    """fire that goes red as it goes out"""
    x.c = [(t, (1, 1 - .5 * max(0, t / x.life - .3), 1 - .8 * max(0, t / x.life - .3), v[3])) for t, v in x.c]
    return x


def meltdown_cast(m, nt, length, k=.5):
    """Terra: a violet and white flash with a very wide streak and dark red smoke, then her hands gather fire. It grows with 012's hold: let go before tick 90 it is the first of three sizes, before 144 the second; at 144 the third goes off"""
    b, w = Book(m, nt, 'two200'), lives(hold=(10, 14))
    films = [i for i, s in enumerate(b.sprites('flarered_00_shoot')) if len(s.cells) > 7]
    out = once(shine(b, 1.1, VIOLET, lives(34), 1., k) + [one(b, 'flare', 3.2, VIOLET[2], lives(40), 1., k, near=2.2), one(b, 'flare', 2.4, VIOLET[4], lives(34), 1., k, near=2.3), one(b, 'dome', 1.4, (96, 60, 110), lives(30, size=(.2, .9, 1.2)), .6, k), one(b, 'needles', 1.3, VIOLET[3], lives(30), .9, k)]
               + swarm(b, 'puff', 10, .6, ((70, 16, 24), (110, 24, 30), (44, 14, 30)), 1.3, life=48, light=.6, scale=k, up=.4, seed=3) + swarm(b, 'haze', 9, .07, VIOLET[2:], 2.2, life=46, scale=k, up=.4, seed=8))
    out += ([one(b, 'haze', 1., RED[0], w, .65, k, start=8), one(b, 'haze', .55, RED[2], w, .8, k, start=8, spin=1), one(b, 'needles', .8, RED[3], w, .8, k, start=8, spin=1.5)]
            + dust(b, 'flarered_00_shoot', .4, k, start=8, loop=36, flames=5, reach=.6, up=.6, only=films, heat=RED, fire=.8) + dust(b, 'flarered_00_shoot', .5, k, start=8, loop=40, sparks=8, reach=1.2, up=.8, only=small(b, 'flarered_00_shoot')))
    for i, (at, wide) in enumerate(((90, 1.), (128, 1.45))):
        out += once([one(b, 'crescent', 1. * wide, RED[3], lives(24, size=(1.3, .8, .2)), 1., k, start=at), one(b, 'haze', 1.7 * wide, RED[2], lives(20), .8, k, start=at)])
        out += ([one(b, 'haze', 1.5 * wide, RED[0], w, .55, k, start=at + 6), one(b, 'needles', 1.3 * wide, RED[2 + i], w, .7, k, start=at + 6, spin=-1.5 - i), one(b, 'specks', 1.5 * wide, RED[3], w, 1., k, start=at + 6, spin=1. + i)]
                + dust(b, 'flarered_00_shoot', .55 * wide, k, start=at + 6, loop=36, flames=4 + 2 * i, reach=1. * wide, up=.8, only=films, heat=RED, fire=.8, seed=4 + i))
    return out


def meltdown_shot(m, nt, length, k=2.5):
    """the blast as the ball leaves her: a yellow sun with orange rays, white fire, golden bands that run out. (Its cloud of fire is the ball's, which is larger the longer one holds)"""
    b, t = Book(m, nt, 'cmn000'), length - 4
    return ([one(b, 'rays', 4.4, RED[2], lives(int(t * .7), size=(.3, 1., 1.25)), 1., k), one(b, 'haze', 3.8, (255, 150, 40), lives(int(t * .8)), .9, k), one(b, 'haze', 2.6, (255, 214, 90), lives(int(t * .7)), 1., k, near=3.), one(b, 'core', 1.5, (255, 252, 235), lives(int(t * .55)), 1., k, near=3.2)]
            + [one(b, 'crescent', 2.6 + .5 * i, GOLD[2 - i % 2], lives(26, size=(.25, .85, 1.35)), 1., k, start=4 + 3 * i, near=3.3) for i in range(3)] + spray(b, 26, 1.6, .1, (GOLD[3], RED[3]), t, scale=k, reach=3., seed=2) + [one(b, 'specks', 2.6, RED[4], lives(t - 4, size=(.2, 1., 1.3)), 1., k, start=4, near=3.4)])


def meltdown(m, nt, length, k=.42):
    """the ball: dark fire in a bright orange ring, with a tail of light, fire and embers it leaves behind; and, where it left her, the cloud of lava fire with hundreds of embers that lingers"""
    b, w, flame = Book(m, nt, 'cmn000'), lives(hold=(4, 14)), fire(Book(m, nt, 'cmn000'))
    two = Book(m, nt, 'two200')
    cloud = [cooled(x) for x in (one(b, LAVA, 2.4, WHITE, lives(62, size=(.35, 1., 1.12), light=((0, .2), (.1, 1.), (.45, .95), (1, 0))), 1., 1., near=1.6), one(b, LAVA, 1.8, WHITE, lives(54, size=(.35, 1., 1.3), light=((0, .2), (.1, 1.), (.45, .9), (1, 0))), 1., 1., near=1.8, spin=1.5))] + [
             one(b, 'puff', 2.5, (150, 26, 12), lives(66, size=(.4, 1., 1.15)), .6, 1., near=1.4)]
    cloud += [one(b, 'specks', 2. + .35 * i, RED[2 + i % 3], lives(74 - 6 * i, size=(.2, .85, 1.25)), 1., 1., near=2., spin=(-1) ** i * .5) for i in range(4)]
    cloud = sized(cloud, .5)                                # no larger than 012's blast
    for x in cloud:
        x.shed = 200, 3                                     # one of each, left where the ball was born
    out = flare(m, nt, length, 'red', k)
    out += [one(two, 'crescent', 1.35 * k, RED[3], w, 1., spin=5, near=2.3), one(two, 'ring', 1.35 * k, RED[4], w, 1., near=2.35)]
    return (out + cloud + tail(b, .5, 2.6, RED, film=321) + flames(two, flame, 7, .55, RED, .2, 46, 10, up=.2) + left(b, 'specks', 3, .5, RED[2:], .2, 50, 12, up=.2) + left(b, 'haze', 5, .07, RED[2:], .5, 54, 10, up=.3, seed=6))


def meltdown_burst(m, nt, length, k, close):
    """Flare's red blast, with rays that shoot up, golden bands, lava fire that goes on burning, and embers"""
    b, t = Book(m, nt, 'cmn000'), length - 6
    return (flare_burst(m, nt, length, 'red', k, close)[3:] + [one(b, 'haze', 3.2, RED[4], lives(18), 1., 1 / k, near=3.3), cooled(one(b, LAVA, 2.6, WHITE, lives(t, size=(.4, 1., 1.2)), .95, 1 / k, start=3, near=3.4)), one(b, 'rays', 6.5, RED[2], lives(int(t * .6), size=(.3, 1., 1.25)), .9, 1 / k, near=3.2)]
            + [one(b, 'crescent', 3. + .5 * i, GOLD[2], lives(26, size=(.2, .9, 1.25)), .9, 1 / k, start=2 + 3 * i, near=3.5) for i in range(2)] + [one(b, 'specks', 3.4 + .6 * i, RED[2 + i], lives(t - 3 * i, size=(.2, .9, 1.25)), 1., 1 / k, near=3.6, spin=(-1) ** i * .4) for i in range(3)]
            + spray(b, 22, 2.2, .14, (RED[3], RED[2], GOLD[3]), int(t * .7), scale=1 / k, reach=3.6, up=75, seed=4))


def lying(b, pictures, colour, way, light=1., scale=1., spin=0, late=8):
    """NT's drawn circles flat on the floor, each solid in `colour`; pictures: (number, m from its middle to its edge, (x, z) m). Each comes `late` ticks after the one before, as in NT"""
    out = []
    for i, (n, wide, (x, z)) in enumerate(pictures):
        w = way(light)
        w['c'] = [(t, (*(c / 255 for c in colour), v[3])) for t, v in w['c']]
        out.append(Piece(b.m.card(b.picture(n, ALPHA, 256), wide / scale, wide / scale, blend=ALPHA, flat=True), late * i, near=.3, p=[(0, (x / scale, .05 / scale, z / scale))],
                         r=[(0, (0, 0, 0)), (w['life'], (0, spin * (1 if i % 2 else -1) * w['life'], 0))], **w))
    return out


GREEN = (20, 120, 50), (50, 190, 95), (110, 235, 150), (190, 255, 210), (250, 255, 250)


SIGNS = dict(signs=((127, 2.6, (0, 0)), (128, 1., (2.3, .9)), (131, 1., (-2.1, 1.3)), (129, 1.1, (.5, -2.5))),                 # NT's pictures: one large circle under her, small ones round it
             circle=((127, 3.6, (0, 0)), (131, 1.6, (0, 0)), (128, 1.2, (3.2, 1.6)), (130, 1.2, (-3.3, 1.)), (129, 1.3, (-.6, 3.6))))


def rods(b, k, n=5, reach=1.6, long=5., above=2.5, every=8, ticks=26, seed=2):
    """long green rods of light that shoot up out of the floor round her one after another, each leaning outward, a ball of light at its head and a star where it came out"""
    rng, out, loop = np.random.default_rng(seed), [], every * (n - 1) + ticks + 8               # (its last six ticks, unseen: back to where it began, or each turn begins higher)
    haze, U = mask(b, 'haze'), np.array([(0, 0), (1, 0), (1, 1), (0, 1)], float)
    T = np.array([(0, 1, 2), (0, 2, 3), (4, 5, 6), (4, 6, 7)])

    def piece(mesh, p, colour, light, t, near, face=1):
        c = [(0, 0.), (t, 0.), (t + 3, light), (t + ticks - 9, light), (t + ticks, 0.), (loop + 8, 0.)]
        return Piece(mesh, 0, loop + 8, p=p, c=[(u, (*(q / 255 for q in colour), v)) for u, v in c], face=face, near=near, hold=(1, loop))
    for i in range(n):
        a, lean, t = 2 * np.pi * (2 * i + rng.uniform(-.3, .3)) / n, np.radians(rng.uniform(9, 17)), 1 + every * i          # (2 * i: the next comes up on her other side)
        out_, up = np.array([np.cos(a), 0, np.sin(a)]), np.array([0, 1., 0])
        d, side, foot = np.sin(lean) * out_ + np.cos(lean) * up, np.array([-np.sin(a), 0, np.cos(a)]), reach * out_
        flows = lambda at: [(0, tuple((foot + at * d) / k)), (t, tuple((foot + at * d) / k)), (t + ticks, tuple((foot + (at + long + above) * d) / k)), (loop - 6, tuple((foot + (at + long + above) * d) / k)), (loop, tuple((foot + at * d) / k))]
        for wide, colour, light in ((.17, GREEN[1], .8), (.07, GREEN[3], .97)):
            P = np.array([(x * w * wide + y * long / 2 * d) / k for w in (side, np.cross(d, side)) for x, y in ((-1, 1), (1, 1), (1, -1), (-1, -1))])
            mesh = b.m.mesh(P, T, np.vstack([U, U])[T], np.full((4, 3, 4), 8 / 15), haze, ALPHA)
            out.append(piece(mesh, flows(-long / 2), colour, light, t, 0, face=0))
        for wide, colour, light, near in ((.7, GREEN[1], .75, .3), (.4, GREEN[2], .9, .35), (.22, GREEN[4], 1., .4)):
            out.append(piece(one(b, 'haze', wide, colour, lives(20), 1., k).mesh, flows(-.3), colour, light, t, near))
        still = tuple((foot + (0, .1, 0)) / k)
        out.append(piece(one(b, 'flare', .8, GREEN[3], lives(20), 1., k).mesh, [(0, still)], GREEN[3], .9, t, .5))
    return out


def column(b, wide, high, foot=0.):
    """an upright band `wide` m to each side and `high` m up from the floor, as strong all the way and fading out over its last quarter (and over its lowest part `foot`)"""
    rows = ((0, 0), (foot, .5), (.75, .5), (1, 0)) if foot else ((0, .5), (.75, .5), (1, 0))
    P = np.array([(x * wide, y * high, 0) for y, _ in rows for x in (-1, 1)])
    uv = np.array([(x, v) for _, v in rows for x in (0, 1)], float)
    T = np.array([t for i in range(0, 2 * len(rows) - 2, 2) for t in ((i, i + 1, i + 3), (i, i + 3, i + 2))])
    return b.m.mesh(P, T, uv[T], np.full((len(T), 3, 4), 8 / 15), mask(b, 'haze'), ALPHA)


def apocalypse(m, nt, length, part, k):
    """Ultimecia's: a crimson dome with a wide blue, white and red streak; circles of green signs round her on the floor, green rods of light that shoot up out of it; then the signs turn
    yellow and a green pillar with a white-gold core rises in a spray of golden sparks, and golden and green dust comes down. 012's ring on the floor stays"""
    b = Book(m, nt, 'eht200')
    if part == 'finger':
        w = lives(hold=(8, 10))
        return shine(b, .55, GREEN, w, scale=k, spin=1) + cross(b, 1.3, GREEN[3], w, 1., k) + left(b, 'haze', 4, .08, GREEN[2:], .5, 24, 8, scale=k)
    if part in ('circle', 'signs'):
        wide, w = (3.6, lives(hold=(12, 14))) if part == 'signs' else (7., lives(hold=(8, 14)))
        floor = b.m.card(mask(b, 'haze'), .5 * wide / k, .5 * wide / k, colour=[(*(8 / 15 * x / 255 for x in GREEN[1]), 8 / 15)] * 4, blend=ALPHA, flat=True)
        out = [Piece(floor, 0, near=.2, **w(.7))] + lying(b, SIGNS[part], (70, 255, 95), w, 1., k, .8)
        if part == 'signs':
            heat, up = CRIMSON, dict(scale=k, at=(0, 1., 0))
            out += once([one(b, 'dome', 2.7, (226, 16, 70), lives(34, size=(.25, 1., 1.25)), 1., **up), one(b, 'haze', 3., (214, 14, 60), lives(32), .85, **up), one(b, 'crescent', 1.5, (255, 140, 190), lives(26, size=(.3, 1., 1.2)), .8, spin=6, **up),
                         one(b, 'flare', 5.4, (255, 255, 255), lives(36), 1., near=3.4, **up)] + [replace(one(b, 'half', 4.6, c, lives(38), 1., k, at=(0, 1., 0), near=3.5), r=[(0, (0, 0, a))]) for c, a in (((74, 70, 255), 180), ((255, 40, 40), 0))]
                        + spray(b, 8, 2., .12, ((120, 90, 255), (255, 60, 90)), 34, .8, k, at=(0, 1., 0), reach=2.4, up=80) + shine(b, 1.2, GREEN, lives(26), 1., k, start=12))
            out += rods(b, k)
        return out
    t = length - 8
    if part == 'pillar':
        out, grow = [], ((0, 0), (.08, 1.), (.5, .9), (1, 0))
        for wide, heat, light, near in ((1.9, GREEN[1], .85, .4), (1.1, GREEN[2], .95, .6), (.8, GOLD[3], .9, .7), (.4, GREEN[4], 1., .8)):
            w = ways(46, [(0, .3), (.15, 1.), (1, 1.03)], [(x, light * v) for x, v in grow])
            w['c'] = [(x, (*(q / 255 for q in heat), v[3])) for x, v in w['c']]
            out.append(Piece(column(b, wide / k, 20. / k), 6, 46, face=2, near=near, **w))                                    # 20 m: as high as 012's, which hits up there
        for wide, high, heat in ((1., 1.9, GOLD[3]), (.6, 1.6, GOLD[4])):                                                     # the core that shoots up out of it
            card = b.m.card(mask(b, 'haze'), wide / k, high / k, blend=ALPHA)
            out.append(Piece(card, 6, 62, face=2, near=1.2, p=[(0, (0, .8 / k, 0)), (16, (0, 1.6 / k, 0)), (62, (0, 18. / k, 0))], s=[(0, .4), (6, 1.2), (30, 1.), (62, .6)], c=[(0, (*(q / 255 for q in heat), 0)), (4, (*(q / 255 for q in heat), 1)), (48, (*(q / 255 for q in heat), 1)), (62, (*(q / 255 for q in heat), 0))]))
        return (out + shine(b, 2.4, GOLD, lives(34), scale=k, start=6) + [one(b, 'needles', 4.4, GOLD[3], lives(30, size=(.3, 1., 1.25)), 1., k, start=6), one(b, 'haze', 3., GREEN[1], lives(50), .55, k, start=6)]
                + lying(b, SIGNS['circle'], (255, 232, 60), lives(50), 1., k, .8, 4) + spray(b, 44, 1.5, .07, (GOLD[3], GOLD[2], GOLD[4]), 40, scale=k, start=6, at=(0, .8, 0), reach=3.4, up=85, seed=3, late=14)
                + swarm(b, 'haze', 22, .07, (GOLD[3], GREEN[2], GREEN[3]), 1.8, life=t - 34, scale=k, start=30, up=-1.4, seed=6, near=.6) + dust(b, 'apocalypse_02_exp', .8, k, start=6, life=t - 6, sparks=22, reach=4., up=1.2, least=.12, only=small(b, 'apocalypse_02_exp')))
    return ([one(b, 'needles', 3., GOLD[3], lives(int(t * .7), size=(.3, 1., 1.2)), 1., k)] + shine(b, 1.8, GREEN, lives(int(t * .7)), scale=k) + [one(b, 'haze', 1., GOLD[4], lives(int(t * .5)), 1., k, near=2.2)]
            + spray(b, 20, 1.2, .07, (GOLD[3], GREEN[3]), int(t * .7), scale=k, reach=2.4, seed=5) + dust(b, 'apocalypse_02_exp', .8, k, life=t, sparks=16, reach=3., least=.1, only=small(b, 'apocalypse_02_exp')))


def beam(b, wide, long, colour, way, light=1., scale=1., start=0, near=.3):
    """a beam from the middle `long` m along y, `wide` m to each side: three sheets through its axis"""
    w = way(light)
    w['c'] = [(t, (*(q / 255 for q in colour), v[3])) for t, v in w['c']]
    w['s'] = [(t, (v, 1., v)) for t, v in w['s']]
    return [Piece(column(b, wide / scale, long / scale), start, near=near, r=[(0, (0, a, 0))], **w) for a in (0, 60, 120)]


def delta(m, nt, length, part, k=1.):
    """Exdeath's. A teal flash with a wide blue streak, two white squares and thin rings that turn, round them NT's golden seal with its pointed rim, upright before him; out of its middle a white-blue
    burst and the beam (012 turns the effect: y is ahead of him here)"""
    b = Book(m, nt, 'fiv200')
    if part == 'cast':
        t, out = length - 6, []
        circle = b.draws('delta_00_circle')
        big, d = 2.4, circle[3]                             # (as wide as 012's)
        layers = [(b.mesh(d.meshes[0], d.picture, tuple(8 / 15 * c for c in (255, 218, 140)), tuple(big * 2 / 3.8 * x / 100 / k for x in d.size), ALPHA, axes=(0, 2, 1)), WHITE, 8, 50, .1, 1.)]
        for kind, wide, colour, start, spin, near, light in (('haze', 1.5, (190, 180, 255), 10, 0, .06, .3), ('target', 1.05, (226, 214, 255), 8, 0, .14, 1.), ('square', 1.85, (222, 228, 255), 0, -170, .16, 1.),
                                                             ('square', 1.85, (190, 196, 255), 3, 130, .15, .95), ('square', 1., (255, 236, 250), 6, 220, .18, .95), ('haze', .5, (255, 120, 130), 12, 0, .2, .8)):
            layers.append((b.m.card(mask(b, kind), wide * big / 1.75 / k, wide * big / 1.75 / k, blend=ALPHA, flat=True), colour, start, spin, near, light))
        for mesh, colour, start, spin, near, light in layers:
            life = t - start
            way = ways(life, [(0, .3), (.1, 1.08), (.16, 1.), (.9, 1.02), (1, 1.1)], [(0, 0), (.08, light), (.88, light), (1, 0)], tuple(c / 255 for c in colour))
            out.append(Piece(mesh, start, life, near=near, r=[(0, (0, 0, 0)), (life, (0, spin, 0))], **way))
        return (out + [one(b, 'haze', 2.6, CYAN[2], lives(30, size=(.4, 1., 1.2)), .8, k), one(b, 'haze', 1.1, CYAN[4], lives(20), .9, k), one(b, 'flare', 5., DEEP[2], lives(34), 1., k, near=1.5), one(b, 'flare', 3., WHITE, lives(28), 1., k, near=1.6),
                       one(b, 'haze', .7, (215, 200, 255), lives(t - 10), .6, k, start=8, near=.3)] + [x for side in (-1.3, 1.3) for x in flicker(b, BOLT, 1.3, (WHITE,), 2, life=26, scale=k, at=(side, 0, 0), reach=.3, seed=int(side + 3))])
    t = length - 4
    w = lives(t - 6, size=(.3, 1., .5), light=((0, 0), (.06, 1.), (.6, 1.), (1, 0)))
    out = beam(b, 1.3, 5., DEEP[1], w, .55, k) + beam(b, .75, 5., DEEP[2], w, .8, k, near=.4) + beam(b, .38, 5., WHITE, w, 1., k, near=.5)
    out += shine(b, 2.4, DEEP, lives(int(t * .7)), scale=k) + [one(b, 'haze', 2., WHITE, lives(int(t * .6), size=(.3, 1., 1.1)), 1., k, near=1.5), one(b, 'core', 1.15, WHITE, lives(int(t * .6), size=(.3, 1., 1.1)), 1., k, near=1.6), one(b, 'haze', 2.4, DEEP[3], lives(int(t * .6)), .9, k), one(b, 'needles', 3.6, DEEP[3], lives(int(t * .6), size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 5., DEEP[3], lives(int(t * .7)), 1., k, near=2.)]
    rng = np.random.default_rng(3)                      # sparks that fly along with it
    for i in range(22):
        x = one(b, 'haze', round(rng.uniform(.06, .14), 2), (DEEP[3], DEEP[4], GOLD[3])[i % 3], lives(int(rng.uniform(.4, .7) * t)), 1., k, start=int(rng.uniform(0, .3) * t), near=.4)
        a, far = rng.uniform(0, 7), rng.uniform(.3, 1.1)
        x.p = [(0, (0, .3 / k, 0)), (x.life, (far * np.cos(a) / k, rng.uniform(2.5, 5) / k, far * np.sin(a) / k))]
        out.append(x)
    return out + spray(b, 18, 1.5, .09, (GOLD[3], GOLD[4], WHITE), int(t * .7), scale=k, reach=2.2, seed=6)


ROSE = (200, 40, 70), (245, 95, 105), (255, 150, 140), (255, 205, 180), (255, 250, 240)


def pillars(b, places, high, life, k, late=0, seed=1, heats=((ROSE[1], ROSE[3], WHITE), (ORANGE[1], ROSE[3], WHITE))):
    """upright pillars of light, in turn in the colours `heats` (edge, inside, core), that shoot up at `places` ((x, z, how wide) m)"""
    rng, out = np.random.default_rng(seed), []
    for i, (x, z, wide) in enumerate(places):
        t, tall, start = int(life * rng.uniform(.75, 1)), high * rng.uniform(.65, 1), int(late * i / len(places))
        wide = 2.4 * wide                                   # (a haze is seen over half of its width)
        for w, colour, light, near in zip((wide, wide * .5, wide * .22), heats[i % len(heats)], (.75, .9, 1.), (.3, .36, .42)):
            c = tuple(q / 255 for q in colour)
            out.append(Piece(column(b, w / k, tall / k), start, t, face=2, near=near, p=[(0, (x / k, 0, z / k))], s=[(0, (.5, .1, 1)), (.18 * t, (1, 1, 1)), (t, (.35, 1.1, 1))],
                             c=[(0, (*c, 0)), (.08 * t, (*c, light)), (.5 * t, (*c, light * .9)), (t, (*c, 0))]))
    return out


def curtain(b, wide, high, colour, life, k, light=1., start=0, spin=20):
    """NT's round curtain of upright shafts of light, `wide` m across and `high` m up from the floor"""
    d = b.draws('hyperdrive_00_bullet')[13]
    P, T = b.points(d.meshes[0])
    P = P[np.unique(T)]
    box, foot = np.ptp(P, 0), (P.max(0) + P.min(0)) / 2 * (1, 0, 1) + P.min(0) * (0, 1, 0)
    mesh = b.mesh(d.meshes[0], d.picture, tuple(8 / 15 * c for c in colour), (wide / box[0] / k, high / box[1] / k, wide / box[2] / k), ALPHA, middle=tuple(foot))
    return Piece(mesh, start, life, near=.5, r=[(0, (0, 0, 0)), (life, (0, spin, 0))], **ways(life, [(0, (.5, .2, .5)), (.15, (1, 1, 1)), (1, (1.15, 1.1, 1.15))], [(0, 0), (.1, light), (.55, light), (1, 0)]))


def shafts(b, high, life, k, light=.9, start=0, spin=14, at=(0, 0, 0)):
    """NT's own beams of Hyperdrive, standing in one another, `high` m up from the floor: rose outside, white-gold inside"""
    out = []
    for i, colour in ((5, ROSE[3]), (4, GOLD[3]), (3, GOLD[4]), (2, WHITE)):
        d = b.draws('hyperdrive_00_bullet')[i]
        mesh = b.mesh(d.meshes[0], d.picture, tuple(8 / 15 * c for c in colour), tuple(high / 12 * x / 100 / k for x in d.size), ALPHA)      # (the tallest is 12 m in NT)
        out.append(Piece(mesh, start + i % 3, life - 3, near=.3 + .03 * len(out), p=[(0, tuple(v / k for v in at))], r=[(0, (0, 40 * i, 0)), (life - 3, (0, 40 * i + spin * (-1) ** i, 0))],
                         **ways(life - 3, [(0, (.6, .1, .6)), (.2, (1, 1, 1)), (1, (.6, 1.1, .6))], [(0, 0), (.08, light), (.55, light), (1, 0)])))
    return out


def hyperdrive(m, nt, length, part, k=1.):
    """Kefka's: a white-gold flash in rings of light, then a rose glow that stays on him; pillars of rose and gold light run along the floor in a rain of embers; where they end a crowd of tall ones.
    (The heart: hyper_heart)"""
    b = Book(m, nt, 'six200')
    if part == 'glow':
        w = lives(hold=(8, 14))
        # (behind him, as in NT: he is seen dancing in it)
        return ([one(b, 'haze', 2., ROSE[1], w, .85, k, near=-.6), one(b, 'haze', 1.1, ROSE[3], w, .9, k, near=-.45), one(b, 'spikes', 1.7, ROSE[3], w, .6, k, spin=1, near=-.5), one(b, 'haze', .3, ROSE[4], w, .8, k, near=.3)]
                + left(b, 'haze', 5, .06, ROSE[2:], .8, 26, 9, scale=k, up=.5)
                + once([one(b, 'haze', 3.4, GOLD[3], lives(24), .9, k, near=-.6), one(b, 'rays', 3.2, GOLD[4], lives(26, size=(.3, 1., 1.2)), .8, k, near=-.5), one(b, 'haze', 1.5, WHITE, lives(12), .9, k),
                        one(b, 'arcs', 3.4, GOLD[3], lives(36, size=(.35, 1., 1.15)), .9, k), one(b, 'flare', 4.2, WHITE, lives(22), .9, k, near=-.4)]))
    if part == 'floor':
        return [on_floor(b, 1.6, ROSE, lives(hold=(8, 14)), .55, k, -.05)] + left(b, 'haze', 5, .06, ROSE[2:], .9, 34, 10, scale=k, up=1.4, seed=4)
    t = length - 4
    if part == 'start':
        return shine(b, 1.6, ORANGE, lives(t), scale=k) + [one(b, 'needles', 2.6, GOLD[3], lives(t, size=(.3, 1., 1.2)), 1., k), on_floor(b, 2., GOLD, lives(t), .9, k, -.05)] + shafts(b, 3.6, t, k) + spray(b, 16, .9, .07, (GOLD[3], ROSE[2]), t, scale=k, reach=2., up=80, seed=2)
    if part == 'run':
        return ([curtain(b, 1.5, 4., ROSE[2], t, k, .8)] + shafts(b, 4.6, t, k) + pillars(b, ((.3, .2, .14), (-.3, -.25, .16)), 4.5, t, k) + [on_floor(b, 1.1, ORANGE, lives(t), .9, k, -.05), one(b, 'haze', .6, GOLD[4], lives(int(t * .7)), 1., k, at=(0, .3, 0))]
                + swarm(b, 'haze', 8, .06, (GOLD[3], ROSE[2]), .9, life=t, scale=k, up=1.6, near=.5))
    if part == 'end':
        return pillars(b, ((0, 0, .2), (.3, -.2, .14)), 4., t, k) + swarm(b, 'haze', 9, .06, (GOLD[3], ROSE[2]), 1., life=t, scale=k, up=1.4, near=.5)
    if part == 'hit':
        return (shine(b, 1.6, ORANGE, lives(int(t * .6)), scale=k) + [one(b, 'needles', 2.8, GOLD[3], lives(int(t * .6), size=(.3, 1., 1.2)), 1., k)] + spray(b, 18, 1., .07, (GOLD[3], ROSE[2], ORANGE[2]), int(t * .8), scale=k, reach=2.2, seed=6)
                + swarm(b, 'haze', 14, .07, (GOLD[3], ROSE[2]), 1.8, life=t, scale=k, up=.6, near=.5))
    k *= .55                                                # (012's blast is 7 m wide)
    rng = np.random.default_rng(8)
    ring = [(r * np.cos(a), r * np.sin(a), w) for r, a, w in zip((0, .6, .8, .7, 1.4, 1.6, 1.5, 1.7, 1.4, 1.6, 1.5), np.radians((0, 10, 130, 250, 40, 85, 140, 185, 230, 285, 335)), (.6, .4, .3, .38, .24, .3, .2, .28, .22, .3, .2))]
    out = [curtain(b, 4.4, 4.6, ROSE[2], 84, k, .85), curtain(b, 2.6, 5.4, GOLD[3], 70, k, .9, 6, -30)] + shafts(b, 5.6, 74, k) + shafts(b, 4.8, 60, k, start=8, at=(1.1, 0, .6)) + shafts(b, 4.4, 60, k, start=14, at=(-1., 0, -.8)) + pillars(b, ring, 5.2, 74, k, late=16) + [on_floor(b, 4.6, ORANGE, lives(90), .9, k, -.05)]
    out += [replace(x, p=[(0, (0, .9 / k, 0))]) for x in shine(b, 4.4, GOLD, lives(48), scale=k) + [one(b, 'haze', 3., GOLD[4], lives(40, size=(.3, 1., 1.1)), 1., k, near=2.9), one(b, 'core', 1.5, GOLD[4], lives(34, size=(.3, 1., 1.15)), 1., k, near=3.), one(b, 'rays', 5., GOLD[3], lives(40, size=(.3, 1., 1.2)), .8, k), one(b, 'needles', 4.4, GOLD[4], lives(36, size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 5., WHITE, lives(38), .9, k, near=3.)]]
    return out + spray(b, 26, 1.1, .07, (GOLD[3], ROSE[2], ORANGE[2]), 46, scale=k, at=(0, .5, 0), reach=3.4, up=75, seed=3, late=16) + swarm(b, 'haze', 26, .07, (GOLD[3], ROSE[2], ORANGE[2]), 2.6, life=110, scale=k, start=14, up=1.8, seed=9, near=.6, late=20)


def heart_line(age=0, n=40):
    """NT's own heart (effect hyperdrive_01_shoot, four curves that are filled with points): two half circles and two long arcs, m from its middle, closed -> (n * 4, 3).
    age: ticks after the shot. NT stirs the points with a field of eddies; its strength is made after the video: whole for half a second, in rags after one"""
    half = []
    for middle, size, x, y, angle in (((.22, .13), .26, (.55, .9526), (.866, -.5), np.pi), ((0, .37), .245, (2.1, 0), (0, -3), 1.0647)):
        t = np.linspace(np.pi / 2 - angle, np.pi / 2, n)[:, None]
        half.append(middle + size * (np.cos(t) * x + np.sin(t) * y))
    half = np.concatenate(half)
    P = np.concatenate([half, half[::-1] * (-1, 1)])
    P = np.c_[P, np.zeros(len(P))]
    rng, off = np.random.default_rng(5), np.zeros_like(P)
    for wide, much in ((.55, 1.), (.24, .55), (.11, .3)):
        for _ in range(4):
            way = rng.normal(size=3)
            off += much / 2 * np.sin(P @ (way / np.linalg.norm(way)) * 2 * np.pi / wide + rng.uniform(0, 7))[:, None] * rng.normal(size=3)
    return P + .055 * (max(age - 14, 0) / 32) ** 2 * off


def hyper_heart(m, nt):
    """with the shot NT's heart stands 1 m before Kefka and 25 cm over his hips, where it stays: white-gold, then red, and it goes to rags (counted from tick 8 of the shot)"""
    b, at, out, step, last = Book(m, nt, 'six200'), (0, 1.68, 1.), [], 5, 85        # (012's hips are 1.43 m up at that tick)
    across = np.exp(-((np.arange(32) - 15.5) / 6.5) ** 2) * np.clip((15.5 - abs(np.arange(32) - 15.5)) / 4, 0, 1)
    looks = [m.picture(np.dstack([hot(np.tile(across[:, None], 32), heat), np.tile((across * 1.5).clip(0, 1)[:, None], 32)]))
             for heat in (((255, 45, 15), (255, 75, 25), (255, 140, 55), (255, 235, 150), WHITE), ((225, 20, 15), (245, 35, 25), (255, 70, 35), (255, 150, 80), (255, 240, 195)))]
    rags = np.random.default_rng(3).uniform(0, 1, 23)
    for age in range(0, last - step, step):
        P = heart_line(age)
        n, wide = len(P), np.interp(age, (0, 30, last), (.3, .2, .11))
        along = np.gradient(P, axis=0)
        side = np.c_[along[:, 1], -along[:, 0], np.zeros(n)]
        side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-6)
        whole = np.clip(1 + (np.interp(np.arange(n), np.linspace(0, n, 23), rags) - np.interp(age, (45, last), (0, 1.1))) * 4, 0, 1)
        # (a band in the heart's plane and one across it: it is seen from every side)
        V = np.concatenate([P + side * wide, P - side * wide, P + (0, 0, wide), P - (0, 0, wide)])
        k = np.arange(n - 1)
        T = np.concatenate([np.c_[f, f + 1, f + n + 1, f + n][:, c] for f in (k, k + 2 * n) for c in ((0, 1, 2), (0, 2, 3))])
        uv = np.c_[np.tile(np.arange(n) % 2, 4) * .5 + .25, np.repeat((.02, .98, .02, .98), n)]
        light = np.tile(whole, 4) * 8 / 15
        mesh = m.mesh(V, T, uv[T], np.c_[np.full((4 * n, 3), 8 / 15), light][T], looks[age > 24], ALPHA, pieces=4)
        ends = age + 2 * step >= last
        out.append(Piece(mesh, age, 2 * step, p=[(0, at)], s=[(0, .7), (3, 1.)] if not age else [(0, 1.)],
                         c=[(0, (1, 1, 1, 0)), (2 if not age else step, (1, 1, 1, 1)), (step if ends else 2 * step - 1, (1, 1, 1, 1)), (2 * step, (1, 1, 1, 0))]))
    out += [one(b, 'haze', 1.7, ORANGE[1], lives(40), .5, at=at, near=-.1), one(b, 'core', .7, GOLD[4], lives(12), 1., at=at, near=.1)]
    return out + [replace(x, p=[(t, tuple(np.add(v, at))) for t, v in x.p]) for x in swarm(b, 'haze', 14, .05, (GOLD[3], ROSE[2], ORANGE[2]), 1.1, life=50, start=10, up=.4, seed=5, near=0, late=20)]


WIRE = tuple(('bolt', i, ((90, 90, 100), (190, 195, 210), (240, 244, 255), WHITE, WHITE)) for i in range(3))
CRACK = tuple(('bolt', i, ((0, 0, 0),) * 5) for i in range(3))


def noise_ball(b, wide, k, seed=2, rows=12, turn=24):
    """a round ball `wide` m from its middle to its skin, of the noise of a broken picture: the floor cuts it in a round line, where a card would end in a straight one"""
    rng = np.random.default_rng(seed)
    grain = np.where(rng.random((128, 128)) < .22, rng.uniform(.5, 1., (128, 128)), rng.uniform(.02, .12, (128, 128)))
    a, e = np.meshgrid(np.linspace(0, 2 * np.pi, turn + 1), np.linspace(-np.pi / 2, np.pi / 2, rows + 1))
    P = np.stack([np.cos(e) * np.cos(a), np.sin(e), np.cos(e) * np.sin(a)], 2).reshape(-1, 3) * wide / k
    to = lambda n, times: 1 - np.abs(1 - np.linspace(0, times, n + 1) % 2)          # (there and back, so that no seam shows)
    uv = np.stack(np.meshgrid(to(turn, 8), to(rows, 4)), 2).reshape(-1, 2)
    i = (np.arange(rows)[:, None] * (turn + 1) + np.arange(turn)).ravel()
    T = np.vstack([np.stack([i, i + turn + 1, i + 1], 1), np.stack([i + 1, i + turn + 1, i + turn + 2], 1)])
    return b.m.mesh(P, T, uv[T], np.full((len(T), 3, 4), 8 / 15), b.m.picture(np.dstack([grain] * 3 + [np.ones_like(grain)])), ALPHA)


def forsaken(m, nt, length, part, k=1.):
    """Kefka's ball as it bursts: white, with black splinters and rays, white cracks and the noise of a broken picture. (Until then the move is 012's)"""
    b = Book(m, nt, 'six200')
    t = min(length - 6, 42)                                 # (012's ball breaks up from tick 30 on and is gone by 42; only a few sparks last as long as the effect)
    flash, rest = lives(int(t * .5), size=(.3, 1., 1.15)), lives(t, size=(.3, 1., 1.08), light=((0, 0), (.1, 1.), (.7, 1.), (1, 0)))
    big, up = (5., 1.2) if part == 'burst' else (2., 0)     # (as wide as 012's dome, and not half under the floor)
    out = [Piece(noise_ball(b, big * .72, k), 0, near=0, r=[(0, (0, 0, 0)), (t, (0, 2 * t, 0))], **rest(.95)), one(b, 'ring', big * .8, WHITE, rest, 1., k, near=big + .15),
           one(b, 'haze', big * .6, WHITE, flash, 1., k, near=big + .4), one(b, 'rays', big * 1.8, WHITE, flash, 1., k, near=big + .3), one(b, 'needles', big * 2., WHITE, flash, 1., k, near=big + .3), one(b, 'beams', big * 1.7, (12, 12, 14), lives(int(t * .7), size=(.4, 1., 1.2)), .8, k, near=big + .35)]
    out += [one(b, 'flare', big * x, WHITE, flash, 1., k, at=(0, y, 0), near=big + .45) for x, y in ((2.2, 0), (1.6, .3), (1.8, -.35))]
    out += (flicker(b, WIRE, big * .9, (WHITE,), 4, life=t - 12, scale=k, reach=big * .4, near=big + .3) + flicker(b, CRACK, big, (WHITE,), 3, life=t - 12, scale=k, reach=big * .4, near=big + .32, seed=4) + spray(b, 14, big * .5, .1, ((8, 8, 10), WHITE), int(t * .8), scale=k, reach=big * 1.3, seed=5)
            + swarm(b, 'shard', 18, .22, ((8, 8, 10), (240, 242, 248), (20, 20, 24)), big * 1.4, life=t, scale=k, up=-.3, seed=7, least=.3, near=big))
    return [replace(x, p=[(i, tuple(np.add(v, (0, up / k, 0)))) for i, v in x.p or [(0, (0, 0, 0))]]) for x in out]


BOLT = tuple(('bolt', i, ((20, 90, 230), (60, 160, 255), (150, 215, 255), (235, 248, 255), WHITE)) for i in range(3))


def havoc_wing(m, nt, length, k=.8):
    """Kefka's strike: a white and rosy flash with golden rays and needles, and feathers thrown ahead in a rosy light. (The wings: havoc_wings)"""
    b, rng = Book(m, nt, 'six200'), np.random.default_rng(3)
    t, out = length - 6, []
    out += [one(b, 'haze', 3.6, PINK[2], lives(t), .7, k), one(b, 'rays', 4.4, ORANGE[3], lives(32, size=(.3, 1., 1.2)), .8, k)] + shine(b, 2.8, PINK, lives(36), scale=k) + [one(b, 'spikes', 4.6, GOLD[4], lives(30, size=(.3, 1., 1.2)), 1., k, near=3.6), one(b, 'haze', 2.2, WHITE, lives(34), 1., k, near=3.7)]
    out += [one(b, 'ring', 3., ORANGE[3], lives(32, size=(.2, .9, 1.2)), .8, k, start=2)]
    y, x = (np.mgrid[:128, :128] - 63.5) / 64                                                          # one feather: a leaf with a bright quill
    leaf = np.clip((1 - np.abs(x) / np.maximum(.2 * np.clip(1 - y * y, 0, 1) ** .7 * (1 - .35 * y), 1e-3)) * 5, 0, 1) * (np.abs(y) < .97)
    quill = np.exp(-(x / .03) ** 2)
    picture = m.picture(np.dstack([*(np.clip(c + .3 * quill - .12 * (y > 0) * y, 0, 1) for c in (.86, .72, .98)), leaf]), mask=True)
    for i, to in enumerate(turns(rng, 46)[1]):
        size, life = rng.uniform(.2, .48), int(rng.uniform(.7, 1) * t)
        card = m.card(picture, size * .8 / k, size / k, blend=ALPHA)
        far = (to * (2., 1.8, 1.6) * rng.uniform(.5, 1.1) + (0, .4, 1.8)) / k                   # (+z: ahead)
        out.append(Piece(card, int(rng.integers(0, 5)), life, near=.4, p=[(0, tuple(far * .1)), (.25 * life, tuple(far * .8)), (life, tuple(far * 1.15 - (0, .8 / k, 0)))],
                         r=[(0, tuple(rng.uniform(0, 360, 3))), (life, tuple(rng.uniform(0, 540, 3)))], **ways(life, [(0, .5), (.2, 1), (1, .85)], [(0, 1.), (.75, .95), (1, 0)])))
    out += spray(b, 34, 1.7, .1, (WHITE, PINK[3], PINK[4]), int(t * .6), scale=k, reach=3.2, seed=5) + [one(b, 'arcs', 4.2, PINK[3], lives(40, size=(.2, .9, 1.3)), .9, k, near=3.), one(b, 'specks', 3.4, PINK[4], lives(t, size=(.25, .9, 1.2)), 1., k, near=3.2)]
    return out + dust(b, 'havocwing_00_bullet', .8, k, life=t, sparks=18, reach=3.4, up=.4, least=.1, only=small(b, 'havocwing_00_bullet'))


def havoc_wings(m, nt):
    """NT's wings on Kefka's back, for his chest bone (x: to his head, -y: out of his back, z: to his left). They come out as he begins to flip, sweep round with him, and close to a fan that
    stabs: his back is to the enemy then. Counted from tick 8 of the motion; 012's own wings stab from tick 46 to 84 of it and are away at 100"""
    b, out = Book(m, nt, 'six200'), []
    size, draws = 4.6 / 1.97, b.draws('havocwing_00_bullet')
    turn, s = [(0, 80), (8, 48), (20, 62), (32, 50), (40, 14)], [(0, .05), (7, .5), (34, .55), (41, 1.), (74, 1.), (88, .3)]
    for d, side in zip(draws, (-1, 1)):                    # (a turn to the minus is to his left)
        mesh = b.mesh(d.meshes[0], d.picture, d.colour[2::-1], (size, size, -size), SOLID, axes=(1, 2, 0))
        out.append(Piece(mesh, 0, 88, near=.3, p=[(0, (.2, -.05, -.12 * side))], r=[(t, (side * a, 0, 0)) for t, a in turn], s=s,
                         c=[(0, (1, 1, 1, 0)), (3, (1, 1, 1, 1)), (78, (1, 1, 1, 1)), (88, (1, 1, 1, 0))]))
    return out


def havoc_start(m, nt, length, k=1.):
    """as the wings come out: a white and orange flash with golden rays, and rings one in the other that run out"""
    b, t = Book(m, nt, 'six200'), length - 3
    return (shine(b, 2.4, ORANGE, lives(t), scale=k) + [one(b, 'rays', 3.8, GOLD[3], lives(t, size=(.3, 1., 1.25)), 1., k), one(b, 'spikes', 3.4, GOLD[4], lives(t, size=(.3, 1., 1.2)), .9, k, near=3.)]
            + [one(b, 'arcs', 3.2 + .8 * i, ORANGE[3 - i], lives(t - 3 * i, size=(.3, .85, 1.4)), 1., k, start=2 * i, near=3.1, spin=1 - 2 * i) for i in range(2)] + [one(b, 'dome', 2.4, PINK[2], lives(t, size=(.2, .9, 1.3)), .6, k)])


def havoc_glow(m, nt, length):
    """the rosy white light on each wing (012 squeezes this effect to the wing's shape), feathers and sparks that come off it"""
    b, w = Book(m, nt, 'six200'), lives(length - 3, size=(.4, 1., 1.), light=((0, 0), (.12, 1.), (.7, .9), (1, 0)))
    return ([one(b, 'haze', 1.1, PINK[2], w, .85, near=.05), one(b, 'haze', .65, PINK[4], w, 1., near=.08)] + swarm(b, 'haze', 5, .1, PINK[3:], .9, life=length - 14, up=-.4, seed=2, near=.1, late=10))


def rocks(b, meshes, picture, n, size, ring, high, life, k, colour=(255, 255, 255), start=0, seed=1, late=10, side=128, heat=None):
    """NT's lumps of rock (its `meshes`), about `size` m, thrown up off the floor between `ring` m from the middle, turning; they hang at up to `high` m, then drop"""
    made = []
    for q in meshes:
        P, T = b.points(q)
        P = P[np.unique(T)]
        made.append(b.mesh(q, picture, colour, 1 / np.ptp(P, 0).max() / k, SOLID, middle=tuple((P.max(0) + P.min(0)) / 2), side=side, heat=heat))
    return thrown(made, n, size, ring, high, life, k, start, seed, late)


def thrown(meshes, n, size, ring, high, life, k, start=0, seed=1, late=10):
    """n of the `meshes` (1 m large) as rocks() throws them"""
    rng, out = np.random.default_rng(seed), []
    for i in range(n):
        mesh = meshes[i % len(meshes)]
        a, r, t, up = 2 * np.pi * (i + rng.uniform(-.4, .4)) / n, rng.uniform(*ring), int(life * rng.uniform(.75, 1)), high * rng.uniform(.25, 1)
        way = [(u * t, (r * (1 + .35 * u) * np.cos(a) / k, v * up / k, r * (1 + .35 * u) * np.sin(a) / k)) for u, v in ((0, -.1), (.15, .55), (.3, .85), (.5, 1.), (.7, .9), (.85, .6), (1, .15))]
        turn, s = rng.uniform(0, 360, 3), size * rng.uniform(.5, 1.5)
        out.append(Piece(mesh, start + int(rng.integers(0, late + 1)), t, near=0, p=way, s=[(0, s)], r=[(0, tuple(turn)), (t, tuple(turn + rng.uniform(-300, 300, 3)))], c=[(0, (1, 1, 1, 1)), (.85 * t, (1, 1, 1, 1)), (t, (1, 1, 1, 0))]))
    return out


QUAKE = (GOLD[1], GOLD[3], WHITE), (CRIMSON[1], CRIMSON[2], CRIMSON[3]), (GOLD[1], GOLD[3], GOLD[4])


def earthquake(m, nt, length, part, k=1.):
    """Garland's. A huge red flash with a white-gold star at his weapon; the blow bursts white and gold, then tall pillars of gold and crimson light stand round him, black lumps of rock fly up
    between them, grey smoke, and thin pale domes run out"""
    b, t, rubble = Book(m, nt, 'one200'), length - 4, range(61, 67)
    if part == 'shot':
        return ([one(b, 'haze', 6., CRIMSON[1], lives(t, size=(.5, 1., 1.1)), .95, k), one(b, 'haze', 3.4, CRIMSON[2], lives(t, size=(.4, 1., 1.1)), .9, k), one(b, 'rays', 4.2, CRIMSON[2], lives(t - 4, size=(.3, 1., 1.15)), .9, k), one(b, 'dome', 2.6, CRIMSON[3], lives(t - 8, size=(.3, .9, 1.2)), .7, k), one(b, 'flare', 4.4, CRIMSON[3], lives(t), 1., k, near=2.4)]
                + shine(b, 1.9, GOLD, lives(t), scale=k, spin=1) + [one(b, 'needles', 2.2, GOLD[4], lives(t, size=(.3, 1., 1.2)), 1., k, near=2.2)] + spray(b, 14, 1., .06, (GOLD[3], CRIMSON[3]), t, scale=k, reach=2.4, seed=2))
    if part == 'hit':
        return shine(b, 1.1, GOLD, lives(t), scale=k) + [one(b, 'needles', 1.6, GOLD[3], lives(t, size=(.3, 1., 1.2)), 1., k)] + spray(b, 10, .6, .05, (GOLD[3], CRIMSON[2]), t, scale=k, reach=1.4, seed=6) + rocks(b, rubble, 83, 5, .14, (.1, .5), .8, t - 4, k, seed=4, late=2)
    up = lambda xs: [replace(x, p=[(i, tuple(np.add(v, (0, .9 / k, 0)))) for i, v in x.p or [(0, (0, 0, 0))]]) for x in xs]
    if part == 'finish':
        return (up([one(b, 'dome', 2.6, (200, 190, 170), lives(t - 10, size=(.3, .95, 1.25)), .5, k), one(b, 'arcs', 3.2, GOLD[4], lives(t - 12, size=(.3, .9, 1.3)), .5, k)] + shine(b, 2., GOLD, lives(30), scale=k)) + rocks(b, rubble, 83, 16, .42, (.5, 2.2), 2.8, t - 8, k, seed=9, late=4)
                + swarm(b, 'puff', 8, .9, ((92, 86, 80), (64, 60, 58)), 2., life=t - 4, light=.5, scale=k, up=.9, seed=3))
    rng, n = np.random.default_rng(5), 15
    ring = [(r * np.cos(a), r * np.sin(a), w) for i in range(n) for r, a, w in [((.9, 1.7, 2.3)[i % 3] * rng.uniform(.85, 1.1), 2 * np.pi * (i * 4 % n + rng.uniform(-.3, .3)) / n, rng.uniform(.14, .28))]]
    return (up(shine(b, 3.4, GOLD, lives(34), scale=k) + [one(b, 'needles', 4.2, GOLD[4], lives(30, size=(.3, 1., 1.2)), 1., k, near=3.), one(b, 'rays', 4., GOLD[3], lives(32, size=(.3, 1., 1.2)), .9, k), one(b, 'core', 1.5, WHITE, lives(22), 1., k, near=3.)])
            + [on_floor(b, 2.8, GOLD, lives(t - 10), .8, k, -.05)] + pillars(b, ring, 5.2, t - 24, k, late=16, seed=3, heats=QUAKE)
            + rocks(b, rubble, 83, 34, .5, (.5, 2.5), 3.6, t - 16, k, start=3, seed=2, late=12)
            + swarm(b, 'puff', 12, .9, ((92, 86, 80), (64, 60, 58), (120, 112, 100)), 2.2, life=t - 10, light=.5, scale=k, up=1.2, start=4, seed=7)
            + up([one(b, 'dome', 3., (190, 184, 170), lives(50, size=(.2, .8, 1.3)), .6, k, start=6 + 12 * i) for i in range(2)]) + spray(b, 22, 1.1, .05, (GOLD[3], GOLD[2], CRIMSON[2]), 44, scale=k, start=2, at=(0, .3, 0), reach=3.2, up=70, seed=3, late=14))


BLAZE = (120, 22, 4), (225, 72, 12), (255, 135, 32), (255, 200, 85), (255, 245, 190)


def blaze(b, wide, high, life, k, n=22, start=0, seed=1, light=.9):
    """a pillar of fire: NT's film of fire in many cards that rise, winding, from the floor to `high` m, its burning light behind them, embers"""
    rng, out, two = np.random.default_rng(seed), [], Book(b.m, b.nt, 'two200')             # (the film is the Emperor's)
    for x, colour, v in ((1.5, BLAZE[1], .6), (.9, BLAZE[2], .75), (.45, BLAZE[3], .8)):
        c = tuple(q / 255 for q in colour)
        out.append(Piece(column(b, x * wide / k, high * 1.1 / k), start, life, face=2, near=.1, s=[(0, (.5, .15, 1)), (.2 * life, (1, 1, 1)), (life, (.5, 1.1, 1))], c=[(0, (*c, 0)), (.12 * life, (*c, v)), (.6 * life, (*c, v * .9)), (life, (*c, 0))]))
    for i in range(n):
        t, w = int(rng.uniform(20, 30)), wide * rng.uniform(.9, 1.5)
        mesh, cells = two.card(fire(b), round(w, 1) / k, round(w, 1) / k, BLAZE)
        a, foot = rng.uniform(0, 7), rng.uniform(0, .45) * high
        way = [(u * t, (wide * .4 * np.cos(a + 3 * u) / k, (foot + u * .6 * high) / k, wide * .4 * np.sin(a + 3 * u) / k)) for u in (0, .33, .67, 1)]
        out.append(Piece(mesh, start + int((life - t) * i / n), t, face=1, near=.35, p=way, cells=[(j * t / 16, at) for j, at in enumerate(cells)], r=[(0, (0, 0, rng.uniform(-40, 40)))],
                         **ways(t, [(0, .6), (.35, 1.), (1, 1.2)], [(0, 0), (.15, light), (.6, light * .85), (1, 0)])))
    return out + swarm(b, 'haze', 16, .06, BLAZE[2:], wide * 1.6, life=life - 8, scale=k, start=start, up=high * .6, seed=seed + 1, near=.5, late=8)


def tidal(m, nt, length, part, k=1.):
    """Zidane's Tidal Flame. A cyan flash with a long level streak on the blade; he lands in a tall winding pillar of fire; fire goes round him, and where it hits stands another pillar, a white-cyan star in it"""
    b, t = Book(m, nt, 'nin100'), length - 4
    if part == 'cast':
        return (shine(b, 1.3, CYAN, lives(36), scale=k) + [one(b, 'flare', 4.4, CYAN[2], lives(38), 1., k, near=1.6), one(b, 'flare', 3., WHITE, lives(34), 1., k, near=1.7), one(b, 'needles', 1.5, CYAN[4], lives(40, size=(.3, 1., 1.2)), .9, k)]
                + swarm(b, 'haze', 12, .08, CYAN[2:], 1.5, life=50, scale=k, up=-.3, seed=4) + dust(b, 'tidal_03_fire', .3, k, start=14, life=t - 16, sparks=10, reach=1.2, up=.5, least=.06, only=small(b, 'tidal_03_fire')))
    if part == 'ball':
        w = lives(hold=(4, 10))
        return [one(b, 'haze', .75, BLAZE[1], w, .7, k), one(b, 'haze', .45, BLAZE[3], w, .9, k)] + flames(Book(m, nt, 'two200'), fire(b), 6, .7, BLAZE, .15, 22, 8, scale=k, up=.3) + left(b, 'haze', 3, .05, BLAZE[2:], .5, 26, 8, scale=k, up=.4)
    if part == 'pillar':
        return blaze(b, 1.3, 4.4, t, k, 30) + shine(b, 1.8, BLAZE, lives(30), scale=k) + [one(b, 'needles', 2.4, BLAZE[3], lives(24, size=(.3, 1., 1.2)), .9, k), on_floor(b, 1.6, BLAZE, lives(t), .9, k, -.05)] + spray(b, 16, .9, .06, BLAZE[2:], 34, scale=k, reach=2.2, up=80, seed=2)
    if part == 'hit':
        low = [replace(x, p=[(i, tuple(np.add(v, (0, -.7 / k, 0)))) for i, v in x.p or [(0, (0, 0, 0))]]) for x in blaze(b, 1.3, 4., t - 6, k, 28, seed=5)]
        return low + shine(b, 1.5, CYAN, lives(30), scale=k) + [one(b, 'needles', 2.6, CYAN[4], lives(28, size=(.3, 1., 1.2)), 1., k, near=2.), one(b, 'flare', 3.6, CYAN[3], lives(30), 1., k, near=2.), one(b, 'haze', 2.6, BLAZE[1], lives(50), .6, k)] + spray(b, 18, 1., .06, (CYAN[4], BLAZE[3]), 30, scale=k, reach=2.6, seed=7)
    return (shine(b, 1.5, BLAZE, lives(int(t * .7)), scale=k) + [one(b, 'needles', 2., BLAZE[3], lives(int(t * .6), size=(.3, 1., 1.2)), .9, k)] + spray(b, 12, .8, .06, BLAZE[2:], int(t * .8), scale=k, reach=1.8, seed=4)
            + dust(b, 'tidal_03_fire', .3, k, life=t, sparks=10, reach=1.6, up=.6, least=.06, only=small(b, 'tidal_03_fire')))


ROSY = (150, 18, 45), (225, 50, 85), (255, 115, 140), (255, 190, 200), (255, 246, 246)
ORCHID = (110, 10, 190), (175, 35, 235), (225, 90, 255), (245, 180, 255), (255, 248, 255)
STORM = (25, 60, 220), (70, 120, 255), (140, 185, 255), (205, 228, 255), (255, 255, 255)
AMETHYST = (60, 25, 170), (110, 65, 240), (165, 130, 255), (215, 200, 255), (255, 252, 255)
DUSK = (8, 4, 24), (16, 8, 44), (34, 18, 80), (60, 36, 130), (110, 70, 200)
MAKO = (10, 80, 62), (25, 165, 125), (85, 225, 185), (180, 250, 226), (245, 255, 252)          # (Sephiroth's green)
LILAC = (135, 90, 225), (175, 135, 248), (212, 190, 255), (238, 230, 255), (255, 255, 255)
SPARK = tuple(('bolt', i, AMETHYST) for i in range(3))


def half(c):
    """a colour for a mesh's corners: the game draws them twice as bright"""
    return tuple(8 / 15 * x for x in c)


def raised(pieces, up):
    """the same pieces, `up` higher"""
    return [replace(x, p=[(t, tuple(np.add(v, (0, up, 0)))) for t, v in x.p or [(0, (0, 0, 0))]]) for x in pieces]


def opening(b, heat, k, t=34, wide=1.):
    """the flash with which NT's fighters begin an HP attack: all red, a white star, and a long level streak"""
    w = lives(t, size=(.5, 1., 1.1))
    return ([one(b, 'haze', 4.2 * wide, heat[1], w, .85, k), one(b, 'haze', 2.3 * wide, heat[2], w, .8, k), one(b, 'rays', 3.4 * wide, heat[2], lives(t - 4, size=(.3, 1., 1.15)), .8, k)] + shine(b, 1.1 * wide, heat, lives(t), scale=k)
            + [one(b, 'flare', 4.8 * wide, heat[3], w, 1., k, near=2.), one(b, 'flare', 3.2 * wide, WHITE, lives(t - 4), 1., k, near=2.1), one(b, 'needles', 1.9 * wide, heat[4], lives(t - 4, size=(.3, 1., 1.2)), .9, k)]
            + spray(b, 12, .9, .05, heat[2:], t, scale=k, reach=2.6 * wide, seed=2))


def disc(b, kind, wide, colour, way, light, k, spin=0, start=0):
    """a mask() lying level, turning `spin` degrees a tick"""
    key, w = ('disc', kind, wide, colour, k), way(light)
    if key not in b.made:
        side = wide / k / (RIM if kind in ('ring', 'crescent', 'orb') else 1)
        b.made[key] = b.m.card(mask(b, kind), side, side, colour=[(*(c / 255 for c in half(colour)), 8 / 15)] * 4, blend=ALPHA, flat=True)
    return Piece(b.made[key], start, near=.3, r=[(0, (0, 0, 0)), (w['life'], (0, spin * w['life'], 0))], **w)


def petals(b, n, k, life, high=1.6, ring=(.2, 2.2), start=0, seed=3):
    """NT's rose petals, blown up and floating down"""
    made = [b.m.card(b.picture(94, SOLID, 128), .36 / k, .5 / k, uv=(i / 4, 0, (i + 1) / 4, 1), blend=ALPHA) for i in range(4)]         # (its four petals)
    return thrown(made, n, .1, ring, high, life, k, start, seed, late=6)


def ribbons(b, mesh, picture, heat, wide, k, start, life, grow=(.6, 1., 1.15), n=3, spin=300, light=.9, tilt=12):
    """NT's bands of smoke and glitter that go round the fighter, each `wide` m and tilted another way"""
    P, T = b.points(mesh)
    box, out = np.ptp(P[np.unique(T)], axis=0).max(), []
    flat = np.argsort(np.ptp(P[np.unique(T)], axis=0))      # its thinnest side up
    axes = (int(flat[2]), int(flat[0]), int(flat[1]))
    for i in range(n):
        q, t = b.mesh(mesh, picture, half(heat[i % len(heat)]), wide / box / k * (1 - .12 * i), ALPHA, axes=axes), life - 4 * (i % 2)
        lean = ((tilt, 0, -tilt), (-tilt, 0, tilt), (tilt, 0, tilt))[i % 3]
        out.append(Piece(q, start + 2 * i, t, near=.1, r=[(0, (lean[0], 360 * i / n, lean[2])), (t, (lean[0], 360 * i / n + spin, lean[2]))], **ways(t, list(zip((0, .35, 1), grow)), [(0, 0), (.2, light), (.65, light), (1, 0)])))
    return out


def lightning_start(m, nt, petal=14, up=1.):
    """how NT's Lightning begins an HP attack: a crimson flash with a long level streak, rose petals, then gold smoke goes round her and the blade"""
    b = Book(m, nt, 'tht100')
    return raised(opening(b, ROSY, 1.) + ribbons(b, 66, 52, (GOLD[2], GOLD[4], GOLD[1]), 2.1, 1., 16, 40), up) + petals(b, petal, 1., 64)


def razor_gale(m, nt, length, part, k=1.):
    """Lightning's Razor Gale: a level disc of magenta light in a violet bubble, dark at its rim; it bursts as a magenta star, out of which long pale streaks and black thorns stand"""
    b, t = Book(m, nt, 'tht100'), length - 4
    rim = lambda way, wide, spin: [disc(b, 'haze', wide * 1.15, ORCHID[0], way, .65, k), disc(b, 'arcs', wide, DUSK[0], way, .6, k, -spin), disc(b, 'crescent', wide * .95, ORCHID[2], way, 1., k, spin), disc(b, 'ring', wide * .8, ORCHID[4], way, .9, k, -spin),
                                   disc(b, 'haze', wide * .45, ORCHID[3], way, .9, k)]
    if part == 'shoot':
        w, s = lives(44, size=(.3, 1., 1.25)), lives(36, size=(.3, 1., 1.1))
        return ([one(b, 'haze', 2.1, ORCHID[1], w, .75, k), one(b, 'dome', 1.9, ORCHID[1], w, .8, k), one(b, 'arcs', 2., DUSK[1], w, .8, k, spin=3), one(b, 'crescent', 1.7, DUSK[1], w, .45, k, spin=-3)] + rim(s, 1.7, 9) + shine(b, .7, ORCHID, lives(34), scale=k)
                + swarm(b, 'shard', 8, .12, (DUSK[0], DUSK[2]), 1.8, life=46, scale=k, up=.6, seed=4) + spray(b, 10, .7, .04, ORCHID[2:], 30, scale=k, reach=1.9, seed=6))
    if part == 'fly':
        w = lives(hold=(4, 8))
        return rim(w, 1.25, 11) + [one(b, 'haze', .5, ORCHID[2], w, .8, k), one(b, 'haze', .25, ORCHID[4], w, 1., k)] + left(b, 'haze', 4, .09, ORCHID[2:], .8, 24, 8, scale=k) + left(b, 'shard', 2, .1, (DUSK[0],), .7, 26, 10, scale=k, seed=5)
    big = 1. if part == 'hit' else .6
    late = lives(46, size=(.8, 1., .5))
    aslant = one(b, 'flare', 3.3 * big, ORCHID[4], late, 1., k, start=18)
    aslant.r = [(0, (0, 0, -42))]
    out = ([one(b, 'haze', 2.9 * big, ORCHID[1], lives(54), .85, k), one(b, 'arcs', 2.5 * big, DUSK[1], lives(50, size=(.4, 1., 1.15)), .7, k, spin=-.6), one(b, 'dome', 2.1 * big, ORCHID[2], lives(26, size=(.3, 1., 1.2)), .6, k),
            one(b, 'rays', 2.9 * big, ORCHID[3], lives(30, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 2.7 * big, ORCHID[4], lives(28, size=(.3, 1., 1.2)), 1., k)] + shine(b, 1.7 * big, ORCHID, lives(34), scale=k)
           + [one(b, 'thorns', 1.7 * big, DUSK[0], late, .9, k, start=18), one(b, 'haze', .9 * big, ORCHID[2], late, .9, k, start=18), one(b, 'needles', 1. * big, ORCHID[4], late, 1., k, start=18), one(b, 'flare', 2.8 * big, ORCHID[3], late, 1., k, start=18), aslant]
           + spray(b, 16, .9, .045, ORCHID[2:], 36, scale=k, reach=2.7 * big, seed=3) + swarm(b, 'shard', 12, .13, (DUSK[0], DUSK[2]), 2.6 * big, life=70, scale=k, up=.5, seed=8))
    return out + (petals(b, 12, k, 76, high=1.1, ring=(.3, 2.2)) if part == 'hit' else [])


def strikes(b, n, high, colour, k, life=None, loop=None, wide=.5, seed=1):
    """NT's forked strikes of lightning, from the floor `high` m up, each there for a few ticks, again and again"""
    rng, out = np.random.default_rng(seed), []
    for i in range(n):
        q = b.mesh((57, 58)[i % 2], 58, half(colour), (wide * high / 20 / k, wide * high / 20 / k, high / 20 / k), ALPHA, axes=(0, 2, 1))
        end = loop or life
        a = int((end - 12) * i / n)
        c = [(0, 0.), (a + .5, 0.), (a + 1, 1.2), (a + 3, .4), (a + 4, 1.), (a + 7, .8), (a + 9, 0.), (end, 0.)]
        out.append(Piece(q, 0, end + (4 if loop else 0), near=.3, r=[(0, (0, rng.uniform(0, 360), 0))], c=[(t, (1, 1, 1, v)) for t, v in c + ([(end + 4, 0.)] if loop else [])], **(dict(hold=(0, loop)) if loop else {})))
    return out


def thunderfall(m, nt, length, part, k=1.):
    """Lightning's Thunderfall: a broad upright column of blinding blue-white light, lightning in it; at the last blow a white flash full of rose petals"""
    b = Book(m, nt, 'tht100')
    bands = (1.5, STORM[0], .5), (.9, STORM[1], .7), (.45, STORM[3], .9)
    if part == 'bolt':                                      # (the move's strikes, one after another)
        t = length - 16
        return [Piece(column(b, x / k, 14. / k, .09), 0, t, face=2, near=.2 + .05 * i, s=[(0, (.3, 1, 1)), (4, (1, 1, 1)), (t, (.5, 1, 1))], c=[(a * t, (*(q / 255 for q in colour), v * light)) for a, v in ((0, 0), (.08, 1), (.2, .6), (.3, 1), (.6, .7), (1, 0))])
                for i, (x, colour, light) in enumerate(bands)] + strikes(b, 3, 14., STORM[4], k, life=t, wide=.16) + [one(b, 'haze', 1., STORM[2], lives(t), .6, k, at=(0, .7, 0)), one(b, 'needles', 1.2, STORM[4], lives(t - 10), .7, k, at=(0, .7, 0))]
    if part == 'column':                                    # where they will fall: it comes up slowly
        w = held(26, 14, light=.7)
        out = [Piece(column(b, x / k, 16. / k, .08), 0, face=2, near=.2 + .05 * i, **{**w, 's': [(t, (v, 1., v)) for t, v in w['s']], 'c': [(t, (*(q / 255 for q in colour), v[3] * light)) for t, v in w['c']]})
               for i, (x, colour, light) in enumerate(bands)]
        return out + left(b, 'haze', 5, .06, STORM[2:], 1.2, 30, 10, scale=k, up=3.)
    return ([one(b, 'haze', 2.6, STORM[2], lives(40), .85, k), one(b, 'rays', 3., STORM[3], lives(30, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.8, STORM[4], lives(30, size=(.3, 1., 1.2)), 1., k), one(b, 'core', .9, WHITE, lives(20), 1., k)] + shine(b, 1.6, STORM, lives(34), scale=k)
            + flicker(b, BOLT, 1.8, (WHITE,), 3, life=44, scale=k, seed=5) + spray(b, 14, .9, .045, STORM[2:], 34, scale=k, reach=2.6, seed=4) + petals(b, 26, k, 84, high=1.3, ring=(.2, 2.4)))


def films(b, name, *pictures):
    """the numbers of NT's flames with those pictures in its effect `name`"""
    return [i for i, s in enumerate(b.sprites(name)) if s.picture in pictures and len(s.cells) > 7][:2]


def dark_flame(m, nt, length, part, k=1.):
    """the Dark Knight's Dark Flame: pillars of violet and pink light shoot up round him out of splinters of light, dark lumps and violet fire fly, and violet smoke stays"""
    b, t, name = Book(m, nt, 'for100'), length - 4, 'darkflame_01_exp'
    if part == 'point':
        return shine(b, .9, ORCHID, lives(t), scale=k) + [one(b, 'needles', 1.4, ORCHID[3], lives(t - 6, size=(.3, 1., 1.2)), .9, k)] + spray(b, 10, .5, .04, ORCHID[2:], t, scale=k, reach=1.3, seed=3)
    if part == 'hit':
        return swarm(b, 'puff', 7, .5, (AMETHYST[0], ORCHID[0], DUSK[2]), .9, life=t - 20, light=.5, scale=k, up=1., seed=4) + swarm(b, 'haze', 12, .06, ORCHID[2:], 1.3, life=t - 10, scale=k, up=1.2, seed=5)
    rng = np.random.default_rng(3)
    ring = [(0, 0, .42)] + [(r * np.cos(a), r * np.sin(a), w) for i in range(6) for a, r, w in [(np.pi / 3 * i + rng.uniform(-.3, .3), rng.uniform(1., 1.6), rng.uniform(.14, .24))]]
    return ([on_floor(b, 2.3, ORCHID, lives(t), .8, k, -.05)] + pillars(b, ring, 5.5, t - 14, k, late=12, seed=4, heats=((ORCHID[0], ORCHID[2], WHITE), (AMETHYST[0], AMETHYST[2], ORCHID[4])))
            + raised(shine(b, 1.5, ORCHID, lives(34), scale=k), .5 / k) + spray(b, 22, 1.1, .07, (ORCHID[3], ORCHID[4], AMETHYST[2]), 40, scale=k, at=(0, .05, 0), up=72, reach=2.3, seed=5, late=8)
            + dust(b, name, .55, k, life=t - 8, flames=8, reach=1.7, up=1.4, only=films(b, name, 41), heat=AMETHYST, fire=.85, start=3) + dust(b, name, .5, k, life=t - 10, flames=6, reach=1.9, up=1.6, only=films(b, name, 62), heat=DUSK, fire=.8, start=5, seed=6)
            + swarm(b, 'haze', 22, .05, ORCHID[2:], 2.2, life=t - 10, scale=k, up=2., seed=7, late=10))


def dark_sword(m, nt):
    """he holds the sword up: violet smoke streams off the blade"""
    b = Book(m, nt, 'for100')
    return left(b, 'puff', 5, .22, (ORCHID[1], AMETHYST[1], DUSK[3]), .6, 26, 8, light=.7, ticks=34, up=.6, near=.5) + left(b, 'haze', 4, .07, ORCHID[2:], .9, 28, 8, ticks=34, up=.7, seed=4, near=1.1)


def jecht_beam(m, nt, length, part, k=1.):
    """Jecht's: a ball of violet light with lightning all over it gathers at him, shoots off, and bursts white and violet; grey-violet rings stay"""
    b, t, w = Book(m, nt, 'ten200'), length - 4, lives(hold=(5, 8))
    if part == 'charge':
        return [one(b, 'haze', 1.1, AMETHYST[0], w, .7, k), one(b, 'dome', .95, AMETHYST[2], w, .7, k, spin=3), one(b, 'haze', .5, AMETHYST[3], w, .8, k)] + flicker(b, SPARK, 1.3, (WHITE,), 4, loop=40, scale=k) + left(b, 'haze', 3, .05, AMETHYST[2:], 1., 24, 8, scale=k)
    if part == 'fly':
        return [one(b, 'haze', .75, AMETHYST[1], w, .8, k), one(b, 'haze', .45, AMETHYST[3], w, .9, k), one(b, 'core', .24, WHITE, w, 1., k)] + flicker(b, SPARK, .9, (WHITE,), 3, loop=30, scale=k, seed=3) + left(b, 'haze', 3, .07, AMETHYST[2:], .5, 20, 6, scale=k)
    if part == 'shoot':
        return (shine(b, 1.3, AMETHYST, lives(t), scale=k) + [one(b, 'rays', 2., AMETHYST[3], lives(t - 4, size=(.3, 1., 1.2)), .8, k), one(b, 'needles', 2., AMETHYST[4], lives(t - 4, size=(.3, 1., 1.2)), 1., k), one(b, 'ring', 1.4, AMETHYST[3], lives(t - 6, size=(.2, .9, 1.2)), .8, k)]
                + flicker(b, SPARK, 1.7, (WHITE,), 3, life=t - 4, scale=k, seed=4) + spray(b, 12, .7, .045, AMETHYST[2:], t, scale=k, reach=2., seed=5))
    big = 1. if part == 'burst' else .7
    stays = lives(t - 16, size=(.5, 1., 1.12))
    return ([one(b, 'haze', 3.2 * big, AMETHYST[1], lives(56), .85, k), one(b, 'rays', 3.4 * big, AMETHYST[3], lives(34, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 3.2 * big, AMETHYST[4], lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1.2 * big, WHITE, lives(26), 1., k)]
            + shine(b, 2. * big, AMETHYST, lives(40), scale=k) + flicker(b, SPARK, 2.6 * big, (WHITE,), 4, life=52, scale=k, seed=6)
            + [one(b, 'arcs', 2.5 * big, (190, 180, 225), stays, .8, k, start=10, spin=2), one(b, 'ring', 2. * big, AMETHYST[3], stays, .7, k, start=12), one(b, 'dome', 2.3 * big, AMETHYST[2], stays, .5, k, start=10), one(b, 'flare', 2.6 * big, AMETHYST[3], lives(50), 1., k, start=14)]
            + spray(b, 20, 1., .05, AMETHYST[2:], 40, scale=k, reach=3. * big, seed=7))


def jecht_start(m, nt, length, k=.5):
    """how NT's Jecht begins: a flash of fire with a long level streak"""
    b = Book(m, nt, 'ten200')
    return once(raised(opening(b, BLAZE, k) + dust(b, 'hpatk_00_start', .5, k, life=48, sparks=14, reach=2., up=.5, least=.06, only=small(b, 'hpatk_00_start')), .15 / k))


def jecht_end(m, nt, length, k=.2):
    """after Jecht Blade: a yellow-white burst at the sword's last blow, and fire floats all round him"""
    b, t = Book(m, nt, 'ten200'), length - 12
    i, = [i for i, s in enumerate(b.sprites('blade_03_hpslash')) if s.picture == 54 and s.blend == 1]
    return raised(shine(b, 1.9, BLAZE, lives(32), scale=k) + [one(b, 'rays', 2.8, BLAZE[3], lives(28, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.8, BLAZE[4], lives(28, size=(.3, 1., 1.2)), 1., k)] + spray(b, 18, 1., .05, BLAZE[2:], 34, scale=k, reach=2.8, seed=8)
                  + dust(b, 'blade_03_hpslash', .9, k, life=t, flames=18, reach=2.6, up=.9, only=[i], heat=BLAZE, fire=.9) + swarm(b, 'haze', 24, .05, BLAZE[2:], 2.6, life=t, scale=k, up=1.2, seed=5, late=8), .1 / k)


def crushing_blow(m, nt, length, k=1.):
    """Lightning's Crushing Blow: she bursts forward in white and gold light with long rays, rocks fly, pale rosy streaks trail behind her, rose petals float"""
    b = Book(m, nt, 'tht100')                                # (the fighter stands 0.7 m behind the middle)
    cone = [Piece(b.mesh(26, 29, half(c), w / k, ALPHA), 2 * i, 46, near=.2, r=[(0, (0, 0, a)), (46, (0, 0, a + 150))], **ways(46, [(0, .5), (.3, 1.), (1, 1.15)], [(0, 0), (.1, v), (.55, v), (1, 0)]))
            for i, (c, w, a, v) in enumerate(((ROSY[3], 1., 0, .8), (WHITE, .75, 120, .9), (GOLD[3], .55, 240, .8)))]
    return (shine(b, 1.7, GOLD, lives(34), scale=k) + [one(b, 'haze', 2.8, GOLD[1], lives(36), .6, k), one(b, 'rays', 3.4, GOLD[3], lives(32, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 3., GOLD[4], lives(30, size=(.3, 1., 1.2)), 1., k),
                                                       one(b, 'flare', 4.2, ROSY[3], lives(40), 1., k, near=2.)] + cone
            + spray(b, 16, 1.1, .05, (GOLD[3], GOLD[4], ROSY[3]), 36, scale=k, reach=3., seed=3) + swarm(b, 'shard', 12, .14, ((40, 32, 30), (70, 56, 48)), 2.4, life=54, scale=k, up=.4, seed=5)
            + petals(b, 12, k, 76, high=1., ring=(.2, 1.8), seed=6) + swarm(b, 'haze', 12, .05, (GOLD[2], (205, 240, 130)), 2., life=70, scale=k, up=.6, seed=8))


def worn(ch):
    """012's own picture on each of the fighter's triangles (figure.load's order): which of ch.textures (n,), and the corners' places in it (n, 3, 2)"""
    which, places = [], []
    for i, p in enumerate(ch.parts):
        for j, mesh in enumerate(p.meshes):
            for g in ch.mesh_geometry(i, j):
                uv = np.asarray(g['uvs'], float).reshape(-1, 2)[np.asarray(g['tris'], int).reshape(-1, 3)]
                places.append(uv - np.floor(uv.mean(1, keepdims=True)))
                which += [ch.materials[mesh.material].textures[0]] * len(uv)
    return np.array(which), np.concatenate(places)


def afterimages(m, motion, frames, parts, colour, life, delay=0, light=.72, arms=GOLD[2]):
    """what NT leaves of a fighter on the way of a dash: 012's own body, pale in `colour` but with its own light and dark places, and `parts`, the weapons in hand, in `arms`, in the poses of `motion`
    at `frames` (30 a second), see-through, each left in the world where the fighter was then. For an effect on the fighter himself that begins `delay` ticks into the motion"""
    ch, P, T, B, W, part = figure.load(bytes(m.disc.read('obj/p_%s_1p.gmo' % m.code)))
    clip, rest, (which, uv), looks = next(x for x in ch.motions if x.name == motion), figure.bind_rest(ch), worn(ch), []
    for names, pale in (('p_' + m.code,), True), (parts, False):
        on = np.array([p[0] in names for p in part])
        for t in np.unique(which[on]):
            a = gim.decode(ch.textures[t].gim[4:]) / 255.                                      # (see-through where 012's is: the weapons are cut out)
            light_of = a[..., :3].max(-1, keepdims=True)
            a[..., :3] = (.3 + .7 * light_of ** .7) * np.array(colour) / 255 if pale else light_of * np.array(arms) / 255
            looks.append((on & (which == t), m.picture(a)))
    out = []
    for f, M in zip(frames, figure.poses(ch, clip, np.array(frames, float))):
        Q = figure.skin(P, B, W, M @ rest)
        N = np.cross(Q[T[:, 1]] - Q[T[:, 0]], Q[T[:, 2]] - Q[T[:, 0]])
        up = np.repeat(.5 + .5 * N[:, 1:2] / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12), 3, 1)[..., None]       # (lighter above, so that arms and legs show)
        for on, picture in looks:
            shade = np.concatenate([np.repeat(.36 + .2 * up[on], 3, -1), np.ones_like(up[on])], -1)
            out.append(Piece(m.mesh(Q, T[on], uv[on], shade, picture, ALPHA, pieces=3, solid=True), 2 * f - delay, life, shed=(200, 3),
                             c=[(0, (1.3, 1.3, 1.3, 0)), (3, (1.3, 1.3, 1.3, light)), (life // 3, (1, 1, 1, light)), (life, (1, .85, .92, 0))]))
    return out


def lightning_strike(m, nt, length=None, k=1.):
    """Lightning's Lightning Strike. Round her: a ring of blue-white strikes, blinding at their feet. Where it hits (`length`): a rosy white burst full of petals"""
    b = Book(m, nt, 'tht100')
    if length:
        return ([one(b, 'haze', 2.8, ROSY[2], lives(44), .8, k), one(b, 'rays', 3.2, (225, 222, 232), lives(36, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.8, WHITE, lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'core', .9, WHITE, lives(22), 1., k)]
                + shine(b, 1.7, ROSY, lives(38), scale=k) + flicker(b, BOLT, 1.7, (WHITE,), 3, life=44, scale=k, seed=7) + spray(b, 14, .9, .045, (STORM[3], ROSY[3]), 34, scale=k, reach=2.6, seed=4) + petals(b, 30, k, 92, high=1.4, ring=(.2, 2.5)))
    ring = [(1.9 * np.cos(a), 1.9 * np.sin(a), .2) for a in np.pi / 3 * np.arange(6) + .5]
    return (pillars(b, ring, 6., 40, k, late=10, seed=5, heats=((STORM[0], STORM[2], WHITE), (STORM[1], STORM[3], WHITE)))
            + [one(b, kind, wide, colour, lives(32), 1., k, at=(x, .15, z), start=2 * i) for i, (x, z, _) in enumerate(ring) for kind, wide, colour in (('haze', .9, STORM[2]), ('needles', .8, STORM[4]))])


def gabranth_start(m, nt):
    """how NT's Gabranth begins an HP attack: a red flash with a long level streak"""
    return raised(opening(Book(m, nt, 'dlc120'), CRIMSON, 1., 40), .6)


def execution(m, nt, length, part, k=1.):
    """Gabranth's Execution: red light round a white star flies at the foe with thin gold rays; a large white ball with a rosy rim bursts, flames of gold and orange and black bits fly out of it"""
    b, t, name = Book(m, nt, 'dlc120'), length - 4, 'execution_02_exp'
    if part == 'fly':
        return ([one(b, 'haze', .8, CRIMSON[2], lives(t), .7, k), one(b, 'needles', 1., GOLD[4], lives(t), .9, k, spin=1), one(b, 'flare', 2.2, CRIMSON[3], lives(t), .9, k)]
                + left(b, 'haze', 4, .07, (GOLD[3], CRIMSON[2]), .5, 22, 6, scale=k, ticks=t - 30))
    if part == 'hit':
        return (shine(b, 1.1, STORM, lives(30), scale=k) + [one(b, 'needles', 2.2, GOLD[4], lives(28, size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 2.6, STORM[3], lives(30), 1., k)] + spray(b, 12, 1., .04, (GOLD[3], WHITE), 30, scale=k, reach=2.2, seed=4)
                + swarm(b, 'shard', 6, .1, (DUSK[0],), 1.5, life=40, scale=k, seed=3))
    return ([one(b, 'haze', 3.2, CRIMSON[2], lives(38), .8, k), one(b, 'rays', 3.6, CRIMSON[3], lives(36, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 3.4, GOLD[3], lives(46, size=(.3, 1., 1.2)), 1., k, near=3.),
             one(b, 'core', 2., WHITE, lives(30), 1., k, near=3.)] + shine(b, 1.9, CRIMSON, lives(36), scale=k) + spray(b, 24, 1.2, .06, (GOLD[2], GOLD[3], BLAZE[2]), 48, scale=k, reach=3.2, seed=6)
            + dust(b, name, .5, k, life=t, flames=12, reach=1.9, up=.5, only=films(b, name, 90), heat=BLAZE, fire=.9, start=2, most=2.2) + swarm(b, 'shard', 16, .14, (DUSK[0], (40, 20, 14)), 2.8, life=64, scale=k, up=.4, seed=9)
            + swarm(b, 'haze', 14, .05, BLAZE[2:], 2.4, life=t - 6, scale=k, up=.6, seed=10))


def hatred(m, nt, length, part, k=1.):
    """Gabranth's Hatred: the red start, then a blinding white star with straight rays all ways, red at its edge, black bits in it; thin crossed rays stand a moment longer"""
    b, t = Book(m, nt, 'dlc120'), length - 4
    if part == 'sign':
        return once(raised(opening(b, CRIMSON, k, 40), .7 / k))
    out = ([one(b, 'haze', 3.8, CRIMSON[1], lives(38), .8, k), one(b, 'haze', 3., CRIMSON[4], lives(34), .95, k), one(b, 'core', 1.8, WHITE, lives(28), 1., k, near=3.), one(b, 'rays', 4.2, CRIMSON[3], lives(36, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 4., WHITE, lives(34, size=(.3, 1., 1.15)), 1., k, near=3.), one(b, 'needles', 3.6, WHITE, lives(38, size=(.3, 1., 1.2)), 1., k, near=3.)]
            + shine(b, 2.2, CRIMSON, lives(32), scale=k) + spray(b, 26, 1.5, .05, (WHITE, CRIMSON[3], CRIMSON[4]), 36, scale=k, reach=3.6, seed=3) + swarm(b, 'shard', 18, .13, (DUSK[0], (50, 8, 10)), 3.2, life=t - 6, scale=k, seed=5))
    for a in (0, 55, 118):
        x = one(b, 'flare', 3.8, WHITE, lives(38, size=(.8, 1., .7)), 1., k, start=16, near=2.5)
        out.append(replace(x, r=[(0, (0, 0, a))], s=[(i, (v, .35 * v, v)) for i, v in x.s]))
    return raised(out, 1. / k)


def fated_circle(m, nt, length, part, k=1.):
    """Squall's Fated Circle: a rosy white flash with a long violet and pink level streak, a red one goes round with sparks; the ring of blasts is orange, yellow and white with long rays, flames and embers"""
    b, t, name = Book(m, nt, 'eht100'), length - 4, 'fatedcircle_02_sparks'
    if part == 'slash':
        return ([one(b, 'haze', 3.8, RED[2], lives(34), .7, k)] + shine(b, 1.5, PINK, lives(30), scale=k) + [one(b, 'flare', 5., PINK[3], lives(36), 1., k, near=2.), one(b, 'flare', 3.4, WHITE, lives(30), 1., k, near=2.1), one(b, 'rays', 2.8, PINK[3], lives(28, size=(.3, 1., 1.2)), .8, k)]
                + [disc(b, 'crescent', 2.6, RED[1], lives(40, size=(.5, 1., 1.1)), .55, k, 14, start=4), disc(b, 'arcs', 3., CRIMSON[1], lives(52, size=(.5, 1., 1.15)), .8, k, -7, start=6), disc(b, 'haze', 3., CRIMSON[0], lives(t - 8), .5, k, start=4)]
                + swarm(b, 'haze', 24, .06, RED[2:], 3., life=t - 8, scale=k, up=.5, seed=3) + spray(b, 12, .8, .045, RED[2:], 40, scale=k, reach=3., seed=5))
    if part == 'blast':                                     # (many at a time: few pieces)
        return ([one(b, 'haze', 1.7, RED[2], lives(36), .65, k), one(b, 'core', .8, WHITE, lives(26), 1., k), one(b, 'rays', 2., GOLD[3], lives(32, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.1, GOLD[4], lives(30, size=(.3, 1., 1.2)), 1., k)] + shine(b, 1.2, RED, lives(30), scale=k)
                + spray(b, 5, .8, .05, RED[3:], 30, scale=k, reach=2., seed=4) + blaze(b, .7, 1.4, t - 16, k, n=4, start=4, light=.85, seed=2)[3:11])
    return (shine(b, 1.6, RED, lives(36), scale=k) + [one(b, 'rays', 3., RED[3], lives(34, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.8, GOLD[4], lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 3.2, PINK[3], lives(34), 1., k, near=2.)]
            + spray(b, 16, .9, .05, RED[2:], 36, scale=k, reach=2.6, seed=7) + swarm(b, 'haze', 14, .06, RED[2:], 2., life=t - 8, scale=k, up=.8, seed=8))


def soul_eater(m, nt, length=64, part='start', k=1.):
    """the Dark Knight's Soul Eater: violet smoke round him, a violet wave, a dark orb with a bright violet rim at his sword hand, white and violet stars where it hits, at last a large blast with dark smoke"""
    b, t, name = Book(m, nt, 'for100'), length - 4, 'souleater_03_exp'
    if part == 'start':
        return raised(opening(b, ORCHID, k, 34, .8), .3 / k) + raised(dust(b, 'souleater_00_wind', .6, k, life=t, flames=10, reach=.9, up=.9, only=films(b, 'souleater_00_wind', 42), heat=AMETHYST, fire=.7), .6 / k) + swarm(b, 'haze', 14, .05, ORCHID[2:], 1.4, life=t, scale=k, up=1., seed=4)
    if part == 'wave':
        return [one(b, 'haze', 1., ORCHID[1], lives(40), .6, k), one(b, 'crescent', 1.2, ORCHID[2], lives(36, size=(.6, 1., 1.3)), .9, k, spin=9), one(b, 'crescent', .9, WHITE, lives(32, size=(.6, 1., 1.3)), .8, k, spin=9)] + left(b, 'haze', 4, .06, ORCHID[2:], .6, 20, 5, scale=k, ticks=30)
    if part == 'orb':
        w = lives(t, size=(.3, 1., 1.))
        return ([one(b, 'haze', .95, AMETHYST[0], w, .8, k), one(b, 'orb', .6, DUSK[1], w, .95, k), one(b, 'ring', .62, ORCHID[3], w, 1., k, spin=4), one(b, 'arcs', .78, ORCHID[2], w, .9, k, spin=-5), one(b, 'crescent', .5, AMETHYST[2], w, .8, k, spin=8)]
                + flicker(b, SPARK, .8, (WHITE,), 2, life=t - 4, scale=k, seed=3) + left(b, 'haze', 3, .05, ORCHID[2:], .7, 22, 7, scale=k, ticks=t - 26))
    if part == 'stream':
        return left(b, 'puff', 4, .25, (ORCHID[0], AMETHYST[1], DUSK[2]), .5, 24, 7, light=.6, scale=k, ticks=t - 28, up=.3, near=.4)
    if part == 'star':
        return shine(b, 1., ORCHID, lives(t), scale=k) + [one(b, 'needles', 1.8, ORCHID[4], lives(t, size=(.3, 1., 1.2)), 1., k), one(b, 'rays', 1.8, ORCHID[3], lives(t, size=(.3, 1., 1.2)), .8, k)] + spray(b, 8, .6, .04, ORCHID[2:], t - 4, scale=k, reach=1.6, seed=3)
    return ([one(b, 'haze', 3., ORCHID[1], lives(44), .8, k), one(b, 'dome', 2.2, DUSK[2], lives(56, size=(.4, 1., 1.15)), .7, k), one(b, 'rays', 3.2, ORCHID[3], lives(36, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 2.9, ORCHID[4], lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1., WHITE, lives(24), 1., k)]
            + shine(b, 1.8, ORCHID, lives(38), scale=k) + dust(b, name, .5, k, life=t, flames=9, reach=1.6, up=.7, only=films(b, name, 42, 39), heat=AMETHYST, fire=.8, start=3) + swarm(b, 'puff', 7, .7, (DUSK[1], DUSK[2], AMETHYST[0]), 1.6, life=t - 8, light=.6, scale=k, up=.7, start=4, seed=6)
            + spray(b, 18, .9, .05, ORCHID[2:], 38, scale=k, reach=2.7, seed=5) + swarm(b, 'haze', 16, .05, ORCHID[2:], 2.2, life=t - 8, scale=k, up=.8, seed=7))




def first_flash(m, nt, name, heat, up=.3, t=36, wide=1.):
    """how a fighter of NT (its file `name`) begins an HP attack: a flash in `heat` with a long level streak"""
    return raised(opening(Book(m, nt, name), heat, 1., t, wide), up)


def leaning(x, tilt, turn, spin):
    """a disc() that leans by `tilt` degrees (x, z), from `turn` on round its own middle, `spin` degrees in all"""
    return replace(x, r=[(0, (tilt[0], turn, tilt[1])), (x.life, (tilt[0], turn + spin, tilt[1]))])


def jecht_shot(m, nt, length, part, k=1.):
    """Jecht's Ultimate Jecht Shot (NT: Jecht Meteor): fire where he kicks; the rock bursts yellow and white with long rays, pink light round it, black rocks fly, fire and embers"""
    b, t, name = Book(m, nt, 'ten200'), length - 4, 'jechtshot_03_exp'
    if part == 'kick':
        return (shine(b, 1.5, BLAZE, lives(30), scale=k) + [one(b, 'rays', 2.6, BLAZE[2], lives(28, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.6, BLAZE[4], lives(28, size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 4., BLAZE[3], lives(36), 1., k, near=2.)]
                + dust(b, name, .5, k, life=t, flames=8, reach=1.5, up=.5, only=films(b, name, 60), heat=BLAZE, fire=.9, start=2) + spray(b, 14, .9, .05, BLAZE[2:], 34, scale=k, reach=2.6, seed=3))
    return ([one(b, 'haze', 3.9, ROSY[2], lives(50), .7, k), one(b, 'rays', 4., BLAZE[3], lives(44, size=(.3, 1., 1.2)), .9, k, near=3.), one(b, 'spikes', 3.6, BLAZE[4], lives(38, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1.5, WHITE, lives(30), 1., k)] + shine(b, 2.3, BLAZE, lives(44), scale=k)
            + dust(b, name, .5, k, life=t - 6, flames=16, reach=2.2, up=.8, only=films(b, name, 60), heat=BLAZE, fire=.9, start=3, most=2.4) + rocks(b, (83, 84), 124, 12, .5, (.4, 2.6), 2.6, t - 14, k, colour=(70, 52, 46), seed=7)
            + spray(b, 22, 1.2, .06, BLAZE[2:], 46, scale=k, reach=3.4, seed=5) + swarm(b, 'haze', 20, .06, BLAZE[2:], 2.8, life=t - 10, scale=k, up=1., seed=8))


def saints_fall(m, nt, length, part, k=1.):
    """the Paladin's Saint's Fall: a violet crescent in a ball of violet glass as he swings, blue-white light streams behind him down to the floor; a blinding blue-white star with straight rays, white splinters fly"""
    b, t = Book(m, nt, 'for100'), length - 4
    if part == 'swing':
        return ([one(b, 'dome', 1.3, LILAC[1], lives(t), .7, k), one(b, 'crescent', 1.15, AMETHYST[2], lives(38, size=(.5, 1., 1.2)), .9, k, spin=10), one(b, 'arcs', 1.3, LILAC[2], lives(t), .7, k, spin=-6)] + shine(b, .7, STORM, lives(36), scale=k)
                + swarm(b, 'haze', 10, .05, STORM[2:], 1.3, life=t - 5, scale=k, up=.3, seed=3))
    if part == 'fall':
        return left(b, 'haze', 4, .55, (STORM[1], STORM[2], LILAC[1]), .25, 26, 5, light=.55, scale=k, ticks=t - 32) + left(b, 'haze', 4, .06, STORM[2:], .6, 28, 6, scale=k, ticks=t - 34, seed=4)
    if part == 'rush':
        return [one(b, 'haze', 1.5, STORM[1], lives(t), .6, k), one(b, 'rays', 2., STORM[3], lives(t, size=(.3, 1., 1.2)), .7, k), one(b, 'flare', 2., STORM[3], lives(t), .8, k)] + spray(b, 10, .9, .05, STORM[2:], t, scale=k, reach=2.2, seed=5, late=2)
    big = 1. if part == 'burst' else .6                     # (the burst: NT's last one, he lands)
    return ([one(b, 'haze', 3. * big, LILAC[0], lives(44), .7, k), one(b, 'rays', 3.4 * big, STORM[3], lives(36, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 3.2 * big, WHITE, lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1. * big, WHITE, lives(24), 1., k)] + shine(b, 1.9 * big, STORM, lives(38), scale=k)
            + spray(b, int(20 * big), 1., .05, STORM[2:], 38, scale=k, reach=3. * big, seed=6) + swarm(b, 'shard', int(16 * big), .15, (WHITE, (222, 226, 240)), 2.4 * big, life=t - 6, scale=k, up=.5, seed=7) + swarm(b, 'haze', int(12 * big), .05, ORCHID[2:], 2.2 * big, life=t - 6, scale=k, up=.5, seed=8))


def energy_rain(m, nt, length, part, k=1.):
    """Tidus's Energy Rain: a fan of white-gold beams out of the floor, a ball of violet glass with lightning round him, a rain of white and violet bolts; they burst white and violet, black splinters fly"""
    b, t = Book(m, nt, 'ten100'), length - 4
    if part == 'ball':
        return [one(b, 'dome', 1.3, LILAC[2], lives(t), .7, k, start=2), one(b, 'haze', 1.2, AMETHYST[1], lives(t), .5, k)] + flicker(b, SPARK, 1.4, (WHITE,), 2, life=t - 6, scale=k, seed=3)
    if part == 'bolt':                                      # (many at a time: few pieces)
        w = lives(hold=(3, 8))
        return [one(b, 'haze', .6, ORCHID[1], w, .7, k), one(b, 'haze', .3, WHITE, w, 1., k, near=.6)] + left(b, 'haze', 2, .2, (ORCHID[2], LILAC[3]), .05, 18, 4, light=.8, scale=k, grow=(1., .7, .2))
    big = 1. if part == 'burst' else .5
    out = [one(b, 'haze', 2.8 * big, ORCHID[1], lives(min(46, t)), .75, k), one(b, 'rays', 3. * big, LILAC[3], lives(28, size=(.3, 1., 1.2)), .9, k), one(b, 'core', .9 * big, WHITE, lives(24), 1., k)] + shine(b, 1.8 * big, ORCHID, lives(30), scale=k) + spray(b, int(14 * big), .9, .05, ORCHID[2:], 27, scale=k, reach=2.6 * big, seed=4, late=2)
    return out + swarm(b, 'shard', int(20 * big), .16, (DUSK[0], (30, 16, 40)), 2.1 * big, life=t - 4, scale=k, up=.9 * big, seed=6)


def narrow_beams(b, picture, n, ring, high, wide, lean, colour, light, seed=1):
    """n shafts of light that stand in a ring on the floor and lean outward by `lean` degrees, each `high` m long and `wide` m to each side at its top: two sheets through each other, with the
    right half of NT's `picture` (a point below, wide above;, it fades upward) -> one mesh"""
    rng, P, T, uv, C, c = np.random.default_rng(seed), [], [], [], [], [x / 255 for x in half(colour)]
    for i in range(n):
        a, d, h, w = 2 * np.pi * (i + rng.uniform(-.3, .3)) / n, np.radians(rng.uniform(*lean)), rng.uniform(*high), rng.uniform(*wide)
        out, side = np.array([np.cos(a), 0, np.sin(a)]), np.array([-np.sin(a), 0, np.cos(a)])
        up = np.cos(d) * np.array([0, 1, 0]) + np.sin(d) * out
        for q in (side, np.cross(up, side)):
            k = len(P)
            P += [out * ring + up * y + q * x for x, y in ((-w, 0), (w, 0), (w, h), (-w, h))]
            for t in ((0, 1, 2), (0, 2, 3)):
                T.append([k + x for x in t])
                uv.append([((.51, .99), (.99, .99), (.99, .02), (.51, .02))[x] for x in t])
                C.append([(*c, 8 / 15 * light)] * 3)
    return b.m.mesh(np.array(P), np.array(T), np.array(uv), np.array(C), b.picture(picture, ALPHA), ALPHA)


def rain_start(m, nt):
    """how NT's Tidus begins it: a ring of narrow white shafts of light shoots up out of the floor round him, their edges pale gold"""
    b, t, out = Book(m, nt, 'ten100'), 38, []
    for i in range(3):
        for wide, colour, light in (((.3, .5), GOLD[3], .55), ((.14, .26), WHITE, 1.)):
            out.append(Piece(narrow_beams(b, 17, 7, .35 + .2 * i, (2., 3.4), wide, (10 + 7 * i, 18 + 7 * i), colour, light, seed=i + 1), 2 * i, t, near=.1, s=[(0, (1, .2, 1)), (7, (1, 1, 1)), (t, (1.1, 1.15, 1.1))], c=[(0, (1, 1, 1, 0)), (3, (1, 1, 1, 1)), (18, (1, 1, 1, .9)), (t, (1, 1, 1, 0))]))
    return out + swarm(b, 'haze', 14, .05, GOLD[2:], 1.3, life=52, up=1.5, seed=4)


def meteodrive(m, nt, length, part, k=1.):
    """Tifa's Meteodrive: white-gold rays as she throws, a golden streak falls with her; where they land a white and orange burst, then a pillar of fire stands there, its smoke dark red"""
    b, t = Book(m, nt, 'dlc110'), length - 4
    if part == 'throw':
        return shine(b, 1.3, GOLD, lives(36), scale=k) + [one(b, 'rays', 3., GOLD[3], lives(34, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.8, WHITE, lives(32, size=(.3, 1., 1.2)), .9, k)] + left(b, 'haze', 4, .5, (GOLD[1], BLAZE[2], GOLD[2]), .15, 26, 4, light=.7, scale=k, ticks=t - 32) + left(b, 'haze', 4, .06, GOLD[2:], .6, 30, 6, scale=k, ticks=t - 36, seed=4)
    return ([one(b, 'haze', 3.6, BLAZE[1], lives(44), .8, k), one(b, 'rays', 3.8, BLAZE[3], lives(38, size=(.3, 1., 1.2)), .9, k, near=3.), one(b, 'spikes', 3.5, GOLD[4], lives(34, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1.3, WHITE, lives(26), 1., k)] + shine(b, 2.1, BLAZE, lives(38), scale=k)
            + raised(blaze(b, 1.5, 4.2, 104, k, n=24, start=10, seed=5), -1.75 / k) + swarm(b, 'puff', 9, .8, ((60, 8, 6), (36, 8, 10)), .9, life=92, light=.5, scale=k, start=40, up=2.6, seed=6) + spray(b, 20, 1.1, .055, BLAZE[2:], 42, scale=k, reach=3.2, seed=7)
            + swarm(b, 'shard', 12, .15, ((40, 30, 26), (64, 50, 42)), 2.6, life=70, scale=k, up=.9, seed=9))


def rod(b, axis, ends, wide, colour, way, light, k, near=.3):
    """a long glow along an axis (0: x, 1: y, 2: z) of the bone, between `ends` m, `wide` m to each side: two sheets through each other"""
    along, side, other = np.roll(np.eye(3), axis, 1)
    P = np.array([q * y * wide + along * x for q in (side, other) for x, y in ((ends[0], -1), (ends[0], 1), (ends[1], 1), (ends[1], -1))]) / k
    T, uv = np.array([(0, 1, 2), (0, 2, 3), (4, 5, 6), (4, 6, 7)]), np.array([(0, 0), (1, 0), (1, 1), (0, 1)] * 2, float)
    return Piece(b.m.mesh(P, T, uv[T], np.full((4, 3, 4), (*(c / 255 for c in half(colour)), 8 / 15)), mask(b, 'haze'), ALPHA), 0, near=near, **way(light))


def gungnir(m, nt, length, part, k=1.):
    """Kain's Gungnir: the lance glows gold with a white star at his hand, flies as a golden streak, and a large white flash becomes a ball of yellow fire"""
    b, t, name = Book(m, nt, 'for110'), length - 4, 'gungnir_05_exp_lv1'
    w = lives(hold=(8, 12))
    if part == 'lance':                                     # (y runs along it, to its butt)
        return [rod(b, 1, (-1.1, 1.9), .16, GOLD[1], w, .8, k), rod(b, 1, (-1., 1.7), .06, GOLD[3], w, 1., k, .5)] + shine(b, .45, GOLD, w, .8, k) + [one(b, 'needles', .8, GOLD[3], w, .8, k, spin=2)] + left(b, 'haze', 4, .06, GOLD[2:], .7, 26, 8, scale=k, up=.3)
    if part == 'fly':
        return [rod(b, 1, (-.6, 2.2), .2, GOLD[1], w, .8, k), rod(b, 1, (-.5, 2.), .08, GOLD[4], w, 1., k, .5)] + shine(b, .9, GOLD, w, scale=k) + [one(b, 'needles', 1.3, GOLD[4], w, .9, k, spin=4)] + left(b, 'haze', 4, .08, GOLD[2:], .5, 24, 5, scale=k)
    return raised([one(b, 'haze', 3.9, LILAC[1], lives(38), .7, k), one(b, 'rays', 4., LILAC[3], lives(34, size=(.3, 1., 1.2)), .9, k, near=3.), one(b, 'core', 2., WHITE, lives(30), 1., k, near=3.), one(b, 'spikes', 3.6, GOLD[4], lives(36, size=(.3, 1., 1.2)), 1., k)] + shine(b, 2.4, GOLD, lives(42), scale=k)
            + dust(b, name, .9, k, life=80, flames=20, reach=3.6, up=1.6, only=films(b, name, 70), heat=(BLAZE[1], BLAZE[2], GOLD[2], GOLD[3], GOLD[4]), fire=.95, start=8, most=3.6) + spray(b, 22, 1.2, .055, GOLD[2:], 44, scale=k, reach=3.3, seed=5) + swarm(b, 'haze', 20, .06, BLAZE[2:], 2.6, life=104, scale=k, up=1.2, seed=6), 1.1 / k)


def gungnir_start(m, nt):
    """how NT's Kain begins it: a violet flash, thin blue-white lines of light go round him"""
    b = Book(m, nt, 'for110')
    lines = [leaning(disc(b, 'arcs', wide, c, lives(44, size=(.6, 1., 1.2)), .8, 1., start=s), tilt, 90 * s, way) for s, wide, c, tilt, way in ((2, 2.6, STORM[3], (14, -10), 200), (5, 2.2, LILAC[3], (-24, 16), -220), (8, 2.9, STORM[2], (8, 26), 180))]
    return raised(opening(b, AMETHYST, 1., 38) + lines, .3)


def genesis_rock(m, nt, length, part, k=1.):
    """Golbez's Genesis Rock: violet fire on him, each rock in a ball of violet light with yellow-brown smoke; it bursts as a white and violet star, black rocks fly"""
    b, t = Book(m, nt, 'for200'), length - 4
    if part == 'rock':                                      # (several at a time: few pieces)
        w = lives(hold=(6, 8))
        return ([one(b, 'haze', 2.2, AMETHYST[1], w, .35, k, near=-.6)] + flicker(b, SPARK, 1.5, (WHITE,), 2, loop=34, scale=k, seed=2)   # (the light behind the rock)
                + left(b, 'puff', 2, .8, ((120, 92, 56), (88, 66, 44)), .9, 26, 9, light=.5, scale=k) + left(b, 'haze', 2, .09, ORCHID[2:], 1.5, 24, 8, scale=k, seed=3))
    if part == 'cast':                                      # (its middle is 1 m under his)
        return raised(dust(b, 'genesisrock_00_shoot', .5, k, life=t - 10, flames=10, reach=1.1, up=1.4, only=films(b, 'genesisrock_00_shoot', 89, 87), heat=AMETHYST, fire=.75, most=1.6), 1.3 / k) + raised(swarm(b, 'shard', 12, .12, (DUSK[0], DUSK[1]), 1.9, life=t - 12, scale=k, up=1.2, seed=4)
                + swarm(b, 'haze', 14, .05, ORCHID[2:], 1.7, life=t - 12, scale=k, up=1.4, seed=5), 1. / k)
    return ([one(b, 'haze', 1.9, ORCHID[1], lives(40), .75, k), one(b, 'rays', 2.6, AMETHYST[3], lives(34, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 2.6, WHITE, lives(30, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1.1, WHITE, lives(24), 1., k)] + shine(b, 1.8, ORCHID, lives(34), scale=k)
            + rocks(b, (107,), 182, 11, .42, (.3, 2.3), 1.7, 54, k, colour=(60, 52, 66), seed=6, late=3) + swarm(b, 'puff', 12, 1.15, ((120, 92, 56), DUSK[2], AMETHYST[1]), 1.6, life=60, light=.8, scale=k, up=.6, seed=7)
            + spray(b, 16, 1., .05, ORCHID[2:], 36, scale=k, reach=3., seed=8))


def genesis_start(m, nt):
    """how NT's Golbez begins it: a blue flash with a long level streak, yellow and blue lightning"""
    b = Book(m, nt, 'for200')
    return first_flash(m, nt, 'for200', STORM, up=.6) + raised(flicker(b, tuple(('bolt', i, GOLD) for i in range(3)) + BOLT, 2.2, (WHITE,), 5, life=34, reach=1.2, seed=3), .8)


def planes(b, places, ends, life, k, heats, start=0):
    """upright planes of light, soft at both ends, between `ends` m, at `places` ((x, z, how wide) m), in turn in the colours `heats` (edge, core)"""
    w = lives(life, size=(.5, 1., 1.05), light=((0, 0), (.1, 1.), (.55, .9), (1, 0)))
    return [replace(rod(b, 1, ends, wide * q, c, w, v, k, near), start=start + i % 3, p=[(0, (x / k, 0, z / k))]) for i, (x, z, wide) in enumerate(places) for q, c, v, near in zip((1., .4), heats[i % len(heats)], (.8, 1.), (.3, .4))]


def planted(pieces):
    """the same pieces, left where the effect is born, also those that start later: they are born with the first and unseen until then"""
    out = []
    for x in pieces:
        n, late = x.start, lambda keys: [(0, keys[0][1])] * bool(x.start) + [(t + x.start, v) for t, v in keys]
        out.append(replace(x, start=0, life=n + x.life, p=late(x.p), r=late(x.r), s=late(x.s), c=([(0, (1, 1, 1, 0)), (n - .5, (1, 1, 1, 0))] if n else []) + [(t + n, v) for t, v in x.c], shed=(200, 3)))
    return out


def paladin_force(m, nt, length, part, k=1.):
    """the Paladin's Paladin Force: an orb of violet-blue glass with a ring at his hand, blue-white light where he cuts, a star round him as he dives, at last white and violet blades of light"""
    b, t = Book(m, nt, 'for100'), length - 4
    if part == 'orb':
        w = lives(hold=(4, 8)) if length == 60 else lives(t, size=(.3, 1., 1.05))
        return ([one(b, 'haze', .75, AMETHYST[1], w, .7, k), one(b, 'orb', .42, AMETHYST[2], w, .9, k), one(b, 'ring', .55, LILAC[3], w, 1., k, spin=3), one(b, 'arcs', .7, STORM[3], w, .8, k, spin=-3), one(b, 'needles', .6, WHITE, w, .9, k, spin=2)]
                + left(b, 'haze', 3, .05, STORM[2:], .6, 20, 7, scale=k, ticks=None if length == 60 else t - 24))
    if part == 'star':                                      # (012 shows it as what flies, and 2.7 times as large round him as he dives)
        return [one(b, 'needles', .42, WHITE, lives(hold=(4, 8)), .9, k, spin=3), one(b, 'haze', .3, STORM[2], lives(hold=(4, 8)), .7, k)] + left(b, 'haze', 3, .04, STORM[2:], .35, 20, 6, scale=k)
    if part == 'rush':
        return ([one(b, 'haze', 1.6, STORM[1], lives(t), .6, k), one(b, 'rays', 2.2, LILAC[3], lives(t, size=(.3, 1., 1.2)), .8, k), one(b, 'flare', 2.6, STORM[3], lives(t), .9, k)]
                + spray(b, 10, .9, .05, STORM[2:], t, scale=k, reach=2.3, seed=5, late=2))
    if part == 'cut':
        return (shine(b, 1.3, STORM, lives(30), scale=k) + [one(b, 'flare', 2.6, LILAC[3], lives(32), 1., k), one(b, 'needles', 2., WHITE, lives(28, size=(.3, 1., 1.2)), 1., k)] + spray(b, 12, .8, .045, STORM[2:], 30, scale=k, reach=2.2, seed=4)
                + swarm(b, 'shard', 8, .12, (WHITE, LILAC[3]), 1.7, life=t - 8, scale=k, up=.3, seed=3))
    return planted(blades_of_light(b, k, 44, ((LILAC[1], .5), (STORM[2], .5), (WHITE, .85)), -1.1) + shine(b, .7, LILAC, lives(26), .8, k)
            + swarm(b, 'shard', 12, .14, (WHITE, LILAC[3], STORM[3]), 1.8, life=t - 8, scale=k, up=1.8, seed=3) + swarm(b, 'haze', 18, .05, LILAC[2:], 1.6, life=t - 8, scale=k, up=2., seed=6))


def blades_of_light(b, k, life, heats, foot, high=(1.6, 3.4), ring=.15, wide=(.12, .24)):
    """long blades of light that shoot up and apart out of a small `ring` `foot` m up, one ring of them per (colour, strength); what is in the middle stays in sight"""
    out = []
    for i, (colour, light) in enumerate(heats):
        t = life - 3 * i
        mesh = narrow_beams(b, 17, 8, ring / k, tuple(x / k for x in high), tuple(x / k for x in wide), (8 + 11 * i, 20 + 13 * i), colour, light, seed=i + 2)
        out.append(Piece(mesh, 2 * i, t, near=.1, p=[(0, (0, foot / k, 0))], r=[(0, (0, 0, 0)), (t, (0, 25 - 20 * i, 0))], s=[(0, (.6, .1, .6)), (8, (1, 1, 1)), (t, (1.2, 1.15, 1.2))], c=[(0, (1, 1, 1, 0)), (3, (1, 1, 1, 1)), (.5 * t, (1, 1, 1, .85)), (t, (1, 1, 1, 0))]))
    return out


def triumphant_grasp(m, nt, length, part, k=1.):
    """Jecht's Triumphant Grasp: violet light in his hand, a ball of violet fire with a dark trail; where he grabs a blue-white star, then a cloud of violet and magenta fire with black rocks"""
    b, t, w = Book(m, nt, 'ten200'), length - 4, lives(hold=(5, 8))
    name = 'finger_01_exp'
    if part == 'hand':
        return ([one(b, 'haze', .6, ORCHID[1], w, .8, k), one(b, 'haze', .3, ORCHID[3], w, .9, k), one(b, 'needles', .55, ORCHID[4], w, .9, k, spin=3)] + left(b, 'puff', 3, .3, (ORCHID[0], DUSK[2], AMETHYST[1]), .35, 24, 7, light=.7, scale=k, near=.2)
                + left(b, 'haze', 3, .05, ORCHID[2:], .5, 22, 8, scale=k, seed=3))
    if part == 'charge':
        return shine(b, .9, ORCHID, lives(34), scale=k) + [one(b, 'rays', 1.9, PINK[2], lives(32, size=(.3, 1., 1.2)), .8, k), one(b, 'flare', 3., ORCHID[3], lives(36), 1., k)] + spray(b, 10, .7, .04, ORCHID[2:], 30, scale=k, reach=1.8, seed=3)
    if part == 'blast':                                     # (one after another along his way: few pieces)
        return ([one(b, 'haze', 1.5, ORCHID[1], lives(t), .8, k), one(b, 'rays', 1.9, ORCHID[3], lives(t, size=(.3, 1., 1.2)), .9, k)] + shine(b, 1., ORCHID, lives(t - 4), scale=k)
                + dust(b, name, .6, k, life=t, flames=4, reach=1., up=.3, only=films(b, name, 55), heat=ORCHID, fire=.8, most=1.5) + swarm(b, 'shard', 5, .14, (DUSK[0],), 1.4, life=t, scale=k, seed=4, late=1))
    return ([one(b, 'haze', 3.4, ORCHID[1], lives(46), .8, k), one(b, 'rays', 3.8, PINK[3], lives(38, size=(.3, 1., 1.2)), .9, k), one(b, 'spikes', 3.3, WHITE, lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'core', 1.2, WHITE, lives(26), 1., k)] + shine(b, 2., PINK, lives(38), scale=k)
            + dust(b, name, .8, k, life=t, flames=9, reach=2., up=.9, only=films(b, name, 55), heat=(DUSK[2], ORCHID[0], ORCHID[1], PINK[2], PINK[3]), fire=.75, start=3, most=2.4) + swarm(b, 'puff', 14, 1.7, (ORCHID[1], AMETHYST[1], DUSK[2], PINK[1]), 1.5, life=t - 6, light=1., scale=k, up=.8, seed=6)
            + rocks(b, (83, 84), 124, 9, .4, (.4, 2.2), 1.9, t - 30, k, colour=(46, 34, 52), seed=7, late=3) + spray(b, 16, 1., .05, ORCHID[2:], 40, scale=k, reach=3.1, seed=5))


def blasting_zone(m, nt, length, part, k=1.):
    """Squall's Blasting Zone: a magenta flash, a white star with violet rays on the raised blade, out of which a tall blade of golden fire with pink lightning stands; it falls as a line of fire, and bursts white and gold"""
    b, t, name = Book(m, nt, 'eht100'), length - 4, 'blastingzone_05_sword_l'
    bolts = tuple(('bolt', i, PINK) for i in range(3))
    if part == 'start':
        return raised(flicker(b, bolts, 1.1, (WHITE,), 3, life=t - 10, scale=k, reach=.5, seed=4) + swarm(b, 'haze', 16, .05, PINK[2:], 1.3, life=t - 4, scale=k, up=1.3, seed=2), .9 / k)\
            + raised([leaning(disc(b, 'arcs', w, c, lives(t - 6 - i, size=(.5, 1., 1.15)), .8, k, start=i), (x, z), 70 * i, 260) for i, (w, c, x, z) in enumerate(((1.5, GOLD[3], 5, -4), (2.1, GOLD[2], -6, 5), (2.7, GOLD[3], 3, 7)))], .25 / k)       # (FF8's golden wind over the floor)
    if part == 'blade':                                     # (y runs along it)
        w = lives(t, size=(.5, 1., 1.), light=((0, 0), (.12, 1.), (.8, 1.), (1, 0)))
        return ([rod(b, 1, (.2, 9.), .6, BLAZE[2], w, .7, k), rod(b, 1, (.2, 8.5), .3, GOLD[3], w, .9, k, .4), rod(b, 1, (.2, 8.), .12, WHITE, w, 1., k, .5)] + [one(b, 'needles', .7, PINK[3], w, .7, k, spin=-1)]
                + [x for y in (1.5, 3., 4.5) for x in flicker(b, bolts, 1.1, (WHITE,), 1, life=t - 12, scale=k, at=(0, y, 0), reach=.2, seed=int(2 * y))] + swarm(b, 'haze', 12, .06, BLAZE[2:], 1.5, life=t - 8, scale=k, seed=5))
    if part == 'line':
        places = ((0, 0, .34), (.3, 1.2, .22), (-.25, -1.2, .24))
        return (pillars(b, places, 2.4, t - 10, k, late=6, seed=3, heats=((BLAZE[1], BLAZE[3], WHITE), (PINK[1], BLAZE[3], WHITE))) + blaze(b, .8, 1.8, t - 2, k, n=10, seed=2)[3:] + raised(flicker(b, bolts, 1.2, (WHITE,), 2, life=t - 12, scale=k, reach=.5, seed=6), .7 / k))
    big = 1. if part == 'end' else .6
    return ([one(b, 'needles', 1.5 * big, GOLD[3], lives(24, size=(.3, 1., 1.2)), .8, k)] + flicker(b, bolts, 1.2 * big, (WHITE,), 2, life=32, scale=k, reach=.3, seed=3)
            + spray(b, int(20 * big), 1., .05, (GOLD[3], GOLD[4], PINK[3]), 36, scale=k, reach=3. * big, seed=5) + swarm(b, 'haze', int(18 * big), .06, BLAZE[2:], 2.4 * big, life=t - 8, scale=k, up=.9, seed=6))


def rough_divide(m, nt, length, part, k=1.):
    """Squall's Rough Divide after FF8: blue-violet light along the blade; the cut throws up dark stone and yellow streaks, white-blue whirls of light drift up, then a slanting column of violet and gold light stands"""
    b, t, w = Book(m, nt, 'eht100'), length - 4, lives(hold=(4, 8))
    if part == 'blade':                                     # (y runs along it)
        w = lives(t, size=(.5, 1., 1.))
        return [rod(b, 1, (-.2, 1.5), .16, VIOLET[1], w, .7, k), rod(b, 1, (-.1, 1.4), .06, CYAN[3], w, 1., k, .4)] + swarm(b, 'haze', 10, .05, (CYAN[2], VIOLET[2]), .9, life=t - 5, scale=k, seed=3)
    if part == 'dash':
        return left(b, 'haze', 3, .3, (VIOLET[1], STORM[1]), .15, 22, 4, light=.5, scale=k) + left(b, 'haze', 4, .05, STORM[2:], .6, 24, 6, scale=k, seed=4)
    rng, whirls, column = np.random.default_rng(5), [], []
    for i in range(7):                                      # (each a small light with thin arcs round it)
        a, far, up, s, size, life = 2.4 * i, rng.uniform(.5, 1.5), rng.uniform(.6, 2.4), 4 + 2 * i, rng.uniform(.28, .5), int(rng.uniform(30, 42))
        way = [(0, (0, 0, 0)), (.4 * life, tuple(np.array((np.cos(a) * far, up * .6, np.sin(a) * far)) / k)), (life, tuple(np.array((np.cos(a) * far * 1.2, up, np.sin(a) * far * 1.2)) / k))]
        whirls += [replace(one(b, kind, wide * size, c, lives(life), light, k, s, spin), p=way) for kind, wide, c, light, spin in (('haze', .8, STORM[3], .8, 0), ('arcs', 1., CYAN[3], .9, 8))]
    for i, (x, wide, edge, core) in enumerate(((0, .8, VIOLET[2], WHITE), (.45, .55, VIOLET[1], VIOLET[3]), (-.45, .55, VIOLET[1], VIOLET[3]), (.85, .35, GOLD[1], GOLD[3]), (-.85, .35, GOLD[1], GOLD[3]), (1.15, .18, GOLD[2], GOLD[4]), (-1.2, .18, GOLD[2], GOLD[4]))):
        column += [replace(rod(b, 1, (-2., 3.6), wide * q, c, lives(t - 22, size=(.4, 1., .8)), v, k, near), start=8 + 2 * (i // 2), p=[(0, (x / k, 0, (i % 3 - 1) * .2 / k))], r=[(0, (0, 0, -22))]) for q, c, v, near in ((1., edge, .6, .1), (.4, core, .85, .15))]
    return planted(whirls + column + [one(b, 'needles', 1.3, WHITE, lives(18, size=(.3, 1., 1.2)), .8, k)] + spray(b, 14, 1.1, .05, (GOLD[3], GOLD[4]), 30, scale=k, reach=2.8, seed=5)
            + swarm(b, 'shard', 18, .17, ((62, 58, 54), (38, 36, 36), (96, 90, 82)), 2., life=t - 10, scale=k, up=.9, seed=6))          # (the one who is hit flies off with the effect: all stays where the cut was)


def rough_start(m, nt):
    """how FF8's Squall begins it: walls of cyan light stand round him, violet lightning between them, a few red streaks. They stand apart: he stays in sight"""
    b, t = Book(m, nt, 'eht100'), 40
    places, w = [(1.35 * np.cos(a), 1.35 * np.sin(a), w) for a, w in zip(np.radians(np.arange(10, 370, 45)), (1.2, .8, 1.4, .9, 1.2, .8, 1.3, 1.))], lives(t, size=(.6, 1., 1.05), light=((0, 0), (.12, 1.), (.5, .8), (1, 0)))
    walls = [replace(rod(b, 1, (-.6, high), wide * q, c, w, v, 1., .1), start=i % 3, p=[(0, (x, 0, z))]) for i, (x, z, wide) in enumerate(places) for q, c, v, high in ((1., (CYAN[0], STORM[0])[i % 2], .55, 3.2), (.6, CYAN[1], .5, 2.9), (.25, CYAN[3], .45, 2.5))]
    return planted(walls + [x for i in range(3) for x in flicker(b, SPARK, 1.3, (WHITE,), 1, life=t - 6, at=(1.2 * np.cos(2.1 * i), 1.2, 1.2 * np.sin(2.1 * i)), reach=.15, seed=3 + i)]
            + spray(b, 9, 1.6, .07, (CRIMSON[1], RED[1]), t - 4, at=(0, 1., 0), reach=2.6, seed=8))                                       # (he leaps out of them)


def jecht_shots(m, nt, length, part, k=1.):
    """Tidus's Jecht Shot: at each kick a blue-white star with large thin rings that run out, blue-white light round the ball, at last a great white ball in rings"""
    b, t = Book(m, nt, 'ten100'), length - 4
    if part == 'ball':
        w = lives(hold=(4, 7))
        return [one(b, 'haze', .6, BLUE[1], w, .6, k), one(b, 'needles', .7, BLUE[3], w, .8, k, spin=4)] + left(b, 'haze', 3, .35, (BLUE[1], STORM[2], BLUE[2]), .15, 20, 4, light=.6, scale=k) + left(b, 'haze', 3, .06, BLUE[2:], .5, 22, 6, scale=k, seed=4)
    big = {'kick': .7, 'hit': .6, 'end': 1.}[part]
    circles = [one(b, 'ring', w * big, c, lives(min(t - 10, 44) - 3 * i, size=(.2, .85, 1.15)), .7, k, start=3 * i) for i, (w, c) in enumerate(((2.9, BLUE[3]), (2.1, STORM[2])))]
    return (circles + [one(b, 'needles', 1.2 * big, BLUE[3], lives(22, size=(.3, 1., 1.2)), .8, k)] + spray(b, int(18 * big), .9, .045, BLUE[2:], 34, scale=k, reach=3. * big, seed=5)
            + swarm(b, 'haze', int(16 * big), .05, BLUE[2:], 2.4 * big, life=t - 6, scale=k, up=.3, seed=6))


def jecht_shots_start(m, nt):
    """how NT's Tidus begins it: a wind round him (the shafts are 012's own)"""
    b = Book(m, nt, 'ten100')
    return raised([leaning(disc(b, 'arcs', w, BLUE[3], lives(40, size=(.5, 1., 1.2)), .6, 1., start=s), (x, z), 90 * s, 200) for s, w, x, z in ((3, 1.5, 10, -8), (7, 1.9, -12, 9))], .8)


GATE_SLABS = ((175, 2.1, 1.9, 20), (-156, 2.5, 2.8, 17), (-131, 2.1, 4., 13), (-106, 2.3, 2.2, 20), (133, 2.2, 3.4, 14), (-70, 2.2, 3.3, 14), (95, 2.3, 1.6, 24), (75, 2.4, 1.7, 24), (52, 2.2, 3.8, 13), (20, 2., 1.8, 22), (-28, 2.1, 1.9, 20), (0, 2.6, 2.8, 17),
              (-46, 2.5, 2.5, 20), (155, 2.4, 2.5, 20), (114, 2.5, 2.2, 20))                          # (where 012's own stand and as tall, three in the gaps; he looks along 90: low there, so that one sees whom he fights)


def slabs(b, meshes, picture, places, life, k, heat, start=0):
    """NT's slabs of rock (its `meshes`, 1 m tall, the foot at 0), one at each (azimuth in degrees, m from the middle, m tall, degrees it leans out): half as wide as tall, thrust up out of the floor, they stand, then sink back.
    Seen from inside the ring only, as 012's own: those between the camera and the fighter do not hide him"""
    made, out = [], []
    for q in meshes:
        mesh = b.meshes[q]
        P, N, c, T = mesh.fields[gepk.POSITION][:, :3].astype(float), mesh.fields[gepk.NORMAL][:, :3].astype(float), mesh.fields[gepk.COLOUR].astype(float), mesh.triangles
        c[:, :3] = 255 * (.55 + .45 * np.clip(N @ (.45, .6, .66), 0, 1))[:, None]                      # (light and dark sides: 012 does not light an effect)
        T = T[(np.abs(P[T]) < 5).all((1, 2)) & (N[T].mean(1)[:, 2] > -.6) & (N[T].mean(1)[:, 1] < .85)]     # (without the far triangle that only makes its box large; z is to the middle; without the top, which alone would show of the near ones)
        face = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        T = np.where(((face * N[T].mean(1)).sum(1) < 0)[:, None], T[:, ::-1], T)
        b.meshes[q] = replace(mesh, fields={**mesh.fields, gepk.COLOUR: c}, triangles=T)
        made.append(b.mesh(q, picture, WHITE, 1., SOLID, side=512, heat=heat, solid=True, one_sided=True))
        b.meshes[q] = mesh
    for i, (turn, far, tall, lean) in enumerate(places):
        a, t = np.radians(turn), life - 2 * (i % 4)
        at = lambda u: (far * np.cos(a) / k, u * tall / k, far * np.sin(a) / k)
        tilt = lambda part: (part * lean * np.sin(a), np.degrees(np.arctan2(-np.cos(a), -np.sin(a))) + 14 * (i % 3 - 1), -part * lean * np.cos(a))
        out.append(Piece(made[i % len(made)], start + i % 4, t, near=0, p=[(0, at(-.9)), (4, at(-.04)), (t - 12, at(-.07)), (t, at(-1.1))], r=[(0, tilt(.5)), (9, tilt(1.)), (t, tilt(1.15))], s=[(0, (.75 * tall / k, tall / k, .75 * tall / k))], c=[(0, (1, 1, 1, 1)), (t - 5, (1, 1, 1, 1)), (t, (1, 1, 1, 0))]))
    return out


def crater(b, shape, picture, life, k):
    """012's crater (its mesh `shape`, 7 m wide) in NT's rock"""
    P, c, T = shapes.old_shape(b.m.fep.refs('MDL')[shape].decode())
    c = np.column_stack([np.full((len(c), 3), .5), c[:, 3]])
    return [Piece(b.m.mesh(.7 * P / k, T, (P[:, [0, 2]] / 5)[T], c[T], b.picture(picture, SOLID, 512, .62), ALPHA), 0, life, p=[(0, (0, -.02 / k, 0))], c=[(0, (1, 1, 1, 1)), (life - 24, (1, 1, 1, 1)), (life, (1, 1, 1, 0))])]


def hells_gate(m, nt, length=None, part='fall', k=1.):
    """Sephiroth's Hell's Gate: shafts of green light fall with him; where he stops broad blades of green-white light, green smoke; where he reaches the
    floor ('floor') a crown of tall slabs of rock as well, in the place of 012's, which lean out of it between the blades, and dark rocks that fly"""
    b, t = Book(m, nt, 'sev200'), (length or 48) - 4
    if part == 'fall':
        ring = [(.55 * np.cos(a), .55 * np.sin(a), w) for a, w in zip(np.radians(np.arange(0, 360, 60)), (.16, .1, .2, .12, .18, .1))]
        return planes(b, ring, (-.6, 4.5), t, k, ((MAKO[1], MAKO[3]), (MAKO[2], MAKO[4]))) + left(b, 'haze', 4, .05, MAKO[2:], .6, 24, 6, scale=k, ticks=t - 28, seed=4)
    if part == 'hit':
        return [one(b, 'needles', 1.3, MAKO[3], lives(24, size=(.3, 1., 1.2)), .8, k)] + spray(b, 14, .9, .05, MAKO[2:], 34, scale=k, reach=2.6, seed=5) + swarm(b, 'haze', 14, .06, MAKO[2:], 2.2, life=60, scale=k, up=1., seed=6)
    return planted(blades_of_light(Book(m, nt, 'ten100'), k, 62, ((MAKO[1], .6), (MAKO[2], .55), (WHITE, .7)), -.1, (2.2, 4.4), .5, (.22, .5)) + [leaning(disc(b, 'arcs', w, GREY[2], lives(50, size=(.4, 1., 1.15)), .5, k, start=s), (x, z), 80 * s, 200) for s, w, x, z in ((2, 2.6, 5, -4), (6, 3.3, -4, 6))]
                   + swarm(b, 'puff', 12, 1.3, (MAKO[0], (70, 96, 92), (40, 62, 60)), 2.6, life=68, light=.4, scale=k, start=4, up=.8, seed=3)
                   + (crater(b, 28, 121, 94, k) + slabs(b, (64, 65, 66), 121, GATE_SLABS, 44, k, .62) + [x for x in rocks(b, (71, 72, 73), 121, 30, .3, (1., 3.8), 3.4, 84, k, start=2, seed=7, late=8, side=512, heat=.62) if abs(x.p[-1][1][0]) > .5 * abs(x.p[-1][1][2])] if part == 'floor' else [])   # (none at the camera behind him)
                   + swarm(b, 'haze', 24, .06, MAKO[2:], 3., life=84, scale=k, up=2.4, seed=8))


def heavens_light(m, nt, length, part, k=1.):
    """Sephiroth's Heaven's Light: a silver star and green motes on the blade as he draws it up, a tall soft column of pale blue and green light, motes that rise in it"""
    b, t = Book(m, nt, 'sev200'), length - 4
    if part == 'blade':
        return [one(b, 'needles', .8, STORM[3], lives(34, size=(.3, 1., 1.2)), .9, k), one(b, 'flare', 1.6, STORM[3], lives(34), .8, k)] + left(b, 'haze', 5, .05, (*MAKO[2:], STORM[3]), .6, 30, 5, scale=k, ticks=50, seed=3)
    if part == 'column':                                    # (012 puts it 4 m under his feet)
        bands = planes(b, ((0, 0, .75),), (0., 13.), 44, k, ((STORM[1], STORM[3]),)) + planes(b, [(far * np.cos(a), far * np.sin(a), w) for a, far, w in zip(np.radians(np.arange(20, 380, 60)), (.8, 1., .6, 1.1, .8, .9), (.34, .22, .4, .26, .3, .2))], (.5, 12.), 40, k, ((MAKO[0], MAKO[2]), (STORM[0], STORM[3])), start=2)
        return bands + raised(swarm(b, 'haze', 30, .07, (*MAKO[2:], STORM[3]), 1.5, life=100, scale=k, up=5., seed=5), 4. / k)
    return [one(b, 'needles', 1.4, STORM[3], lives(24, size=(.3, 1., 1.2)), .8, k)] + spray(b, 16, 1., .05, (MAKO[3], STORM[3], WHITE), 36, scale=k, reach=2.8, seed=5) + swarm(b, 'haze', 16, .06, (*MAKO[2:], STORM[3]), 2., life=70, scale=k, up=1.4, seed=6) + [
        leaning(disc(b, 'arcs', w, GREY[3], lives(44, size=(.5, 1., 1.2)), .6, k, start=s), (x, z), 90 * s, 240) for s, w, x, z in ((1, 1.7, 62, 10), (5, 2.1, 70, -14))]


def searchlight(m, nt, length, part, k=1.):
    """Cecil's Searchlight: a ball of violet glass in thin rings at his hand, which stays in the air as a small white light and shoots blue-white ones"""
    b, t, w = Book(m, nt, 'for100'), length - 4, lives(hold=(4, 8))
    if part == 'cast':
        x = lives(t, size=(.3, 1., 1.05))
        return [one(b, 'haze', .8, AMETHYST[1], x, .7, k), one(b, 'orb', .45, AMETHYST[2], x, .9, k), one(b, 'arcs', .85, STORM[3], x, .9, k, spin=-3), one(b, 'needles', .7, WHITE, x, .9, k, spin=2)] + swarm(b, 'haze', 14, .05, STORM[2:], 1.3, life=t - 6, scale=k, up=.3, seed=3)
    if part == 'light':
        return shine(b, .55, STORM, w, .9, k) + [one(b, 'ring', .42, LILAC[3], w, .9, k, spin=2), one(b, 'arcs', .6, STORM[3], w, .8, k, spin=-4), one(b, 'needles', .7, STORM[4], w, .8, k, spin=2)] + left(b, 'haze', 4, .05, STORM[2:], .6, 26, 8, scale=k, up=.2)
    if part == 'shoot':
        return [one(b, 'needles', .9, WHITE, lives(t, size=(.3, 1., 1.2)), .9, k), one(b, 'flare', 1.5, STORM[3], lives(t), .9, k)] + spray(b, 8, .5, .035, STORM[2:], t, scale=k, reach=1.2, seed=3, late=1)
    if part == 'shot':
        return [one(b, 'haze', .5, STORM[1], w, .8, k), one(b, 'haze', .25, WHITE, w, 1., k, near=.5), one(b, 'needles', .6, STORM[3], w, .8, k, spin=4)] + left(b, 'haze', 3, .26, (STORM[1], STORM[2], LILAC[2]), .05, 16, 3, light=.7, scale=k, grow=(1., .7, .2))
    big = 1. if part == 'hit' else .6
    return [one(b, 'haze', 1. * big, STORM[1], lives(26), .6, k), one(b, 'needles', 1.3 * big, WHITE, lives(24, size=(.3, 1., 1.2)), .9, k)] + spray(b, int(14 * big), .6, .04, STORM[2:], 30, scale=k, reach=1.8 * big, seed=4, late=2) + swarm(b, 'shard', int(10 * big), .1, (WHITE, LILAC[3]), 1.5 * big, life=t - 6, scale=k, up=.3, seed=5)


def spiral_cut(m, nt, length, part, k=1.):
    """Tidus's Spiral Cut: wind round him as he dives; where he lands a cloud of pink, violet and orange, golden streaks, dark stones, a red ring of wind"""
    b, t = Book(m, nt, 'ten100'), length - 4
    if part == 'wind':                                      # (also that of two of his other leaps)
        return [leaning(disc(b, 'arcs', w, GREY[3], lives(t - 6, size=(.5, 1., 1.2)), .6, k, start=s), (x, z), 90 * s, 260) for s, w, x, z in ((0, .9, 10, -8), (4, 1.2, -12, 9))]
    return raised([one(b, 'needles', 1.8, GOLD[3], lives(26, size=(.3, 1., 1.2)), .8, k)] + swarm(b, 'puff', 14, 1.1, (PINK[1], ORCHID[1], BLAZE[2], ROSY[2], AMETHYST[1]), 2.3, life=t - 26, light=.6, scale=k, start=2, up=1.3, seed=3)
                  + spray(b, 22, 1.1, .055, (GOLD[3], GOLD[4], PINK[3]), 42, scale=k, reach=3.4, seed=5) + swarm(b, 'haze', 20, .06, (*GOLD[2:], PINK[2]), 2.6, life=t - 20, scale=k, up=1.2, seed=6), .6 / k)\
        + [leaning(disc(b, 'arcs', w, c, lives(t - 10 - s, size=(.3, 1., 1.15)), .9, k, start=s), (x, z), 70 * s, 260) for s, w, c, x, z in ((2, 2.4, ROSY[1], 8, -10), (7, 3., ROSY[2], -12, 6))]\
        + rocks(Book(m, nt, 'ten200'), (83, 84), 124, 9, .26, (.5, 2.8), 2., t - 32, k, colour=(58, 50, 48), start=9, seed=7, late=3)


def straightarrow(m, nt, length, part, k=1.):
    """Firion's Straightarrow (NT: Bullseye): a blue-green star gathers on the bow, a long thin arrow of light; where it hits a wide line of light, long white splinters"""
    b, t, w = Book(m, nt, 'two100'), length - 4, lives(hold=(4, 8))
    if part == 'draw':
        x = lives(54, size=(.2, .8, 1.1), light=((0, 0), (.3, .7), (.8, 1.), (1, 0)))
        return [one(b, 'haze', .55, CYAN[1], x, .8, k), one(b, 'haze', .25, WHITE, x, 1., k, near=.5), one(b, 'needles', .9, CYAN[3], x, .9, k, spin=2)] + swarm(b, 'haze', 14, .05, CYAN[2:], 1.1, life=50, scale=k, seed=3)
    if part == 'shoot':
        return [one(b, 'needles', 1.3, WHITE, lives(24, size=(.3, 1., 1.2)), .9, k)] + spray(b, 16, .8, .04, CYAN[2:], 32, scale=k, reach=2.2, seed=4)
    if part == 'fly':
        return tail(b, .16, 3.6, CYAN, scale=k) + [one(b, 'haze', .4, CYAN[1], w, .8, k), one(b, 'haze', .2, WHITE, w, 1., k, near=.4), one(b, 'needles', .8, CYAN[3], w, .9, k, spin=4)] + left(b, 'haze', 4, .05, CYAN[2:], .4, 24, 5, scale=k)
    return ([one(b, 'haze', 1.8, CYAN[1], lives(30), .6, k), one(b, 'flare', 4.2, CYAN[3], lives(30), .9, k), one(b, 'needles', 1.9, WHITE, lives(30, size=(.3, 1., 1.2)), .9, k)]
            + spray(b, 14, 1.9, .13, (WHITE, CYAN[4], CYAN[3]), 44, scale=k, reach=2.6, seed=5) + spray(b, 16, .9, .06, CYAN[2:], 52, scale=k, reach=3.4, seed=9, late=2) + swarm(b, 'shard', 20, .28, (WHITE, CYAN[3], CYAN[4]), 2.8, life=50, scale=k, up=.4, seed=6))


def thunder_barret(m, nt, length, part, k=1.):
    """Squall's Thunder Barret (NT: Lightning Shot): a blue-white star in his hand, a strike of lightning out of the sky, forked blue-violet lightning round the one it hits"""
    b, t = Book(m, nt, 'eht100'), length - 4
    if part == 'hand':
        return shine(b, .5, STORM, lives(t), .9, k) + [one(b, 'needles', 1., STORM[4], lives(t, size=(.3, 1., 1.2)), .9, k), one(b, 'flare', 1.9, STORM[3], lives(t), .8, k)] + flicker(b, BOLT, .6, (WHITE,), 2, life=t - 8, scale=k, seed=3)
    if part == 'mark':                                      # (11 ticks long)
        return [one(b, 'haze', .6, STORM[1], lives(hold=(2, 4)), .6, k)]
    if part == 'bolt':
        return planes(b, ((0, 0, .5),), (-1., 13.), t - 4, k, ((STORM[1], WHITE),)) + strikes(Book(m, nt, 'tht100'), 2, 12., STORM[4], k, life=t, wide=.16) + spray(b, 10, .7, .045, STORM[2:], t - 3, scale=k, up=70, reach=2., seed=4, late=1)
    big = 1. if part == 'hit' else .5
    return [one(b, 'haze', 1.3 * big, AMETHYST[1], lives(30), .5, k), one(b, 'needles', 1.5 * big, WHITE, lives(24, size=(.3, 1., 1.2)), .8, k)] + flicker(b, BOLT + SPARK, 1.4 * big, (WHITE,), 3, life=min(t - 8, 36), scale=k, reach=.3, seed=5)\
        + spray(b, int(14 * big), .8, .045, (STORM[3], AMETHYST[3], WHITE), min(t - 4, 32), scale=k, reach=2.4 * big, seed=6) + swarm(b, 'shard', int(16 * big), .13, (WHITE, LILAC[2], STORM[2]), 1.9 * big, life=min(t - 5, 46), scale=k, up=.6, seed=7)


def braver(m, nt, length, part, k=1.):
    """Cloud's Braver: blue-green light along the sword, motes off it; where it strikes cyan light stands up out of the floor, blue wisps of wind run round it, pale stones fly"""
    b, t = Book(m, nt, 'sev100'), length - 4
    if part == 'sword':                                     # (y runs along it)
        w = lives(t, size=(.5, 1., 1.))
        return [rod(b, 1, (-1.3, 1.3), .24, CYAN[1], w, .6, k), rod(b, 1, (-1.2, 1.2), .08, CYAN[3], w, .9, k, .4)] + left(b, 'haze', 5, .05, CYAN[2:], .7, 28, 6, scale=k, up=.3, ticks=t - 32, seed=3)
    if part == 'fall':
        return [one(b, 'needles', .8, CYAN[3], lives(34, size=(.3, 1., 1.1)), .8, k)] + left(b, 'haze', 4, .32, (CYAN[0], CYAN[1], STORM[1]), .2, 24, 4, light=.5, scale=k, ticks=34) + left(b, 'haze', 4, .05, CYAN[2:], .7, 28, 6, scale=k, ticks=34, seed=4)
    if part == 'hit':
        return [one(b, 'needles', 1., CYAN[3], lives(22, size=(.3, 1., 1.2)), .8, k)] + spray(b, 12, .7, .045, CYAN[2:], 30, scale=k, reach=2., seed=4) + swarm(b, 'haze', 10, .05, CYAN[2:], 1.6, life=t - 6, scale=k, up=.5, seed=5)
    wisps = [leaning(disc(b, 'arcs', w, c, lives(t - 10 - s, size=(.3, 1., 1.2)), .8, k, start=s), (x, z), 70 * s, 300) for s, w, c, x, z in ((1, 1.8, CYAN[2], 10, -8), (4, 2.4, CYAN[1], -14, 6), (8, 2.9, CYAN[3], 5, 14))]
    return planted(planes(b, ((.55, .3, .2), (-.5, .4, .26), (.2, -.6, .18), (-.35, -.5, .16)), (-1.2, 5.), 44, k, ((CYAN[1], CYAN[3]), (STORM[1], CYAN[4]))) + wisps + spray(b, 18, 1., .05, CYAN[2:], 38, scale=k, reach=3., seed=5) + rocks(Book(m, nt, 'ten200'), (83, 84), 124, 12, .26, (.6, 2.6), 2.2, t - 6, k, colour=(96, 108, 118), seed=7, late=2) + swarm(b, 'haze', 20, .06, CYAN[2:], 2.4, life=t - 6, scale=k, up=1.6, seed=6))


MAGENTA = (150, 10, 90), (225, 30, 130), (251, 70, 165), (255, 165, 215), (255, 240, 250)


def turned(mesh, way, k=1., angle=0., spin=0., start=0, near=.4, **more):
    """a piece that looks at the camera: `mesh`, turned `angle` degrees in the picture, and `spin` more a tick"""
    return Piece(mesh, start, face=1, near=near, r=[(0, (0, 0, angle)), (way['life'], (0, 0, angle + spin * way['life']))], **{**way, **more})


UP = (0, 2, 1)                                              # NT's z becomes our y


def flare_star(m, nt, length, part, k=1.):
    """Kuja's Flare Star, all of it NT's own: a violet and red star with a long level streak and pink lightning; balls of white-pink fire in a red net, in the place of 012's; they burst in a shell of red and pink fire
    with red and violet rays, and leave violet motes"""
    b, t = Book(m, nt, 'nin200'), length - 4
    red, violet, pink, orange = (255, 0, 0), (128, 0, 255), (255, 60, 150), (255, 128, 32)
    glow = lambda n, colour, wide: b.mesh(15, n, half(colour), wide / k, ALPHA)           # (mesh 15: a card 1 m wide)
    if part == 'start':
        w, short = lives(38, size=(.5, 1., 1.1)), lives(22, size=(.6, 1., 1.15))
        return ([turned(glow(7, violet, 3.2), w(.7)), turned(glow(15, (167, 79, 255), 2.6), w(.9), spin=.5), turned(glow(17, (255, 60, 40), 1.9), w(.8), spin=-.5), turned(b.mesh(58, 17, violet, (7. / k, .3 / k, 1.), ADD), w(1.), near=1.5),
                 turned(b.mesh(10, 12, violet, 11. / k, ADD), w(.7), spin=4), turned(b.mesh(3, 37, red, 7. / k, ADD), short(.35))]
                + [turned(b.mesh(q, 135, WHITE, 1.7 / k, ADD), short(1.), angle=a, start=s, near=.8) for q, a, s in ((59, 20, 0), (60, 140, 3), (61, 250, 6), (62, 320, 9))]
                + swarm(b, 'haze', 14, .05, (MAGENTA[2], BLAZE[3]), 1.8, life=t - 10, scale=k, up=.5, seed=3))
    if part in ('ball', 'shot'):
        w, wide = lives(hold=(4, 8)) if part == 'shot' else lives(hold=(8, 12)), .8 if part == 'ball' else .36
        return ([turned(glow(7, (150, 0, 24), wide * 3.4), w(.75)), turned(glow(7, (255, 0, 60), wide * 2.8), w(.7)), turned(b.mesh(70, 87, WHITE, wide / k, SOLID), w(1.), spin=5), turned(b.mesh(69, 57, red, 1.12 * wide / k, ADD), w(1.), spin=-7),
                 turned(glow(7, pink, wide * 1.5), w(1.), near=.7), turned(glow(12, WHITE, wide * .95), w(1.), near=.8), turned(b.mesh(58, 17, pink, (wide * 4.5 / k, wide * .22 / k, 1.), ADD), w(.9), near=.9)]
                + left(b, 'haze', 4, .05, (MAGENTA[2], BLAZE[3], VIOLET[2]), .5, 26 if part == 'ball' else 16, 8 if part == 'ball' else 5, scale=k, seed=3))
    shell, late, flash = lives(44, size=(.3, 1., 1.08)), lives(t, size=(.3, .95, 1.1)), lives(20, size=(.4, 1., 1.1))
    rng = np.random.default_rng(4)
    return ([turned(glow(7, (160, 0, 30), 6.4), shell(.6)), turned(b.mesh(70, 87, WHITE, 4.8 / k, SOLID), shell(.55), spin=1), turned(b.mesh(69, 57, red, 5. / k, ADD), shell(1.), spin=-1), turned(b.mesh(71, 36, red, 4.8 / k, ADD), late(.8)),
             turned(b.mesh(50, 37, orange, 4.8 / k, ADD), flash(.6)), turned(b.mesh(73, 129, (251, 36, 133), 5. / k, ADD), late(.9), spin=2), turned(glow(15, (167, 79, 255), 5.), flash(1.), near=1.2), turned(glow(16, WHITE, 3.), flash(.9), near=1.3), turned(b.mesh(58, 17, pink, (8. / k, .3 / k, 1.), ADD), shell(1.), near=1.5)]
            + [turned(b.mesh(23, q, c, (3.4 / k, 3.4 / k, far / k), ADD, axes=UP), shell(.9), angle=i * 40 + rng.uniform(-14, 14), start=i % 3, near=1.) for i, (q, c, far) in enumerate([(49, red, 5.), (7, violet, 4.), (49, WHITE, 4.4)] * 3)]
            + spray(b, 24, .8, .045, (BLAZE[2], BLAZE[3], MAGENTA[2]), min(t, 40), scale=k, reach=3.4, seed=5) + swarm(b, 'haze', 9, .45, (MAGENTA[1], VIOLET[1]), 2.4, life=t - 6, light=.7, scale=k, start=2, up=.5, seed=6))


def kujas_ultima(m, nt, length, part, k=1.):
    """Kuja's Ultima: a blue-violet flash with a red streak; balls of white-hot magenta fire fall with a tail, each bursts small; at last a large magenta and white burst with
    pink clouds"""
    b, t = Book(m, nt, 'nin200'), length - 4
    if part == 'start':
        w = lives(44, size=(.5, 1., 1.1))
        return ([one(b, 'haze', 2.4, VIOLET[1], w, .7, k)] + shine(b, .8, VIOLET, lives(36), .9, k) + [one(b, 'flare', 3.6, MAGENTA[2], w, .9, k, near=2.)]
                + swarm(b, 'haze', 22, .05, (MAGENTA[2], MAGENTA[3], DEEP[3]), 1.5, life=90, scale=k, up=2.2, seed=3))
    if part == 'ball':
        w = lives(hold=(4, 10))
        return ([one(b, 'haze', 1.5, MAGENTA[1], w, .9, k), one(b, 'haze', .75, MAGENTA[3], w, 1., k, near=.6), one(b, 'haze', .42, WHITE, w, 1., k, near=.8), one(b, 'needles', .8, MAGENTA[3], w, .8, k, spin=2)]
                + left(b, 'haze', 3, .7, (MAGENTA[1], MAGENTA[2]), .03, 22, 3, light=.9, scale=k, grow=(1., .6, .1)) + left(b, 'haze', 3, .05, (MAGENTA[2], DEEP[2]), .6, 26, 8, scale=k, seed=4))
    if part == 'hit':
        return [one(b, 'haze', 1.6, MAGENTA[1], lives(28), .8, k), one(b, 'needles', 1.6, MAGENTA[3], lives(22, size=(.3, 1., 1.2)), .9, k)] + spray(b, 9, .5, .035, (MAGENTA[2], MAGENTA[3]), 26, scale=k, reach=1.5, seed=3, late=2) + swarm(b, 'haze', 8, .06, (MAGENTA[2], DEEP[2]), 1.4, life=min(t, 48), scale=k, up=.3, seed=4)
    return ([one(b, 'haze', 4., MAGENTA[1], lives(50), .6, k), one(b, 'rays', 4.2, MAGENTA[2], lives(36, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 4., MAGENTA[3], lives(32, size=(.3, 1., 1.2)), 1., k)] + shine(b, 1.7, MAGENTA, lives(28), .9, k)
            + swarm(b, 'puff', 14, 1., (MAGENTA[1], MAGENTA[2], VIOLET[1]), 3., life=t - 8, light=.85, scale=k, start=3, up=.9, seed=3) + spray(b, 26, 1.1, .05, (MAGENTA[2], MAGENTA[3], DEEP[3]), 44, scale=k, reach=4.4, seed=5)
            + swarm(b, 'haze', 26, .07, (MAGENTA[2], MAGENTA[3], DEEP[2]), 4., life=t - 4, scale=k, up=1., seed=6))


def shockwave_pulsar(m, nt, length, part, k=1.):
    """Ultimecia's Shockwave Pulsar, all of it NT's own: a ball of dark polished metal with a white rim, in a white star with golden rays; it bursts in cream light inside a golden shell, with
    white rays and black cracks"""
    b, t, gold = Book(m, nt, 'eht200'), length - 4, (255, 200, 96)
    if part in ('hand', 'ball'):
        # (`near`: only the order of its own pieces: who stands before the ball hides it)
        d, hand = (.44, True) if part == 'hand' else (.6, False)
        # in her hand: a white star, a white ball in it that turns to metal, and the rays come in one after another; the one that flies has it all
        w = lambda born, light, big=1.: dict(life=56, hold=(44, 46), s=[(0, .3), (born, .3), (born + 10, big), (44, 1.), (56, 1.1)], c=[(0, (1, 1, 1, 0)), (born, (1, 1, 1, 0)), (born + 8, (1, 1, 1, light)), (46, (1, 1, 1, light)), (56, (1, 1, 1, 0))]) if hand else held(6, 10, light=light)
        metal = lambda heat, blend: b.mesh(97, 110, half(WHITE), 6.25 * d / k, blend, heat=heat)
        white = [turned(metal(((225, 222, 216), WHITE), SOLID), {**w(0, 1.), 'c': [(0, (1, 1, 1, 0)), (4, (1, 1, 1, 1)), (16, (1, 1, 1, 1)), (34, (1, 1, 1, 0))]}, spin=1.5, near=.04)] if hand else []
        return ([turned(b.mesh(15, 11, half((255, 236, 180)), 3. * d / k, ALPHA), w(0, .75, 1.35), near=.01), turned(metal(((6, 9, 12), (26, 38, 46), (92, 114, 124), (240, 248, 250)), SOLID), w(0, 1.), spin=1.5, near=.03), turned(b.mesh(98, 67, half((255, 226, 198)), 1.01 * d / k, ADD, side=128), w(0, .8), spin=-2, near=.05),
                 turned(b.mesh(94, 28, (255, 245, 215), 6.5 * d / k, ADD), w(0, 1.), near=.06)] + white
                # NT's rays as they are, all in NT's sizes (its ball is 1 m wide): a thin level line, and cones of light from the middle of the ball, each to its own side; the picture holds two kinds, a sharp and a soft one
                + [turned(b.mesh(q, n, half((255, 250, 226)), tuple(.85 * x * d / k for x in size), ALPHA, axes=UP, facing=.25, cell=cell), w(born, light), angle=a, spin=spin, near=.01) for q, n, cell, size, a, born, light, spin in (
                    (103, 34, (0, 2), (8., 8., 6.), 18, 10, 1., .05), (103, 34, (1, 2), (7., 7., 6.), 36, 16, .8, .05), (101, 35, None, (.8, .8, 8.), 86, 22, 1., 0), (102, 9, None, (1.5, 1.5, 6.), 86, 22, .8, 0),
                    (103, 34, (1, 2), (5., 5., 5.), 122, 26, .9, -.05), (103, 34, (1, 2), (5., 5., 5.5), -24, 30, .9, -.05), (103, 34, (0, 2), (5., 5., 4.6), -74, 34, .7, .05))])
    shell, flash, rng = lives(46, size=(.3, 1., 1.1)), lives(24, size=(.3, 1., 1.15)), np.random.default_rng(3)
    fan = lambda n, off: [(i + off) * 360 / n + rng.uniform(-12, 12) for i in range(n)]
    dark = [(20, 15, 10), (34, 26, 16)]
    return ([turned(b.mesh(106, 118, half((214, 196, 164)), 8. / k, ALPHA, side=128), shell(.45)), turned(b.mesh(105, 5, gold, 6.2 / k, ADD), shell(1.), near=.06), turned(b.mesh(31, 48, (255, 240, 200), 9.6 / k, ADD, side=128), shell(.9), spin=.5, near=.06),
             turned(b.mesh(15, 11, half((255, 240, 190)), 6. / k, ALPHA), flash(.9), near=.06), turned(b.mesh(15, 5, half((240, 180, 128)), 7. / k, ALPHA), shell(.5))]
            + [turned(b.mesh(18, 38, half((255, 250, 226)), (4. / k, 4. / k, 7. / k), ALPHA, axes=UP, side=128, facing=.25), lives(40, size=(.35, 1., 1.15))(.8), angle=a, start=i % 4, near=.04) for i, a in enumerate(fan(5, 0))]
            + [turned(b.mesh(103, 34, half((255, 250, 226)), (6. / k, 6. / k, 4.5 / k), ALPHA, axes=UP, facing=.25, cell=(i % 2, 2)), lives(34, size=(.35, 1., 1.15))(.9), angle=a, start=i % 3, near=.04) for i, a in enumerate(fan(5, .5))]
            + [turned(b.mesh(42, 83, (8, 6, 4), (1.6 / k, 1.6 / k, 3.2 / k), ALPHA, axes=UP, facing=.25, cell=(5 * i % 16, 16)), lives(40, size=(.4, 1., 1.1))(1.), angle=a, start=3, near=.02) for i, a in enumerate(fan(9, .5))]
            + swarm(b, 'core', 14, .06, dark, 3.2, life=56, scale=k, start=3, up=.4, seed=5) + swarm(b, 'haze', 16, .05, ((215, 180, 95), (250, 225, 150)), 2.8, life=64, scale=k, up=.8, seed=6))


def script(b, near, far):
    """two of the four words of NT's ring of writing, twice as large, so that they go round: from `near` to `far` m -> (the writing as two flat half rings, each with a picture of its word: NT's mesh has 12,000
    triangles; a wall 1 m high on the letters' outline)"""
    key = 'script', near, far
    if key not in b.made:
        P, T = b.points(107)
        P, T = P[:, :2], T[(P[T][..., 1] > 0).all(1)]
        lo, hi = (f(np.hypot(*P[np.unique(T)].T)) for f in (np.min, np.max))
        place = lambda q: (np.arctan2(q[:, 1], q[:, 0]) * 2 / np.pi, .04 + .92 * (np.hypot(*q.T) - lo) / (hi - lo))      # (how far round: 0..2, how far out: 0..1)
        level = lambda a, r, y=0.: np.stack([(near + (far - near) * r) * np.cos(a * np.pi), np.full(np.shape(a), y), -(near + (far - near) * r) * np.sin(a * np.pi)], -1)
        rings, (a, r) = [], place(P)
        for h in (0, 1):
            im = Image.new('L', (2048, 512))
            pen = ImageDraw.Draw(im)
            for q in T[(a[T].mean(1) // 1) == h]:
                pen.polygon([((a[i] - h) * 2048, r[i] * 512) for i in q], 255)
            x = np.asarray(im.resize((512, 128), Image.LANCZOS)) / 255.
            u, n = np.linspace(0, 1, 33), np.arange(32)
            uv = np.array([(i, j) for j in (0, 1) for i in u])
            tri = np.concatenate([np.stack([n, n + 1, n + 34], 1), np.stack([n, n + 34, n + 33], 1)])
            rings.append(b.m.mesh(level(uv[:, 0] + h, uv[:, 1]), tri, uv[tri], np.full((64, 3, 4), 8 / 15), b.m.picture(np.dstack([np.ones((128, 512, 3)), x]), True), ALPHA, pieces=4))
        # the outline: the foot of the walls NT lets rise from its letters, every third point of it
        P, T = b.points(117)
        q, same = np.unique(P[:, :2].round(4), axis=0, return_inverse=True)
        same, to = same.ravel(), {}
        for t in T:
            foot = [same[i] for i in t if P[i, 2] < .01]
            if len(foot) == 2 and foot[0] != foot[1] and min(q[foot][:, 1]) > 0:
                to.setdefault(foot[0], set()).add(foot[1])
                to.setdefault(foot[1], set()).add(foot[0])
        A, B = [], []
        while to:
            loop = [next(iter(to))]
            while loop[-1] in to:
                loop += [x for x in to.pop(loop[-1]) if x in to][:1]
            loop = loop[::3]
            A, B = A + loop, B + loop[1:] + loop[:1]
        foot = [np.array(place(q[x])) for x in (A, B)]
        n = np.arange(len(A))
        points = np.concatenate([level(*foot[0]), level(*foot[1]), level(*foot[1], 1.), level(*foot[0], 1.)])
        c = np.concatenate([np.full(2 * len(n), .5), np.full(2 * len(n), .02)])
        tri = np.concatenate([np.stack([n, n + len(n), n + 2 * len(n)], 1), np.stack([n, n + 2 * len(n), n + 3 * len(n)], 1)])
        uv = np.stack([np.full(len(c), .5), c], 1)
        b.made[key] = rings, b.m.mesh(points, tri, uv[tri], np.where(c[:, None] > .1, (32 / 255, 100 / 255, 1., 1.), (0, 0, .1, 1.))[tri], b.picture(28), ADD, pieces=4)
    return b.made[key]


def judgment_circle(b, k, high, way, r=2.6):
    """NT's magic circle on the floor, `r` m from its middle to its line: two squares in two circles, a broad ring, large writing round it from whose letters blue light rises, and round all of it low blue and tall violet walls
    of light, a veil and a violet ribbon. No wider than 012's own circle with its writing. 012 shows it `k` times as wide and `high` times as high (its meshes are in the package once for every size)"""
    far = 1.5 * r
    rings, wall = script(b, 1.03 * r, far)

    def put(mesh, light, spin=0., up=.05, tall=1., tint=None):
        w = way(light)
        w['s'] = [(t, (v / k, v * tall / high, v / k)) for t, v in w['s']]
        w['c'] = [(t, (*(tint or v[:3]), v[3])) for t, v in w['c']]
        return Piece(mesh, 0, near=.15, p=[(0, (0, up / high, 0))], r=[(0, (0, 0, 0)), (w['life'], (0, spin * w['life'], 0))], **w)
    level = lambda q, n, colour, light, wide=2 * r, tall=1., kind=ALPHA, spin=0., up=.03: put(b.mesh(q, n, colour, (wide, wide, tall), kind, axes=UP), light, spin, up)
    return ([level(25, 6, (14, 4, 40), .7, wide=2.2 * far), level(15, 5, (40, 12, 120), .8, wide=2.6 * far), level(110, 26, half((255, 215, 110)), 1., spin=.8, up=.05), level(110, 26, (64, 50, 20), .8, kind=ADD, spin=.8, up=.06), level(112, 26, half((255, 120, 30)), 1., up=.05)]
            + [put(x, 1., -.5, tint=(.85, .88, 1.)) for x in rings] + [put(wall, .04, -.5, tall=.7), put(wall, .02, -.5, tall=2.2)]
            + [level(111, 28, (120, 95, 30), .5, tall=.25, kind=ADD, spin=.8), level(115, 28, (20, 64, 190), .05, wide=2 * far, tall=.7, kind=ADD), level(115, 59, (128, 50, 255), .35, wide=2.05 * far, tall=3.2, kind=ADD, spin=1.),
               level(116, 49, (64, 32, 200), .8, wide=1.5 * far, tall=3., kind=ADD, spin=-1.5), put(b.mesh(118, 5, (200, 50, 220), (2 * far, 3., 2 * far), ADD), .2, .5)])


def hells_judgment(m, nt, length, part, k=1.):
    """Ultimecia's Hell's Judgment: pink balls at her hands; NT's magic circle in the place of 012's, also in the finish"""
    b = Book(m, nt, 'eht200')
    if part == 'hand':
        w = lives(hold=(8, 10))
        return [one(b, 'haze', .5, MAGENTA[1], w, .7, k, near=.01), one(b, 'needles', .6, MAGENTA[3], w, .9, k, spin=2, near=.02), one(b, 'haze', .16, WHITE, w, 1., k, near=.03)] + left(b, 'haze', 3, .04, MAGENTA[1:4], .4, 24, 8, scale=k, seed=3)
    if part == 'ring':                                      # (012 stretches it 3 times to the sides, 2 times up)
        gold = Piece(b.mesh(15, 5, half((255, 205, 90)), 7. / k, ALPHA, axes=UP), 0, 20, near=.2, hold=(17, 19), p=[(0, (0, .1 / k, 0))], **ways(16, [(0, .3), (.4, 1), (1, 1.15)], [(0, 0), (.2, .9), (1, 0)]))     # (once: unseen while the rest goes on)
        return judgment_circle(b, k, 2., lives(hold=(8, 14))) + [gold] + [Piece(b.mesh(19, 50, (120, 110, 255), (6. / k, 6. / k, 3.2 / k), ADD, axes=UP), 0, near=.2, r=[(0, (0, 0, 0)), (24, (0, 20, 0))], **held(8, 14, light=.4))]
    if part == 'hit':
        return [one(b, 'haze', .9, MAGENTA[1], lives(24), .6, k), one(b, 'needles', 1.1, BLAZE[4], lives(20, size=(.3, 1., 1.2)), .9, k)] + spray(b, 8, .5, .035, (MAGENTA[3], BLAZE[3]), 24, scale=k, reach=1.4, seed=3, late=2)
    return judgment_circle(b, k, k, lives(46, size=(.9, 1., 1.1)))          # (with 012's own beams: NT's over them are too much)


def stood(mesh, life, k=1., size=(.5, 1., 1.1), high=(.2, 1., 1.05), light=1., spin=0., angle=0., at=(0, 0, 0), start=0, near=.3):
    """an upright piece that grows out of the floor at `at` and turns round itself, `spin` degrees a tick"""
    return Piece(mesh, start, life, near=near, p=[(0, tuple(x / k for x in at))], r=[(0, (0, angle, 0)), (life, (0, angle + spin * life, 0))],
                 **ways(life, [(t, (a, h, a)) for t, a, h in zip((0, .2, 1), size, high)], [(0, 0), (.08, light), (.6, light * .9), (1, 0)]))


def ultimate_shield(m, nt, length, part, k=1.):
    """the Warrior's Ultimate Shield: blue light and violet lightning on the shield, a violet trail where it flies, violet and white crescents at every blow; at last a white star in pink and
    violet, arcs of white light round it"""
    b, t = Book(m, nt, 'one100'), length - 4
    bow = lambda q, n, colour, wide, blend=ALPHA: b.mesh(q, n, half(colour), (wide / 1.5 / k, wide / 1.5 / k, .05 / k), blend, middle=(-.23, -.1, 0) if q == 104 else (-.44, -.14, 0), side=128)      # NT's crescents of light, seen from the front
    if part == 'charge':
        w = lives(hold=(10, 8))
        return (shine(b, .7, STORM, w, .7, k) + [one(b, 'needles', .9, STORM[4], w, .8, k, spin=2), turned(b.mesh(116, 149, half((120, 60, 255)), 1.7 / k, ALPHA), w(1.), spin=4)]
                + flicker(b, BOLT, .7, (WHITE,), 3, loop=30, scale=k, seed=3) + left(b, 'haze', 4, .05, (STORM[3], VIOLET[2]), .8, 26, 6, scale=k, seed=4))
    if part == 'trail':                                     # (on the shield itself)
        return (left(b, 'haze', 3, .5, (VIOLET[1], VIOLET[2], STORM[1]), .03, 20, 2, light=.6, scale=k, ticks=84, grow=(1., .7, .1)) + left(b, 'haze', 2, .2, (VIOLET[3], WHITE), .02, 16, 2, light=.8, scale=k, ticks=84, grow=(1., .7, .1), seed=5)
                + left(b, 'haze', 4, .06, (STORM[3], VIOLET[2]), .7, 30, 5, scale=k, ticks=84, seed=3))
    if part == 'blow':
        w = lives(t, size=(.7, 1., 1.1))
        return ([one(b, 'haze', 1., STORM[2], w, .5, k), one(b, 'needles', 1.5, STORM[4], lives(t - 4, size=(.3, 1., 1.2)), .9, k), turned(bow(105, 104, VIOLET[1], 2.3), w(.9), angle=40, spin=-9), turned(bow(104, 69, VIOLET[3], 2.5), w(1.), angle=60, spin=-9)]
                + spray(b, 12, .8, .045, (STORM[3], WHITE, VIOLET[3]), t - 4, scale=k, reach=2., seed=4) + swarm(b, 'haze', 7, .07, (VIOLET[2], STORM[3]), 1.5, life=t - 6, scale=k, seed=5))
    shell, late = lives(34, size=(.35, 1., 1.1)), lives(t - 8, size=(.4, 1., 1.15))
    return ([one(b, 'haze', 2.2, ORCHID[1], shell, .6, k), one(b, 'rays', 2.7, PINK[3], shell, .8, k), one(b, 'needles', 2.5, WHITE, lives(32, size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 2.8, LILAC[3], lives(t), .9, k)] + shine(b, .9, PINK, lives(24), .9, k)
            + [leaning(disc(b, 'arcs', w, c, late, .9, k, start=i), (x, z), 80 * i, 260) for i, (w, c, x, z) in enumerate(((1.5, WHITE, 62, 14), (1.9, PINK[3], 70, -20), (1.7, LILAC[2], -58, 10)))]
            + [turned(bow(105, 104, VIOLET[1], 2.6), shell(.9), angle=20, spin=-9), turned(bow(104, 69, WHITE, 2.8), shell(.9), angle=40, spin=-9)]
            + spray(b, 22, 1.1, .05, (WHITE, PINK[3], STORM[3]), 36, scale=k, reach=3., seed=6) + swarm(b, 'haze', 18, .07, (VIOLET[2], ORCHID[2], STORM[2]), 2.6, life=t - 8, scale=k, seed=7))


def shining_wave(m, nt, length, part, k=1.):
    """the Warrior's Shining Wave: each wave a tall thin beam of white and violet light out of the floor, tongues of golden fire at its foot, violet motes after it"""
    b, t, gold = Book(m, nt, 'one100'), length - 4, (255, 190, 70)
    if part == 'wave':
        beams = [stood(b.mesh(q, n, half(c), (wide / k, high / 9.95 / k, wide / k), ALPHA, side=128), t - 8, k, light=v, spin=2, angle=a, near=.25 + .05 * i) for i, (q, n, c, wide, high, v, a) in enumerate((
            (65, 34, VIOLET[1], 2.6, 6.5, .6, 0), (65, 34, (150, 150, 255), 1.6, 7.5, .8, 45), (66, 40, VIOLET[2], 1.5, 6., .9, 20), (66, 40, WHITE, 1.1, 7., 1., 65)))]
        fire = [stood(b.mesh(q, 100, half(gold), (1.7 / k, high / k, 1.7 / k), ALPHA, side=128), t - 12, k, light=.9, spin=5, angle=a, near=.35) for q, high, a in ((70, 1.9, 0), (71, 1.6, 130), (70, 1.4, 240))]
        return (beams + fire + [stood(b.mesh(47, 36, half(gold), (1.9 / k, 1.1 / k, 1.9 / k), ALPHA, side=128), t - 10, k, light=.8, spin=3, near=.3)]
                + swarm(b, 'haze', 7, .05, (VIOLET[2], ORCHID[2], GOLD[3]), 1., life=t - 8, scale=k, start=3, up=1.8, seed=4))
    return ([one(b, 'haze', 1.9, ORCHID[1], lives(40), .6, k), one(b, 'needles', 2.2, WHITE, lives(30, size=(.3, 1., 1.2)), 1., k), one(b, 'rays', 2., VIOLET[3], lives(36, size=(.3, 1., 1.2)), .8, k)]
            + spray(b, 18, .9, .05, (GOLD[3], VIOLET[3], WHITE), 38, scale=k, reach=2.7, seed=5) + swarm(b, 'haze', 18, .06, (VIOLET[2], ORCHID[2], GOLD[3]), 2.2, life=t - 8, scale=k, up=-.5, seed=6))


def stellar_circle(m, nt, length, part, k=1.):
    """Zidane's Stellar Circle 5, NT's own whirl: a funnel of blue wind with bands of light and lightning in it, a violet one inside; 012's script stays"""
    b, t, blue, violet = Book(m, nt, 'nin100'), length - 4, (43, 165, 255), (190, 60, 255)
    bolt = tuple((q, q, q) for q in (0, 0, 70, 170, 255))    # (the lightning alone, without the grey it lies on)
    funnel = lambda q, n, c, wide, heat=None: b.mesh(q, n, half(c), (wide / 1.33 / k, 5.2 / 2.26 / k, wide / 1.33 / k), ALPHA, heat=heat)
    if part == 'whirl':
        long = t - 8
        return ([stood(funnel(q, n, c, wide, heat), long - i, k, size=(.7, 1., 1.05), high=(.1, 1., 1.), light=v, spin=s, angle=40 * i, start=i, near=.2 + .04 * i) for i, (q, n, c, wide, heat, v, s) in enumerate((
                    (41, 71, blue, 4.6, None, .16, 4), (42, 68, (120, 205, 255), 4.7, None, .75, 7), (43, 55, blue, 4.5, None, .45, 10), (44, 112, WHITE, 4.5, bolt, 1., 5), (45, 55, violet, 1.7, None, .4, 12), (46, 112, (225, 150, 255), 1.6, bolt, .8, 8)))]
                + swarm(b, 'haze', 20, .06, (*CYAN[2:], VIOLET[2]), 2., life=long - 46, scale=k, start=4, up=3.6, seed=4, late=40))
    if part == 'hit':
        return [one(b, 'needles', 1.1, CYAN[4], lives(t, size=(.3, 1., 1.2)), .8, k)] + spray(b, 10, .6, .04, (CYAN[3], VIOLET[3]), t - 4, scale=k, reach=1.6, seed=5)
    return ([one(b, 'haze', 1.9, blue, lives(44), .6, k), one(b, 'needles', 2.3, WHITE, lives(32, size=(.3, 1., 1.2)), .9, k), one(b, 'rays', 2.3, VIOLET[3], lives(36, size=(.3, 1., 1.2)), .8, k)]
            + [turned(b.mesh(q, 54, half(c), 2.6 / k, ALPHA, side=128), lives(t - 20, size=(.4, 1., 1.2))(.9), angle=a, spin=6, start=i) for i, (q, c, a) in enumerate(((39, blue, 0), (40, violet, 90), (39, WHITE, 200)))]
            + spray(b, 20, 1., .05, (CYAN[3], VIOLET[3], WHITE), 40, scale=k, reach=3., seed=6) + swarm(b, 'haze', 20, .06, (*CYAN[2:], VIOLET[2]), 2.6, life=t - 8, scale=k, up=.8, seed=7))


def finishing_touch(m, nt, length, part, k=1.):
    """Cloud's Finishing Touch: NT's grey whirlwind round him, white bands of wind and teal motes in it; bows of wind at every hit, a white star in a glass shell at the last"""
    b, t, teal = Book(m, nt, 'sev100'), length - 4, (110, 225, 255)
    funnel = lambda q, n, c, wide, high: b.mesh(q, n, half(c), (wide / 1.36 / k, high / 2.25 / k, wide / 1.36 / k), ALPHA)
    bow = lambda n, c, wide: b.mesh(66, n, half(c), wide / 2.46 / k, ALPHA)
    if part == 'whirl':
        long = t - 12
        return ([stood(funnel(q, n, c, wide, high), long - i, k, size=(.6, 1., 1.15), high=(.1, 1., 1.05), light=v, spin=s, angle=70 * i, start=i, near=.1 + .03 * i) for i, (q, n, c, wide, high, v, s) in enumerate((
                    (68, 152, (190, 205, 215), 4.4, 4.6, .24, 9), (70, 152, (150, 190, 215), 3.6, 4.2, .2, 13), (68, 73, (190, 215, 230), 4.5, 4.7, .42, 12), (68, 73, teal, 3.5, 4.4, .38, 17)))]
                + swarm(b, 'haze', 18, .06, (teal, WHITE, CYAN[3]), 2., life=long - 40, scale=k, start=6, up=3.2, seed=4, late=40) + swarm(b, 'puff', 8, .7, ((150, 165, 175), (110, 130, 145)), 1.9, life=long - 50, light=.4, scale=k, start=8, up=.5, seed=6, late=40))
    last = part == 'last'
    big = 1.5 if last else 1.
    out = ([one(b, 'needles', 1.5 * big, teal, lives(24, size=(.3, 1., 1.2)), .5, k)]
           + [turned(bow(n, c, w * big), lives(30, size=(.5, 1., 1.25))(.6), angle=a, spin=s, start=i) for i, (n, c, w, a, s) in enumerate(((96, WHITE, 2.1, 20, 9), (93, (170, 205, 225), 2.5, 200, 7), (96, teal, 1.7, 110, -9)))]
           + spray(b, 12, .7, .04, (WHITE, teal, CYAN[3]), t - 20, scale=k, reach=1.9 * big, seed=5))
    if last:
        out += [turned(b.mesh(67, 86, half(WHITE), 3.1 / 2.08 / k, ALPHA), lives(t - 12, size=(.3, 1., 1.2))(.5), spin=3), one(b, 'rays', 3., teal, lives(34, size=(.3, 1., 1.2)), .5, k)]
    return out


def meteorain(m, nt, length, part, k=1.):
    """Cloud's Meteorain: a teal flash and red fire round him, small rocks rise; NT's burning rock in the place of 012's, as large, fire behind it; where one lands NT's pillars of fire, lumps of hot rock and smoke"""
    b, t, lumps, warm, hot_ = Book(m, nt, 'sev100'), length - 4, (110, 112, 114, 116), (150, 125, 115), (255, 110, 30)
    if part == 'body':                                      # (many at a time: few pieces)
        w, (P, T) = lives(hold=(4, 10)), b.points(107)
        P = P[np.unique(T)]
        rock = b.mesh(107, 188, (190, 172, 160), 1.15 / np.ptp(P, 0).max() / k, SOLID, middle=tuple((P.max(0) + P.min(0)) / 2), side=256)
        return ([Piece(rock, 0, 16, near=0, hold=(4, 10), s=[(0, 1.)], r=[(0, (-90, 0, 0))], c=[(0, (1, 1, 1, 1))])]           # (its hot end ahead)
                + [one(b, 'haze', 1.9, ORANGE[1], w, .45, k, near=-.6)] + tail(b, .42, 2.6, BLAZE, k, .7)
                + flames(Book(m, nt, 'two200'), fire(b), 4, .8, BLAZE, .2, 24, 8, scale=k) + left(b, 'haze', 2, .07, BLAZE[2:], .6, 26, 8, scale=k))
    if part == 'call':
        return ([one(b, 'flare', 3.2, CYAN[3], lives(30, size=(.3, 1., 1.2)), .8, k), one(b, 'haze', 2.2, BLAZE[0], lives(t - 20), .45, k)]
                + [turned(b.mesh(66, n, half(c), w / 2.46 / k, ALPHA), lives(44, size=(.5, 1., 1.25))(.7), angle=a, spin=s, start=i) for i, n, c, w, a, s in ((6, 96, BLAZE[1], 2.4, 30, 8), (16, 93, BLAZE[2], 2.8, 210, 7), (30, 96, BLAZE[1], 2.6, 120, 9))]
                + raised(rocks(b, lumps, 188, 7, .2, (.5, 1.2), 1.9, t - 24, k, colour=warm, start=6, seed=3, late=16), -1.2 / k) + swarm(b, 'haze', 22, .055, BLAZE[2:], 1.7, life=t - 20, scale=k, start=4, up=1.6, seed=4))
    small = part == 'hit'
    size = .7 if small else 1.
    fire_ = [] if small else [stood(b.mesh(109, n, half(c), (wide / .12 / k, high / .85 / k, wide / .12 / k), ALPHA), life, k, size=(.5, 1., .7), high=(.2, 1., 1.1), light=v, at=(x, 0, z), start=i, near=.1 + .04 * i) for i, (n, c, wide, high, life, v, x, z) in enumerate((
        (49, hot_, 6., 6.8, 60, .9, 0, 0), (48, BLAZE[3], 4., 4., 50, .8, .1, 0), (49, BLAZE[1], 3.6, 5.6, 56, .9, .9, .5), (49, BLAZE[1], 3., 5., 54, .9, -.8, .6), (49, hot_, 3., 3.6, 50, .9, -.2, -.9)))]
    return (fire_ + [one(b, 'needles', 2.2 * size, BLAZE[3], lives(26, size=(.3, 1., 1.2)), .6, k)]
            + rocks(b, lumps, 188, 8 if small else 16, .3, (.3, 2. * size), 2.6 * size, 56, k, colour=warm, start=2, seed=5, late=5) + rocks(b, lumps, 188, 6, .3, (.3, 1.8 * size), 2. * size, 52, k, colour=(70, 52, 46), start=3, seed=8, late=6)
            + spray(b, 14, .8, .05, BLAZE[2:], 40, scale=k, reach=2.8 * size, seed=6) + swarm(b, 'puff', 7, 1. * size, ((70, 48, 42), (44, 34, 34)), 1.6 * size, life=84, light=.5, scale=k, start=10, up=.9, seed=7))


def cyclone(m, nt, length, part, k=1.):
    """Kain's Cyclone: a green shell of wind and a star at the lance, a ball of green and teal wind flies out of it, and breaks up in rings of wind that lie round the foe and rise"""
    b, t, green, teal, pale = Book(m, nt, 'for110'), length - 4, (24, 215, 150), (24, 160, 215), (170, 255, 225)
    ball = lambda q, n, c, wide: b.mesh(q, n, half(c), wide / 2. / k, ALPHA)
    if part == 'shoot':
        return ([turned(ball(33, 56, c, w), lives(t - 20 - 4 * i, size=(.3, 1., 1.25))(.9), angle=80 * i, spin=s, start=i) for i, (c, w, s) in enumerate(((green, 2.4, 5), (teal, 1.9, -6)))]
                + [one(b, 'haze', 1.9, green, lives(40), .6, k), one(b, 'needles', 2.2, pale, lives(34, size=(.3, 1., 1.2)), 1., k), one(b, 'flare', 2.8, green, lives(30, size=(.3, 1., 1.2)), .8, k)]
                + spray(b, 14, .8, .04, (green, pale, teal), 36, scale=k, reach=2., seed=3))
    if part == 'ball':
        w, turn = lives(hold=(5, 8)), lambda v: dict(life=31, hold=(5, 23), **ways(31, [(0, .3), (.16, 1.), (.75, 1.), (1, 1.15)], [(0, 0), (.16, v), (.75, v), (1, 0)]))       # (18 ticks again and again: a whole turn)
        return ([turned(ball(q, n, c, wide), turn(v), angle=a, spin=s) for q, n, c, wide, v, a, s in ((47, 56, teal, 1.5, .9, 0, 20), (47, 56, green, 1.3, .9, 140, -20), (48, 58, pale, 1.25, .8, 60, 20))]
                + [one(b, 'haze', 1.5, green, w, .7, k), one(b, 'haze', .55, pale, w, 1., k)] + left(b, 'haze', 4, .07, (green, pale, teal), .6, 26, 6, scale=k) + left(b, 'puff', 2, .5, ((40, 130, 110),), .3, 24, 8, light=.4, scale=k, seed=4))
    lying = lambda q, n, c, wide, high: b.mesh(q, n, half(c), (wide / 5.05 / k, high / .54 / k, wide / 5.05 / k), ALPHA)
    big, late = (1., 104) if part == 'hit' else (.7, 76)
    return ([stood(lying(q, n, c, w * big, h * big), late - 3 * i, k, size=(.35, 1., 1.25), high=(.6, 1., 1.3), light=v, spin=s, angle=100 * i, at=(0, y * big, 0), start=3 * i, near=.1 + .04 * i) for i, (q, n, c, w, h, y, v, s) in enumerate((
                (29, 56, green, 3.3, .8, -.5, .9, 11), (29, 30, pale, 2.7, .7, 0, 1., -14), (29, 56, teal, 2.9, .9, .5, .9, 12), (29, 30, green, 3.6, .7, .9, .9, 9)))]
            + [turned(b.mesh(48, 36, half(green), 2.5 * big / 1.66 / k, ALPHA), lives(44, size=(.4, 1., 1.3))(.9), spin=7), turned(b.mesh(25, 31, half(pale), 2.9 * big / 4.24 / k, ALPHA, middle=(0, 0, 0)), lives(40, size=(.5, 1., 1.25))(.8), angle=30, spin=10)]
            + [one(b, 'haze', 2.4 * big, green, lives(50), .7, k), one(b, 'needles', 2.3 * big, pale, lives(34, size=(.3, 1., 1.2)), 1., k)]
            + spray(b, 16, .9, .045, (green, pale, teal), 44, scale=k, reach=2.6 * big, seed=5) + swarm(b, 'haze', 16, .06, (green, pale), 2.2 * big, life=late - 8, scale=k, up=1.4, seed=6))


def dolphin_blow(m, nt, length, part, k=1.):
    """Tifa's Dolphin Blow: a red flash at her fist, then NT's water: strands that wind up a pillar of foam, rings of it on the floor and drops all round"""
    b, t, water, foam = Book(m, nt, 'dlc110'), length - 4, (60, 125, 235), (150, 200, 255)
    tall = lambda q, n, c, own, wide, high, **how: b.mesh(q, n, half(c), (wide / own[0] / k, high / own[1] / k, wide / own[0] / k), ALPHA, **how)
    if part == 'pillar':
        long = t - 8
        return ([stood(tall(q, n, c, own, w, h), long - 2 * i, k, size=(.5, 1., 1.15), high=(.05, 1., 1.1), light=v, spin=s, angle=50 * i, start=i, near=.1 + .04 * i) for i, (q, n, c, own, w, h, v, s) in enumerate((
                    (163, 218, water, (.5, 1.), 2., 3.6, .8, 3), (167, 222, foam, (8.7, 18.4), 2.6, 4.2, 1., 9), (169, 220, water, (8.7, 18.4), 2.3, 3.9, 1., -7), (158, 220, foam, (4.9, .5), 2.9, .35, .9, 6), (159, 222, WHITE, (4.9, .5), 3.3, .4, 1., -5)))]
                + [one(b, 'needles', 1.8, foam, lives(30, size=(.3, 1., 1.2)), .9, k)] + spray(b, 22, .5, .05, (WHITE, foam, water), 56, scale=k, up=35, reach=2.6, seed=3) + swarm(b, 'haze', 18, .05, (WHITE, foam), 1.5, life=long - 14, scale=k, start=6, up=1.7, seed=5))
    if part == 'rise':
        return [one(b, 'haze', 1.4, water, lives(44), .5, k), one(b, 'rays', 1.9, CRIMSON[2], lives(18, size=(.3, 1., 1.2)), .8, k), one(b, 'flare', 2.2, CRIMSON[3], lives(16, size=(.3, 1., 1.2)), .8, k)] + left(b, 'haze', 5, .07, (WHITE, foam, water), .5, 34, 4, scale=k, ticks=40, up=-.2)
    return ([one(b, 'needles', 1.8, foam, lives(24, size=(.3, 1., 1.2)), .5, k),
             turned(b.mesh(161, 223, half(foam), 2.1 / k, ALPHA), lives(t - 12, size=(.4, 1., 1.3))(.8), spin=2)] + spray(b, 18, .6, .045, (WHITE, foam, water), 40, scale=k, reach=2., seed=7))


def retribution(m, nt, length, part, k=1.):
    """Shantotto's: bands of pink and violet glitter swirl in to her, then she bursts white and violet with twinkling stars; violet smoke trails behind the staff"""
    b, t = Book(m, nt, 'ele100'), length - 4
    if part == 'cast':
        glow = lives(34)
        return (ribbons(b, 1, 86, (ORCHID[2], ROSY[2], AMETHYST[2]), 3.6, k, 0, 30, grow=(1.25, .9, .25), n=3, spin=340, tilt=25, light=.55) + ribbons(b, 4, 136, (ROSY[1], ORCHID[1]), 3., k, 2, 28, grow=(1.2, .8, .3), n=2, spin=-300, tilt=35, light=.55)
                + [replace(x, start=x.start + 24) for x in [one(b, 'haze', 2.1, LILAC[1], glow, .8, k), one(b, 'rays', 2.3, LILAC[3], lives(28, size=(.3, 1., 1.2)), .8, k)] + shine(b, 1.5, LILAC, glow, scale=k) + swarm(b, 'needles', 12, .22, (WHITE, ORCHID[4]), 2., life=44, scale=k, seed=3) + spray(b, 16, .6, .04, ORCHID[2:], 32, scale=k, reach=2., seed=4)]
                + [disc(b, 'crescent', 1.1, ORCHID[2], lives(50), .7, k, 9, start=30), disc(b, 'arcs', 1.4, ORCHID[3], lives(50), .7, k, -7, start=32)])
    if part == 'trail':
        return left(b, 'puff', 5, .3, (ORCHID[0], ORCHID[1], AMETHYST[1]), .3, 40, 6, light=.55, scale=k, ticks=26, up=.15) + left(b, 'haze', 5, .06, ORCHID[2:], .5, 36, 6, scale=k, ticks=26, up=.1, seed=5)
    return (shine(b, 1.8, LILAC, lives(t), scale=k) + [one(b, 'haze', 2.3, LILAC[0], lives(t), .8, k), one(b, 'rays', 2.5, LILAC[3], lives(t - 2, size=(.3, 1., 1.2)), .9, k), one(b, 'needles', 2.4, ORCHID[4], lives(t - 2, size=(.3, 1., 1.2)), 1., k), one(b, 'core', .7, WHITE, lives(16), 1., k)]
            + spray(b, 18, .8, .045, ORCHID[2:], t - 2, scale=k, reach=2.3, seed=6, late=2) + swarm(b, 'shard', 8, .1, (DUSK[0], AMETHYST[0]), 2., life=t - 4, scale=k, seed=7, late=2))


MOVES = {
    'for200': [('P0042_GRA_C_%s' % name, partial(genesis_rock, part=part), 'all') for name, part in (('EISYO', 'cast'), ('BODY', 'rock'), ('BODY2', 'rock'), ('HIT', 'burst'), ('HIT_B', 'burst'))],
    'gst130': [('P0130_SHINKU_%s' % name, partial(razor_gale, part=part, k=k), 'all') for name, part, k in (('APPER', 'shoot', .4), ('BODY', 'fly', .43), ('HIT', 'hit', .8), ('HIT_MAP', 'wall', .5))]
              + [('P0130_TENMEI_APPER', partial(thunderfall, part='column', k=1.65), 'all'), ('P0130_RAIKOU_BODY', partial(thunderfall, part='bolt', k=1.3), 'all'), ('P0130_TENMEI_HIT', partial(thunderfall, part='hit', k=.8), 'all'),
                 ('P0130_ZETSUEI_TOSSHIN', partial(crushing_blow, k=1.2), 'all'), ('P0130_RAIKOU_HIT', partial(lightning_strike, k=1.2), 'all')],
    'two100': [('P0021_SH_%s' % name, partial(straightarrow, part=part, k=k), 'all') for name, part, k in (('SHOT_HAND', 'draw', .23), ('SHOT_LOOP_SHOT', 'shoot', .52), ('BODY', 'fly', 1.), ('HIT', 'hit', 1.2), ('HIT_BG', 'hit', 1.), ('HIT_OBJ', 'hit', .9))],
    'for100': [('P0041_HOLLY_SWORD_%s' % name, partial(paladin_force, part=part, k=k), 'all') for name, part, k in (('APPEAR', 'orb', .3), ('BODY', 'star', .3), ('TOSSIN', 'rush', 1.), ('HIT', 'pillar', 1.), ('IAI_HIT', 'cut', 1.), ('APPEAR2', 'orb', .25))]
              + [('P0041_%s' % name, partial(searchlight, part=part, k=k), 'all') for name, part, k in (
        ('SEARCH_APPESR', 'cast', .5), ('SEARCH_BODY', 'light', .4), ('SEARCH_CANCEL', 'gone', .8), ('FUNNEL_LASER_APPEAR', 'shoot', 1.), ('FUNNEL_LASER_BODY', 'shot', .7), ('FUNNEL_LASER_HIT', 'hit', 1.))]
              + [('P0041_DARK_FIER_%s' % name, partial(dark_flame, part=part, k=k), 'all') for name, part, k in (('APPEAR', 'point', 1.), ('BODY', 'pillars', 1.3), ('HIT_BIND', 'hit', 1.))]
              + [('P0041_%s' % name, partial(soul_eater, part=part, k=k), 'all') for name, part, k in (
        ('TUKI_SONIC', 'wave', 1.5), ('SOUL_EATER_ABSORB', 'stream', 1.33), ('SOUL_EATER_BODY', 'orb', .5), ('SOUL_EATER_ABSORB_HIT', 'star', 1.3), ('SOUL_EATER_HIT', 'blast', .9))]
              + [('P0041_SWORD_AR_%s' % name, partial(saints_fall, part=part, k=k), 'all') for name, part, k in (('APPEAR', 'swing', 1.), ('KISEKI', 'fall', 1.), ('JET', 'rush', 1.), ('HIT', 'hit', .75))],
    'ten100': [('P0101_P_TEN100_JECKT_%s' % name, partial(jecht_shots, part=part, k=k), 'all') for name, part, k in (('SHOOT', 'kick', .55), ('SHOOT2', 'kick', .65), ('BLITZBALL_BODY', 'ball', .7), ('SHOOT2_HIT', 'hit', .8), ('SHOOT2_FINISH', 'end', .85))]
              + [('P0101_P_TEN100_SPIRALCUT_%s' % name, partial(spiral_cut, part=part, k=k), 'all') for name, part, k in (('PRODUCTION', 'wind', .25), ('BOM', 'burst', 2.5))]
              + [('P0101_P_TEN100_ENERGY_RAIN_%s' % name, partial(energy_rain, part=part, k=k), 'all') for name, part, k in (('CHAGE', 'ball', .25), ('BODY', 'bolt', 1.), ('BOM', 'burst', 1.5), ('HIT', 'burst', 1.5), ('HIT_SHO', 'small', 1.2), ('HIT_WOLL', 'small', .7))],
    'sev110': [('P0073_M_DRIVE_KISEKI', partial(meteodrive, part='throw'), 'all'), ('P0073_M_DRIVE_EXP', partial(meteodrive, part='burst', k=1.4), 'all')]      # (the burst: also that of her other dives)
              + [('P0073_DOLPHIN_%s' % name, partial(dolphin_blow, part=part, k=k), 'all') for name, part, k in (('WATER', 'pillar', .5), ('KISEKI', 'rise', 1.), ('HIT', 'hit', .5))],
    'for110': [('P0043_GUNGUNIL_%s' % name, partial(gungnir, part=part, k=k), 'all') for name, part, k in (('WEP', 'lance', .3), ('LANCE', 'fly', .35), ('ADD', 'fly', .35), ('EXP', 'burst', .8), ('EXP2', 'burst', .8))]
              + [('P0043_EARO_%s' % name, partial(cyclone, part=part, k=k), 'all') for name, part, k in (('HASSHA', 'shoot', .5), ('TAMA', 'ball', .4), ('HIT', 'hit', .7), ('HIT_BG', 'wall', .45))],
    'gst200': [('P0122_P_GST200_%s' % name, partial(draw, part=part, k=k), 'all') for name, draw, part, k in (
        ('EGZ_APPER', execution, 'fly', .5), ('EGZ_HIT', execution, 'hit', 1.5), ('EGZ_BOM', execution, 'burst', 1.), ('GRAVITATION_CHAGE', hatred, 'sign', 1.), ('GRAVITATION_ATTACK', hatred, 'burst', 1.))],
    'eht100': [('P0081_%s' % name, partial(draw, part=part, k=k), 'all') for name, draw, part, k in (('BLADE_EISYO', blasting_zone, 'start', 1.), ('BLADE_SWORD', blasting_zone, 'blade', 1.), ('BLADE_HASIRA', blasting_zone, 'line', .55), ('BLADE_HIT', blasting_zone, 'hit', 1.), ('BLADE_FIN_HIT', blasting_zone, 'end', 1.2),
              ('RUSH2_TAME', rough_divide, 'blade', 1.), ('RUSH2_JET', rough_divide, 'dash', 1.), ('RUSH2_HIT', rough_divide, 'burst', 1.))]
              + [('P0081_THUNDARA_%s' % name, partial(thunder_barret, part=part), 'all') for name, part in (('EISYO', 'hand'), ('APP', 'mark'), ('BULLET', 'bolt'), ('HIT', 'hit'), ('VANISH', 'gone'))]
              + [('P0081_CIRCLE_%s' % name, partial(fated_circle, part=part, k=k), 'all') for name, part, k in (('KIRAI', 'slash', 2.3), ('BOMB', 'blast', .65), ('BOMB_HIT', 'hit', 1.2))],
    'ten200': [('P0102_P_TEN200_J_FINGER_%s' % name, partial(triumphant_grasp, part=part, k=k), 'all') for name, part, k in (('MAIN', 'hand', .15), ('CHARGE', 'charge', .3), ('MLT', 'blast', .24), ('FINISH', 'burst', .22))]
              + [('P0102_P_TEN200_J_BEAM_%s' % name, partial(jecht_beam, part=part, k=k), 'all') for name, part, k in (('CHARGE', 'charge', .5), ('SHOOT', 'shoot', .4), ('BODY', 'fly', .5), ('BOMB', 'burst', .18), ('HIT', 'hit', .35))]
              + [('P0102_P_TEN100_JECKT_SHOOT', partial(jecht_shot, part='kick', k=2.), 'all'), ('P0102_P_TEN100_JECKT_SHOOT_HIT', partial(jecht_shot, part='burst', k=.36), 'all'),
                 ('P0102_P_TEN100_JECKT_SHOOT_BGHIT', partial(jecht_shot, part='burst', k=.4), 'all'), ('P0102_HVY_AURA_701A', jecht_start, 'all'), ('P0102_FINISH_SHIT_HVY_TEN200', jecht_end, 'all')],     # (the aura: Jecht Blade's and Jecht Beam's)
    'gst100': [('P0111_RETRVIEWTER_%s' % name, partial(retribution, part=part, k=k), 'all') for name, part, k in (('HATS_01', 'cast', .4), ('KISEKI', 'trail', .3), ('HIT_01', 'hit', .44))],
    'one100': [('P0010_SHIELD_A', both(lambda m, nt, n: shine(Book(m, nt, 'one100'), 1.5, GOLD, lives(40), .8), dusty('shieldlight_00', .7, life=60, sparks=14, reach=1.6, up=.8, most=3., glow=.3)), (0, 1, 2)),
               ('P0010_SHIELD_B', both(shield_of_light, dusty('solshield_00_nomal', .6, .5, life=116, sparks=12, reach=1.6, up=.4, most=2., glow=0)), (2,)),       # 2: the ring, which shows how far it reaches
               ('P0010_SHIELD_HIT', lambda m, nt, n: hp_burst(m, nt, n, 1.2), (6,))]      # 6: the blur of the picture
              + [('P0010_P_ONE100_SD_%s' % name, partial(ultimate_shield, part=part, k=k), 'all') for name, part, k in (('GLOW', 'charge', 1.), ('BASH', 'trail', .4), ('HIT', 'blow', 1.), ('FINISH', 'burst', 1.2))]
              + [('P0010_LIGHT_WAVE_%s' % name, partial(shining_wave, part=part, k=k), 'all') for name, part, k in (('A', 'wave', .3), ('HIT', 'hit', 1.2))],
    'sev100': [('P0071_P_SEV100_HAKOU_BODY', blade_beam, (0,)),                  # 0: the sparks
               ('P0071_P_SEV100_HAKOU_HIT', blade_beam_hit, ()),
               ('P0071_P_SEV100_KYOUGIRI_KENATSU', cross_slash, ())]
              + [('P0071_P_SEV100_BRAVER%s' % name, partial(braver, part=part, k=k), 'all') for name, part, k in (('', 'sword', .75), ('_HIT', 'hit', 1.), ('_FINISH', 'fall', 1.), ('_FINISH_HIT', 'burst', 1.), ('_FINISH_HIT_AIR', 'burst', 1.))]
              + [('P0071_P_SEV100_GARYUU%s' % name, partial(finishing_touch, part=part, k=k), 'all') for name, part, k in (('', 'whirl', .8), ('_HIT', 'hit', 1.), ('_FIN_HIT', 'last', 1.2))]
              + [('P0071_P_SEV100_METEO_%s' % name, partial(meteorain, part=part, k=k), stay) for name, part, k, stay in (('CALL', 'call', 1., 'all'), ('BODY', 'body', .66, (2, 3)), ('HIT', 'hit', 1., 'all'), ('HIT_LAND', 'land', 1., 'all'))],
    'nin200': [('P0092_P_NIN200_FLARESTAR_BALL_CHAGE', partial(flare_star, part='ball', k=.6), ()), ('P0092_P_NIN200_FLARESTAR_BALL', partial(flare_star, part='shot', k=.6), ()),
               ('P0092_P_NIN200_HOLLYSTAR_CHAGE', partial(seraphic, part='charge', k=0.2), ()),
               ('P0092_P_NIN200_BIG_HOLLY_BALL_SHOOT', partial(seraphic, part='shoot', k=0.3), ()),
               ('P0092_P_NIN200_BIG_HOLLY_BALL', partial(seraphic, part='ball', k=0.5), ()),
               # 012's rings at the end: 8, 9 round ones, 14, 15 the two bands that cross
               ('P0092_P_NIN200_HOLLYSTAR_BOM', partial(seraphic, part='burst', k=0.35), (8, 9, 14, 15))] + [('P0092_P_NIN200_%s' % name, partial(draw, part=part, k=k), 'all') for name, draw, part, k in (
        ('FLARESTAR_CHAGE', flare_star, 'start', .3), ('FLARE_FINAL', flare_star, 'burst', 1.),
        ('ALTMA_ARIA_DAI', kujas_ultima, 'start', .6), ('ALTMA_BALL', kujas_ultima, 'ball', .6), ('ALTMA_HIT', kujas_ultima, 'hit', 1.), ('ALTMA_BOM', kujas_ultima, 'burst', 1.6))],
    'six200': [('P0062_ALTIMA_BODY_SIX200', partial(ultima, part='body'), ()),
               ('P0062_ALTIMA_EXP_SIX200', partial(ultima, part='burst'), ()),
               ('P0062_WING_HIT_SIX200', havoc_wing, ()),
               ('P0062_WING_GLOW_SIX200', havoc_start, ()),
               ('P0062_WING_KISEKI_SIX200', havoc_glow, ()),
               ('P0062_TRYN_EISYO_SIX200', trine_cast, ()),
               ('P0062_TRYN_APP_SIX200', trine_sign, ()),
               ('P0062_TRYN_BODY_SIX200', both(moved('trine_01_sign', 1.6, .5, held=(6, 16), light=.4, only=(0, 1)), lambda m, nt, n: [one(Book(m, nt, 'six200'), 'haze', .8, GOLD[1], lives(hold=(6, 16)), .6, .5)]), ()),
               ('P0062_TRYN_HIT_SIX200', trine_burst, ()),
               ('P0062_TRYN_HIT_MAP_SIX200', partial(trine_burst, wide=.7), ())]
              + [('P0062_H_DRIVE_%s_SIX200' % name, partial(hyperdrive, part=part, k=k), ()) for name, part, k in (
        ('EISYO', 'glow', .5), ('TAME2', 'floor', 1.2), ('SHOT', 'start', 2.), ('BODY', 'run', .5), ('VANISH', 'end', 1.), ('EXP', 'burst', 1.), ('EXP_HIT', 'hit', 1.))]
              + [('P0062_MSING_%s_SIX200' % name, partial(forsaken, part=part, k=k), ()) for name, part, k in (('EXP', 'burst', 1.4), ('EXP_HIT', 'hit', 1.4))],
    'fiv200': [('P0052_DELTA_EISYO_FIV200', partial(delta, part='cast'), ()),
               ('P0052_DELTA_BODY_FIV200', partial(delta, part='beam'), ())],
    'one200': [('P0012_QUAKE_%s' % name, partial(earthquake, part=part, k=k), 'all') for name, part, k in (('SHOT', 'shot', 1.), ('EXP', 'burst', 1.5), ('HIT', 'hit', 1.2), ('EXP_FINISH', 'finish', 1.5))],
    'nin100': [('P0091_DFLAME_%s' % name, partial(tidal, part=part, k=k), 'all') for name, part, k in (
        ('APP', 'cast', 1.), ('SHOT', 'pillar', 1.3), ('BULLET', 'ball', 1.), ('APP2', 'burst', 1.4), ('EXP', 'burst', 1.6), ('HIT', 'hit', 1.8), ('APP3', 'burst', 1.3), ('BG_HIT', 'burst', 1.))]
              + [('P0091_SUTRA_%s' % name, partial(stellar_circle, part=part, k=k), 'all') for name, part, k in (('APP', 'whirl', 1.), ('HIT', 'hit', 1.), ('HIT_B', 'burst', .8))],
    'eht200': [('P0082_P_EHT200_APC_ARIA2', partial(apocalypse, part='finger', k=1.), ()),
               ('P0082_P_EHT200_APC_ARIA', partial(apocalypse, part='signs', k=1.8), (2, 3, 5, 6, 7, 8, 9, 10)),       # 012's floating script
               ('P0082_APC_MAGIC_APPER', partial(apocalypse, part='circle', k=2.), (0, 1)),       # (the same)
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
               ('P0082_P_EHT200_HELLJ_ARIA', partial(hells_judgment, part='ring', k=3.), ('all', 0, 1, 2, 3, 4, 5)),          # (012's own circle and its writing)
               ('P0082_P_EHT200_SPEAR_SHOOT', partial(orb_cast, heat=CYAN, wide=.95, k=1.0, name='javelin_01_shoot', star=.6, body=.6, life=36), ()),
               ('P0082_P_EHT200_SPEAR_HIT', partial(orb_burst, heat=CYAN, wide=1.8, k=0.5, name='spear_02_lv2'), ()),
               ('P0082_LIGHT_SWORD_A', both(partial(orb_flight, heat=CRIMSON, wide=0.7, k=1.0), moved('blade_02_lv0', 3., held=(3, 8), light=.6, only=(0, 2, 3), face=0), moved('blade_00_weapon', 2.4, held=(3, 8), only=(0,)), dusty('blade_04_lv2', .6, loop=30, light=.7, flames=0, sparks=10, reach=.5, back=1.6, glow=0)), ()),
               ('P0082_P_EHT200_SWORD_APPER', blade_shoot, ()),
               ('P0082_P_EHT200_SWORD_HANDGLOW', blade_cast, ()),
               ('P0082_P_EHT200_SWORD_WOLL', partial(orb_burst, heat=CRIMSON, wide=1.1, k=0.8, name='sword_02_sign_lv2'), ())] + [('P0082_P_EHT200_%s' % name, partial(draw, part=part, k=k), 'all') for name, draw, part, k in (
        ('SWAVEP_ARIA', shockwave_pulsar, 'hand', .5), ('SWAVEP_BODY', shockwave_pulsar, 'ball', 1.), ('SWAVEP_BODY_SHO', shockwave_pulsar, 'ball', 1.), ('PARSER_BOM', shockwave_pulsar, 'burst', .75), ('PARSER_BOM_GROUND', shockwave_pulsar, 'burst', .75),
        ('HELLJ_ARIA2', hells_judgment, 'hand', .55), ('HELLJ_HIT', hells_judgment, 'hit', .6), ('HELLJ_FINISH_HIT', hells_judgment, 'burst', 2.))],
    'sev200': [('P0072_P_SEV200_SHADOW_F_CHARA', partial(shadow_flare, part='aura'), ()),
               ('P0072_P_SEV200_SHADOW_F_BALL', partial(shadow_flare, part='ball'), ()),
               ('P0072_P_SEV200_SHADOW_F_HIT', partial(shadow_flare, part='burst'), ())]
              + [('P0072_P_SEV200_QUAKE_BODY', partial(hells_gate, part='floor'), ('all', 0, 3))]         # (0, 3: 012's crater and slabs)
              + [('P0072_P_SEV200_%s' % name, partial(draw, part=part, k=k), 'all') for name, draw, part, k in (
        ('QUAKE_CANCEL', hells_gate, 'land', 1.2), ('QUAKE_HIT', hells_gate, 'hit', 1.), ('QUAKE_HIT_LOW', hells_gate, 'hit', .8), ('QUAKE_CANCEL_HIT', hells_gate, 'hit', 1.4), ('703A_BODY', heavens_light, 'column', .8), ('703A_SWORD', heavens_light, 'blade', 1.), ('703A_HIT', heavens_light, 'hit', 1.))],
    'two200': [('P0022_%sFLARE_%s' % (air, part), partial(draw, colour=colour), ()) for air, colour in (('', 'blue'), ('AIR_', 'red')) for part, draw in (  # 012's: on the ground blue,
        ('EISYO', flare_hand), ('SHOT', flare_shot), ('BODY', flare), ('EXP', flare_burst), ('BG_HIT', flare_burst))]                                                                                     # it follows; in the air red
              + [('P0022_%sFLARE_HIT' % air, lambda m, nt, n: hp_burst(m, nt, n, 1.5), (5, 6)) for air in ('', 'AIR_')]
              + [('P0022_GUN_TRAP_BODY', light_crest, ())],
    'six100': [('P0061_GRAVIGA_%s' % name, partial(graviga, part=part, k=k), ()) for name, part, k in (
        ('EISYO', 'cast', 1.), ('EISYO_HAND', 'hand', 1.), ('APP', 'ball', .57), ('BODY', 'ball', .57), ('HIT', 'burst', .6), ('HIT_MAP', 'wall', .6))]
              + [('P0061_HOLLY_%s' % name, partial(holy, part=part, k=k), ()) for name, part, k in (
        ('EISYO', 'cast', .5), ('SHOT', 'shot', 1.), ('APP_SHOT_SIX100', 'shot', 1.), ('BODY', 'ball', 1.4), ('HIT', 'burst', .8), ('HIT_MAP', 'burst', 2.))]
              + [('P0061_MELTON_EISYO', meltdown_cast, ()),
                 ('P0061_MELTON_SHOT', meltdown_shot, ()),
                 ('P0061_MELTON_BODY', meltdown, ()),
                 ('P0061_MELTON_EXP', partial(meltdown_burst, k=.65, close=2.6), ()),
                 ('P0061_MELTON_EXP_HIT', partial(meltdown_burst, k=.28, close=2.6), ())],
}


# 012's fighter -> [(a new effect's name, what NT draws, 012's effect that is started by the same motion, the bone it follows, its first tick of the motion[, another motion to start it])]
ADDED = {'sev200': [('NT_GATE_SEV200', hells_gate, 'P0072_P_SEV200_QUAKE_CANCEL_LEAF_0', 'root', 38, '_660A')],
         'for200': [('NT_GENESIS_FOR200', genesis_start, 'P0042_GRA_C_EISYO_LEAF_0', 'root', 2)],
         'six200': [('NT_WINGS_SIX200', havoc_wings, 'P0062_WING_GLOW_SIX200_LEAF_0', 'chest', 8), ('NT_HEART_SIX200', hyper_heart, 'P0062_H_DRIVE_SHOT_SIX200_LEAF_0', 'root', 8)],
         'gst130': [('NT_RAZOR_GST130', lightning_start, 'P0130_SHINKU_KISEKI_LEAF_0', 'root', 2), ('NT_THUNDER_GST130', lightning_start, 'P0130_TENMEI_KISEKI_LEAF_0', 'root', 2),
                    ('NT_CRUSH_GST130', lightning_start, 'P0130_ZETSUEI_TOSSHIN_LEAF_0', 'root', 2), ('NT_STRIKE_GST130', lambda m, nt: lightning_start(m, nt, up=.2), 'P0130_RAIKOU_FINISH_LEAF_0', 'root', 2, '_710A'),
                    ('NT_GHOSTS_GST130', lambda m, nt: afterimages(m, '_730A', (22.5, 24, 25, 26, 27.5, 30), ('wep4', 'wep5'), (255, 205, 220), 52, 40), 'P0130_ZETSUEI_TOSSHIN_LEAF_0', 'trans_include', 40),
                    ('NT_BOLTS_GST130', lightning_strike, 'P0130_RAIKOU_FINISH_LEAF_0', 'trans_include', 40)],
         'for100': [('NT_FORCE_FOR100', lambda m, nt: first_flash(m, nt, 'for100', LILAC, up=.6, wide=.5), 'P0041_HOLLY_SWORD_APPEAR_LEAF_0', 'root', 2), ('NT_SWORD_FOR100', dark_sword, 'P0041_DARK_FIER_APPEAR_LEAF_0', 'wep0', 8), ('NT_SOUL_FOR100', soul_eater, 'P0041_TUKI_SONIC_LEAF_0', 'root', 2),
                    ('NT_SAINT_FOR100', lambda m, nt: saints_fall(m, nt, 84, 'burst'), 'P0041_SWORD_AR_APPEAR_LEAF_0', 'root', 122, '_702A')],
         'gst200': [('NT_EXECUTION%s_GST200' % motion, gabranth_start, 'P0122_P_GST200_GRAVITATION_ATTACK_LEAF_0', 'root', 2, motion) for motion in ('_702A', '_702B')],
         'ten200': [('NT_GRASP_TEN200', lambda m, nt: first_flash(m, nt, 'ten200', BLAZE, up=.6), 'P0102_P_TEN200_J_FINGER_MAIN_LEAF_0', 'root', 2, '_700A'), ('NT_SHOOT_TEN200', lambda m, nt: first_flash(m, nt, 'ten200', BLAZE, up=.8), 'P0102_P_TEN100_JECKT_SHOOT_LEAF_0', 'root', 2, '_702A')],
         'ten100': [('NT_SHOTS_TEN100', jecht_shots_start, 'P0101_P_TEN100_JECKT_SHOOT_PRODUCTION_LEAF_0', 'trans_include', 2, '_706A'), ('NT_RAIN_TEN100', rain_start, 'P0101_P_TEN100_ENERGY_RAIN_CHAGE_LEAF_0', 'trans_include', 2, '_705A'),
                    ('NT_GHOSTS_TEN100', lambda m, nt: afterimages(m, '_700A', (49, 53, 57.5, 62.5), ('wep0',), (135, 165, 255), 46, 94, .5, (120, 205, 255)), 'P0101_P_TEN100_SPIRALCUT_PRODUCTION_LEAF_0', 'fighter', 94, '_700A')],
         'eht100': [('NT_DIVIDE%s_EHT100' % motion, rough_start, 'P0081_RUSH2_TAME_LEAF_0', 'root', 2, motion) for motion in ('_701A', '_712A')],
         'sev110': [('NT_METEO_SEV110', lambda m, nt: first_flash(m, nt, 'dlc110', CRIMSON), 'P0073_M_DRIVE_KISEKI_LEAF_0', 'root', 2, '_701A')],
         'for110': [('NT_GUNGNIR_FOR110', gungnir_start, 'P0043_GUNGUNIL_WEP_LEAF_0', 'root', 2, '_720A')]}
# 012's fighter -> [(script, bone)]: the parts of his body NT's effects stand in for (Havoc Wing: 012's own wings, wep0 and wep1). Not drawn while the file is the one the game reads
HIDDEN = {'six200': [(10090, 62), (10090, 63)]}


def comet(b):
    """the look of a tail across, from edge to core"""
    v = np.exp(-((np.arange(32) - 15.5) / 7.5) ** 2) * np.clip((15.5 - abs(np.arange(32) - 15.5)) / 3, 0, 1)
    return b.m.picture(np.dstack([hot(np.tile(v[:, None], 32), ((90, 125, 245), (150, 175, 255), (220, 230, 255), (250, 252, 255), WHITE)), np.tile(v[:, None], 32)]), mask=True)


# 012's fighter -> {012's effect: (its piece that draws the way it flew, NT's picture of it, m to each side, ticks long)}: such a tail bends with the way, and there is none while it stands
BANDS = {'six100': {'P0061_HOLLY_BODY': (0, comet, .3, 9)}}


def pack(data, code, nt, disc):
    m = effect_maker.Maker(data)
    m.code, m.disc = code, disc
    for name, draw, stay in MOVES[code]:
        length, = [e.body.duration for e in m.fep.effects() if e.name == name + '_LEAF_0']
        bands = ()
        if name in BANDS.get(code, ()):
            piece, picture, wide, ticks = BANDS[code][name]
            bands = [(piece, side, picture(Book(m, nt, 'cmn000')), ticks) for side in ((wide, 0, 0), (0, wide, 0))]
        m.effect(name + '_LEAF_0', draw(m, nt, length), instead=True, stay=stay, bands=bands)
    for name, draw, like, bone, delay, *motion in ADDED.get(code, ()):
        names, A = [e.name for e in m.fep.effects()], m.pack.fepa
        like = next(i for i in range(len(A.records)) if names[A.info(i)['effect']] == like)       # (the move; what comes after it is the EX burst)
        r = A.records[A.add(like, effect=m.effect(name, draw(m, nt)))]
        struct.pack_into('<9f', r, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1)
        if bone == 'fighter':
            struct.pack_into('<I', r, 0x70, 1)          # (on the fighter himself, wherever the motion takes him; a record with 0 sits on the bone named)
        struct.pack_into('<I', r, 0x74, delay)
        r[0xA8:0xC8] = bone.encode().ljust(32, b'\0')
        if motion:
            r[0xC8:0xE8] = motion[0].encode().ljust(32, b'\0')
        m.pack.fxse.records[-1][:] = bytes(len(m.pack.fxse.records[-1]))       # (silent)
    return m.to_bytes()


def only_added(old, new, names):
    """shapes.only_drawn for a fighter who gets new effects: ValueError unless all that was there is as before but for shapes and pictures, and the effects `names`, each with one place that a
    motion starts and no sound, are all that came."""
    from dfx import fep, objx
    a, b = (fep.EffectPackage.from_bytes(objx.Arc.from_bytes(x).get('effe').data) for x in (old, new))
    n, was, now = len(names), a.fep.effects(), b.fep.effects()
    if [e.name for e in now[len(was):]] != names or len(now) != len(was) + n or len(b.fepa.records) != len(a.fepa.records) + n or len(b.fxse.records) != len(a.fxse.records) + n:
        raise ValueError('not just the new effects came')
    if any(any(r) for r in b.fxse.records[-n:]) or [b.fepa.info(i)['effect'] for i in range(len(a.fepa.records), len(b.fepa.records))] != [e.name_index for e in now[-n:]]:
        raise ValueError('a new effect has a sound or no place')
    if a.fepa.records != b.fepa.records[:-n] or a.fxse.records != b.fxse.records[:-n]:
        raise ValueError('the places or sounds of the effects are not the same')
    if [(e.name, e.body.duration, e.body.a, e.body.c, e.body.d) for e in was] != [(e.name, e.body.duration, e.body.a, e.body.c, e.body.d) for e in now[:-n]]:
        raise ValueError('the effects are not the same')
    x, y = ([(e.type, e.tag, e.tag == 'effe' or bytes(e.data)) for e in objx.Arc.from_bytes(q).entries] for q in (old, new))
    p, q = ([e for e in x.mpk.entries if e[0] not in (0x40, 0x4D, 0x5A)] for x in (a, b))
    if x != y or p != q:
        raise ValueError('something else is not the same')


def write(nt, disc, recipe, folder):
    """the fighter's moveset file in his mod, with what shapes.py has for him -> its size before and after, or shapes.write's answer for one who has no move here"""
    from dfx import objx
    code = recipe['mod']['code']
    path = os.path.join(folder, 'shapes', 'obj', 'p_%s.objx' % code)
    if os.path.exists(path[:-4] + 'shots'):
        os.remove(path[:-4] + 'shots')
    if code not in MOVES:
        return shapes.write(nt, disc, recipe, folder)
    raw = bytes(disc.read('obj/p_%s.objx' % code))
    rows = [r for r in shapes.ROWS if r.code == code]
    arc = objx.Arc.from_bytes(shapes.objx_with(raw, rows, nt, shapes.shared_pictures(bytes(disc.read(sparks.SHARED)))) if rows else raw)
    entry, = arc.find('effe')
    entry.data = pack(entry.data, code, nt, disc)
    new = arc.to_bytes()
    only_added(raw, new, [a[0] for a in ADDED[code]]) if code in ADDED else shapes.only_drawn(raw, new)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):                               # (sets of mods share files by hard links)
        os.remove(path)
    with open(path, 'wb') as f:
        f.write(new)
    if code in HIDDEN:                                     # an NtShots file (runtime/nt_scenes.h) with PART rows alone
        with open(path[:-4] + 'shots', 'wb') as f:
            f.write(struct.pack('<4sI4sI', b'NTSH', 0, b'PART', len(HIDDEN[code])) + b''.join(struct.pack('<IfII', script, 0, bone, 0) for script, bone in HIDDEN[code]))
    print("NT's effects in %d of 012's: %d bytes -> %d" % (len(MOVES[code]), len(raw), len(new)))
    return len(raw), len(new)


if __name__ == '__main__':
    import charmod
    from .archive import NTArchive
    for c in sys.argv[4:]:
        write(NTArchive(sys.argv[1]), charmod.Disc(sys.argv[2]), {'mod': {'code': c}}, sys.argv[3])
