"""A mesh with fewer triangles: the edges whose loss shows least go first (quadric errors, Garland and Heckbert 1997). Points only; places in pictures are made anew after it."""
import heapq

import numpy as np


def best(ends, M):
    """edges (n, 2, 3) and the errors of their two ends together (n, 4, 4) -> [(cost, [x, y, z])], where each goes when it is taken away. Many at once: numpy's calls cost more than their work.
    The numbers are the ones each edge would give alone, to the last bit: packages are compared by their hashes"""
    A, B = ends[:, 0], ends[:, 1]
    mid, d = (A + B) / 2, A - B
    long = (d ** 2).sum(1)
    trace = M[:, 0, 0] + M[:, 1, 1] + M[:, 2, 2]
    left, right = M[:, :3, :3] + np.eye(3) * (1e-9 * trace)[:, None, None], -M[:, :3, 3, None]
    none = np.zeros(len(M), bool)
    try:
        own = np.linalg.solve(left, right)[..., 0]
    except np.linalg.LinAlgError:
        own = mid.copy()
        for i in range(len(M)):
            try:
                own[i] = np.linalg.solve(left[i], right[i, :, 0])
            except np.linalg.LinAlgError:
                none[i] = True
    none |= np.sqrt(((own - mid) ** 2).sum(1)) > 2 * np.sqrt(long)
    X = np.ones((len(M), 4, 4))
    X[:, 0, :3], X[:, 1, :3], X[:, 2, :3], X[:, 3, :3] = A, B, mid, own
    cost = np.einsum('nij,njk,nik->ni', X, M, X)
    cost[none, 3] = np.inf
    i, n = cost.argmin(1), np.arange(len(M))
    return list(zip((np.maximum(cost[n, i], 0) + 1e-9 * long).tolist(), X[n, i, :3].tolist()))


def turned(p, q):
    """whether a triangle looks the other way after its points p went to q"""
    def normal(a, b, c):
        x, y, z, u, v, w = b[0] - a[0], b[1] - a[1], b[2] - a[2], c[0] - a[0], c[1] - a[1], c[2] - a[2]
        return y * w - z * v, z * u - x * w, x * v - y * u
    (a, b, c), (d, e, f) = normal(*p), normal(*q)
    return a * d + b * e + c * f < 0


def thinned(P, T, want, worth=None):
    """points (n, 3), triangles (m, 3) -> the same with about `want` triangles. worth: a number for each point, more triangles stay where it is high"""
    P, first, k = np.unique(np.asarray(P, float).round(5), axis=0, return_index=True, return_inverse=True)
    T = k.ravel()[T]
    T = np.unique(np.sort(T, 1), axis=0, return_index=True)[1], T
    T = T[1][np.sort(T[0])]
    T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
    N = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    area = np.linalg.norm(N, axis=1)
    N = N / np.maximum(area, 1e-12)[:, None]
    plane = np.c_[N, -(N * P[T[:, 0]]).sum(1)]
    Q = np.zeros((len(P), 4, 4))
    K = plane[:, :, None] * plane[:, None] * (area if worth is None else area * np.asarray(worth, float)[first][T].mean(1))[:, None, None]
    E = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1)
    for j in range(3):
        np.add.at(Q, T[:, j], K)
    edge, first, count = np.unique(E, axis=0, return_index=True, return_counts=True)
    for (a, b), f in zip(edge[count == 1], first[count == 1]):                      # an open edge holds its line
        n = np.cross(P[b] - P[a], N[f % len(T)])
        n = n / max(np.linalg.norm(n), 1e-12)
        q = np.append(n, -n @ P[a])
        Q[[a, b]] += np.outer(q, q) * 4 * ((P[b] - P[a]) ** 2).sum()
    faces, at = {i: t.tolist() for i, t in enumerate(T)}, [set() for _ in P]
    for i, t in faces.items():
        for v in t:
            at[v].add(i)
    stamp, heap, at_ = [0] * len(P), [], P.tolist()                                # at_: the points as Python's numbers, far faster one at a time
    for some in np.array_split(edge, len(edge) // 8192 + 1):
        heap += [(c, a, b, 0, 0, x) for (a, b), (c, x) in zip(some.tolist(), best(P[some], Q[some[:, 0]] + Q[some[:, 1]]))]
    heapq.heapify(heap)
    while len(faces) > want and heap:
        _, a, b, sa, sb, x = heapq.heappop(heap)
        if sa != stamp[a] or sb != stamp[b]:
            continue
        both = at[a] & at[b]
        if any(turned([at_[v] for v in faces[i]], [x if v == a or v == b else at_[v] for v in faces[i]]) for i in (at[a] | at[b]) - both):
            continue
        P[a], at_[a] = x, x
        Q[a] += Q[b]
        for i in both:
            for v in faces.pop(i):
                at[v].discard(i)
        for i in at[b]:
            faces[i] = [a if v == b else v for v in faces[i]]
            at[a].add(i)
        at[b] = set()
        stamp[a] += 1
        stamp[b] = -1
        ends = [(a, v) if a < v else (v, a) for v in {v for i in at[a] for v in faces[i]} - {a}]
        if ends:
            i = np.array(ends)
            for (v, w), (c, x) in zip(ends, best(P[i], Q[i[:, 0]] + Q[i[:, 1]])):
                heapq.heappush(heap, (c, v, w, stamp[v], stamp[w], x))
    F = np.array(list(faces.values()))
    u, t = np.unique(F, return_inverse=True)
    return P[u], t.reshape(-1, 3)
