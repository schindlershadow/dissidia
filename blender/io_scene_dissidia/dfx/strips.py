"""Triangle lists -> one triangle strip (GE PRIM 4) per draw.

The runtime decodes every index of a draw as its own vertex, so a triangle list costs 3 vertex decodes per triangle and a
strip 1 to 2: for a model of tens of thousands of triangles that is most of its per-frame cost on a phone. Greedy strips
along shared edges, joined into one strip with degenerate triangles. Winding is kept: strip triangle k is
(s[k], s[k+1], s[k+2]) for even k and (s[k+1], s[k], s[k+2]) for odd k, as on the GE, and a triangle only extends a strip
when that order turns the same way as the list's triangle (the game culls back faces).
"""
from collections import defaultdict
import heapq


def stripify(tris):
    """tris: [(a, b, c)] -> list of strips (each a list of vertex indices). Each strip starts at the unused triangle
    with the fewest unused neighbours (SGI-style: no stranded scraps) on its best rotation; a neighbour must keep the
    strip's winding (a double-sided copy shares the edge, turned the other way). Where the strip cannot go straight on it
    turns: a b c -> a b a c, one repeated vertex, where a new strip costs about four (24 Dec: NT bodies 2.0 -> 1.5-1.7
    vertices a triangle)."""
    tris = [tuple(t) for t in tris]
    n = len(tris)
    used = [len(set(t)) < 3 for t in tris]
    ahead = defaultdict(list)                   # an edge in a triangle's own direction -> (the triangle, its third corner)
    edge_tris = defaultdict(list)
    for t, (a, b, c) in enumerate(tris):
        if used[t]:
            continue
        for x, y, z in ((a, b, c), (b, c, a), (c, a, b)):
            ahead[x, y].append((t, z))
            edge_tris[frozenset((x, y))].append(t)
    nbrs = [() if used[t] else [u for e in ((a, b), (b, c), (c, a)) for u in edge_tris[frozenset(e)] if u != t]
            for t, (a, b, c) in enumerate(tris)]
    deg = [len(x) for x in nbrs]

    def walk(first, taken):
        """strip from rotation `first` -> (strip, its other triangles, turns); taken: set of tris claimed in this trial"""
        strip, tl, turns = list(first), [], 0

        def over(p, q, k):                      # the best triangle across the edge p q as the strip's k-th
            e = (p, q) if k % 2 == 0 else (q, p)
            return min(((deg[u], u, x) for u, x in ahead.get(e, ()) if not used[u] and u not in taken), default=None)

        while True:
            a, b, c = strip[-3:]
            nxt = over(b, c, len(strip) - 2)
            if nxt is None:
                nxt = over(a, c, len(strip) - 1)
                if nxt is None:
                    return strip, tl, turns
                strip.insert(-1, a)
                turns += 1
            strip.append(nxt[2])
            taken.add(nxt[1])
            tl.append(nxt[1])

    heap = [(deg[t], t) for t in range(n) if not used[t]]
    heapq.heapify(heap)
    strips = []

    def claim(t):
        used[t] = True
        for u in nbrs[t]:
            if not used[u]:
                deg[u] -= 1
                heapq.heappush(heap, (deg[u], u))

    while heap:
        d, start = heapq.heappop(heap)
        if used[start] or d != deg[start]:
            continue
        a, b, c = tris[start]
        s, tl, _ = max((walk(r, {start}) for r in ((a, b, c), (b, c, a), (c, a, b))), key=lambda w: 0.8 * len(w[1]) - w[2])
        claim(start)
        for t in tl:
            claim(t)
        strips.append(s)
    return strips


def join(strips):
    """one strip: the strips in a row, joined by degenerate triangles, each at a place that keeps its winding. From its
    other end a strip keeps it at places of the same parity as its number of triangles, so few need padding; one that
    starts on the vertex the last one ended with goes first (one repeat less)."""
    ends = defaultdict(list)
    for i in range(len(strips) - 1, -1, -1):
        ends[strips[i][0]].append((i, 0))
        ends[strips[i][-1]].append((i, 1))
    done, out, first = [False] * len(strips), [], 0

    def cost(i, back):                          # repeated vertices before strip i
        s = strips[i]
        c = 1 if s[-1 if back else 0] == out[-1] else 2
        return c + (len(out) + c + (len(s) if back else 0)) % 2

    while True:
        while first < len(strips) and done[first]:
            first += 1
        if first == len(strips):
            return out
        k, back = first, 0
        if out:
            near = ends[out[-1]] = [x for x in ends[out[-1]] if not done[x[0]]]
            c, k, back = min((cost(i, b), i, b) for i, b in near[-8:] + [(first, 0), (first, 1)])
            out += [out[-1]] + [strips[k][-1 if back else 0]] * (c - 1)
        done[k] = True
        out += strips[k][::-1] if back else strips[k]


def strip_triangles(s):
    """the triangles a strip draws (degenerates left out), each as the list order would give it"""
    out = []
    for k in range(len(s) - 2):
        t = (s[k], s[k + 1], s[k + 2]) if k % 2 == 0 else (s[k + 1], s[k], s[k + 2])
        if len(set(t)) == 3:
            out.append(t)
    return out


def list_to_strip(idx):
    """triangle-list indices -> strip indices, or None when the strip would not be shorter"""
    tris = [tuple(idx[i:i + 3]) for i in range(0, len(idx) - 2, 3)]
    s = join(stripify(tris))
    return s if len(s) < len(idx) else None
