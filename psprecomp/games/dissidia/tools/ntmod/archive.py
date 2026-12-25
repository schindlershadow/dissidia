"""Dissidia NT (PC Free Edition) file system.

The game keeps its files as COMMON/<sha256>: XOR-obfuscated with a key derived from the file's decompressed size, then
stored as deflate chunks of 0x8000 bytes. The index (COMMON/dafb4dd6...) lists every file with its original path,
sizes and flags. Scheme and key table from Cethleann's "Yshtola" support (neptuwunium/Cethleann, MIT licence,
Copyright (c) 2019 HealingBrew).

    nt = NTArchive('<steam>/DISSIDIA FINAL FANTASY NT Free Edition')
    data = nt.read('character/p_tht100_1p1c/p_tht100_1p1c.gmpk')
    for kind, blob in gmpk_split(data): ...      # ('g1m', bytes), ('g1t', bytes)
"""
import os
import struct
import zlib

import numpy as np

# Cethleann YshtolaDissidiaSettings.XorTruth (Dissidia NT PC)
_TRUTH = (b'ahcTaNwLcATREpxtZEXM8n2uuOn44R3QjvCqXKYfrhaee6svbPvfhxjqCBt2ZQ8nX6TxSt4l9IMpOj1lAeATjpDtcGPQDnqn'
          b'2wZRJ6qkwWoVy2kk8IxM7861NQ6zeMA7zOrdxunA07BshCT2rB7WyTU6D7Qu3fzciFahnemYvHcloUZDe8oEzwIiPzrPrqWJ'
          b'CDVDnv13QCI0ieqrDuUU65C5o7RcBXoL5yugOsAYBlgpLohOw0nuc0mlt86c2TqQ6F44mGeLzUjCsihAANjkX71U6zmiaSjT'
          b'uGM4FXiKg1iOrdh9wbq6Yc4T1HjV1jV2grl82axAqEUNgXQLOcQvJQzqLzIdUgFH7oy01EC3bZ63R3Q1JqrywTQUmIzV3m3B')
_MULT, _DIV = 0x69, 0xB
ENCRYPTED, COMPRESSED = 0x80000000, 0x40000000
INDEX_PREFIX = 'dafb4dd6'


def xor_key(length):
    mag = (length * _MULT // _DIV) & 0xFFFFFFFFFFFFFFFF
    b = bytes(x for x in struct.pack('<Q', mag) if x != 0)[::-1]
    if len(b) > 4:
        raise ValueError('file too large for the NT key scheme')
    n = len(_TRUTH) if len(b) == 4 else len(_TRUTH) * len(b)
    return bytes(_TRUTH[i % len(_TRUTH)] ^ b[i % len(b)] for i in range(n))


def crypt(data, key):
    """XOR with the key, except bytes that are 0 or equal to the key byte (they are stored as is)"""
    a = np.frombuffer(data, np.uint8)
    k = np.frombuffer(key, np.uint8)
    kk = np.resize(k, len(a))
    keep = (a == 0) | (a == kk)
    return np.where(keep, a, a ^ kk).astype(np.uint8).tobytes()


def decompress(data, size):
    out = bytearray()
    pos = 0
    while pos < len(data) and len(out) < size:
        n = struct.unpack_from('<I', data, pos)[0]
        pos += 4
        cursor = pos
        if n <= 0x8000:
            out += data[pos:pos + n]
        else:
            n -= 0x8000
            out += zlib.decompressobj(-15).decompress(data[pos + 2:pos + n])
        pos = (cursor + n + 0xF) & ~0xF
    return bytes(out[:size])


def unpack(data, size, flags):
    if flags & ENCRYPTED:
        data = crypt(data, xor_key(size))
    if flags & COMPRESSED and len(data) > 4 and data[4] == 0x78:
        data = decompress(data, size)
    return data


def parse_index(raw):
    """the index file -> [{name (COMMON file), id, flags, dsize, csize, path (original)}]"""
    size = struct.unpack_from('<I', raw)[0]
    buf = unpack(raw[4:], size, ENCRYPTED | COMPRESSED)
    if buf[:4] == b'RESP' or struct.unpack_from('<i', buf)[0] != 0x10:
        raise ValueError('unknown NT index layout (expected the PC IDTable)')
    # IDTable: header {offset, count, ...}; 32-byte entries {name off, original path off, flags, id, csize, dsize, 0, 0};
    # strings at header.offset + off
    off, count = struct.unpack_from('<ii', buf)
    s = lambda o: buf[off + o:buf.index(b'\0', off + o)].decode('ascii', 'replace')
    out = []
    for i in range(count):
        p, op, flags, eid, csize, dsize, _, _ = struct.unpack_from('<iiIIIIII', buf, off + i * 32)
        out.append({'name': s(p), 'id': eid, 'flags': flags, 'dsize': dsize, 'csize': csize, 'path': s(op)})
    return out


class NTArchive:
    """An NT install (the folder holding COMMON/), or a folder with just the files a build needs (same names)."""

    def __init__(self, root):
        self.root = root
        common = os.path.join(root, 'COMMON') if os.path.isdir(os.path.join(root, 'COMMON')) else root
        self.common = common
        idx = next((f for f in os.listdir(common) if f.startswith(INDEX_PREFIX)), None)
        if idx is None:
            raise FileNotFoundError('no Dissidia NT index (COMMON/%s...) in %s' % (INDEX_PREFIX, root))
        with open(os.path.join(common, idx), 'rb') as f:
            raw = f.read()
        try:
            self.entries = parse_index(raw)
        except (zlib.error, struct.error, IndexError, ValueError) as e:
            raise OSError('Dissidia NT file damaged: the index (%s)' % e) from None
        self.by_path = {e['path']: e for e in self.entries}

    def has(self, path):
        """listed in the index (a listed file that is not on the disk is an error: read)"""
        return path in self.by_path

    def file_of(self, path):
        """the COMMON file holding an original path (to copy just what a build needs)"""
        return os.path.join(self.common, os.path.basename(self.by_path[path]['name']))

    def index_file(self):
        return os.path.join(self.common, next(f for f in os.listdir(self.common) if f.startswith(INDEX_PREFIX)))

    def read(self, path):
        e = self.by_path.get(path)
        if e is None:
            raise KeyError('not in the NT index: %s' % path)
        try:
            with open(self.file_of(path), 'rb') as f:
                raw = f.read()
        except FileNotFoundError:
            raise FileNotFoundError('Dissidia NT file missing: %s (%s)' % (path, e['name'])) from None
        if len(raw) != e['csize']:                          # an install that Steam has not finished
            raise OSError('Dissidia NT file damaged: %s (%s: %d of %d bytes)' % (path, e['name'], len(raw), e['csize']))
        try:
            data = unpack(raw, e['dsize'], e['flags'])
        except (zlib.error, struct.error):
            data = b''
        if len(data) != e['dsize']:                         # right length, wrong content
            raise OSError('Dissidia NT file damaged: %s (%s)' % (path, e['name']))
        return data


def gmpk_split(data):
    """a GMPK package -> [(kind, bytes)] for the G1M models and G1T texture sets in it, in file order. Each chunk
    starts with its magic, a version and its total size, so they are cut out by those headers."""
    out = []
    for magic, kind in ((b'_M1G', 'g1m'), (b'GT1G', 'g1t')):
        i = 0
        while True:
            i = data.find(magic, i)
            if i < 0:
                break
            n = struct.unpack_from('<I', data, i + 8)[0]
            if 16 <= n <= len(data) - i:
                out.append((i, kind, data[i:i + n]))
                i += n
            else:
                i += 4
    out.sort()
    return [(k, b) for _, k, b in out]
