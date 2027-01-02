"""The black wall an EX Burst opens with and how it breaks (`hibg`, section type 9 of a moveset; docs/battle-engine/ex-assist.md "The breaking glass"): one built from cuts and splinters.

Places are metres on the wall, which hangs DISTANCE before the camera of the lead-in's first picture, its middle in the middle of the view. Times are ticks of the lead-in."""
import struct

import numpy as np

DISTANCE, PIECES, MEMORY = 15., 290, 113664                       # how many pieces and how much vertex memory the game has for it (300 places)


def clip(P, a, b):
    """a convex shape cut along the line a..b -> (what lies left of it, what lies right)"""
    d = np.asarray(b, float) - a
    s = d[0] * (P[:, 1] - a[1]) - d[1] * (P[:, 0] - a[0])
    left, right = [], []
    for i in range(len(P)):
        j = (i + 1) % len(P)
        if s[i] >= 0:
            left.append(P[i])
        if s[i] <= 0:
            right.append(P[i])
        if s[i] * s[j] < 0:
            q = P[i] + (P[j] - P[i]) * s[i] / (s[i] - s[j])
            left.append(q), right.append(q)
    return np.array(left).reshape(-1, 2), np.array(right).reshape(-1, 2)


def area(P):
    return .5 * abs(np.sum(P[:, 0] * np.roll(P[:, 1], -1) - P[:, 1] * np.roll(P[:, 0], -1))) if len(P) > 2 else 0.


def cut(P, kite):
    """a convex shape less a convex one (against the clock) -> (what stays, in convex shapes; what falls out)"""
    whole, stays = P, []
    for a, b in zip(kite, np.roll(kite, -1, 0)):
        P, out = clip(P, a, b)
        if area(out) > 1e-5:
            stays.append(out)
        if area(P) <= 1e-5:
            return [whole], None                                  # (they do not meet)
    return stays, P


def slit(middle, angle, length, width):
    """a cut's shape: long, broadest a little off its middle, pointed at both ends. angle: degrees"""
    x = np.array((np.cos(np.radians(angle)), np.sin(np.radians(angle))))
    y, m = np.array((-x[1], x[0])), np.asarray(middle, float)
    return np.array([m - x * length / 2, m - y * width / 2 - x * length * .06, m + x * length / 2, m + y * width / 2 - x * length * .06])


def splinters(middle, half, rays=26, rings=(.7, 2.6, 10.), seed=1):
    """the wall in long splinters that all point at `middle` -> [convex shape]"""
    g, box = np.random.default_rng(seed), np.array([(-1, -1), (1, -1), (1, 1), (-1, 1)]) * half
    a = 2 * np.pi * (np.arange(rays) + g.uniform(-.2, .2, rays)) / rays
    on = np.stack([np.cos(a), np.sin(a)], 1)
    r = [np.full(rays, rings[0])] + [x * g.uniform(.8, 1.2, rays) for x in rings[1:]] + [np.full(rays, 4. * max(half))]
    cells = [middle + on * r[0][:, None]]
    for j in range(len(r) - 1):
        for i in range(rays):
            k = (i + 1) % rays
            q = np.array([on[i] * r[j][i], on[i] * r[j + 1][i], on[k] * r[j + 1][k], on[k] * r[j][k]])
            cells.append(middle + q)
    out = []
    for P in cells:
        P = P if np.sum(P[:, 0] * np.roll(P[:, 1], -1) - P[:, 1] * np.roll(P[:, 0], -1)) > 0 else P[::-1]
        for a_, b_ in zip(box, np.roll(box, -1, 0)):
            P = clip(P, a_, b_)[0]
            if area(P) <= 1e-5:
                break
        else:
            out.append(P)
    return out


def group(t0, t1, fade=0, **v):
    """how pieces go, 144 bytes. t0 = t1 with fade 0: they are a hole from then on. The names are those of the document"""
    d = bytearray(144)
    struct.pack_into('<2I', d, 0, int(t0), int(t1))
    d[20], d[57] = v.pop('mode', 0), 1
    struct.pack_into('<f', d, 60, fade)
    for k, x in v.items():
        at, n = {'middle': (8, 3), 'a': (24, 3), 'k': (48, 1), 'life': (52, 1), 'to': (64, 3), 'to_spread': (76, 3), 'radial': (88, 1), 'speed': (92, 2), 'gravity': (100, 1), 'faster': (104, 1),
                 'axis': (108, 3), 'axis_spread': (120, 3), 'across': (132, 1), 'spin': (136, 2)}[k]
        struct.pack_into('<%df' % n, d, at, *np.atleast_1d(x))
    return bytes(d)


def wall(half, middle, slits, breaks, last, seed=1, thick=.2):
    """slits: [(tick, shape)]; what is left breaks at the tick `breaks`, first at `middle`, gone at `last` -> the section"""
    half, middle = np.asarray(half, float), np.asarray(middle, float)
    shapes = [(P, len(slits)) for P in splinters(middle, half, seed=seed)]
    for i, (_, kite) in enumerate(slits):
        now = []
        for P, g in shapes:
            if g != len(slits):
                now.append((P, g))
                continue
            stays, out = cut(P, kite)
            now += [(Q, g) for Q in stays] + ([(out, i)] if out is not None else [])
        shapes = now
    at, V = {}, []

    def number(p):
        k = tuple(np.round(p, 3))
        if k not in at:
            at[k] = len(V)
            V.append(k)
        return at[k]
    outlines = []
    for P, g in shapes:
        o = [number(p) for p in P]
        o = [x for i, x in enumerate(o) if x != o[i - 1]]
        if len(o) > 2:
            outlines.append((o, g))
    points = np.array(V)
    pieces = []
    for o, g in outlines:                                          # (a neighbour's corner on an edge becomes a corner here too: no gaps to see through)
        full = []
        for i, x in enumerate(o):
            a, d = points[x], points[o[(i + 1) % len(o)]] - points[x]
            t = (points - a) @ d / (d @ d)
            near = np.abs((points - a) @ np.array((-d[1], d[0]))) / np.linalg.norm(d) < 2e-3
            full += [x] + [int(k) for k in np.flatnonzero(near & (t > 1e-4) & (t < 1 - 1e-4))[np.argsort(t[near & (t > 1e-4) & (t < 1 - 1e-4)])]]
        pieces.append((full, g))
    need = sum(len(o) * 40 + (2 * len(o) + 2) * 20 + (3 * len(o) - 6) * 2 for o, _ in pieces)
    if len(pieces) > PIECES or need > MEMORY:
        raise ValueError('the wall has %d pieces and needs %d bytes; there is room for %d and %d' % (len(pieces), need, PIECES, MEMORY))
    m = (*middle, 0.)
    groups = [group(t, t) for t, _ in slits] + [group(breaks, last, 24, middle=m, mode=1, a=m, k=.9, life=20., to=(0, 0, 1.), to_spread=(.25, .25, .5), radial=.8, speed=(.3, .3), faster=.012,
                                                      axis_spread=(1., 1., 1.), across=.6, spin=(4., 4.))]
    rows, outline, fans, base = b'', b'', b'', 4 + 20 * (len(pieces) + 1)
    size = sum(2 * len(o) for o, _ in pieces)
    size += -size % 4
    for o, g in pieces:
        c = points[o].mean(0)
        rows += struct.pack('<2f3I', *c, 1 << g, base + len(outline), base + size + len(fans))
        outline += struct.pack('<%dH' % len(o), *o)
        fans += b''.join(struct.pack('<3H', 0, i, i + 1) for i in range(1, len(o) - 1))
    rows += struct.pack('<2f3I', *c, 1 << g, base + size, base + size + len(fans))
    block = struct.pack('<I', len(pieces)) + rows + outline.ljust(size, b'\0') + fans
    first = 8 + 36
    g_ = struct.pack('<I', len(groups)) + b''.join(groups)
    v_ = struct.pack('<I', len(V)) + points.astype('<f4').tobytes()
    return b'hibg' + struct.pack('<B3x3IHbB4fI', 1, first, first + len(g_), first + len(g_) + len(v_), 0, -1, int(round(thick * 100)), *half, DISTANCE, 0., 0) + g_ + v_ + block + bytes(-len(block) % 4)


def shapes_of(data):
    """the first wall of a section -> [(outline (n, 2), mask of its groups)], [(t0, t1)] of the groups"""
    g, v, q = struct.unpack_from('<3I', data, 8)
    n = lambda o: struct.unpack_from('<I', data, o)[0]
    V = np.frombuffer(data, '<f4', 2 * n(v), v + 4).reshape(-1, 2)
    R = [struct.unpack_from('<2f3I', data, q + 4 + 20 * i) for i in range(n(q) + 1)]
    out = []
    for a, b in zip(R, R[1:]):
        fans = np.frombuffer(data, '<u2', (b[4] - a[4]) // 2, q + a[4])
        out.append((V[np.frombuffer(data, '<u2', len(fans) // 3 + 2, q + a[3])], a[2]))
    return out, [struct.unpack_from('<2I', data, g + 4 + 144 * i) for i in range(n(g))]
