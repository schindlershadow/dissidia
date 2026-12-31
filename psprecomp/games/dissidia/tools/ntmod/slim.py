"""An effect package (FEP) made smaller without a change in what it draws: the game's effect pool holds two fighters' packages, and a second one that finds no room has no effects.

- pictures and meshes that are the same are kept once, those no effect uses go
- meshes become strips (retail's own are mostly strips): a corner is stored once or twice, not for every side it belongs to
- equal lists are stored once: only blocks without pointers (the game turns the pointers of a block into addresses once for each that names it) that need not follow their header (parameters do)"""
import heapq
import struct

import numpy as np

from . import body                                                                  # noqa: F401  (puts dfx on the path)
from dfx import fep

U32 = struct.Struct('<I')
SAME = {'node.track.keys', 't1.spawn.nodes', 't1.chans', *('node.p%d' % i for i in range(40, 72, 4))}
KINDS = 'MDL', 'ANM', 'TEX'                                                         # (meshes and flipbooks first: they name pictures)


def strip(T):
    """triangles (n, 3) -> corners of one strip that draws each of them once, turned the same way"""
    T = [tuple(t) for t in np.asarray(T).tolist() if len(set(t)) == 3]
    edges = {}
    for i, t in enumerate(T):
        for k in range(3):
            edges.setdefault((t[k], t[(k + 1) % 3]), []).append(i)
    left, out = set(range(len(T))), []

    def free(a, b, used=()):
        return next((i for i in edges.get((a, b), ()) if i in left and i not in used), None)

    def run(t, first):
        s, used = list(t), {first}
        while True:
            odd = len(s) % 2
            i = free(*((s[-1], s[-2]) if odd else (s[-2], s[-1])), used)            # the edge as the next side has it
            if i is None:                                                           # over the other edge of the last side: its first corner once more
                i = free(*((s[-3], s[-1]) if odd else (s[-1], s[-3])), used)
                if i is None:
                    return s, used
                s.insert(-1, s[-3])
            used.add(i)
            s.append(next(v for v in T[i] if v not in s[-2:]))
    order = [(sum(free(b, a) is not None for a, b in zip(t, t[1:] + t[:1])), i) for i, t in enumerate(T)]
    heapq.heapify(order)
    while order:                                                                    # from the sides with the fewest neighbours left
        _, i = heapq.heappop(order)
        if i not in left:
            continue
        s, used = max((run(T[i][k:] + T[i][:k], i) for k in range(3)), key=lambda x: len(x[1]) - .3 * len(x[0]))
        left -= used
        for j in used:
            for a, b in zip(T[j], T[j][1:] + T[j][:1]):
                n = free(b, a)
                if n is not None:
                    heapq.heappush(order, (sum(free(d, c) is not None for c, d in zip(T[n], T[n][1:] + T[n][:1])), n))
        if out:
            out += [out[-1], s[0]] + ([s[0]] if len(out) % 2 else [])               # (sides without area lead on to the next; each strip starts at an even corner)
        out += s
    return out


def sides(corners, kind):
    """the triangles a list (3) or a strip (4) of corners draws, each from its smallest corner on, those without area left out"""
    c = list(corners)
    T = [c[i:i + 3] for i in range(0, len(c) - 2, 3)] if kind == 3 else [c[i:i + 3] if i % 2 == 0 else [c[i + 1], c[i], c[i + 2]] for i in range(len(c) - 2)]
    return sorted(min(t[k:] + t[:k] for k in range(3)) for t in T if len({*t}) == 3)


def stripped(raw):
    """a mesh file with its lists of triangles as strips where that is smaller"""
    m = fep.Mdl(raw)
    rows, data = [], b''
    for g in m.groups:
        for p in g['prims']:
            size, at = p['vsize'], p['vtx_off']
            v = [raw[at + size * i:at + size * (i + 1)] for i in range(p['nverts'])]
            if p['prim'] == 3 and p['z'] == 0 and size:
                number = {x: i for i, x in enumerate(dict.fromkeys(v))}
                corner, points = [number[x] for x in v], list(number)
                s = strip(np.array(corner).reshape(-1, 3)) if len(v) else []
                if 0 < len(s) < len(v):
                    v, p = [points[i] for i in s], {**p, 'prim': 4}
            rows.append((p, v))
    if all(p['prim'] == q['prim'] for (p, _), q in zip(rows, (q for g in m.groups for q in g['prims']))):
        return raw
    prim_at = struct.unpack_from('<3I', raw, struct.unpack_from('<I', raw, 0x18)[0])[1]
    start = (prim_at + 24 * len(rows) + 15) // 16 * 16
    head = bytearray(raw[:prim_at])
    for p, v in rows:
        head += struct.pack('<6I', p['prim'], p['vtype'], p['vsize'], p['z'], len(v), start + len(data))
        data += b''.join(v)
        data += b'\0' * (-len(data) % 4)
    return bytes(head).ljust(start, b'\0') + data


def _links(f):
    """every place in the effects that names a mesh, a flipbook or a picture by its number: (kind, block, offset, format)"""
    seen = set()
    for i in range(f.n_bodies):
        for n in f.body(i).nodes:
            for ps in n.param_sets() if n else ():
                for _, ch, _, _, (blk, rel, size) in ps.entries():
                    for kind, at, fmt in fep.LINKS.get(ch, ()):
                        if at + struct.calcsize(fmt) <= size and (id(blk), rel + at) not in seen and struct.unpack_from(fmt, blk.data, rel + at)[0] >= 0:
                            seen.add((id(blk), rel + at))
                            yield kind, blk, rel + at, fmt


def _names(kind, raw):
    """where a mesh or a flipbook names its pictures"""
    m = fep.Mdl(raw) if kind == 'MDL' else fep.Anm(raw)
    return [m.mat_off + 24 * i for i in range(len(m.materials))] if kind == 'MDL' else [m.offs[0] + 4 * i for i in range(len(m.tex_ids))]


def _same(f, kind):
    """{number: the number of the first one like it}, {id: id}"""
    first, to, ids = {}, {}, {}
    for r in f.refs(kind):
        key = r.index
        if not r.system:
            at = 8 if kind == 'MDL' else 4
            key = bytes(r.raw[:at] + r.raw[at + 4:])
        k = first.setdefault(key, r)
        to[r.index], ids[r.id] = k.index, k.id
    return to, ids


def _drop(f, kind, keep):
    """only the resources `keep` stay -> {old number: new}"""
    k, refs = fep.KINDS.index(kind), f.refs(kind)
    table = f.header.ptrs[0x30 + 4 * k]
    gone = {id(r.block) for r in refs if r.index not in keep}
    gone |= {id(r.data_block) for r in refs if r.index not in keep and not r.system}
    stay = [r for r in refs if r.index in keep]
    for r in stay:                                                                  # (one of the game's own library has no data here, its pointer names whatever comes next)
        if id(r.data_block) in gone:
            r.block.ptrs[12] = next((x.data_block for x in stay if not x.system), f.header)
    table.data[:] = bytes(4 * len(stay)) + table.data[4 * len(refs):]
    table.ptrs = {4 * i: r.block for i, r in enumerate(stay)}
    f.blocks[:] = [b for b in f.blocks if id(b) not in gone]
    f._set_h16(0x20 + 2 * k, len(stay))
    return {r.index: i for i, r in enumerate(stay)}


def slim(data):
    """an effect section (MPK) -> the same, smaller"""
    pack = fep.EffectPackage.from_bytes(data)
    f = pack.fep
    links = list(_links(f))
    for r in f.refs('MDL'):
        if not r.system:
            new = stripped(bytes(r.raw))
            if len(new) < len(r.raw):
                f.set_res_bytes('MDL', r.index, new)
    pictures = _same(f, 'TEX')[1]
    for kind in ('MDL', 'ANM'):
        for r in f.refs(kind):
            if not r.system:
                for at in _names(kind, r.raw):
                    old, = U32.unpack_from(r.data_block.data, at)
                    U32.pack_into(r.data_block.data, at, pictures.get(old, old))
    for kind in KINDS:
        mine, to = [x for x in links if x[0] == kind], _same(f, kind)[0]
        used = {to[struct.unpack_from(fmt, b.data, at)[0]] for _, b, at, fmt in mine}
        if kind == 'TEX':
            number = {r.id: r.index for r in f.refs('TEX')}
            used |= {number[i] for k in ('MDL', 'ANM') for r in f.refs(k) if not r.system for i in (U32.unpack_from(r.raw, at)[0] for at in _names(k, r.raw)) if i in number}
        used |= {r.index for r in f.refs(kind) if r.system} | {0}
        new = _drop(f, kind, used)
        for _, b, at, fmt in mine:
            struct.pack_into(fmt, b.data, at, new[to[struct.unpack_from(fmt, b.data, at)[0]]])
    first, to = {}, {}
    for b in f.blocks:
        if not b.ptrs and b.kinds and set(b.kinds) <= SAME:
            to[id(b)] = first.setdefault((bytes(b.data), b.align), b)
    for b in f.blocks:
        b.ptrs = {k: to.get(id(x), x) for k, x in b.ptrs.items()}
    f.blocks[:] = [b for b in f.blocks if to.get(id(b), b) is b]
    return pack.to_bytes()
