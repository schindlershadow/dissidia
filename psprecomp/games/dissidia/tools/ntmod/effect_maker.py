"""New effects in a 012 fighter's effect package (FEP, FEPA; docs/effects.md), piece by piece: pictures, meshes, cards, their ways and colours over time, weapon trails.
For fighters whose moves 012 has no effects for (burst.py).

    m = Maker(open(section, 'rb').read())
    glow = m.card(m.picture(rgba))                                                   # a card a metre to each side
    e = m.effect('NAME', [Piece(glow, 0, 20, p=[(0, (0, 1, 0))], s=[(0, 1.), (20, 3.)], c=[(0, WHITE), (20, NONE)], face=1)])
    m.bind(e, motion='_801A', bone='trans_include')                                  # plays from the motion's first tick

Places in metres, turns in degrees (x, y, z; the matrix is Rx Ry Rz), sizes as factors, colours 0..1 and more (red, green, blue, strength), times in ticks (60 a second); all seen
from the bone, y up. A value goes in a straight line from one key to the next. What effect files store the other way round (y and z) is turned here."""
import struct
from dataclasses import dataclass

import numpy as np

from . import body                                                                  # noqa: F401  (puts dfx on the path)
from dfx import fep
from .shapes import tex
from .slim import slim

ADD, ALPHA = 0x000A0600, 0x00070600
WHITE, NONE = (1., 1., 1., 1.), (1., 1., 1., 0.)
FLIP = np.array([1., -1, -1])
CHANNELS = 2, 5, 8, 16, 14, 11                                                      # place, turn, size, colour (each with a rate), the matrix, the mesh
RUNNING, CHILDREN = 20, {18, 26, 30, 150, 151}                                      # a mesh whose picture runs; channels that start other pieces by number
SIZES, STATE = (28, 28, 28, 32, 6, 26), 48                                          # of their parameters, of the state of each of the first four


@dataclass
class Piece:
    mesh: int
    start: float
    life: float
    p: list = ((0, (0, 0, 0)),)
    r: list = ((0, (0, 0, 0)),)
    s: list = ((0, 1.),)
    c: list = ((0, WHITE),)
    face: int = 0            # 1: turned to the camera
    near: float = 0          # so many metres nearer to the camera for what hides it, not to the eye
    hold: tuple = None       # (from, to): these ticks again and again until the effect is stopped, then on to the end. For effects that play until then (projectiles)
    run: tuple = None        # the picture runs over the mesh: (right, down) pictures a tick. The mesh's own places in the picture stay as they are


def thin(times, values, tol):
    """the keys needed so that straight lines between them stay within tol of `values` -> [(time, value)]"""
    t, v = np.asarray(times, float), np.asarray(values, float).reshape(len(times), -1)
    keep, todo = {0, len(t) - 1}, [(0, len(t) - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        x = (t[a + 1:b] - t[a]) / (t[b] - t[a])
        off = np.abs(v[a] + (v[b] - v[a]) * x[:, None] - v[a + 1:b]).max(1)
        if off.max() > tol:
            k = a + 1 + int(off.argmax())
            keep.add(k)
            todo += [(a, k), (k, b)]
    return [(t[k], v[k]) for k in sorted(keep)]


class Maker:
    def __init__(self, data):
        self.pack = fep.EffectPackage.from_bytes(data)
        self.fep = self.pack.fep
        flat = [e for e in self.fep.effects() if e.body.a == 0 and all(e.body.nodes)]
        self.like = min(flat, key=lambda e: len(self.fep.effect_blocks(e.index))).index
        self.spare = []
        self.trails = next(e.index for e in self.fep.effects() if any(n and 106 in [t.chan for t in n.tracks] for n in e.body.nodes))
        self.record = next(i for i in range(len(self.pack.fepa.records)) if self.pack.fepa.info(i)['bone'] and self.pack.fepa.info(i)['motion'])
        self.sides = {}                                                            # of the pictures made here, and of the meshes that have them
        self.thrown = next((i for i, r in enumerate(self.pack.fepa.records) if not r[0x88] and not r[0xC8] and r[0x48] == 1 and 'SHOT' in self.fep.names()[self.pack.fepa.rec_effect(i)][1]), None)     # one the game's own projectiles have
        self.local = {k: next(r.index for r in self.fep.refs(k) if not r.system) for k in ('TEX', 'MDL')}

    def to_bytes(self):
        return slim(self.pack.to_bytes())

    def picture(self, rgba):
        """a picture (h, w, 4) 0..1, sides powers of two -> its id"""
        rgba = np.asarray(rgba, float)
        if rgba.shape[1] < 16:                                                  # (stored in blocks 16 wide: a narrower one comes out scrambled)
            rgba = np.repeat(rgba, 16 // rgba.shape[1], 1)
        n = self.fep.clone_resource('TEX', self.local['TEX'])
        i = self.fep.refs('TEX')[n].id
        self.fep.set_res_bytes('TEX', n, tex(rgba.clip(0, 1), i))
        self.sides[i] = np.shape(rgba)[1::-1]
        return i

    def mesh(self, P, T, uv, colour, picture, blend=ADD, pieces=1, solid=False):
        """points (n, 3) m, triangles, and for each corner (m, 3, 2) its place in the picture (v down) and (m, 3, 4) its colour 0..1. pieces: cut into so many along its
        longest side; a place is one of 256 steps of its piece. solid: what is
        behind it stays hidden -> its number"""
        P, uv, colour = np.asarray(P, float)[T], np.asarray(uv, float), np.asarray(colour, float)
        mid = P.mean(1)
        along = int(np.ptp(mid, axis=0).argmax())
        groups = [g for g in np.array_split(np.argsort(mid[:, along], kind='stable'), pieces) if len(g)]
        n = self.fep.clone_resource('MDL', self.local['MDL'])
        head, prim, data = 0x1C + 24, b'', b''
        start = (head + (52 + 24) * len(groups) + 15) // 16 * 16
        rows = b''
        for k, g in enumerate(groups):
            q, w = P[g].reshape(-1, 3), uv[g].reshape(-1, 2)
            lo, hi = q.min(0), q.max(0)
            half, centre = np.maximum((hi - lo) / 2, 1e-4) * 128 / 127, (hi + lo) / 2
            ulo = w.min(0)
            wide = np.maximum(np.ptp(w, axis=0), 1e-4) * 128 / 255
            v = np.zeros(len(q), [('uv', 'u1', 2), ('c', '<u2'), ('p', 'i1', 3), ('x', 'u1')])
            v['uv'], v['p'] = np.rint((w - ulo) / wide * 128), np.rint((q - centre) / half * 128)
            c = np.rint(colour[g].reshape(-1, 4).clip(0, 1) * 15).astype(np.uint16)
            v['c'] = c[:, 0] | c[:, 1] << 4 | c[:, 2] << 8 | c[:, 3] << 12
            rows += struct.pack('<3I10f', 1, head + 52 * len(groups) + 24 * k, 1, *half, *centre, *wide, *ulo)
            prim += struct.pack('<6I', 3, 0x99, 8, 0, len(v), start + len(data))
            data += v.tobytes()
        i = self.fep.refs('MDL')[n].id
        raw = struct.pack('<4s2H5I', b'MDL\0', 1, 8, i, 1, 0x1C, len(groups), head) + struct.pack('<5Ii', picture, 0, 3 if solid else 7, blend, 0, -1) + rows + prim
        self.fep.set_res_bytes('MDL', n, raw.ljust(start, b'\0') + data)
        self.sides['mesh', n] = self.sides.get(picture)
        return n

    def card(self, picture, width=1., height=1., uv=(0, 0, 1, 1), colour=None, blend=ADD, flat=False):
        """a flat card, `width` and `height` to each side of its middle, upright or (flat) lying"""
        P = np.array([(-width, height, 0), (width, height, 0), (width, -height, 0), (-width, -height, 0)], float)
        U = np.array([(uv[0], uv[1]), (uv[2], uv[1]), (uv[2], uv[3]), (uv[0], uv[3])], float)
        T = np.array([(0, 1, 2), (0, 2, 3)])
        c = np.full((2, 3, 4), 8 / 15) if colour is None else np.asarray(colour, float)[T]
        return self.mesh(P[:, [0, 2, 1]] if flat else P, T, U[T], c, picture, blend)

    def reuse(self, motions, records, contacts, shots):
        """new effects take the places of those that only play on other motions than these, that no event starts (records: the numbers events have) and that no hit sets off (contacts: the
        numbers hits have), that no projectile looks like (shots: the numbers those have), and of those nothing plays: a package holds 128"""
        A = self.pack.fepa
        of, name = {}, lambda r: fep._cstr(r[0xC8:0xE8])
        bits = lambda r: struct.unpack_from('<Q', r, 0x3C)[0]
        contact = lambda r: 0 if r[0x48] or name(r) else bits(r)
        unseen = lambda r: not name(r) and r[0x48] and bits(r) and not any(bits(r) >> k & 1 for k in shots if k < 64)
        for i, r in enumerate(A.records):
            of.setdefault(A.rec_effect(i), []).append(r)
        for i, e in enumerate(self.fep.effects()):
            mine = of.get(e.name_index, [])
            if i not in (self.like, self.trails) and all((name(r) and name(r) not in motions or contact(r) and not any(contact(r) >> k & 1 for k in contacts) or unseen(r))
                                                                  and struct.unpack_from('<I', r, 0x24)[0] not in records for r in mine):
                self.spare.append(i)
                for r in mine:
                    r[0xC8:0xE8] = b'none'.ljust(32, b'\0')
                    struct.pack_into('<Q', r, 0x3C, 0)

    def effect(self, name, pieces, ends=0, instead=False, stay=()):
        """ends: when it is stopped early it fades (0: in 30 ticks, 1: in 15) or is gone at once (2) -> its number for bind(). instead: the pieces take the place of those of the
        effect `name`, which keeps its number, places, sounds, length and end; `stay`: the numbers of its own pieces that stay, drawn as before"""
        f = self.fep
        if instead:
            n, = [e.index for e in f.effects() if e.name == name]
        elif self.spare:
            n = self.spare.pop(0)
            self.pack.fxse.records[f.effect(n).name_index][:] = bytes(self.pack.fxse.REC)          # (its sounds)
        else:
            n, _ = self.pack.clone_effect(self.like, name)
            self.pack.fepa.records.pop()                                           # (clone_effect's own; bind() makes them)
        e = f.effect(n)
        b = e.body.block
        old, born = e.body.nodes, {i: t for t, who in e.body.spawns() for i in who}
        length, stay = e.body.duration, [(born[i], old[i]) for i in stay]
        if any(CHILDREN & {t.chan for t in n.tracks} for _, n in stay):
            raise ValueError('%s: a piece that starts others cannot stay' % name)
        keep = {id(e.block), id(e.block.ptrs[8]), id(b), id(b.ptrs[40])} | {id(x) for x in e.leaves}
        for it in b.ptrs[40].ptrs.values():
            keep |= {id(it), id(it.ptrs[4])}
        todo = [x.block for _, x in stay]
        while todo:
            x = todo.pop()
            if id(x) not in keep:
                keep.add(id(x))
                todo += x.ptrs.values()
        gone = [x for x in f.effect_blocks(n) if id(x) not in keep]
        at = f.blocks.index(gone[0])
        serial = max(s for i in range(f.n_bodies) for _, s in f.body(i).serials()) + 1
        gone_ids = {id(x) for x in gone}
        f.blocks[:] = [x for x in f.blocks if id(x) not in gone_ids]
        at = min(at, len(f.blocks))
        new = []

        def block(kind, data=b'', ptrs=()):
            x = fep.Block(data, {kind}, fep.KIND_ALIGN.get(kind, 4))
            x.ptrs.update(ptrs)
            new.append(x)
            return x

        def table(kind, items):
            return block(kind, bytes(4 * len(items)), {4 * i: x for i, x in enumerate(items)})
        pieces = sorted(pieces, key=lambda p: p.start)
        nodes = [self._node(block, i, p) for i, p in enumerate(pieces)]
        when = [int(round(p.start)) for p in pieces]
        for t, x in stay:
            struct.pack_into('<H', x.block.data, 6, len(nodes))
            nodes.append(x.block)
            when.append(t)
        channels = sorted({c for p in pieces for c in self._channels(p)} | {t.chan for _, x in stay for t in x.tracks})
        spawn = []
        for t in sorted(set(when)):
            who = [i for i, x in enumerate(when) if x == t]
            spawn.append(block('t1.spawn.it', struct.pack('<2HI', t, len(who), 0), {4: block('t1.spawn.nodes', struct.pack('<%dH' % len(who), *who))}))
        b.ptrs.update({28: table('t1.spawn', spawn), 32: table('t1.nodes', nodes), 36: block('t1.chans', struct.pack('<%dH' % len(channels), *channels))})
        pairs = b''.join(struct.pack('<2H', t, serial + i) for i, t in enumerate(when))
        b.ptrs[44] = table('t1.p44', [block('t1.p44.it', struct.pack('<2HI', len(when), 0, 0), {4: block('t1.p44.it.p4', pairs)})])
        b.ptrs[48] = b.ptrs[44]                                                    # (none of these; never followed)
        last = int(max(p.start + p.life for p in pieces)) + 1
        if instead and last > length:
            raise ValueError('%s: a piece ends at %d, the effect at %d' % (name, last, length))
        way = struct.unpack_from('<4I', b.data) if instead else (0, last, 0, ends)     # (a projectile lives as long as its effect, and may play it until it hits)
        if not way[0] & 2 and any(p.hold for p in pieces):
            raise ValueError('%s: nothing stops its pieces' % name)
        struct.pack_into('<4I6H', b.data, 0, *way, len(spawn), len(nodes), len(channels), 12, 1, 0)
        f.blocks[at:at] = new
        return f.effect(n).name_index

    @staticmethod
    def _channels(p):
        return CHANNELS[:-1] + (RUNNING,) if p.run else CHANNELS

    def _node(self, block, index, p):
        life = max(1, int(round(p.life)))
        ways = []
        for keys, k in ((p.p, FLIP), (p.r, FLIP), (p.s, 100.), (p.c, 128.)):
            keys = [(min(int(round(t)), life - 1), np.broadcast_to(np.asarray(v, float), (4 if keys is p.c else 3,)) * k) for t, v in keys]
            keys = [q for i, q in enumerate(keys) if i + 1 == len(keys) or keys[i + 1][0] > q[0]]       # (two at one tick: the later)
            if keys[0][0]:
                keys.insert(0, (0, keys[0][1]))
            ways.append([(t, v, (keys[i + 1][1] - v) / (keys[i + 1][0] - t) if i + 1 < len(keys) else v * 0,
                          (keys[i + 1][0] if i + 1 < len(keys) else life) - t) for i, (t, v) in enumerate(keys)])

        def params(i, key):
            _, v, rate, _ = key
            return struct.pack('<4f', *v) + struct.pack('<4f', *rate) if i == 3 else struct.pack('<3f4x3f', *v, *rate)
        fixed = [struct.pack('<6B', 0, p.face, 0, 0, 0, 0), struct.pack('<3fif', 0, 0, -p.near, p.mesh, 1.) + bytes((0, 0, 0, 0, 1 if p.near else 0, 3))]
        if p.run:                                                                  # (counted in dots of the picture)
            step = np.asarray(p.run, float) * self.sides['mesh', p.mesh]
            fixed[1] = struct.pack('<3fi4f', 0, 0, -p.near, p.mesh, 0, 0, *step).ljust(64, b'\0') + struct.pack('<f', 1.) + bytes((0, 0, 0, 0, 0, 3, 0))

        def params_set(kind, start, entries, length):
            """entries: [(track, start, length, bytes)]"""
            off = (12 + 8 * len(entries) + 15) // 16 * 16
            rows, data = b'', bytearray()
            for i, t, n, raw in entries:
                data += b'\0' * (-len(data) % 16)
                rows += struct.pack('<4H', i, off + len(data), t, n)
                data += raw
            head = block(kind, struct.pack('<2HI', start, length, len(entries)) + bytes(4))
            head.ptrs[8] = block(kind + '.p8', (rows.ljust(off - 12, b'\0') + bytes(data)).ljust((off + len(data) + 3) // 4 * 4 - 12, b'\0'))
            return head
        first = [(i, 0, w[0][3], params(i, w[0])) for i, w in enumerate(ways)] + [(4 + i, 0, life, x) for i, x in enumerate(fixed)]
        init = params_set('node.p32', 0, [(i, 0, 0, raw) for i, _, _, raw in first], 0)
        segs = [params_set('node.p36.it', 0, first, min(x[2] for x in first))]
        for t in sorted({k[0] for w in ways for k in w} - {0}):
            now = [(i, t, k[3], params(i, k)) for i, w in enumerate(ways) for k in w if k[0] == t]
            segs.append(params_set('node.p36.it', t, now, min(x[2] for x in now)))
        if len(segs) > 255:
            raise ValueError('a piece with more than 255 keys')
        links = [(), (), (), (), ((0, 2, 1), (0, 2 * STATE, STATE)), ((3, 4), (3 * STATE, 4 * STATE))]
        tracks = [block('node.track', struct.pack('<2HI4x', c, min(i, 4) * STATE, len(k[0]) if k else 0),
                        {8: block('node.track.keys', struct.pack('<%dH' % (2 * len(k[0])), *k[0], *k[1]) if k else bytes(4))}) for i, (c, k) in enumerate(zip(self._channels(p), links))]
        order = [(0, 1, 2, 3, 4), (5,), (), (0, 1, 2, 3) + ((5,) if p.run else ()), (), (0, 4), (), ()]
        lists = [block('node.p%d' % (40 + 4 * i), struct.pack('<%dH' % len(x), *x)) if x else None for i, x in enumerate(order)]
        data = struct.pack('<4H4B2H4B8B', 2 if p.hold else 0, 4 * STATE + (32 if p.run else 0), life, index, len(CHANNELS), 2, 0, 1, *(p.hold or (0, 1)), 0, min(life, 255), 1, len(segs), *map(len, order)).ljust(72, b'\0')
        ptrs = {28: block('node.tracks', bytes(24), {4 * i: x for i, x in enumerate(tracks)}), 32: init,
                36: block('node.segs', bytes(4 * len(segs)), {4 * i: x for i, x in enumerate(segs)})}
        ptrs.update({40 + 4 * i: x or lists[0] for i, x in enumerate(lists)})
        return block('t1.node', data, ptrs)

    def trail(self, name, tip, base, new, old, samples=8, picture=None, blend=ADD):
        """the band a blade leaves: from `base` to `tip` (m, seen from the bone) over the last `samples` ticks (15 at most), the colours (r, g, b, strength; 0..1) of its young and its old end.
        Only swing() starts one: tied to a motion (bind) it never shows"""
        n, _ = self.pack.clone_effect(self.trails, name)
        self.pack.fepa.records.pop()
        f = self.fep
        tex_at = next(r.index for r in f.refs('TEX') if r.id == picture) if picture else None
        for node in f.effect(n).body.nodes:
            for ps in node.param_sets():
                for _, ch, _, _, (blk, rel, _) in ps.entries():
                    if ch == 106:
                        struct.pack_into('<3fh', blk.data, rel, *(np.asarray(tip, float) * FLIP), samples)
                        struct.pack_into('<3f', blk.data, rel + 16, *(np.asarray(base, float) * FLIP))
                    if ch == 105:
                        struct.pack_into('<8f', blk.data, rel, *(255. * x for x in (*new, *old)))
                        struct.pack_into('<f', blk.data, rel + 56, 0.)
                        blk.data[rel + 81] = int(blend == ADD)                  # (0: alpha, seen on a bright floor too)
                        blk.data[rel + 84] = 6
                        if picture:
                            h, w = (fep.Tex(f.refs('TEX')[tex_at].raw).h, fep.Tex(f.refs('TEX')[tex_at].raw).w)
                            struct.pack_into('<i', blk.data, rel + 44, tex_at)
                            struct.pack_into('<4H', blk.data, rel + 64, 0, 0, w, h)
                            struct.pack_into('<2f', blk.data, rel + 48, 0., 0.)
        return f.effect(n).name_index

    def bind(self, effect, motion, bone, delay=0, life=0, at=(0, 0, 0), follow=True, turn=(0, 0, 0), size=(1, 1, 1), root=False):
        """`effect` plays when the fighter starts `motion` (its name must be its alone), `delay` ticks later, on `bone`; it ends with the motion or after `life` ticks.
        turn: degrees about x, y, z (Rx Ry Rz). root: it sits where the fighter stands, `bone` does not count"""
        A = self.pack.fepa
        r = A.records[A.add(self.record, effect=effect)]
        struct.pack_into('<9f', r, 0, *at, *turn, *size)
        struct.pack_into('<2I', r, 0x30, life, 0)
        struct.pack_into('<6I', r, 0x70, int(root), delay, 0, 0x100 | (not follow), 0, 0)
        r[0xA8:0xE8] = bone.encode().ljust(32, b'\0') + motion.encode().ljust(32, b'\0')
        struct.pack_into('<4fI', r, 0xE8, 0, 0, 0, 100, 0)

    def swing(self, trail, bone, number=9999, bit=None):
        """a trail on a weapon's bone -> the number for the event that draws it: 0x042A `bone_effect` {slot 0..15, record 9999, this number, scale 0}, while the weapon's part is shown.
        number, bit: a record of our own, for trails roster.cpp draws (`armtrail=`)"""
        A = self.pack.fepa
        rows = [r for r in A.records if struct.unpack_from('<I', r, 0x24)[0] == 9999]
        bit = bit if bit is not None else next(b for b in range(31, -1, -1) if not any(struct.unpack_from('<I', r, 0x44)[0] >> b & 1 for r in rows))
        i = A.add(next(i for i, r in enumerate(A.records) if r is rows[0]), effect=trail)
        r = A.records[i]
        struct.pack_into('<9fI', r, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, number)
        struct.pack_into('<4I', r, 0x3C, 0, 0, 1 << bit, 0)
        r[0xA8:0xE8] = bone.encode().ljust(32, b'\0') + bytes(32)
        return bit

    def shot(self, effect):
        """`effect` as what a projectile looks like -> the number for its record (charmod_magi `effect`): a bit of the two words at +0x3C, which the game looks for among the records
        with a 1 at +0x48. 012's own fighters use the bits below 32"""
        A, f = self.pack.fepa, self.fep
        used = [struct.unpack_from('<Q', r, 0x3C)[0] for r in A.records if r[0x48]]
        bit = next(b for b in range(32, 64) if not any(u >> b & 1 for u in used))
        r = A.records[A.add(self.thrown, effect=effect)]
        struct.pack_into('<9f', r, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1)
        struct.pack_into('<Q', r, 0x3C, 1 << bit)
        r[0xC8:0xE8] = bytes(32)                                                   # (its own effect may have gone: reuse)
        return bit

    def contact(self, effect, number, sounds=()):
        """`effect` as what is seen and heard on the foe when a hit with the contact effect `number` (hits.json `hit_effect_bit`) lands. sounds: [(bank id, slot)], together"""
        A = self.pack.fepa
        hits = [i for i, r in enumerate(A.records) if not r[0x48] and not r[0xC8] and struct.unpack_from('<Q', r, 0x3C)[0]]
        if any(struct.unpack_from('<Q', A.records[i], 0x3C)[0] >> number & 1 for i in hits):
            raise ValueError('contact effect %d is taken' % number)
        r = A.records[A.add(hits[0], effect=effect)]
        struct.pack_into('<9f', r, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1)
        struct.pack_into('<Q', r, 0x3C, 1 << number)
        self.sound(effect, sounds)

    def sound(self, effect, sounds):
        """`effect` is heard when it starts: [(bank id, slot)], together"""
        row = self.pack.fxse.records[effect]
        row[:] = bytes(len(row))
        for i, (bank, slot) in enumerate(sounds):
            struct.pack_into('<2I', row, 20 * i, 100 * bank, slot)

    def loose(self, effect, number=None):
        """`effect` tied to nobody, started by number (`number`, else a free one) -> that number (event 0x0219, or the runtime: nt_engine.cpp way_light)"""
        A = self.pack.fepa
        i = A.add(self.record, number, effect)
        r = A.records[i]
        struct.pack_into('<9f', r, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1)
        struct.pack_into('<8I', r, 0x30, 0, 0, 0, 0, 0, 0, 0, 0)
        struct.pack_into('<6I', r, 0x70, 0, 0, 0, 0, 0, 0)
        r[0x88:0xE8] = bytes(96)
        struct.pack_into('<4fI', r, 0xE8, 0, 0, 0, 100, 0)
        return A.rec_id(i)

    def while_ex(self, effect):
        """`effect`, one that lasts, is there as long as the fighter is in EX Mode, where he stands. 012's own switch for the EX parts (battle overlay FUN_08ACA4D8) starts every record with
        2 at +0x34, keeps its handle and stops it with the parts; no fighter of the disc has one"""
        r = self.pack.fepa.records[self.pack.fepa.add(self.record, effect=effect)]
        struct.pack_into('<9f', r, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1)
        struct.pack_into('<2I', r, 0x30, 0, 2)
        r[0x38:0x70] = bytes(0x38)
        struct.pack_into('<6I', r, 0x70, 1, 0, 0, 0, 0, 0)                          # (tied to a model's name, or it would be left behind: belong)
        r[0xC8:0xE8] = bytes(32)
        struct.pack_into('<4fI', r, 0xE8, 0, 0, 0, 100, 0)

    def belong(self, model):
        """every effect of a motion is of `model` (its first 8 letters): the game passes over the ones of another, such as the fighter this one was made from"""
        for r in self.pack.fepa.records:
            if r[0x88]:
                r[0x88:0xA8] = model.encode().ljust(32, b'\0')

    def unbind(self, motions):
        """the effects the fighter it came from had on these motions stay silent"""
        for r in self.pack.fepa.records:
            if fep._cstr(r[0xC8:0xE8]) in motions:
                r[0xC8:0xE8] = b'none'.ljust(32, b'\0')
