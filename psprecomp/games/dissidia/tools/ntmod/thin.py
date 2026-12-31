"""A mesh with fewer triangles: the edges whose loss shows least go first (quadric errors, Garland and Heckbert 1997). Points only; places in pictures are made anew after it."""
import heapq

import numpy as np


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
    stamp, heap = np.zeros(len(P), int), []

    def push(a, b):
        M = Q[a] + Q[b]
        ways = [P[a], P[b], (P[a] + P[b]) / 2]
        try:
            ways.append(np.linalg.solve(M[:3, :3] + np.eye(3) * 1e-9 * np.trace(M[:3, :3]), -M[:3, 3]))
            if np.linalg.norm(ways[3] - ways[2]) > 2 * np.linalg.norm(P[a] - P[b]):
                ways.pop()
        except np.linalg.LinAlgError:
            pass
        X = np.c_[np.array(ways), np.ones(len(ways))]
        cost = np.einsum('ij,jk,ik->i', X, M, X)
        i = int(cost.argmin())
        heapq.heappush(heap, (max(cost[i], 0) + 1e-9 * ((P[a] - P[b]) ** 2).sum(), a, b, stamp[a], stamp[b], tuple(ways[i])))
    for a, b in edge.tolist():
        push(a, b)
    while len(faces) > want and heap:
        _, a, b, sa, sb, x = heapq.heappop(heap)
        if sa != stamp[a] or sb != stamp[b]:
            continue
        x, both = np.array(x), at[a] & at[b]
        turned = False
        for i in (at[a] | at[b]) - both:
            p = np.array([P[v] for v in faces[i]])
            q = np.array([x if v in (a, b) else P[v] for v in faces[i]])
            if np.cross(p[1] - p[0], p[2] - p[0]) @ np.cross(q[1] - q[0], q[2] - q[0]) < 0:
                turned = True
                break
        if turned:
            continue
        P[a], Q[a] = x, Q[a] + Q[b]
        for i in both:
            for v in faces.pop(i):
                at[v].discard(i)
        for i in at[b]:
            faces[i] = [a if v == b else v for v in faces[i]]
            at[a].add(i)
        at[b] = set()
        stamp[a] += 1
        stamp[b] = -1
        for v in {v for i in at[a] for v in faces[i]} - {a}:
            push(min(a, v), max(a, v))
    F = np.array(list(faces.values()))
    u, t = np.unique(F, return_inverse=True)
    return P[u], t.reshape(-1, 3)
