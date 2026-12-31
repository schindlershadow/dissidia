"""Koei Tecmo G1M models (Dissidia NT PC) -> skeleton + meshes as numpy arrays, for building 012 bodies.

    sk = Skeleton.from_g1m(base_g1m)                 # a character's <name>_MODEL.g1m (the full skeleton)
    m = Model(body_g1m, sk)                          # a part (body, extra parts, a weapon) on that skeleton
    for s in m.submeshes: s.positions, s.normals, s.uvs, s.joints, s.weights, s.triangles, s.material ...

A G1M is a list of chunks (magic, version, size):
  G1MS  skeleton: bones (scale, parent, rotation xyzw, position) and the bone id table. A part whose first bone's
        parent is a large negative number has a "layer" skeleton: its own bones (cloth bones) sit on the character's
        full skeleton (the base), appended after the base's bones.
  G1MG  geometry: sections 0x10002 materials (textures), 0x10004 vertex buffers, 0x10005 vertex layouts, 0x10006
        joint palettes, 0x10007 index buffers, 0x10008 submeshes, 0x10009 mesh groups (names, LODs, cloth kind).
  NUNO / NUNV  cloth: control points on a parent bone. A cloth submesh (mesh group cloth kind 1) stores each vertex
        as weights over four sets of four control points; its rest position is rebuilt from them (see _cloth).
Blend indices are stored as 3 x the palette slot; a layout with fewer weight components than index components
leaves the last weight implied (1 - the others).

Written for this project from the format as documented by the modding community (Cethleann's G1M structures, MIT;
and the published layouts of the G1M tools): no code from those tools.
"""
import struct

import numpy as np

# ---------------------------------------------------------------- quaternions (x, y, z, w)


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return np.array([aw * bx + ax * bw + ay * bz - az * by,
                     aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw,
                     aw * bw - ax * bx - ay * by - az * bz])


def qmat(q):
    x, y, z, w = np.asarray(q, float) / (np.linalg.norm(q) or 1.0)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def chunks(data):
    """-> {magic: [(version, bytes of the whole chunk)]}"""
    magic, ver, size, first, _, count = struct.unpack_from('<4s4sIIII', data)
    if magic != b'_M1G':
        raise ValueError('not a G1M model')
    out, p = {}, first
    for _ in range(count):
        m, v, n = struct.unpack_from('<4sII', data, p)    # version: 4 ASCII digits, compared as a LE uint
        name = m[::-1].decode('ascii', 'replace')           # stored reversed on little-endian (SM1G = G1MS)
        out.setdefault(name, []).append((v, data[p:p + n]))
        p += n
    return out


# ---------------------------------------------------------------- skeleton

class Bone:
    __slots__ = ('name', 'parent', 'scale', 'rot', 'pos', 'abs_rot', 'abs_pos')

    def __init__(self, name, parent, scale, rot, pos):
        self.name, self.parent, self.scale, self.rot, self.pos = name, parent, scale, rot, pos
        self.abs_rot = self.abs_pos = None

    def matrix(self):
        """4x4 rest (bind) matrix in model space"""
        M = np.eye(4)
        M[:3, :3] = qmat(self.abs_rot)
        M[:3, 3] = self.abs_pos
        return M


def _g1ms(chunk):
    data_off, _ = struct.unpack_from('<II', chunk, 12)
    n, nids = struct.unpack_from('<HH', chunk, 20)
    ids = struct.unpack_from('<%dH' % nids, chunk, 28)
    id_of = {}
    for i, v in enumerate(ids):
        if v != 0xFFFF:
            id_of[v] = i
    bones = []
    for i in range(n):
        sx, sy, sz, parent, qx, qy, qz, qw, px, py, pz, _ = struct.unpack_from('<3fi4f4f', chunk, data_off + i * 48)
        bones.append((i, id_of.get(i, i), parent, (sx, sy, sz), np.array([qx, qy, qz, qw]), np.array([px, py, pz])))
    return bones, list(ids)


class Skeleton:
    """bones in order (index = the bone's G1M index); names 'bone_<id>' (id = its slot in the id table), the names the
    recipes use"""

    def __init__(self):
        self.bones, self.ids = [], []

    @classmethod
    def from_g1m(cls, data):
        sk = cls()
        bones, ids = _g1ms(chunks(data)['G1MS'][0][1])
        for i, bid, parent, scale, rot, pos in bones:
            sk.bones.append(Bone('bone_%d' % bid, parent, scale, rot, pos))
        sk.ids = ids
        sk._absolute(0)
        return sk

    def _absolute(self, start):
        for b in self.bones[start:]:
            if b.parent < 0:
                b.abs_rot, b.abs_pos = b.rot, b.pos.astype(float)
            else:
                p = self.bones[b.parent]
                b.abs_rot = qmul(p.abs_rot, b.rot)
                b.abs_pos = qmat(p.abs_rot) @ b.pos + p.abs_pos

    def layered(self, data):
        """a copy of this (base) skeleton with a part's own layer bones appended (cloth bones), or this skeleton when
        the part's G1MS is the whole skeleton. -> (skeleton, index of the part's first own bone or None)"""
        c = chunks(data).get('G1MS')
        if not c:
            return self, None
        bones, ids = _g1ms(c[0][1])
        if len(bones) <= 1 or bones[0][2] >= -200000000:
            return self, None                       # the part's own full skeleton (not a layer)
        if len(ids) == len(self.ids):
            return self, None
        sk = Skeleton()
        sk.bones = [Bone(b.name, b.parent, b.scale, b.rot, b.pos) for b in self.bones]
        for nb, ob in zip(sk.bones, self.bones):
            nb.abs_rot, nb.abs_pos = ob.abs_rot, ob.abs_pos
        sk.ids = list(self.ids)
        off = len(sk.bones)
        for i, bid, parent, scale, rot, pos in bones:
            par = (parent & 0xFFFF) if parent < 0 else parent + off
            sk.bones.append(Bone('clothbone_%d' % i, par, scale, rot, pos))
        sk._absolute(off)
        return sk, off

    def index(self, name):
        return next(i for i, b in enumerate(self.bones) if b.name == name)


# ---------------------------------------------------------------- geometry

SEM = {0: 'position', 1: 'weight', 2: 'joint', 3: 'normal', 4: 'psize', 5: 'uv', 6: 'tangent', 7: 'binormal',
       8: 'tessfactor', 9: 'positiont', 10: 'color', 11: 'fog', 12: 'depth', 13: 'sample'}
DTYPE = {0x00: ('<f4', 1), 0x01: ('<f4', 2), 0x02: ('<f4', 3), 0x03: ('<f4', 4), 0x05: ('u1', 4), 0x07: ('<u2', 4),
         0x09: ('<u4', 4), 0x0A: ('<f2', 2), 0x0B: ('<f2', 4), 0x0D: ('u1n', 4)}


class Submesh:
    """one submesh, its vertices culled to those its triangles use (in buffer order)"""
    __slots__ = ('index', 'name', 'cloth', 'lod', 'material', 'textures', 'positions', 'normals', 'uvs', 'joints',
                 'weights', 'triangles', 'attrs')


def _attr(buf, stride, count, off, dt):
    fmt, n = DTYPE[dt]
    raw = np.frombuffer(buf, np.uint8)[:stride * count].reshape(count, stride)
    if fmt == 'u1n':
        return raw[:, off:off + 4].astype(np.float32) / 255.0
    w = np.dtype(fmt).itemsize
    a = raw[:, off:off + n * w].copy().view(fmt).reshape(count, n)
    return a.astype(np.float32) if a.dtype.kind == 'f' else a.astype(np.int64)


def _strip(ix):
    tris = []
    for k in range(len(ix) - 2):
        a, b, c = ix[k], ix[k + 1], ix[k + 2]
        if a == b or b == c or a == c:
            continue
        tris.append((a, b, c) if k % 2 == 0 else (b, a, c))
    return tris


class Model:
    """a G1M part on a skeleton (Skeleton.from_g1m of the character's _MODEL.g1m; None for a model that carries its
    whole skeleton, such as a weapon)"""

    def __init__(self, data, base=None):
        ch = chunks(data)
        if base is None:
            base = Skeleton.from_g1m(data)
        self.skeleton, self.layer_start = base.layered(data)
        g = ch['G1MG'][0]
        self.version = g[0]
        self._parse_g1mg(g[1])
        self.cloth = _parse_cloth(ch) if ('NUNO' in ch or 'NUNV' in ch) else []
        self.submeshes = [self._submesh(i) for i in range(len(self.subs))]

    # -- sections
    def _parse_g1mg(self, c):
        newer = self.version > 0x30303430
        nsec = struct.unpack_from('<I', c, 44)[0]
        p = 48
        self.materials, self.params, self.vbufs, self.layouts, self.palettes, self.ibufs, self.subs, self.groups = \
            [], [], [], [], [], [], [], []
        for _ in range(nsec):
            typ, size, count = struct.unpack_from('<III', c, p)
            q = p + 12
            if typ == 0x10002:
                for _ in range(count):
                    _, ntex, _, _ = struct.unpack_from('<4I', c, q); q += 16
                    texs = []
                    for _ in range(ntex):
                        tid, layer, kind, sub, tx, ty = struct.unpack_from('<6H', c, q); q += 12
                        texs.append({'id': tid, 'layer': layer, 'kind': kind, 'subkind': sub})
                    self.materials.append(texs)
            elif typ == 0x10003:                             # the shader's numbers, by name, per material
                for _ in range(count):
                    n, = struct.unpack_from('<I', c, q); q += 4
                    own = {}
                    for _ in range(n):
                        size_, ln, _, kind, many = struct.unpack_from('<IIIHH', c, q)
                        if 1 <= kind <= 4:                       # 1-4 floats
                            own[c[q + 16:q + 16 + ln].split(b'\0')[0].decode('ascii', 'replace')] = struct.unpack_from('<%df' % (kind * many), c, q + 16 + ln)
                        q += size_
                    self.params.append(own)
            elif typ == 0x10004:
                pending = 0
                k = 0
                while k < count:
                    _, stride, n = struct.unpack_from('<3I', c, q); q += 12
                    if newer:
                        q += 4
                    self.vbufs.append((stride, n, c[q:q + stride * n]))
                    q += stride * n
                    k += 1
            elif typ == 0x10005:
                for _ in range(count):
                    nl = struct.unpack_from('<I', c, q)[0]; q += 4
                    bl = struct.unpack_from('<%dI' % nl, c, q); q += 4 * nl
                    na = struct.unpack_from('<I', c, q)[0]; q += 4
                    at = []
                    for _ in range(na):
                        bi, off, dt, _, sem, layer = struct.unpack_from('<HH4B', c, q); q += 8
                        at.append((bl[bi], off, dt, SEM.get(sem, 'sem%d' % sem), layer))
                    self.layouts.append(at)
            elif typ == 0x10006:
                for _ in range(count):
                    nj = struct.unpack_from('<I', c, q)[0]; q += 4
                    js = []
                    for _ in range(nj):
                        mm, phys, ji = struct.unpack_from('<3I', c, q); q += 12
                        js.append((ji & 0x7FFFFFFF, phys & 0x7FFFFFFF, bool(ji & 0x80000000)))
                    self.palettes.append(js)
            elif typ == 0x10007:
                for _ in range(count):
                    n, bits = struct.unpack_from('<II', c, q); q += 8
                    if newer:
                        q += 4
                    dt = {8: 'u1', 16: '<u2', 32: '<u4'}[bits]
                    self.ibufs.append(np.frombuffer(c, dt, n, q).astype(np.int64))
                    q += n * bits // 8
                    q += (-q) % 4
            elif typ == 0x10008:
                for _ in range(count):
                    v = struct.unpack_from('<9I', c, q); q += 36
                    prims = [struct.unpack_from('<5I', c, q + 20 * k) for k in range(v[8])]
                    q += 20 * v[8]
                    self.subs.append({'vb': v[1], 'palette': v[2], 'material': v[6], 'ib': v[7],
                                      'prim': prims[0][0], 'ioff': prims[0][3], 'icount': prims[0][4]})
            elif typ == 0x10009:
                for _ in range(count):
                    lod, = struct.unpack_from('<I', c, q); q += 4
                    q += 8
                    n1, n2 = struct.unpack_from('<II', c, q); q += 8
                    if self.version >= 0x30303432:
                        q += 16
                    for _ in range(n1 + n2):
                        name = c[q:q + 16].split(b'\0')[0].decode('ascii', 'replace'); q += 16
                        cloth, _, nunid, ni = struct.unpack_from('<HHII', c, q); q += 12
                        idx = struct.unpack_from('<%dI' % ni, c, q); q += 4 * ni
                        self.groups.append({'lod': lod, 'name': name, 'cloth': cloth, 'nunid': nunid, 'subs': idx})
            p += size

    # -- one submesh
    def _submesh(self, i):
        s = self.subs[i]
        stride_n = {k: (st, n, b) for k, (st, n, b) in enumerate(self.vbufs)}
        lay = self.layouts[s['vb']]
        A = {}
        nverts = None
        for bi, off, dt, sem, layer in lay:
            if dt not in DTYPE:
                continue
            st, n, b = stride_n[bi]
            A[(sem, layer)] = _attr(b, st, n, off, dt)
            nverts = n if nverts is None else nverts
        ix = self.ibufs[s['ib']][s['ioff']:s['ioff'] + s['icount']]
        tris = np.array(_strip(list(ix)) if s['prim'] == 4 else ix.reshape(-1, 3), np.int64).reshape(-1, 3)
        used = np.unique(tris)
        remap = np.full(nverts, -1, np.int64); remap[used] = np.arange(len(used))
        grp = next((g for g in self.groups if i in g['subs']), {'name': '', 'cloth': 0, 'lod': 0, 'nunid': 0})
        m = Submesh()
        m.index, m.name, m.cloth, m.lod = i, grp['name'], grp['cloth'], grp['lod']
        m.material = s['material']
        m.textures = self.materials[s['material']] if s['material'] < len(self.materials) else []
        m.triangles = remap[tris]
        m.attrs = {k: v[used] for k, v in A.items()}
        pos = A[('position', 0)][used]
        m.uvs = A[('uv', 0)][used, :2] if ('uv', 0) in A else np.zeros((len(used), 2), np.float32)
        nrm = A.get(('normal', 0))
        m.normals = nrm[used, :3] if nrm is not None else np.zeros((len(used), 3), np.float32)
        pal = self.palettes[s['palette']] if s['palette'] < len(self.palettes) else []
        # a palette joint without the high bit is one of the part's own layer bones (cloth / physics bones: Yuna's
        # sleeve cords), appended after the base skeleton; with it, a base skeleton bone
        ls = self.layer_start
        bone = lambda e: ls + e[0] if (ls is not None and not e[2] and ls + e[0] < len(self.skeleton.bones)) else e[0]
        # weights: the joint indices are 3 x the palette slot; a missing last weight is 1 - the others
        if ('joint', 0) in A:
            # up to two layers of four influences; the weights may be one short per vertex (implied: 1 - the others)
            ji = np.concatenate([A[(sem, l)][used] for sem, l in sorted(A) if sem == 'joint'], 1)
            wl = [A[(sem, l)][used].astype(np.float64) for sem, l in sorted(A) if sem == 'weight']
            w = np.concatenate(wl, 1) if wl else np.zeros((len(used), 0))
            if w.shape[1] < ji.shape[1]:
                w = np.c_[w, np.clip(1.0 - w.sum(1), 0.0, 1.0), np.zeros((len(used), ji.shape[1] - w.shape[1] - 1))]
            w[w < 1e-5] = 0.0
            slot = ji // 3
            m.joints = np.array([[bone(pal[k]) if k < len(pal) else 0 for k in row] for row in slot], np.int64)
            m.weights = w
        else:
            m.joints = np.zeros((len(used), 1), np.int64)
            m.weights = np.ones((len(used), 1))
        if grp['cloth'] == 1 and self.cloth:
            pos, m.normals = self._cloth(grp['nunid'], m, pal, pos)
            # a cloth vertex's joint data weighs control points, not bones. As the community converters do (and the
            # first NT builds did): a vertex whose first weight is not its largest goes wholly on the palette's
            # first bone; the others keep their data read as bones (a stiff piece near its hanging point)
            w = m.weights
            moved = w[:, 0] < w.max(1)
            w[moved] = 0.0
            w[moved, 0] = 1.0
            m.joints[moved] = bone(pal[0]) if pal else 0
        elif grp['cloth'] == 2:
            pos, m.normals = self._physics_bones(m, pal, pos)
        m.positions = pos[:, :3].astype(np.float64)
        return m

    # -- cloth (NUNO / NUNV): rest positions from the control points
    def _cloth_set(self, nunid):
        k = nunid % 10000
        if 10000 <= nunid < 20000:                         # NUNV entries follow the NUNO ones
            k += sum(1 for c in self.cloth if c['kind'] == 'nuno')
        return self.cloth[k]

    def _cloth_parent(self, nunid):
        return self.skeleton.ids[self._cloth_set(nunid)['parent']] if self.skeleton.ids else 0

    def _cloth(self, nunid, m, pal, pos):
        cs = self._cloth_set(nunid)
        par = self.skeleton.bones[self._cloth_parent(nunid)]
        R, T = qmat(par.abs_rot), par.abs_pos
        cp = cs['points'] @ R.T + T                          # control points: on the cloth's parent bone
        A = m.attrs
        n = len(pos)
        get = lambda k: A[k] if k in A else np.zeros((n, 4))
        sets = [get(('joint', 0)), get(('psize', 0)), get(('fog', 0)),
                next((A[k] for k in sorted(A) if k[0] == 'uv' and k[1] > 2), np.zeros((n, 4)))]
        sets = [np.clip(np.asarray(s_, np.int64), 0, len(cp) - 1) for s_ in sets]
        sw = get(('weight', 0)).astype(np.float64)
        if sw.shape[1] < 4:
            sw = np.c_[sw, np.zeros((n, 4 - sw.shape[1]))]
        c1 = next((A[k] for k in sorted(A) if k[0] == 'color' and k[1] != 0), np.zeros((n, 4))).astype(np.float64)
        bn = get(('binormal', 0)).astype(np.float64)
        nrm = get(('normal', 0)).astype(np.float64)

        def mix(wpts, outer):                                # sum_j outer_j * sum_k w_k * cp[set_j[k]]
            acc = np.zeros((n, 3))
            for j in range(4):
                acc += outer[:, j:j + 1] * np.einsum('nk,nkd->nd', wpts[:, :4], cp[sets[j][:, :4]])
            return acc
        a = mix(pos[:, :4].astype(np.float64), sw)
        b = mix(pos[:, :4].astype(np.float64), c1)
        c = mix(bn, sw)
        d = np.cross(b, c)
        normals = b * nrm[:, 1:2] + c * nrm[:, 0:1] + d * nrm[:, 2:3]
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
        out = d * nrm[:, 3:4] + a
        plain = ~bn.any(1)                                   # no binormal: an ordinary vertex on the parent bone
        out[plain] = pos[plain, :3] @ R.T + T
        normals[plain] = nrm[plain, :3] @ R.T
        return out, normals.astype(np.float32)

    def _physics_bones(self, m, pal, pos):
        """cloth kind 2: each vertex in the space of its (physics) bone"""
        out = pos[:, :3].astype(np.float64).copy()
        nrm = m.normals.astype(np.float64).copy()
        ji = m.attrs.get(('joint', 0))
        if ji is None:
            return out, m.normals
        for v in range(len(out)):
            k = ji[v, 0] // 3
            if k < len(pal) and pal[k][1] < len(self.skeleton.bones):
                b = self.skeleton.bones[pal[k][1]]
                R = qmat(b.abs_rot)
                out[v] = R @ out[v] + b.abs_pos
                nrm[v] = R @ nrm[v]
        return out, nrm.astype(np.float32)


# ---------------------------------------------------------------- NUNO / NUNV control points

def _parse_cloth(ch):
    sets = []
    for magic in ('NUNO', 'NUNV'):
        for ver, c in ch.get(magic, []):
            count = struct.unpack_from('<I', c, 12)[0]
            p = 16
            for _ in range(count):
                typ, size, nsub = struct.unpack_from('<III', c, p)
                q = p + 12
                if magic == 'NUNO' and typ in (0x30001, 0x30003):
                    for _ in range(nsub):
                        s, q = (_nuno1 if typ == 0x30001 else _nuno3)(c, q, ver)
                        s['kind'] = 'nuno'
                        sets.append(s)
                elif magic == 'NUNO' and typ == 0x30002:
                    for _ in range(nsub):                       # no control points: keeps the numbering
                        sets.append({'kind': 'nuno', 'parent': 0, 'points': np.zeros((0, 3))})
                        q = _skip_nuno2(c, q, ver)
                elif magic == 'NUNV' and typ == 0x50001:
                    for _ in range(nsub):
                        s, q = _nunv1(c, q, ver)
                        s['kind'] = 'nunv'
                        sets.append(s)
                p += size
    return sets


def _points(c, q, n):
    pts = np.frombuffer(c, '<f4', n * 4, q).reshape(n, 4)[:, :3].astype(np.float64)
    return pts, q + 16 * n + 24 * n                     # points, then 24 bytes of links per point


def _nuno1(c, q, ver):
    parent = struct.unpack_from('<H', c, q)[0]
    n, nsec, s1, s2, s3 = struct.unpack_from('<5I', c, q + 4)
    q += 24 + 0x3C
    if ver > 0x30303233:
        q += 0x10
    if ver >= 0x30303235:
        q += 0x10
    pts, q = _points(c, q, n)
    q += 48 * nsec + 4 * (s1 + s2 + s3)
    return {'parent': parent, 'points': pts}, q


def _nuno3(c, q, ver):
    parent = struct.unpack_from('<H', c, q)[0]
    n, nsec = struct.unpack_from('<II', c, q + 4)
    s1 = struct.unpack_from('<i', c, q + 12)[0]
    s2, s3 = struct.unpack_from('<ii', c, q + 20)
    q += 28
    if ver < 0x30303330:
        s4 = 0
        q += 0xBC
    else:
        s4 = struct.unpack_from('<i', c, q)[0]
        q += 4 + 8
        q += struct.unpack_from('<I', c, q)[0]
    pts, q = _points(c, q, n)
    q += 48 * nsec + 4 * s1 + 8 * s2 + 12 * s3 + 8 * s4
    return {'parent': parent, 'points': pts}, q


def _skip_nuno2(c, q, ver):
    _, _, na, nb = struct.unpack_from('<Ii2I', c, q)
    q += 16
    q += 48 if ver < 0x30303234 else (76 if ver >= 0x30303238 else 64)
    return q + 32 * na + 4 * nb


def _nunv1(c, q, ver):
    parent = struct.unpack_from('<H', c, q)[0]
    n, nsec, s1 = struct.unpack_from('<IIi', c, q + 4)
    q += 16 + 0x54
    if ver >= 0x30303131:
        q += 0x10
    pts, q = _points(c, q, n)
    q += 48 * nsec + 4 * s1
    return {'parent': parent, 'points': pts}, q


def strand(data, skeleton, submesh, bone):
    """the piece of one submesh that is mostly on `bone`, as a model of its own (one link of a chain NT moves link by link)"""
    model = Model(data, skeleton)
    s = next(x for x in model.submeshes if x.index == submesh)
    on = s.joints[np.arange(len(s.joints)), s.weights.argmax(1)] == [b.name for b in skeleton.bones].index(bone)
    used, tri = np.unique(s.triangles[on[s.triangles].all(1)], return_inverse=True)
    for k in ('positions', 'normals', 'uvs', 'joints', 'weights'):
        if getattr(s, k, None) is not None:
            setattr(s, k, getattr(s, k)[used])
    s.triangles = tri.reshape(-1, 3)
    model.submeshes = [s]
    return model
