"""The same file from every PC, to the last bit: an added fighter goes from player to player, and the game compares hashes (docs/multiplayer.md "Added fighters for a match").
+, -, *, / and the square root are exact by IEEE 754. Sine, exp and powers come from each system's C library (Windows' differs from Linux'), sums of products and LAPACK from a BLAS built for each system,
ties in a sort of Pillow's from qsort. install() puts versions made of the exact operations alone in their places, and compiles the builder's own modules with functions for `**` and `@`.
nt_fighter.py sets NTMOD_SAME, and ntmod/__init__.py installs this in each process of its build. Other builds keep the faster ones. tools/test_nt_same.py has the values both systems gave."""
import ast
import builtins
import importlib.machinery
import math
import os
import sys

import numpy as np

_einsum, _sqrt = np.einsum, np.sqrt
PI, PI_LO = math.pi, 1.2246467991473531772e-16


def _real(f):
    """for a function of one real array: any number in, float32 stays float32, a number gives a number"""
    def g(x, dtype=None):
        x = np.asarray(x)
        kind = dtype or (x.dtype if x.dtype.kind == 'f' else np.float64)
        with np.errstate(all='ignore'):
            out = f(np.atleast_1d(x).astype(np.float64))
        return np.asarray(out, kind).reshape(x.shape)[()]
    return g


def _horner(z, *c):
    out = c[-1]
    for k in c[-2::-1]:
        out = k + z * out
    return out


# the polynomials are those of fdlibm (Sun Microsystems, free to use with this notice: "Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved. Developed at SunPro, a Sun Microsystems, Inc.
# business. Permission to use, copy, modify, and distribute this software is freely granted, provided that this notice is preserved.")
def _sincos(x):
    k = np.rint(x * (2 / PI))                            # shortcut: good to a few last bits up to about a million radians
    r = ((x - k * 1.57079632673412561417e+00) - k * 6.07710050630396597660e-11) - k * 2.02226624871116645580e-21
    z = r * r
    s = r + r * z * _horner(z, -1.66666666666666324348e-01, 8.33333333332248946124e-03, -1.98412698298579493134e-04, 2.75573137070700676789e-06, -2.50507602534068634195e-08, 1.58969099521155010221e-10)
    c = (1 - .5 * z) + z * z * _horner(z, 4.16666666666666019037e-02, -1.38888888888741095749e-03, 2.48015872894767294178e-05, -2.75573143513906633035e-07, 2.08757232129817482790e-09, -1.13596475577881948265e-11)
    q = np.where(np.isfinite(k), k, 0).astype(np.int64) & 3
    return np.where(q & 1, c, s) * np.where(q & 2, -1., 1.), np.where(q & 1, s, c) * np.where((q + 1) & 2, -1., 1.)


sin, cos = _real(lambda x: _sincos(x)[0]), _real(lambda x: _sincos(x)[1])


@_real
def tan(x):
    s, c = _sincos(x)
    return s / c


@_real
def _exp(x):
    k = np.rint(np.clip(np.nan_to_num(x), -800, 800) * 1.44269504088896338700e+00)
    hi, lo = x - k * 6.93147180369123816490e-01, k * 1.90821492927058770002e-10
    r = hi - lo
    t = r * r
    c = r - t * _horner(t, 1.66666666666666019037e-01, -2.77777777770155933842e-03, 6.61375632143793436117e-05, -1.65339022054652515390e-06, 4.13813679705723846039e-08)
    y = np.ldexp(1 - ((lo - (r * c) / (2 - c)) - hi), k.astype(np.int64))
    return np.where(x > 709.79, np.inf, np.where(x < -745.2, 0., y))


def exp(x):
    x = np.asarray(x)
    return _exp(x.real) * (cos(x.imag) + 1j * sin(x.imag)) if x.dtype.kind == 'c' else _exp(x)


@_real
def log(x):
    m, e = np.frexp(x)
    low = m < .70710678118654752440
    m, e = np.where(low, 2 * m, m), np.where(low, e - 1, e).astype(np.float64)
    f = m - 1
    s, half = f / (2 + f), .5 * f * f
    z = s * s
    r = z * _horner(z, 6.666666666666735130e-01, 3.999999999940941908e-01, 2.857142874366239149e-01, 2.222219843214978396e-01, 1.818357216161805012e-01, 1.531383769920937332e-01, 1.479819860511658591e-01)
    y = e * 6.93147180369123816490e-01 - ((half - (s * (half + r) + e * 1.90821492927058770002e-10)) - f)
    return np.where(x > 0, np.where(np.isinf(x), np.inf, y), np.where(x == 0, -np.inf, np.nan))


def log2(x):
    return log(x) * 1.44269504088896338700e+00


def log10(x):
    return log(x) * 4.34294481903251816668e-01


_AT = 3.33333333333329318027e-01, -1.99999999998764832476e-01, 1.42857142725034663711e-01, -1.11111104054623557880e-01, 9.09088713343650656196e-02, -7.69187620504482999495e-02, 6.66107313738753120669e-02, \
    -5.83357013379057348645e-02, 4.97687799461593236017e-02, -3.65315727442169155270e-02, 1.62858201153657823623e-02


@_real
def arctan(x):
    a = np.abs(x)
    i = np.searchsorted([7 / 16, 11 / 16, 19 / 16, 39 / 16], a, 'right')
    t = np.choose(i, [a, (2 * a - 1) / (2 + a), (a - 1) / (a + 1), (a - 1.5) / (1 + 1.5 * a), -1 / a])
    z = t * t
    p = t * z * _horner(z, *_AT)
    hi = np.array([0, 4.63647609000806093515e-01, 7.85398163397448278999e-01, 9.82793723247329054082e-01, 1.57079632679489655800e+00])[i]
    lo = np.array([0, 2.26987774529616870924e-17, 3.06161699786838301793e-17, 1.39033110312309984516e-17, 6.12323399573676603587e-17])[i]
    return np.copysign(np.where(np.isnan(x), x, hi - ((p - lo) - t)), x)


def arctan2(y, x):
    y, x = np.broadcast_arrays(y, x)
    kind = np.result_type(y, x, np.float32 if y.dtype == x.dtype == np.float32 else np.float64)
    y, x = y.astype(np.float64), x.astype(np.float64)
    with np.errstate(all='ignore'):
        a = np.where(y == 0, 0., arctan(np.abs(y) / np.abs(x)))
        return np.asarray(np.copysign(np.where(np.signbit(x), PI - (a - PI_LO), a), y), kind)[()]


@_real
def arcsin(x):
    return arctan2(x, _sqrt((1 - x) * (1 + x)))


@_real
def arccos(x):
    return 2 * arctan2(_sqrt(1 - x), _sqrt(1 + x))


def hypot(x, y):
    return _sqrt(np.multiply(x, x, dtype=np.result_type(x, np.float32)) + np.multiply(y, y, dtype=np.result_type(y, np.float32)))


@_real
def cbrt(x):
    y = np.where(x == 0, 0., exp(log(np.abs(x)) / 3))
    return np.copysign(np.where(y > 0, y - (y * y * y - np.abs(x)) / np.where(y > 0, 3 * y * y, 1), 0), x)


def angle(z, deg=False):
    a = arctan2(np.imag(z), np.real(z))
    return np.degrees(a) if deg else a


def power(a, b, dtype=None):
    """a ** b"""
    if not isinstance(a, (int, float, np.number, np.ndarray)) or not isinstance(b, (int, float, np.number, np.ndarray)) or np.asarray(a).dtype.kind not in 'iufb' or np.asarray(b).dtype.kind not in 'iuf':
        return a ** b
    if np.asarray(a).dtype.kind != 'f' and np.asarray(b).dtype.kind != 'f':
        return a ** b                                    # (whole numbers are exact)
    plain = not isinstance(a, (np.ndarray, np.generic)) and not isinstance(b, (np.ndarray, np.generic))
    if np.ndim(b) == 0 and abs(b) <= 64 and b == int(b):
        n, out, by = abs(int(b)), None, a if isinstance(a, np.ndarray) or plain else a + 0.
        while n:
            if n & 1:
                out = by if out is None else out * by
            n >>= 1
            by = by * by if n else by
        out = by * 0 + 1 if out is None else out + 0. if out is a else out
        return 1 / out if b < 0 else out
    kind = a.dtype if isinstance(a, np.ndarray) and a.dtype.kind == 'f' and np.ndim(b) == 0 and not isinstance(b, np.float64) else np.result_type(np.asarray(a), np.asarray(b), np.float32 if isinstance(a, np.ndarray) else np.float64)
    x, y = np.asarray(a, np.float64), np.asarray(b, np.float64)
    with np.errstate(all='ignore'):
        if y.ndim == 0 and y == .5:
            out = _sqrt(x)
        else:
            out = np.where(y == 0, 1., np.where(x == 0, np.where(y > 0, 0., np.inf), exp(y * log(np.abs(x)))))
            out = np.where((x < 0) & (y != 0), np.where(y == np.rint(y), np.where(np.fmod(y, 2) != 0, -out, out), np.nan), out)
    if plain:
        return float(out) if a >= 0 or not np.isnan(out) else a ** b
    return np.asarray(out, kind)[()]


def matmul(a, b):
    """a @ b"""
    if not isinstance(a, np.ndarray) or not isinstance(b, np.ndarray):
        return a @ b                                     # (sparse ones have their own loops)
    if a.ndim == 1 and b.ndim == 1:
        return _einsum('i,i->', a, b)
    if b.ndim == 1:
        return _einsum('...ij,j->...i', a, b)
    if a.ndim == 1:
        return _einsum('i,...ij->...j', a, b)
    return _einsum('...ij,...jk->...ik', a, b)


def dot(a, b):
    a, b = np.asarray(a), np.asarray(b)
    if not a.ndim or not b.ndim:
        return a * b
    assert b.ndim < 3, 'np.dot of stacks'
    return matmul(a, b)


def _turn(app, aqq, apq):
    """Jacobi's rotation that makes apq zero -> cosine, sine"""
    with np.errstate(all='ignore'):
        t = (aqq - app) / (2 * apq)
        t = np.where(apq == 0, 0., np.where(t < 0, -1., 1.) / (np.abs(t) + _sqrt(1 + t * t)))
    c = 1 / _sqrt(1 + t * t)
    return c, c * t


def _like(v, old):
    """the columns of v with the signs of LAPACK's: +1 or -1 each. (A column and its opposite are both right, and what comes after may have been tried with one of them)"""
    return np.where(_einsum('...ij,...ij->...j', v, old) < 0, -1., 1.)


def eigh(a):
    a = np.array(a, np.float64)
    n, v = a.shape[-1], np.zeros(a.shape) + np.eye(a.shape[-1])
    _, old = _lapack['eigh'](a)
    for _ in range(12 if n > 1 else 0):
        for p in range(n - 1):
            for q in range(p + 1, n):
                c, s = (x[..., None] for x in _turn(a[..., p, p], a[..., q, q], a[..., p, q]))
                for m in (a, v):
                    m[..., :, p], m[..., :, q] = c * m[..., :, p] - s * m[..., :, q], s * m[..., :, p] + c * m[..., :, q]
                a[..., p, :], a[..., q, :] = c * a[..., p, :] - s * a[..., q, :], s * a[..., p, :] + c * a[..., q, :]
    w = np.diagonal(a, axis1=-2, axis2=-1)
    at = np.argsort(w, -1, kind='stable')
    v = np.take_along_axis(v, at[..., None, :], -1)
    return np.take_along_axis(w, at, -1), v * _like(v, old)[..., None, :]


def svd(a, full_matrices=True, compute_uv=True):
    a = np.array(a, np.float64)
    m, n = a.shape[-2:]
    if m < n:
        u, s, v = svd(np.swapaxes(a, -1, -2), full_matrices)
        return np.swapaxes(v, -1, -2), s, np.swapaxes(u, -1, -2)
    _, _, old = _lapack['svd'](a, full_matrices=False)
    u, v = a, np.zeros(a.shape[:-2] + (n, n)) + np.eye(n)
    for _ in range(14 if n > 1 else 0):
        for p in range(n - 1):
            for q in range(p + 1, n):
                P, Q = u[..., p], u[..., q]
                c, s = (x[..., None] for x in _turn(_einsum('...i,...i->...', P, P), _einsum('...i,...i->...', Q, Q), _einsum('...i,...i->...', P, Q)))
                for x in (u, v):
                    x[..., p], x[..., q] = c * x[..., p] - s * x[..., q], s * x[..., p] + c * x[..., q]
    s = _sqrt(_einsum('...ij,...ij->...j', u, u))
    at = np.argsort(-s, -1, kind='stable')
    s, u, v = np.take_along_axis(s, at, -1), np.take_along_axis(u, at[..., None, :], -1), np.take_along_axis(v, at[..., None, :], -1)
    sign = _like(v, np.swapaxes(old, -1, -2))[..., None, :]
    return _filled(u * sign, s, m if full_matrices else n), s, np.swapaxes(v * sign, -1, -2)


def _filled(u, s, k):
    """the columns u / s; where s is nothing, and up to k columns, unit vectors across the others"""
    m, n = u.shape[-2:]
    out = np.zeros(u.shape[:-1] + (k,))
    small = s <= 1e-14 * np.maximum(s[..., :1], 1e-300)
    out[..., :n] = np.where(small[..., None, :], 0, u / np.where(small, 1, s)[..., None, :])
    empty = np.concatenate([small, np.ones(s.shape[:-1] + (k - n,), bool)], -1)
    for i in range(k):
        if empty[..., i].any():
            rest = np.eye(m) - _einsum('...ij,...kj->...ik', out, out)           # the unit axes without what is there already: the longest
            j = np.argmax(np.round(_einsum('...ii->...i', rest), 9), -1)
            new = np.take_along_axis(rest, j[..., None, None] + np.zeros(rest.shape[:-1] + (1,), int), -1)[..., 0]
            out[..., i] = np.where(empty[..., i, None], new / np.maximum(_sqrt(_einsum('...i,...i->...', new, new)), 1e-300)[..., None], out[..., i])
    return out


def pinv(a, rcond=1e-15):
    u, s, v = svd(a, False)
    keep = s > rcond * s[..., :1]
    return _einsum('...ji,...j,...kj->...ik', v, np.where(keep, 1 / np.where(keep, s, 1), 0), u)


def lstsq(a, b, rcond=None):
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    u, s, v = svd(a, False)
    keep = s > (np.finfo(float).eps * max(a.shape) if rcond is None else rcond) * s[:1]
    w = matmul(u.T, b)
    x = matmul(v.T * np.where(keep, 1 / np.where(keep, s, 1), 0), w)
    return x, ((b - matmul(a, x)) ** 2).sum(0, keepdims=b.ndim == 1), int(keep.sum()), s


def det(a):
    a = np.asarray(a, np.float64)
    n = a.shape[-1]
    if n < 3:
        return a[..., 0, 0] * a[..., 1, 1] - a[..., 0, 1] * a[..., 1, 0] if n == 2 else a[..., 0, 0]
    assert n < 5, 'det of a large matrix'
    return sum((-1) ** i * a[..., 0, i] * det(a[..., 1:, [j for j in range(n) if j != i]]) for i in range(n))


def cov(m):
    m = np.atleast_2d(np.asarray(m, np.float64))
    d = m - m.mean(1, keepdims=True)
    return np.squeeze(_einsum('ik,jk->ij', d, d) / (m.shape[1] - 1))


class Random(np.random.Generator):
    def standard_normal(self, size=None, dtype=np.float64, out=None):
        u, v = self.random(size), self.random(size)
        return _sqrt(-2 * log(1 - u)) * cos(2 * PI * v)

    def normal(self, loc=0., scale=1., size=None):
        return loc + scale * self.standard_normal(size)


def default_rng(seed=None):
    return Random(_numpy['default_rng'](seed).bit_generator)


def _rotations():
    """scipy's Rotation and Slerp, with the sines and arc tangents above"""
    from scipy.spatial import transform
    Old = transform.Rotation

    class Rotation:
        def __init__(self, old):
            self.old = old
        from_matrix = classmethod(lambda cls, m: cls(Old.from_matrix(m)))
        from_quat = classmethod(lambda cls, q: cls(Old.from_quat(q)))
        identity = classmethod(lambda cls, *n: cls(Old.identity(*n)))
        concatenate = classmethod(lambda cls, rs: cls(Old.concatenate([r.old for r in rs])))

        @classmethod
        def from_rotvec(cls, v, degrees=False):
            v = np.asarray(v, np.float64) * (PI / 180 if degrees else 1)
            a = _sqrt((v * v).sum(-1, keepdims=True))
            small = a < 1e-3
            return cls(Old.from_quat(np.concatenate([v * np.where(small, .5 - a * a / 48, sin(a / 2) / np.where(small, 1, a)), cos(a / 2)], -1)))

        @classmethod
        def from_euler(cls, seq, angles, degrees=False):
            a = np.asarray(angles, np.float64)
            a = a.reshape(a.shape + (1,)) if len(seq) == 1 and a.ndim < 2 and a.shape[-1:] != (1,) else a
            out = None
            for i, x in enumerate(seq):
                one = cls.from_rotvec(a[..., i, None] * np.eye(3)['xyz'.index(x.lower())], degrees)
                out = one if out is None else out * one if seq.isupper() else one * out
            return out

        @classmethod
        def random(cls, num=None, random_state=None):
            q = default_rng(random_state).standard_normal(4 if num is None else (num, 4))
            return cls(Old.from_quat(q / _sqrt((q * q).sum(-1, keepdims=True))))

        def as_matrix(self):
            return self.old.as_matrix()

        def as_quat(self):
            return self.old.as_quat()

        def as_rotvec(self, degrees=False):
            q = self.old.as_quat()
            q = np.where(q[..., 3:] < 0, -q, q)
            n = _sqrt((q[..., :3] * q[..., :3]).sum(-1, keepdims=True))
            a = 2 * arctan2(n, q[..., 3:])
            small = a < 1e-3
            return q[..., :3] * np.where(small, 2 + a * a / 12, a / np.where(small, 1, n)) * (180 / PI if degrees else 1)

        def magnitude(self):
            return _sqrt((self.as_rotvec() ** 2).sum(-1))

        def as_euler(self, seq, degrees=False):
            assert seq == 'XYZ', seq
            m = self.as_matrix()
            held = np.abs(m[..., 0, 2]) > 1 - 1e-12              # (the first and the last axis are one: all of the turn is the first's)
            out = np.stack([np.where(held, arctan2(m[..., 2, 1], m[..., 1, 1]), arctan2(-m[..., 1, 2], m[..., 2, 2])), arctan2(m[..., 0, 2], hypot(m[..., 0, 0], m[..., 0, 1])),
                            np.where(held, 0., arctan2(-m[..., 0, 1], m[..., 0, 0]))], -1)
            return np.degrees(out) if degrees else out

        def apply(self, v, inverse=False):
            m = self.as_matrix()
            return _einsum('...ji,...j->...i' if inverse else '...ij,...j->...i', m, np.asarray(v, np.float64))

        def inv(self):
            return Rotation(self.old.inv())

        def __mul__(self, other):
            return Rotation(self.old * other.old)

        def __pow__(self, n):
            return Rotation.from_rotvec(self.as_rotvec() * n)

        def __getitem__(self, i):
            return Rotation(self.old[i])

        def __len__(self):
            return len(self.old)

    def Slerp(times, r):
        times, r = np.asarray(times, np.float64), r if isinstance(r, Rotation) else Rotation(r)
        way = (r[:-1].inv() * r[1:]).as_rotvec()

        def at(t):
            t = np.asarray(t, np.float64)
            i = np.clip(np.searchsorted(times, t, 'left') - 1, 0, len(times) - 2)
            return r[i] * Rotation.from_rotvec(way[i] * ((t - times[i]) / (times[i + 1] - times[i]))[..., None])
        return at
    return Rotation, Slerp


def octree(px, colours):
    """Pillow's FASTOCTREE (libImaging/QuantOctree.c): the fullest cells of a fine grid get a colour each, all cells of a coarse one what is left. Equal counts go by the cell's number.
    px: (n, 4) uint8 -> palette (k, 4), index (n,)"""
    shift = lambda bits: sum((px[:, i].astype(np.int64) >> (8 - b)) << s for i, (b, s) in enumerate(zip(bits, np.cumsum((0,) + bits)[:4])))

    def cells(at, size, px=px):
        n = np.bincount(at, minlength=size)
        return n, np.stack([np.bincount(at, px[:, i], size) for i in range(4)], 1)
    fine, rough = shift((3, 4, 3, 3)), shift((2, 2, 2, 2))
    n, total = cells(fine, 1 << 13)
    order = np.argsort(-n, kind='stable')
    order = order[n[order] > 0]
    take = min(len(order), colours - min(len(np.unique(rough)), colours))
    while True:                                          # the fine cells that are taken empty rough ones, which makes room for more of them
        left = ~np.isin(fine, order[:take])
        need = len(np.unique(rough[left]))
        if take + need >= colours or take == len(order):
            break
        take = min(len(order), colours - need)
    nr, rest = cells(rough[left], 1 << 8, px[left])
    large = np.argsort(-nr, kind='stable')
    large = large[nr[large] > 0][:colours - take]
    pal = np.concatenate([total[order[:take]] / n[order[:take], None], rest[large] / nr[large, None]]).astype(np.uint8)
    of_fine, of_rough = np.full(1 << 13, -1), np.zeros(256, np.int64)
    of_fine[order[:take]], of_rough[large] = np.arange(take), take + np.arange(len(large))
    return pal, np.where(of_fine[fine] >= 0, of_fine[fine], of_rough[rough]).astype(np.uint8)


def quantize(self, colors=256, method=None, kmeans=0, palette=None, dither=1):
    from PIL import Image
    if palette is not None or method != 2 and self.mode != 'RGB':
        return _pillow['quantize'](self, colors, method, kmeans, palette, dither)
    if method == 2:
        px = np.asarray(self.convert('RGBA'))
        pal, at = octree(px.reshape(-1, 4), colors)
        at, pal = at.reshape(px.shape[:2]), pal if self.mode == 'RGBA' else pal[:, :3]
    else:                                                    # the median cut
        import charmod_gim
        at, pal = charmod_gim._quantize_np(np.asarray(self), False, colors)
    out = Image.fromarray(np.ascontiguousarray(at), 'L')
    out.putpalette(pal.tobytes(), 'RGBA' if pal.shape[1] == 4 else 'RGB')
    return out


def save(self, fp, format=None, **how):
    """a PNG is packed by run lengths alone: zlib's search for longer matches is another one on each processor (4 % larger, three times as fast)"""
    if format == 'PNG' or format is None and str(fp).lower().endswith('.png'):
        how = {'compress_type': 3, **how}
    return _pillow['save'](self, fp, format, **how)


class _Operators(ast.NodeTransformer):
    """`a ** b` and `a @ b` -> calls of the functions above"""
    def visit_BinOp(self, node):
        self.generic_visit(node)
        name = {ast.Pow: 'power', ast.MatMult: 'matmul'}.get(type(node.op))
        return ast.copy_location(ast.Call(ast.Name('__%s__' % name, ast.Load()), [node.left, node.right], []), node) if name else node

    def visit_AugAssign(self, node):
        assert not isinstance(node.op, (ast.Pow, ast.MatMult)), 'line %d: write it out' % node.lineno
        return self.generic_visit(node)


class _Loader(importlib.machinery.SourceFileLoader):
    def get_code(self, name):                            # (no .pyc: the other builds read those)
        path = self.get_filename(name)
        return compile(ast.fix_missing_locations(_Operators().visit(ast.parse(self.get_data(path), path))), path, 'exec', dont_inherit=True)

    def exec_module(self, module):
        module.__power__, module.__matmul__ = power, matmul
        super().exec_module(module)


class _Finder:
    @staticmethod
    def find_spec(name, path=None, target=None):
        spec = importlib.machinery.PathFinder.find_spec(name, path)
        if spec and type(spec.loader) is importlib.machinery.SourceFileLoader and name != __name__ and _ours(spec.origin):
            spec.loader = _Loader(spec.loader.name, spec.loader.path)
        return spec


def _ours(path, tools=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))):
    path = os.path.abspath(path)
    return not {'.venv', '.libs', 'site-packages'} & set(path.split(os.sep)) and (path.startswith(tools + os.sep) or os.path.basename(os.path.dirname(path)) == 'dfx')


_lapack, _numpy, _pillow = {}, {}, {}


def install():
    if _lapack:
        return
    import scipy.fft
    from PIL import Image, ImageFont
    from scipy.spatial import transform
    _lapack.update(eigh=np.linalg.eigh, svd=np.linalg.svd)
    _numpy['default_rng'] = np.random.default_rng
    _pillow.update(quantize=Image.Image.quantize, save=Image.Image.save)
    for name in ('sin', 'cos', 'tan', 'exp', 'log', 'log2', 'log10', 'arctan', 'arctan2', 'arcsin', 'arccos', 'hypot', 'cbrt', 'angle', 'power', 'matmul', 'dot', 'cov'):
        setattr(np, name, globals()[name])
    for name in ('eigh', 'svd', 'pinv', 'lstsq', 'det'):
        setattr(np.linalg, name, globals()[name])
    np.polyfit.__wrapped__.__globals__['lstsq'] = lstsq
    for name in ('fft2', 'ifft2', 'rfft', 'irfft'):
        setattr(np.fft, name, getattr(scipy.fft, name))
    np.random.default_rng = default_rng
    for name, f in dict(sin=sin, cos=cos, tan=tan, exp=exp, log=log, atan=arctan, atan2=arctan2, asin=arcsin, acos=arccos, hypot=hypot, pow=power).items():
        setattr(math, name, lambda *a, f=f: float(f(*a)))
    transform.Rotation, transform.Slerp = _rotations()
    Image.Image.quantize, Image.Image.save = quantize, save
    ImageFont.core.HAVE_RAQM = False                         # (Windows' Pillow has no raqm to place letters with)
    plain = builtins.open
    builtins.open = lambda file, mode='r', buffering=-1, encoding=None, errors=None, newline=None, *a, **k: \
        plain(file, mode, buffering, encoding, errors, '\n' if newline is None and 'b' not in mode and set(mode) & set('wax') else newline, *a, **k)      # (Windows ends lines with two bytes)
    sys.meta_path.insert(0, _Finder)
