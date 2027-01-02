"""ntmod/simple.py: the skin round loose points, its thinning and its place on a picture (no NT data)"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
from ntmod import side, simple  # noqa: E402
from ntmod.thin import best, thinned  # noqa: E402

rng = np.random.default_rng(1)
ball = rng.normal(size=(60000, 3))
ball *= .2 / np.linalg.norm(ball, axis=1)[:, None]
P, T = simple.skin(np.concatenate([ball, ball * .5]), .01, soft=0)          # (a ball in a ball: the inner one is not seen)
edges = np.sort(simple.across(T), 1)
assert (np.unique(edges, axis=0, return_counts=True)[1] == 2).all(), 'the skin has holes'
r = np.linalg.norm(P, axis=1)
assert .19 < r.min() and r.max() < .21, 'not on the outer points: %.3f .. %.3f' % (r.min(), r.max())
assert (simple.normals(P, T) * P[T].mean(1)).sum(1).min() > 0, 'a side looks inwards'

few = thinned(P, T, 200)
assert len(few[1]) <= 210
top = thinned(P, T, 200, np.where(P[:, 1] > 0, 20, 1))                       # more triangles where they are worth more
high = lambda p, t: (p[t].mean(1)[:, 1] > 0).mean()
assert high(*top) > high(*few) + .1, (high(*top), high(*few))

spots, = simple.spread([few], 128, 128)
taken = np.zeros((128, 128), int)
for tri in spots:                                                            # no two triangles on one place
    a, b, c = tri
    y, x = np.mgrid[:128, :128] + .5
    d = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    u, v = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / d, ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / d
    taken += (u > .001) & (v > .001) & (u + v < .999)
assert taken.max() == 1 and taken.sum() > .3 * 128 * 128, (taken.max(), taken.mean())

x, y = np.meshgrid(np.arange(-.1, .1, .004), np.arange(-1, 1, .004))         # a sword: a blade and a guard, .05 deep
on = (abs(x) < .03 * np.minimum(1, (1 - abs(y)) * 4)) | ((abs(y - .5) < .02))
flat = np.concatenate([np.c_[x[on], y[on], np.full(on.sum(), z)] for z in (.3, .35)])
Q, U = simple.blade(flat, thinned, 70)
assert len(U) <= 72 and np.allclose(np.ptp(Q, 0), np.ptp(flat, 0), atol=.03), (len(U), np.ptp(Q, 0))
assert (np.sign(simple.normals(Q, U)[:, 2]) == np.sign(Q[U].mean(1)[:, 2] - .325)).all(), 'a side of the blade looks inwards'

lines = np.array([[(0, np.cos(a) * r, np.sin(a) * r) for r in np.linspace(.15, .3, 9)] for a in (0, .05, 1.5, 3)])
Q, U = simple.locks(lines, *few, 9, .05)                                      # (the second one is too near the first)
assert len(U) == 30 and max(np.linalg.norm(Q, axis=1)) > .3
for k in range(3):
    lock = U[10 * k:10 * k + 10]
    assert (np.unique(np.sort(simple.across(lock), 1), axis=0, return_counts=True)[1] == 2).all(), 'a lock has a hole'
    assert ((simple.normals(Q, lock) * (Q[lock].mean(1) - Q[lock].mean((0, 1)))).sum(1) > -1e-3).all(), 'a lock is inside out'
ends, M = rng.normal(size=(50, 2, 3)), rng.normal(size=(50, 4, 4))           # many edges at once: to the last bit what each gives alone, also beside one without an answer
M = M @ M.transpose(0, 2, 1)
M[7] = 0
assert best(ends, M) == [x for i in range(50) for x in best(ends[i:i + 1], M[i:i + 1])]
if __name__ == '__main__':                                                   # (each process of the pool reads this file again)
    one, two = side.each(thinned, [(P, T, 200), (P, T, 300)], 2)
    assert all((a == b).all() for a, b in zip(one, few)) and len(two[1]) > len(one[1]), 'another result in a process of its own'
    print('ok')

lines = np.array([np.linspace((0, 1.45, .05), (0, 1.56, .04), 9), np.linspace((0, 1.6, 0), (0, 1.4, .05), 9), np.linspace((0, 1.5, -.1), (0, 1.7, -.1), 9)])
got = simple.hanging(lines, lambda p: p[:, 2] > 0)                            # a fringe lock found from its tip up lay over her eye with its wide root
assert got[0][0, 1] == 1.56 and np.array_equal(got[1:], lines[1:]), 'a lock in front of the face hangs, the others stay (spikes point up)'

# long hair: a card of NT's becomes a strip from its root to its tip, and a picture's locks are solid but for their ends
u, v = np.meshgrid(np.linspace(.4, .5, 9), np.linspace(.7, .9, 30))
card = np.stack([u.ravel(), 1.6 - 2 * v.ravel(), 0 * u.ravel()], 1)
q, at = simple.strip(card, np.stack([u.ravel(), v.ravel()], 1))
assert q.shape == (4, 2, 3) and abs(q[0, 0] - (.4, .2, 0)).max() < .01 and abs(q[3, 1] - (.5, -.2, 0)).max() < .01, 'the corners of the card'
assert np.allclose(at[3, 1], (.5, .9)) and (np.diff(q[:, 0, 1]) < 0).all(), 'and their places in the picture, from the root down'
print('ok: long hair')

g = np.stack([x.ravel() for x in np.meshgrid(np.arange(0, .1, .0025), np.arange(0, .1, .0025), [0., .004])], 1)      # a top 4 mm under a vest
class Two: P, N = g, np.tile([0., 0, 1], (len(g), 1))
assert (simple.covered(Two) == (g[:, 2] == 0)).all(), 'what lies under another cloth is not painted'
