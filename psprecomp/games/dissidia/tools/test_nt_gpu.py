"""ntmod/gpu.py against the same sums in numpy, on random data. Without a card (or wgpu) it only checks that the caller is told so."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import gpu, layers  # noqa: E402


def main():
    r = np.random.default_rng(1)
    if gpu.device() is None:
        assert gpu.hits(np.zeros((1, 3)), np.ones((1, 3)), 1, np.zeros((1, 1), int), np.zeros((1, 3, 3)), 1) is None
        assert gpu.gain() == 0
        print('ok (no card: the processor way only)')
        return
    n, bones, poses = 2000, 60, 150
    D = np.zeros((n, bones), np.float32)
    for _ in range(4):
        D[np.arange(n), r.integers(0, bones, n)] += r.random(n)
    D /= D.sum(1, keepdims=True); pos = np.c_[r.random((n, 3)) * 1.7, np.ones(n)].astype(np.float32)
    M = np.concatenate([np.linalg.qr(r.normal(size=(poses, bones, 3, 3)))[0], r.random((poses, bones, 3, 1)) * .2], -1).astype(np.float32)
    e = r.integers(0, n, (6000, 2)); e = e[e[:, 0] != e[:, 1]]; rest2 = ((pos[e[:, 0], :3] - pos[e[:, 1], :3]) ** 2).sum(1); rest = np.sqrt(rest2)
    t = np.array([r.choice(n, 3, replace=False) for _ in range(1500)]); v = r.integers(0, n, len(t)); sh = r.dirichlet([1, 1, 1], len(t)); side = r.choice([-1., 1.], len(t))
    grow, at, deep = np.zeros(len(e)), np.full(len(e), -1), np.full(len(t), -1.)
    for i, X in enumerate(M):
        p = np.einsum('nij,nj->ni', (D @ X.reshape(bones, 12)).reshape(-1, 3, 4), pos)
        l2 = ((p[e[:, 0]] - p[e[:, 1]]) ** 2).sum(1); g = np.where(l2 > 3.24 * rest2, np.sqrt(l2) - rest, 0)
        at[g > grow] = i; grow = np.maximum(grow, g)
        f = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]); f /= np.linalg.norm(f, axis=1, keepdims=True)
        deep = np.maximum(deep, -side * (((p[t] * sh[..., None]).sum(1) - p[v]) * f).sum(1))
    a, b = gpu.stretch(D, pos, M, e, rest2, rest)
    assert (at >= 0).sum() > 1000 and np.abs(a - grow).max() < 1e-4 and (b != at).mean() < .001
    assert np.abs(gpu.depth(D, pos, M, v, t, sh, side) - deep).max() < 1e-4
    assert np.abs(gpu._depth_numpy(D, pos, M, v, t, sh, side) - deep).max() < 1e-4 and gpu.gain() > 0
    co = r.random((n, 3)); f = np.cross(co[t[:, 1]] - co[t[:, 0]], co[t[:, 2]] - co[t[:, 0]]); m = 1000
    p = r.random((m, 3)); w = r.normal(size=(m, 3)); w /= np.linalg.norm(w, axis=1, keepdims=True); c = r.integers(0, len(t), (m, 24)); has = r.random(c.shape) > .1
    for sg in (1., -1.):
        g, tt, s = layers._nearest(co, t, f, w, p, sg, c, has, .7)
        d, x, uu, vv = gpu.hits(p, sg * w, sg, np.where(has, c, -1), co[t], .7); ok = np.isfinite(g)
        assert ok.sum() > 100 and (np.isfinite(d) == ok).all() and (c[np.arange(m), x][ok] == tt[ok]).all()
        assert np.abs(d[ok] - g[ok]).max() < 1e-4 and np.abs(np.stack([1 - uu - vv, uu, vv], -1)[ok] - s[ok]).max() < 1e-3
    print('ok (%s)' % gpu.adapter().info['device'])


if __name__ == '__main__':
    main()
