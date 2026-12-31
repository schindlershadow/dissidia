"""Koei Tecmo G2A animations (Dissidia NT PC: character/p_<code>/p_<code>_face.gapk, the facial expressions) -> per bone
local rotation / position / scale keys, sampled at whole frames.

    for name, anim in gapk(data): anim.frames, anim.sample(frame) -> {bone_id: {'rot': xyzw, 'pos': xyz, 'scale': xyz}}

GAPK: 'GAPK1.1', u32 at 0x14 = count, u32 offsets from 0x30 (one per animation); the names are the 'MotIndex1DIN'
block's length-prefixed strings, in order.
G2A (version 0300): magic, version, size; f32 frame rate; u32 packed (length in frames = low 14 bits, bone-info bytes =
(packed >> 18) & 0x3FFC); u32 timing-section bytes; u32 entry count. Then:
  bone infos (u32): spline count = bits 0-3, bone id = bits 4-13, timing offset = bits 14-31 (bytes from the timing
    section start, 4-aligned)
  timing section, per spline: u16 kind (0 rotation, 1 position, 2 scale), u16 key count, u32 first data entry, u16
    key frames, padded to 4
  data: 32 bytes per key (four u64 rows = the cubic's coefficients a + b t + c t^2 + d t^3, t = 0..1 over the key's
    span). Per row: three 20-bit signed values (bits 40-59 x, 20-39 y, 0-19 z; each read as the top 20 bits of an
    int32) and a 4-bit exponent e (bits 60-63) that scales all three by the float with bits (e << 23) + 0x32000000.
  A rotation key is an axis * angle vector (radians).
Written for this project from the format as documented by Joschuka's Project-G1M (G2A.h, Utils.h): no code from it.
"""
import re
import struct

import numpy as np


def _rows(q):
    """(n, 4) u64 rows -> (n, 4, 3) coefficients"""
    q = np.asarray(q, np.uint64)
    scale = (((q >> np.uint64(37)) & np.uint64(0x7800000)) + np.uint64(0x32000000)).astype(np.uint32).view(np.float32)

    def comp(shift_right, shift_left=0):
        v = (q << np.uint64(shift_left)) if shift_left else (q >> np.uint64(shift_right))
        return (v & np.uint64(0xFFFFF000)).astype(np.uint32).view(np.int32).astype(np.float64)
    xyz = np.stack([comp(28), comp(8), comp(0, 12)], -1)
    return xyz * scale[..., None]


def _axis_angle_quat(v):
    a = float(np.linalg.norm(v))
    if a < 1.1920929e-05:
        return np.array([v[0] * 0.5, v[1] * 0.5, v[2] * 0.5, np.cos(a * 0.5)])
    s = np.sin(a * 0.5) / a
    return np.array([v[0] * s, v[1] * s, v[2] * s, np.cos(a * 0.5)])


class Anim:
    KINDS = {0: 'rot', 1: 'pos', 2: 'scale'}

    def __init__(self, data):
        magic, ver, _size = struct.unpack_from('<4s4sI', data)
        if magic != b'_A2G':
            raise ValueError('not a G2A animation')
        self.version = ver
        self.rate, packed, timing_bytes, _entries = struct.unpack_from('<fIII', data, 12)
        self.frames = packed & 0x3FFF
        info_bytes = (packed >> 18) & 0x3FFC
        p = 28 + (4 if ver in (b'0400', b'0500') else 0)
        g5 = ver == b'0500'
        timing0, data0 = p + info_bytes, p + info_bytes + timing_bytes
        self.bones = {}                                    # bone id -> {kind: (key frames, (n, 4, 3) coefficients)}
        for i in range(info_bytes // 4):
            w, = struct.unpack_from('<I', data, p + 4 * i)
            count, bid = w & 0xF, (w >> 4) & (0xFF if g5 else 0x3FF)
            o = timing0 + ((w >> 12) if g5 else (w >> 14))
            o -= o % 4
            ch = self.bones.setdefault(bid, {})
            for _ in range(count):
                kind, n, first = struct.unpack_from('<HHI', data, o)
                keys = list(struct.unpack_from('<%dH' % n, data, o + 8))
                o += 8 + 2 * n
                o += -o % 4
                q = np.frombuffer(data, '<u8', 4 * n, data0 + 32 * first).reshape(n, 4)
                ch[self.KINDS.get(kind, kind)] = (keys, _rows(q))

    def _value(self, keys, coef, frame):
        if len(keys) == 1:
            return coef[0, 0]
        ends = keys + ([self.frames] if keys[-1] != self.frames else [])
        k = max(0, min(np.searchsorted(ends, frame, 'right') - 1, len(coef) - 1))
        span = max(ends[k + 1] - ends[k], 1) if k + 1 < len(ends) else 1
        t = min(max((frame - ends[k]) / span, 0.0), 1.0)
        a, b, c, d = coef[k]
        return a + b * t + c * t * t + d * t * t * t

    def sample(self, frame=0, only=None):
        """-> {bone id: {'rot': quaternion xyzw (the file's own handedness, see the caller), 'pos': xyz, 'scale': xyz}}"""
        out = {}
        for bid, ch in self.bones.items():
            if only is not None and bid not in only:
                continue
            o = {}
            for kind, (keys, coef) in ch.items():
                v = self._value(keys, coef, frame)
                o[kind] = _axis_angle_quat(v) if kind == 'rot' else v
            out[bid] = o
        return out


def gapk(data):
    """a GAPK pack -> [(name, Anim)] in file order"""
    if not data.startswith(b'GAPK'):
        raise ValueError('not a GAPK pack')
    n, = struct.unpack_from('<I', data, 0x14)
    offs = struct.unpack_from('<%dI' % n, data, 0x30)
    i = data.find(b'MotIndex')
    names = []
    if i >= 0:
        # the names: length-prefixed strings at the end of the index block
        names = [m.decode('ascii') for m in re.findall(rb'[\x01-\x3f]([A-Za-z0-9_]+)', data[i + 12:offs[0]])][-n:]
    names += ['anim%d' % k for k in range(len(names), n)]
    return [(names[k], Anim(data[o:])) for k, o in enumerate(offs)]


if __name__ == '__main__':       # self-check of the key decoding: python3 -m ntmod.g2a
    one = 2.0 ** -15                                         # 1 << 12 x the exponent-0 scale (float bits 0x32000000 = 2^-27)
    r = _rows([[1 << 40, 1 << 20, 1, 0]])[0]
    assert np.allclose(r[0], [one, 0, 0]) and np.allclose(r[1], [0, one, 0]) and np.allclose(r[2], [0, 0, one]), r
    r = _rows([[(0xFFFFF << 40) | (1 << 60), 0, 0, 0]])[0]   # x = -1, exponent 1 (x 2^1)
    assert np.allclose(r[0], [-2 * one, 0, 0]), r
    q = _axis_angle_quat(np.array([0.0, 0.0, np.pi]))
    assert np.allclose(q, [0, 0, 1, 0], atol=1e-12), q
    print('g2a ok')
