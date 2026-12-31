"""Koei Tecmo G1T texture sets (Dissidia NT PC, version 0600) -> RGBA arrays (mip 0).

Formats used by NT's characters and weapons: 0x59 = BC1 (DXT1), 0x5B = BC3 (DXT5). Decoded by Pillow's DDS reader
(wrapped in a DDS header). Some effect pictures are 0x01: 4 bytes a texel, blue first (their bump maps have the flat colour of the BC3 ones that way
round only). Other formats raise ValueError.
"""
import io
import struct

import numpy as np

FORMATS = {0x59: (b'DXT1', 8), 0x5B: (b'DXT5', 16)}


def _dds(fourcc, w, h, data):
    hdr = struct.pack('<4sIIIIIII44xII4s20xI16x', b'DDS ', 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, h, w, len(data), 0,
                      1, 32, 0x4, fourcc, 0x1000)
    return hdr + data


def entries(data):
    """-> [(index, format, width, height, offset of mip 0)]"""
    magic, ver, size, toff, n = struct.unpack_from('<4s4sIII', data)
    if magic != b'GT1G':
        raise ValueError('not a G1T texture set')
    offs = struct.unpack_from('<%dI' % n, data, toff)
    out = []
    for i, o in enumerate(offs):
        p = toff + o
        fmt, dxdy, ext = data[p + 1], data[p + 2], data[p + 7]
        w, h = 1 << (dxdy & 15), 1 << (dxdy >> 4)
        p += 8
        if ext:
            p += struct.unpack_from('<I', data, p)[0]
        out.append((i, fmt, w, h, p))
    return out


def count(data):
    return struct.unpack_from('<I', data, 16)[0]


def decode(data, index):
    """texture `index` of a G1T -> uint8 array (h, w, 4), row 0 = top"""
    from PIL import Image
    for i, fmt, w, h, p in entries(data):
        if i != index:
            continue
        if fmt == 0x01:
            return np.frombuffer(data, np.uint8, w * h * 4, p).reshape(h, w, 4)[..., [2, 1, 0, 3]]
        if fmt not in FORMATS:
            raise ValueError('G1T texture %d: format 0x%02x not supported' % (i, fmt))
        cc, bs = FORMATS[fmt]
        n0 = max(1, w // 4) * max(1, h // 4) * bs
        im = Image.open(io.BytesIO(_dds(cc, w, h, data[p:p + n0])))
        return np.array(im.convert('RGBA'))
    raise IndexError(index)
