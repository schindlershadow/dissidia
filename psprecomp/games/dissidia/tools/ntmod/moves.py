"""NT's own moves (player/obj/p_<code>.objx, ecb/*_p_<code>.ecb) read, and put into 012's layout. docs/nt-moves.md has the formats and what is proven.
python3 -m ntmod.moves NT_FOLDER fit100 [..]        a list of a fighter's attacks: script, clip, hit windows, power

NT kept 012's engine data: the timelines have the same bytes (charmod_objx.ev_decode reads all of them), the same 60 ticks a second and the same
script -> motion map; the event numbers, the units of the hit volumes (cm) and the tables (ecb) are NT's."""
import struct
import sys

import charmod_objx as co

# NT's hit table atkp (235 bytes a row): where the fields 012 has too are
ATKP = {'id': (0, 'H'), 'power': (5, 'f'), 'hold_forward': (85, 'f'), 'hold_up': (89, 'f'), 'hold_ticks': (93, 'f'), 'follow': (97, 'f'),
        'blow_forward': (101, 'f'), 'blow_up': (109, 'f'), 'level': (161, 'B')}
HP_LEVEL = 6                                         # `level` of the HP hits (Noctis's six; 1 light, 2 middle, 3 the last of a combo, 4 a big one)
BONES = {0x4000: 0x4000, 2: 'chest', 5: 'l_tibia', 6: 'r_tibia', 11: 'head', 19: 'l_hand', 20: 'r_hand', 21: 'l_wep', 22: 'r_wep', 0: 'root', 1: 'root'}


def _same(a, n):
    return (list(a) + [0] * n)[:n]


# NT event -> (012's, its values from NT's). Seen side by side in the scripts both games have (100 jump, 101 fall, 300 air dodge) and in Cloud's
# attacks; ops that are not here have no known counterpart and are left out (`left` of timeline())
RANGED = {0x0000: (0x0005, lambda a: []),                         # may act
          0x0005: (0x0015, lambda a: []),                         # feet on the floor
          0x0004: (0x000A, lambda a: []),                         # in the air
          0x0003: (0x002D, lambda a: []),                         # lands
          0x0532: (0x0006, lambda a: []),                         # cannot be hit
          0x0221: (0x0200, lambda a: a),                          # {hit, volume group}
          0x092B: (0x0402, lambda a: [_whole(a[0]), 0, a[2], 0]),  # turns to the target, degrees a tick
          0x0742: (0x046D, lambda a: a[:4]),
          0x040C: (0x041E, lambda a: _same([], 4)),               # may act at once
          0x0115: (0x0028, lambda a: []),                         # may dodge
          0x0024: (0x0101, lambda a: [0])}                        # the next press of the combo
# (left out on purpose: k020F {magc row, ..} fires a projectile; its table is not converted yet, docs/nt-moves.md)
KEYED = {0x0001: (0x0000, lambda a: []),
         0x0B06: (0x0925, lambda a: _same(a, 9))}                 # ground dash {speed, ticks, angle, distance, arrive radius, longest, also at a foe who is hit, ..}; NT has two more


def _window(start, end):
    """012 looks every 2 ticks: its own hit windows are even and 4 or longer (all 1125 of 23 fighters); half of NT's are 1-3 and would miss"""
    start -= start % 2
    return {'start': start, 'end': end if end >= 65535 else max(end + end % 2, start + 4)}


def _whole(v):
    return int(v['f'] if isinstance(v, dict) else v)


def arc(data):
    """NT's ARC (20 bytes an entry, 012 has 16) -> {type: bytes}: 7 script -> motion, 8 timelines, 5 hit volumes"""
    if data[:4] != b'ARC\x01':
        raise ValueError('not an objx')
    out = {}
    for i in range(struct.unpack_from('<I', data, 4)[0]):
        kind, _, at, _, size = struct.unpack_from('<I4sIII', data, 16 + 20 * i)
        out[kind] = data[at:at + size]
    return out


def ecb(data):
    """a table -> its rows as bytes. "ecb", u32 columns, u32 rows, u32 bytes a row, u32 text at, u32 end, 8 zero bytes; the rows are packed"""
    if data[:4] != b'ecb\0':
        raise ValueError('not an ecb table')
    _, rows, width = struct.unpack_from('<3I', data, 4)
    if 32 + rows * width > len(data):
        raise ValueError('an ecb table that ends too early')
    return [data[32 + width * i:32 + width * (i + 1)] for i in range(rows)]


class Moves:
    """one fighter: scripts [(script, motion, phase)], timelines {motion: timeline}, volumes, hits {id: fields}"""

    def __init__(self, objx, atkp):
        E = arc(objx)
        n, = struct.unpack_from('<I', E[7], 4)
        self.scripts = [struct.unpack_from('<HHI', E[7], 8 + 8 * i) for i in range(n)]
        n, = struct.unpack_from('<I', E[8], 4)
        self.timelines = {}
        for at in struct.unpack_from('<%dI' % n, E[8], 8):
            t = co.ev_decode(E[8][at:at + struct.unpack_from('<H', E[8], at + 6)[0]])
            if t is None:
                raise ValueError('a timeline that does not read')
            self.timelines.setdefault(t['motion'], t)
        n, = struct.unpack_from('<I', E[5], 8)
        self.volumes = [struct.unpack_from('<IBBH10f', E[5], 16 + 48 * i) for i in range(n)]
        self.hits = {}
        for r in ecb(atkp):
            h = {k: struct.unpack_from('<' + f, r, o)[0] for k, (o, f) in ATKP.items()}
            self.hits[h['id']] = h

    @classmethod
    def of(cls, nt, code):
        return cls(bytes(nt.read('player/obj/p_%s.objx' % code)), bytes(nt.read('ecb/atkp_p_%s.ecb' % code)))


def timeline(t, motion, hits=None, groups=None, phase=1):
    """an NT timeline as 012's for its motion `motion` -> (timeline, {(ranged?, NT op): events left out}). hits, groups: {NT's number: 012's}.
    phase: which of the moves that share the clip"""
    left, out = {}, {'motion': motion, 'ranged': [], 'keyed': []}
    for kind, table, mark in (('ranged', RANGED, 'pad'), ('keyed', KEYED, 'x')):
        for e in t[kind]:
            op = int(e['op'], 16)
            if e.get(mark, 0) & 0xFF not in (0, phase):
                continue
            if op not in table or op == 0x0221 and hits is not None and e['args'][0] not in hits:
                left[kind == 'ranged', op] = left.get((kind == 'ranged', op), 0) + 1
                continue
            new, values = table[op]
            args = values(list(e['args']))
            if new == 0x0200:
                args = [(hits or {}).get(args[0], args[0]), (groups or {}).get(args[1], args[1])]
            when = {k: e[k] for k in ('start', 'end', 'frame') if k in e}
            if new == 0x0200:
                when = _window(**when)
            out[kind].append({**when, 'op': '0x%04X' % new, 'args': args})
    return out, left


def hit(h, number, name):
    """an NT hit as 012's record (charmod_objx.hit_encode). Held in front of him for some ticks, or blown away"""
    held = h['hold_ticks'] > 0
    kind = {'class': 2, 'flags': '0x00000012', 'power': 0} if h['level'] == HP_LEVEL else {'class': 0, 'flags': '0x00000000', 'power': max(1, round(h['power']))}
    return {'id': '0x%04X' % number, 'name': name[:15], 'unk_02': 0, 'reaction': 13 if held else 4, 'unk_06': 255, 'unk_07': 0, 'hit_effect_bit': 0,
            'hitstop': 5, 'unk_0e': 0, 'unk_0f': 180, 'rehit': 0, 'shake': '080a0f0f' if held else '00141e1e', 'kb_yaw': 0.0,
            'kb_forward': h['hold_forward' if held else 'blow_forward'], 'kb_up': h['hold_up' if held else 'blow_up'],
            'stun': h['hold_ticks'] if held else 0.0, 'follow': h['follow'] if held else 0.0, 'kb_bone': -1 if held else 0, 'unk_2e': 0, 'unk_30': '0xFFFFFFFF', **kind}


def volumes(own, nt, groups, bones):
    """012's hit volumes (section 5) with NT's of `groups` {NT's: 012's new number} behind them. bones: 012's bone names"""
    n, = struct.unpack_from('<I', own, 8)
    taken = {struct.unpack_from('<I', own, 16 + 32 * i)[0] for i in range(n)}
    if taken & set(groups.values()):
        raise ValueError('volume groups 012 has already: %s' % sorted(taken & set(groups.values())))
    new = b''
    for group, kind, shape, bone, x, y, z, *_, r1, r2, _ in nt:
        if group not in groups:
            continue
        if shape or bone not in BONES:
            raise ValueError('volume group %d: shape %d on NT bone %d has no known counterpart' % (group, shape, bone))   # (1: a long one, Noctis's 56)
        b = BONES[bone]
        new += struct.pack('<IBBH6f', groups[group], kind, 3, b if isinstance(b, int) else bones.index(b), x / 100, y / 100, z / 100, 0, r1 / 100, r2 / 100)
    return own[:8] + struct.pack('<2I', n + len(new) // 32, *struct.unpack_from('<I', own, 12)) + own[16:16 + 32 * n] + new


class Walked:
    """an NT clip (60 frames a second) as one of 30 for scenes.Retarget, without its way over the ground. walk: that way, cm, a row a frame"""

    def __init__(self, clip):
        import numpy as np
        self.clip, self.rate = clip, 30.0
        self.frames, self.bones = (clip.frames + 1) // 2, clip.bones
        self.hips = clip.bones[1]['pos']
        at = np.array([self._raw(*self.hips, f) for f in range(self.frames)])
        self.walk = np.zeros((self.frames, 3))
        self.walk[:, 2] = np.clip(np.maximum.accumulate(at[:, 2]), 0, max(at[-1, 2], 0))      # (forward only; the sway stays in the body)

    def _raw(self, keys, coef, f):
        return self.clip._value(keys, coef, f * self.clip.rate / 30)

    def _value(self, keys, coef, f):
        v = self._raw(keys, coef, f)
        return v - self.walk[min(int(f), self.frames - 1)] if coef is self.hips[1] else v


def motion(r, clip, like):
    """NT's clip on r's body (scenes.Retarget) in the place of 012's motion `like`, its way over the ground in `trans_include` as 012 has it"""
    import numpy as np
    from dfx.motion_encode import build_motion
    from . import scenes
    c = Walked(clip)
    r._cape = r._braid = r._dress = lambda *a, **k: None                   # the cloth stays the game's
    m = r.body(like.name, [c], [c.frames], 0, like, float(c.frames - 1))
    step = r.names['trans_include']
    way = build_motion('w', np.arange(c.frames), {step: (c.walk * r.k, np.tile([0, 0, 0, 1.0], (c.frames, 1)), np.ones((c.frames, 3)))}, tol_t=1e-3)
    m.bindings = [b for b in m.bindings if b.bone != step]
    for b in way.bindings:
        m.fcurves.append(way.fcurves[b.fcurve])
        m.fcurves[-1].name = 'fcurve-%d' % (len(m.fcurves) - 1)
        m.bindings.append(type(b)(step, b.command, b.index, len(m.fcurves) - 1))
    m.bindings.sort(key=lambda b: b.bone)
    return scenes.fine(m) or m


def main(nt_dir, codes):
    from .archive import NTArchive
    from .poses import clip_names
    nt = NTArchive(nt_dir)
    for code in codes:
        m = Moves.of(nt, code)
        names = clip_names(nt.read('character/p_%s/p_%s_mot_00.gapk' % (code, code)))
        by = {}
        for s, k, _ in m.scripts:
            by.setdefault(k, []).append(s)
        lost, all_ = {}, 0
        for k, t in sorted(m.timelines.items()):
            if not any(10000 <= x < 20000 for x in by.get(k, ())):          # 20000 and up: a second form (Rinoa's)
                continue
            _, left = timeline(t, k)
            all_ += len(t['ranged']) + len(t['keyed'])
            for op, n in left.items():
                lost[op] = lost.get(op, 0) + n
            hits = [(e['start'], e['end'], e['args']) for e in t['ranged'] if e['op'] == '0x0221']
            print('%s %-6s scripts %s: %s' % (code, names[k] if k < len(names) else k, by[k], '; '.join(
                '%d-%s hit %d (power %g) group %d' % (a, b if b < 65535 else 'end', x[0], m.hits.get(x[0], {'power': 0})['power'], x[1]) for a, b, x in hits) or 'no hit of its own'))
        print('%s: %d hits, %d events in attacks, %d without a counterpart: %s' % (code, len(m.hits), all_, sum(lost.values()), ' '.join(
            '%s%04X:%d' % ('' if r else 'k', op, n) for (r, op), n in sorted(lost.items(), key=lambda x: -x[1])[:12])))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
