"""012's effect pictures (128x64 and smaller, 16 of them in every fighter's effects) made sharp with NT's:
    python3 -m ntmod.sparks NT_FOLDER DISC OUT_FOLDER          writes OUT_FOLDER/<texture id>.png (a texture pack)
Each cell of a picture keeps its place, its brightness and its colours; only the shape comes from NT's picture (`shape`).
Cells without a like in NT (round glows, gradients) are drawn larger and smooth."""
import os
import re
import struct
import sys

import numpy as np
from PIL import Image

from . import build, g1t

X = 8                                                    # how much larger the new picture is
HEAD = re.compile(rb'TEX\0', re.S)
# {012's picture: [(cell x0 y0 x1 y1 in 012's texels, NT's file, picture, its cells (columns, rows), which of them)]}
# A flipbook: NT's first and last frame, 012's (columns, rows) and how many of them; NT's frames are spread over 012's.
CMN, GOL = 'cmn000', 'for200'
WHOLE = (0, 0, 128, 64)
PICTURES = {
    # every fighter
    '9ed45c1d78b74ca5': [((64, 64, 128, 128), CMN, 99, (2, 2), 0), ((0, 96, 32, 128), GOL, 161, (2, 2), 0), ((32, 96, 64, 128), GOL, 161, (2, 2), 1),
                         ((32, 64, 64, 96), CMN, 130, (2, 1), 1), ((0, 64, 32, 96), GOL, 22, (1, 1), 0)],
    '0b70228ab04805f2': [((0, 0, 128, 128), GOL, 92, (6, 6), 0, 33, (4, 4))],
    'e313277150b00e17': [((0, 0, 128, 128), CMN, 184, (6, 4), 0, 23, (4, 4), 15)],
    'd143c46ee9995a18': [(WHOLE, GOL, 170, 'tile')], '3198126fa0446c69': [(WHOLE, GOL, 69, 'tile')],
    '4c299fed38f01c3e': [(WHOLE, GOL, 45, 'tile')],
    'a04293b819683c14': [(WHOLE, CMN, 257, (16, 1), 5, 'strip')],
    # Golbez
    'c4c9c30f5325b8ff': [((0, 0, 128, 128), GOL, 84, (7, 7), 0, 44, (4, 4))],
    '5aab92fe334f8120': [(WHOLE, GOL, 57, 'tile')],
    '4d592041874cb146': [(WHOLE, GOL, 153, 'tile')],
    'edcbf09ba9549e7c': [(WHOLE, CMN, 257, (16, 1), 9, 'strip')],
    '9de40e9f6dba763a': [(WHOLE, CMN, 286, 'detail')],
    '404aca1bba0bd09a': [(WHOLE, GOL, 169, 'detail')],
    '4ea68f68899b4689': [((0, 0, 64, 64), CMN, 154, (2, 2), 2)],
}
SMOOTH = ['59103a5d7ef08915', 'be1385af69e5d3c2', 'f36266e12cb81a8e', 'ce25e7fc42cb4614', '414b9244a78e718a', 'c5a392e27e435661',
          '0c3791cda3767286', '33bdf240e96f95a7', '545b8045d530bfe8', '9f4817205e5e41cb', 'ffb5d89e53b70d35']


def resize(p, w, h, wrap=False):
    """(h, w, 4) floats 0..1, any channel count"""
    e = 4 if wrap else 0
    if wrap:
        p = np.pad(p, ((e, e), (e, e), (0, 0)), mode='wrap')
    k, j = w / (p.shape[1] - 2 * e), h / (p.shape[0] - 2 * e)
    out = np.dstack([np.asarray(Image.fromarray(p[..., c].astype(np.float32)).resize((round(p.shape[1] * k), round(p.shape[0] * j)), Image.BICUBIC)) for c in range(p.shape[2])])
    y, x = round(e * j), round(e * k)
    return np.clip(out[y:y + h, x:x + w], 0, 1)


def strength(p):
    """how much of the picture is there, 0..1"""
    return p[..., :3].mean(-1) * p[..., 3]


def looks(old):
    """-> (strengths of a cell in order, its colours in that order, evened out)"""
    s = strength(old).ravel()
    o = np.argsort(s, kind='stable')
    c = old.reshape(-1, 4)[o]
    n = max(1, len(o) // 64)
    pad = np.pad(c, ((n, n), (0, 0)), mode='edge')
    sums = np.cumsum(np.vstack([np.zeros((1, 4)), pad]), axis=0)
    return s[o], (sums[2 * n + 1:] - sums[:-2 * n - 1]) / (2 * n + 1)


def glow(s, r, wrap):
    s = np.pad(s, r, mode='wrap' if wrap else 'constant')
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / (r / 2.5)) ** 2)
    k /= k.sum()
    for ax in (0, 1):
        s = np.apply_along_axis(np.convolve, ax, s, k, mode='same')
    return s[r:-r, r:-r]


def window(h, w):
    y, x = (np.clip(np.minimum(np.arange(n) + 0.5, n - np.arange(n) - 0.5) / (0.06 * n), 0, 1) for n in (h, w))
    return y[:, None] * x


def dress(shape, old, wrap=False, bolt=False):
    """a strength picture of NT's -> RGBA with exactly 012's spread of brightness and its colour at each brightness"""
    s, c = looks(old)
    e = shape.shape[1] // 16                               # a little of its glow: NT's full white and its empty parts get a middle and an edge
    shape = np.where(shape < 0.02, 0, shape)
    v = (0.8 * shape + 0.2 * glow(shape, e, wrap)).ravel()
    if bolt:                                              # (as bright as NT's: spread like 012's, a thicker bolt is grey inside)
        v = np.clip(shape + 0.3 * glow(shape, e, wrap), 0, 1).ravel() * s[-1]
        return np.dstack([np.interp(v, s, c[:, k]).reshape(shape.shape) for k in range(4)])
    order = np.sort(v)
    lo, hi = np.searchsorted(order, v, side='left'), np.searchsorted(order, v, side='right') - 1
    at = (lo + (hi - lo) * v / max(order[-1], 1e-6)) / max(1, len(v) - 1)      # (many alike: the empty ones are 012's emptiest, the full ones its brightest)
    return np.dstack([np.interp(at, np.linspace(0, 1, len(s)), c[:, k]).reshape(shape.shape) for k in range(4)])


def spread(p):
    """-> (centre x, y, size) of what is in a cell, in parts of the cell"""
    s = p[..., 3] if p[..., 3].min() < 0.1 else strength(p)
    h, w = s.shape
    s = s ** 2 + 1e-9
    y, x = (np.mgrid[:h, :w] + 0.5) / np.array([h, w])[:, None, None]
    cx, cy = (s * x).sum() / s.sum(), (s * y).sum() / s.sum()
    return cx, cy, np.sqrt((s * ((x - cx) ** 2 + (y - cy) ** 2)).sum() / s.sum())


def shape(nt, old, w, h):
    """NT's cell laid where 012's was, as large as it was"""
    a, b = spread(nt), spread(old)
    k = min(b[2] / a[2], 1.2)
    H, W = nt.shape[:2]
    m = (W / w / k, 0, (a[0] - b[0] / k) * W, 0, H / h / k, (a[1] - b[1] / k) * H)
    im = Image.fromarray((strength(nt) * window(H, W)).astype(np.float32))
    while m[0] > 1.5 or m[4] > 1.5:                       # (smaller than NT's: halve it first, no sparkle)
        im = im.resize((im.width // 2, im.height // 2), Image.BOX)
        m = tuple(v / 2 for v in m)
    s = np.clip(np.asarray(im.transform((w, h), Image.AFFINE, m, Image.BICUBIC)), 0, 1)
    return s * window(h, w)                               # (nothing is cut off at the cell's edge)


def strip(nt, old, w, h):
    """a bolt from side to side: as long as the cell, as high as 012's"""
    def rows(s):
        s, y = s ** 2 + 1e-9, (np.arange(s.shape[0]) + 0.5) / s.shape[0]
        c = (s.sum(1) * y).sum() / s.sum()
        return c, np.sqrt((s.sum(1) * (y - c) ** 2).sum() / s.sum())
    s = strength(nt)
    full = np.flatnonzero(s.max(0) > 0.1)
    s = s[:, full[0]:full[-1] + 1]
    a, b = rows(s), rows(strength(old))
    k, (H, W) = b[1] / a[1], s.shape
    im = Image.fromarray(s.astype(np.float32)).transform((w, h), Image.AFFINE, (W / w, 0, 0, 0, H / h / k, (a[0] - b[0] / k) * H), Image.BICUBIC)
    return np.clip(np.asarray(im), 0, 1)


def cell(p, grid, i):
    c, r = grid
    y, x = i // c, i % c
    H, W = p.shape[:2]
    return p[round(y * H / r):round((y + 1) * H / r), round(x * W / c):round((x + 1) * W / c)]


def paint(old, cells, picture):
    """old: 012's picture (h, w, 4) 0..1 -> the new one, X times as large"""
    out = resize(old, old.shape[1] * X, old.shape[0] * X, wrap=any('tile' in c for c in cells))
    for box, book, index, how, *more in cells:
        nt = picture(book, index)
        x0, y0, x1, y1 = box
        o, w, h = old[y0:y1, x0:x1], (x1 - x0) * X, (y1 - y0) * X
        if how == 'tile':
            new = dress(strength(resize(nt, w, h, True)), o, True)
        elif how == 'detail':                              # 012's colours where they are, NT's fine structure in them
            s = resize(strength(nt)[..., None], w, h, True)
            soft = resize(resize(s, w // 32, h // 32), w, h, True)
            new = resize(o, w, h, True)
            new[..., :3] = np.clip(new[..., :3] * np.clip((s + 0.08) / (soft + 0.08), 0.35, 2.5), 0, 1)
        elif more[-1] == 'strip':
            q = cell(nt, how, more[0])
            new = dress(strip(q if how[1] > 1 else np.rot90(q), o, w, h), o, bolt=True)      # (one row: NT's bolts stand)
        elif len(more) == 1:
            new = dress(shape(cell(nt, how, more[0]), o, w, h), o)
        else:
            first, last, grid, *count = more
            n = count[0] if count else grid[0] * grid[1]
            for k in range(n):
                q = cell(o, grid, k)
                f = first + (last - first) * k / (n - 1)
                hh, ww = q.shape[0] * X, q.shape[1] * X
                if strength(q).max() < 0.02:
                    continue
                y, x = y0 * X + k // grid[0] * hh, x0 * X + k % grid[0] * ww
                out[y:y + hh, x:x + ww] = dress(shape(cell(nt, how, round(f)), q, ww, hh), q)
            continue
        out[y0 * X:y1 * X, x0 * X:x1 * X] = new
    return out


def old_pictures(disc_dir, want):
    """-> {texture id: 012's picture} of the effect pictures on the disc"""
    import texpack_id
    from dfx import fep
    path = next(os.path.join(r, n) for r, _, f in os.walk(disc_dir) for n in f if n.upper() == 'PACKAGE.BIN')
    data, out = open(path, 'rb').read(), {}
    for m in HEAD.finditer(data):
        h = struct.unpack_from('<9I', data, m.start() + 4)
        if h[3] not in (4, 5) or not (8 <= h[6] <= 512 and 8 <= h[7] <= 512) or h[5] > 1 << 20:
            continue
        try:
            t = fep.Tex(data[m.start():m.start() + h[5] + 16 + 1024])
        except (struct.error, IndexError):
            continue                                      # (the four letters inside other data)
        pal = b''.join(bytes(c) for c in t.palette).ljust(1024, b'\0')
        key = '%016x' % texpack_id.make_id(t.indices, 5 if t.bpp == 8 else 4, t.w, t.h, pal, t.bpp)
        if key in want and key not in out:
            out[key] = np.frombuffer(t.to_rgba(), np.uint8).reshape(t.h, t.w, 4) / 255.0
    return out


def main(nt_dir, disc_dir, folder):
    nt, books, seen = build.NTArchive(nt_dir), {}, {}

    def picture(book, i):
        if (book, i) not in seen:
            if book not in books:
                d = nt.read('effect/e_%s.gepk' % book)
                books[book] = d[d.index(b'GT1G'):]
            seen[book, i] = np.asarray(g1t.decode(books[book], i)) / 255.0
        return seen[book, i]

    want = set(PICTURES) | set(SMOOTH)
    old = old_pictures(disc_dir, want)
    os.makedirs(folder, exist_ok=True)
    for key in sorted(old):
        p = paint(old[key], PICTURES.get(key, []), picture)
        Image.fromarray((p * 255).round().astype(np.uint8), 'RGBA').save(os.path.join(folder, key + '.png'))
    print('%d of 012\'s effect pictures made sharp%s' % (len(old), '' if len(old) == len(want) else ', not on this disc: ' + ' '.join(sorted(want - set(old)))))


if __name__ == '__main__':
    main(*sys.argv[1:4])
