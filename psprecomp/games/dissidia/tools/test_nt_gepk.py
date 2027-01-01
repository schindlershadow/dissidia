#!/usr/bin/env python3
"""ntmod/gepk.py on a made-up effect package: read right, and every damaged or cut one is a ValueError. No NT files needed."""
import os
import random
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import gepk  # noqa: E402


def text(s):
    return bytes([len(s)]) + s.encode()


def effect(which, picture, slots=354):
    """one G1FX with one node that draws a mesh"""
    head, node = b'XF1G5200' + bytes(0x38), bytearray(0x300)
    struct.pack_into('<7i', node, 0, len(node), 7, slots, 1, 1, 0x2a0 - 20, 0)
    struct.pack_into('<2H3I', node, 0x240, 1, len(which), 28, 24 + 4 * len(which), 0)
    struct.pack_into('<%dI' % len(which), node, 0x248 + 24 + 4 * len(which), *which)
    struct.pack_into('<2I', node, 0x2a0, 336, 0x70006)
    struct.pack_into('<2HI4H4B3f', node, 0x2c0, 6, 64, 128, 1, 0x82, picture, 0x4010, 10, 20, 30, 40, 1, 2, 3)
    return head + bytes(node)


def sprite(kind, picture, cells=(), size=(50, 70)):
    """the look of one card (kind 0) or streak (2), with its film"""
    look = bytearray(0x50)
    struct.pack_into('<2I', look, 0, 0x50 if cells else 0, 0x70000 | kind)
    struct.pack_into('<4H4B3f', look, 0x28, 1, 0x13, picture, 0x4011, 10, 20, 30, 40, *size, 64)
    return bytes(look) + (struct.pack('<2ifI', 2, 0, 32, len(cells)) + b''.join(struct.pack('<4f', *c) for c in cells) if cells else b'')


def meshes(old=False):
    """two buffers (position, colour, uv; the second with wide indices), three meshes: a square, the same square again, a triangle"""
    def buffer(points, index, wide):
        v = b''.join(struct.pack('<4e4B2e', *p, 1, 255, 0, 0, 128, p[0], p[1]) for p in points)
        return struct.pack('<I12H4I', 3, 1, 0, 11, 0, 1, 8, 13, 10, 1, 12, 10, 5, len(points), 16, len(index), wide) + v + struct.pack('<%d%s' % (len(index), 'HI'[wide - 1]), *index)
    square = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)]
    b = buffer(square + square, [0, 1, 2, 3, 4, 5, 6, 7, 7], 1) + buffer(square[:3], [0, 1, 2], 2)
    rows = [(0, 4, 0, 4, 0, 4), (0, 4, 4, 4, 4, 5), (1, 4, 0, 3, 0, 3)]
    return struct.pack('<4sIIHH', b'ME1G', 0 if old else 0x30303031, 17, 2, 3) + b + b''.join(struct.pack('<2I4H' if old else '<6I', *r) for r in rows) + bytes(60)


def package(parts, names):
    pairs, pool = [], b''
    for start, end in names:
        pairs.append((4 * len(names) + len(pool) + len(text(start)), 4 * len(names) + len(pool)))
        pool += text(start) + text(end)
    n = len(parts)
    table = b'\x06e_testxx'[:7] + b'1DIN' + struct.pack('<3I', 0, len(names), 0) + bytes(8 * len(names)) + b''.join(struct.pack('<2H', *p) for p in pairs) + pool
    at, offsets, body = 48 + 8 * n + len(table), [], b''
    for p in parts:
        offsets.append(at + len(body))
        body += p
    head = struct.pack('<4s11I', b'GEPK', 0, 0x1010000, 48, at + len(body), n, n, 0, 48, 48 + 4 * n, 48 + 8 * n, 0)
    return head + struct.pack('<%dI' % n, *offsets) + struct.pack('<%dI' % n, *map(len, parts)) + table + body


def read(data):
    p = gepk.parts(data)
    return gepk.names(data), gepk.meshes(p[0]), [gepk.draws(q) for q in p[2:]], [gepk.sprites(q) for q in p[2:]]


def main():
    good = package([meshes(), b'GT1G' + bytes(12), effect([2], 5) + sprite(0, 68, [(0, 0, .5, 1), (.5, 0, 1, 1)]) + sprite(2, 9) + sprite(0, 3, size=(0, 0)), effect([0, 1], 7, 352)], [('e_test_', '00_shoot'), ('e_test_', '01_bullet')])
    names, m, d, s = read(good)
    assert names == ['e_test_00_shoot', 'e_test_01_bullet'], names
    assert [len(x.triangles) for x in m] == [2, 2, 1], [x.triangles for x in m]
    assert m[1].triangles.max() == 3 and (m[1].fields[gepk.POSITION][3] == [1, 1, 0, 1]).all()
    assert (m[0].fields[gepk.COLOUR][0] == [255, 0, 0, 128]).all() and (m[0].fields[gepk.UV][1] == [1, 0]).all()
    a, b, c = m[0].triangles[1]
    assert (a, b, c) == (3, 2, 1), 'the second triangle of a strip is wound the other way'
    assert d[0] == [gepk.Draw((2,), 5, 1, 0x82, (10, 20, 30, 40), (1.0, 2.0, 3.0))], d[0]
    assert d[1][0].meshes == (0, 1) and d[1][0].picture == 7
    assert s == [[gepk.Sprite(False, 68, 1, (10, 20, 30, 40), (50, 70), 32, ((0, 0, .5, 1), (.5, 0, 1, 1))), gepk.Sprite(True, 9, 1, (10, 20, 30, 40), (50, 70), 0, ((0, 0, 1, 1),))], []], s
    assert [len(x.triangles) for x in gepk.meshes(meshes(old=True))] == [2, 2, 1]

    for cut in range(0, len(good), 7):
        try:
            read(good[:cut])
        except ValueError:
            continue
        raise AssertionError('a file cut at %d of %d bytes was taken' % (cut, len(good)))
    rnd = random.Random(1)
    for _ in range(4000):                                       # any other error than ValueError ends the test
        bad = bytearray(good)
        for _ in range(rnd.choice((1, 1, 4))):
            bad[rnd.randrange(len(bad))] = rnd.choice((0, 1, 127, 128, 255, rnd.randrange(256)))
        try:
            read(bytes(bad))
        except ValueError:
            pass
    print('ok')


if __name__ == '__main__':
    main()
