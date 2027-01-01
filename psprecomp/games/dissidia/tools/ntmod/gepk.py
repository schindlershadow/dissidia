"""NT's effect packages (effect/e_<code>.gepk, rtm/<scene>/Event_<scene>.gepk): the names, the meshes and which mesh is drawn with which picture.
Layout found from the user's own files; docs/nt-models.md, "NT's effect packages", says what is known and what is guessed. Damaged data: ValueError.

    python3 -m ntmod.gepk NT_FOLDER effect/e_for200.gepk [WORD]      what the effects draw
"""
import struct
from dataclasses import dataclass

import numpy as np

POSITION, NORMAL, UV, TANGENT, COLOUR = 0, 3, 5, 6, 10             # what a vertex field is for
FIELD = {10: ('<f2', 2), 11: ('<f2', 4), 13: ('u1', 4)}            # how it is stored
MESH_NODE = 7                                                      # a node that draws a mesh (the other kinds draw flat cards and strips)


@dataclass
class Mesh:
    fields: dict             # {POSITION: (n, 4), COLOUR: (n, 4) 0..255, UV: (n, 2) ..}
    triangles: np.ndarray    # (m, 3)
    buffer: int


@dataclass
class Draw:
    meshes: tuple            # numbers in meshes(); of more than one, one is picked each time
    picture: int             # number in the package's G1T
    blend: int
    flags: int
    colour: tuple            # r, g, b, a 0..255
    size: tuple              # x, y, z


@dataclass
class Sprite:
    streak: bool             # drawn along the way it flies; not: a card that looks at the camera
    picture: int
    blend: int
    colour: tuple            # as in Draw
    size: tuple              # width, height in cm
    rate: float              # cells a second
    cells: tuple             # (left, top, right, bottom) 0..1 of the picture: one after the other they are a film


def _read(fmt, data, at, what):
    try:
        if at < 0:
            raise struct.error
        return struct.unpack_from(fmt, data, at)
    except struct.error:
        raise ValueError('NT effect package damaged: %s ends early' % what) from None


def parts(data):
    """-> its parts: the meshes (G1EM), the pictures (G1T), then one effect (G1FX) for each of names()"""
    magic, _, _, _, size, n, _, _, at, sizes, _ = _read('<4s10I', data, 0, 'the header')
    if magic != b'GEPK':
        raise ValueError('not an NT effect package')
    if size > len(data):
        raise ValueError('NT effect package damaged: %d of %d bytes' % (len(data), size))
    if n < 2:
        raise ValueError('NT effect package damaged: no meshes and pictures')
    out = []
    for i, (a, s) in enumerate(zip(_read('<%dI' % n, data, at, 'the list of parts'), _read('<%dI' % n, data, sizes, 'the list of parts'))):
        if a + s > len(data):
            raise ValueError('NT effect package damaged: part %d is outside the file' % i)
        out.append(data[a:a + s])
    return out


def names(data):
    """-> [name] of the effects, in the order of the parts from the third on"""
    k = data.find(b'1DIN', _read('<I', data, 40, 'the header')[0])
    if k < 0:
        raise ValueError('NT effect package damaged: no names')
    _, n, _ = _read('<3I', data, k + 4, 'the names')
    q = k + 16 + 8 * n

    def text(o):
        length = _read('<B', data, q + o, 'the names')[0]
        return _read('%ds' % length, data, q + o + 1, 'the names')[0].decode('latin1')
    pair = _read('<%dH' % (2 * n), data, q, 'the names')
    return [text(start) + text(end) for end, start in zip(pair[::2], pair[1::2])]


def _triangles(strip):
    t = np.stack([strip[:-2], strip[1:-1], strip[2:]], 1).astype(np.int64)
    t[1::2] = t[1::2, ::-1]                                       # (every other one is wound the other way)
    return t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]


def meshes(part):
    """the G1EM part -> [Mesh]"""
    magic, version, _, n, count = _read('<4sIIHH', part, 0, 'the meshes')
    if magic != b'ME1G':
        raise ValueError('no meshes (G1EM) in the NT effect package')
    at, buffers = 16, []
    for i in range(n):
        what = 'mesh buffer %d' % i
        k = _read('<I', part, at, what)[0]
        if not 0 < k < 17:
            raise ValueError('NT effect package damaged: %s has %d fields' % (what, k))
        layout = [_read('<4H', part, at + 4 + 8 * j, what) for j in range(k)]
        nv, stride, ni, wide = _read('<4I', part, at + 4 + 8 * k, what)
        at += 20 + 8 * k
        if wide not in (1, 2) or not stride or at + nv * stride + ni * 2 * wide > len(part):
            raise ValueError('NT effect package damaged: %s ends early' % what)
        raw, fields = np.frombuffer(part, 'u1', nv * stride, at).reshape(nv, stride), {}
        for _, off, kind, use in layout:
            if kind not in FIELD:
                raise ValueError('NT effect package: %s has a vertex field of the unknown kind %d' % (what, kind))
            t, c = FIELD[kind]
            width = np.dtype(t).itemsize * c
            if off + width > stride:
                raise ValueError('NT effect package damaged: %s has a field outside its vertices' % what)
            fields[use] = np.frombuffer(raw[:, off:off + width].tobytes(), t).reshape(nv, c)
        at += nv * stride
        buffers.append((nv, fields, np.frombuffer(part, '<u2' if wide == 1 else '<u4', ni, at)))
        at += ni * 2 * wide
    out, row = [], '<6I' if version else '<2I4H'                  # (a few scenes have an older kind of list)
    for i in range(count):
        b, kind, v0, nv, i0, ni = _read(row, part, at + struct.calcsize(row) * i, 'the list of meshes')
        if b >= n or kind != 4 or v0 + nv > buffers[b][0] or i0 + ni > len(buffers[b][2]):
            raise ValueError('NT effect package damaged: mesh %d is outside its buffer' % i)
        _, fields, index = buffers[b]
        t = _triangles(index[i0:i0 + ni].astype(np.int64)) - v0
        if len(t) and (t.min() < 0 or t.max() >= nv):
            raise ValueError('NT effect package damaged: mesh %d uses vertices it has not' % i)
        out.append(Mesh({u: a[v0:v0 + nv] for u, a in fields.items()}, t, b))
    return out


def draws(part):
    """a G1FX part -> [Draw], in file order. Only the nodes that draw a mesh, found by their head; the rest of the program is not read"""
    if part[:4] != b'XF1G':
        raise ValueError('not an NT effect (G1FX)')
    a, out = np.frombuffer(part, '<i4', len(part) // 4), []
    for i in np.flatnonzero((a[1:-7] == MESH_NODE) & ((a[2:-6] == 354) | (a[2:-6] == 352)) & (a[3:-5] == 1) & (a[4:-4] == 1)):
        look = int(4 * i + 20 + a[i + 5])                         # (counted from the place the number itself stands at)
        if _read('<2I', part, look, 'an effect')[1] != 0x70006:
            continue
        one = int(4 * i + 0x240)
        n = _read('<H', part, one + 2, 'an effect')[0]
        which = _read('<%dI' % n, part, one + 8 + _read('<I', part, one + 8, 'an effect')[0], 'an effect')
        blend, flags, picture, _ = _read('<4H', part, look + 0x28, 'an effect')
        out.append(Draw(which, picture, blend, flags, _read('<4B', part, look + 0x30, 'an effect'), _read('<3f', part, look + 0x34, 'an effect')))
    return out


def sprites(part):
    """a G1FX part -> [Sprite], in file order: its flames, sparks, flashes and streaks. How many of each fly, how fast and where to is not read. Those without size or light are left out"""
    if part[:4] != b'XF1G':
        raise ValueError('not an NT effect (G1FX)')
    a, out = np.frombuffer(part, '<u4', len(part) // 4), []
    for i in np.flatnonzero((a[1:] == 0x70000) | (a[1:] == 0x70002)):
        look = 4 * int(i)
        blend, _, picture, _ = _read('<4H', part, look + 0x28, 'an effect')
        colour, size = _read('<4B', part, look + 0x30, 'an effect'), _read('<2f', part, look + 0x34, 'an effect')
        if not (0 < min(size) and max(size) < 1e5 and colour[3]):
            continue
        rate, cells = 0., ((0., 0., 1., 1.),)
        if a[i + 1] == 0x70000 and a[i]:
            table = look + int(a[i])
            _, _, rate, n = _read('<2ifI', part, table, 'an effect')
            if not 0 < n < 1000:
                raise ValueError('NT effect package damaged: a film of %d pictures' % n)
            cells = tuple(_read('<4f', part, table + 16 + 16 * k, 'an effect') for k in range(n))
        out.append(Sprite(bool(a[i + 1] & 2), picture, blend, colour, size, rate, cells))
    return out


def main(nt, path, word=''):
    from .archive import NTArchive
    data = NTArchive(nt).read(path)
    p = parts(data)
    m = meshes(p[0])
    for i, name in enumerate(names(data)):
        for d in draws(p[2 + i]) if word in name else ():
            print('%-34s mesh %s (%s triangles) picture %3d blend %d flags %x colour %s size %s' % (
                name, '/'.join(map(str, d.meshes)), '/'.join(str(len(m[k].triangles)) for k in d.meshes), d.picture, d.blend, d.flags, d.colour,
                ' '.join('%g' % x for x in d.size)))
        for s in sprites(p[2 + i]) if word in name else ():
            print('%-34s %s picture %3d blend %d colour %s size %g %g cells %d' % (name, 'streak' if s.streak else 'card', s.picture, s.blend, s.colour, *s.size, len(s.cells)))


if __name__ == '__main__':
    import sys
    main(*sys.argv[1:])
