"""NT's effects in 012's moves, where both games have the same move. Only what is drawn: shapes.only_drawn holds, so moves, hits, times, sounds and the names, lengths and places
of the effects stay 012's. What shows how far a move reaches, or warns of it, is 012's own and stays (`stay`).
NT's meshes, pictures, colours and sizes; HOW IT MOVES is made by hand: NT's own program for that cannot be read.
The file is the one of shapes.py, <mod>/shapes/obj/p_<code>.objx, with its shapes in it too.

    python3 -m ntmod.move_effects NT_FOLDER DISC_FOLDER MOD_FOLDER CODE [..]"""
import os
import sys

import numpy as np
from PIL import Image

from . import effect_maker, g1t, gepk, shapes, sparks
from .effect_maker import ADD, ALPHA, Piece

SIDE = 256                                                  # of a picture, at most


class Book:
    """what one of NT's effect packages draws, put into the effects of `m` (a Maker): each picture and each mesh once"""
    open = {}

    def __init__(self, m, nt, name):
        if name not in self.open:
            p = gepk.parts(nt.read('effect/e_%s.gepk' % name))
            self.open[name] = gepk.meshes(p[0]), p[1]
        self.m, (self.meshes, self.book), self.made = m, self.open[name], {}

    def picture(self, n, blend=ADD, side=SIDE):
        if (n, blend) not in self.made:
            im = Image.fromarray(np.asarray(g1t.decode(self.book, n))).convert('RGBA')
            im = np.asarray(im.resize([min(x, side) for x in im.size], Image.LANCZOS)) / 255.
            rgb, a = im[..., :3], im[..., 3:]
            if blend == ADD:                                # how much light is in the colour
                im = np.dstack([rgb * a, np.ones(im.shape[:2])])
            else:                                           # how solid it is: how bright NT's picture is
                im = np.dstack([np.ones_like(rgb), rgb.max(2) * a[..., 0]])
            self.made[n, blend] = self.m.picture(im)
        return self.made[n, blend]

    def points(self, k):
        """-> its points (m for a mesh of 100 cm) and the triangles one sees"""
        q = self.meshes[k]
        T = q.triangles[(q.fields[gepk.COLOUR][:, 3][q.triangles] > 0).any(1)]
        return q.fields[gepk.POSITION][:, :3].astype(float), T

    def mesh(self, k, n, colour, size=1., blend=ADD, middle=(0, 0, 0), side=SIDE):
        """NT's mesh `k` with picture `n`: colour (r, g, b) 0..255 of NT's node, size in m (a number, or one an axis), `middle` (of the mesh) goes to 0, 0, 0"""
        key = k, n, tuple(colour), tuple(np.ravel(size)), blend, tuple(middle)
        if key not in self.made:
            P, T = self.points(k)
            q = self.meshes[k]
            c = q.fields[gepk.COLOUR] / 255. * [*(x / 255. for x in colour), 1.]
            uv = q.fields[gepk.UV].astype(float)[:, :2]
            self.made[key] = self.m.mesh((P - middle) * size, T, uv[T], np.clip(c[T], 0, 1), self.picture(n, blend, side), blend, pieces=1 + len(T) // 400)
        return self.made[key]


def ways(life, size, light, colour=(1, 1, 1)):
    """keys of a piece from two lists [(part of its life 0..1, value)]"""
    return dict(s=[(t * life, v) for t, v in size], c=[(t * life, (*colour, v)) for t, v in light])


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
    light = [(0, 0.), (.03, 1.6), (.08, 1.3), (.16, 1.), (.35, .85), (.54, 1.), (.74, .85), (.87, .9), (1, 0.)]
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
    return out


# 012's fighter -> [(his effect, what NT draws, the numbers of 012's pieces that stay)]
MOVES = {
    'one100': [('P0010_SHIELD_B', shield_of_light, (1, 2, *range(11, 20))),       # all but the white glow in the middle and 012's own small shield: the ring is the reach, the rays are the blow
               ('P0010_SHIELD_HIT', lambda m, nt, n: hp_burst(m, nt, n, 1.2), (6,))],      # 6: the blur of the picture
}


def pack(data, code, nt):
    m = effect_maker.Maker(data)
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
