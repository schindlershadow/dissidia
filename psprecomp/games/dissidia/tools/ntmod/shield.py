"""A proof of concept: Warrior of Light's Shield of Light as NT draws it, in place of 012's ring of light. Only what is drawn (shapes.only_drawn): the move, its hits, times and
sounds, and the effect's name, length and place stay 012's. NT's shapes, pictures, colours and size; HOW IT MOVES is made by hand, NT's own program for that cannot be read.

    python3 -m ntmod.shield NT_FOLDER DISC_FOLDER MOD_FOLDER          # writes MOD_FOLDER/shapes/obj/p_one100.objx"""
import os
import sys

import numpy as np
from PIL import Image

from . import effect_maker, g1t, gepk, shapes
from .effect_maker import Piece

CODE, OLD, LENGTH = 'one100', 'P0010_SHIELD_B_LEAF_0', 130
SIZE = np.array([2., 2., 2.])                              # m for one of the mesh (NT: 200 cm)
RECORD = np.array([.5, .5, .6])                            # the size 012 shows its effect at: taken out again
AT = np.array([0., 0., 0.])
#        mesh, picture, colour (r, g, b), strength, how far the picture runs over the shield in the whole time (0: it stands still)
LAYERS = [(136, 10, (255, 128, 64), .10, 0),               # the glow behind
          (136, 5, (255, 235, 160), .10, 0),               # the bright middle
          (138, 0, (255, 190, 110), .035, 0),              # the body
          (138, 110, (255, 225, 150), .12, 3),             # a band of light over it
          (140, 56, (254, 157, 100), .20, 1),              # streaks along the rim
          (141, 74, (150, 135, 118), .42, 1),               # the glitter in it
          (139, 54, (128, 128, 64), .8, 1),
          (137, 5, (255, 160, 80), 1.3, 0),                 # the edge, twice as NT has it
          (137, 5, (255, 200, 120), .9, 0)]
STEPS = 12                                                 # a picture that runs: so many places of it, each fading into the next


def ways(strength, start=0, life=LENGTH - 1):
    """sizes and strengths over time: it springs open, holds with a slow pulse, goes out"""
    s = [(0, .25), (6, 1.12), (11, .97), (16, 1.), (60, 1.02), (104, 1.), (118, 1.04), (129, 1.15)]
    a = [(0, 0.), (4, 1.6), (10, 1.3), (20, 1.), (45, .85), (70, 1.), (95, .85), (112, .9), (129, 0.)]
    size = lambda t: np.interp(t, *zip(*s))
    lit = lambda t: strength * np.interp(t, *zip(*a))
    return size, lit


def picture(part, n, side=256):
    im = Image.fromarray(np.asarray(g1t.decode(part, n))).convert('RGBA')
    im = np.asarray(im.resize([min(x, side) for x in im.size], Image.LANCZOS)) / 255.
    return np.dstack([im[..., :3] * im[..., 3:], np.ones(im.shape[:2])])      # light is added: how much is in the colour


def pack(data, nt):
    m = effect_maker.Maker(data)
    d = gepk.parts(nt.read('effect/e_%s.gepk' % CODE))
    meshes, pictures, out = gepk.meshes(d[0]), {}, []
    everything = meshes[138].fields[gepk.POSITION][:, :3]
    middle = (everything.max(0) + everything.min(0)) / 2
    for k, n, colour, strength, run in LAYERS:
        if n not in pictures:
            pictures[n] = m.picture(picture(d[1], n))
        q = meshes[k]
        P, T = (q.fields[gepk.POSITION][:, :3] - middle) * SIZE / RECORD, q.triangles
        c = q.fields[gepk.COLOUR] / 255. * [*(x / 255. for x in colour), 1.]
        T = T[(c[T][..., 3] > 0).any(1)]
        uv = q.fields[gepk.UV].astype(float)[:, :2]
        _, lit = ways(strength)
        size, _ = ways(1)
        if not run:
            times = [(0, LENGTH - 1, 0.)]
        else:
            w = (LENGTH - 1) / STEPS
            times = [(max(0, w * (i - 1)), min(LENGTH - 1, w * (i + 1)), run * i / STEPS) for i in range(STEPS + 1)]
        for i, (a, b, off) in enumerate(times):
            mesh = m.mesh(P, T, uv[T] + [0, -off], np.clip(c[T], 0, 1), pictures[n], pieces=1 + len(T) // 400)
            a, b = round(a), round(b)
            keys = sorted({t - a for t in (0, 4, 6, 10, 11, 16, 20, 45, 60, 70, 95, 104, 112, 118, 129) if a < t < b} | {0, b - a} | ({round(i * w) - a} if run else set()))
            fade = lambda t: 1. if not run else max(0., 1 - abs(t - i * w) / w)
            out.append(Piece(mesh, a, b - a, p=[(0, AT / RECORD)], s=[(t, size(a + t)) for t in keys],
                             c=[(t, (1, 1, 1, lit(a + t) * fade(a + t))) for t in keys]))
    m.effect(OLD, out, instead=True)
    return m.to_bytes()


def write(nt, disc, folder):
    from dfx import objx
    raw = bytes(disc.read('obj/p_%s.objx' % CODE))
    arc = objx.Arc.from_bytes(raw)
    entry, = arc.find('effe')
    entry.data = pack(entry.data, nt)
    new = arc.to_bytes()
    shapes.only_drawn(raw, new)
    path = os.path.join(folder, 'shapes', 'obj', 'p_%s.objx' % CODE)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):                               # (sets of mods share files by hard links)
        os.remove(path)
    with open(path, 'wb') as f:
        f.write(new)
    return len(raw), len(new)


if __name__ == '__main__':
    import charmod
    from .archive import NTArchive
    print('%d bytes -> %d' % write(NTArchive(sys.argv[1]), charmod.Disc(sys.argv[2]), sys.argv[3]))
