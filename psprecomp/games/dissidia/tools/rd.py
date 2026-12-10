#!/usr/bin/env python3
"""rd.py ADDR [COUNT] [w|h|b|s|p]   read static data from the decrypted EBOOT ELF (default 1 word). p = pointer table (+ names it reads as string).
Env DISSIDIA_ELF overrides ~/dissidia/work_tsgen6/EBOOT.dec.elf."""
import os, struct, sys
ELF = os.environ.get('DISSIDIA_ELF', os.path.expanduser('~/dissidia/work_tsgen6/EBOOT.dec.elf'))
d = open(ELF, 'rb').read()
phoff, = struct.unpack_from('<I', d, 0x1C); phentsize, phnum = struct.unpack_from('<HH', d, 0x2A)
segs = []
for i in range(phnum):
    t, off, va, pa, fsz, msz, fl, al = struct.unpack_from('<8I', d, phoff + i * phentsize)
    if t == 1: segs.append((va, off, fsz, msz))
def rb(a, n):
    for va, off, fsz, msz in segs:
        if va <= a < va + msz:
            o = a - va
            return d[off + o: off + min(o + n, fsz)] if o < fsz else b'\0' * n
    return None
def cstr(a):
    b = rb(a, 80)
    return b.split(b'\0')[0].decode('latin1') if b else None
if __name__ == '__main__':
    a = int(sys.argv[1], 16); n = int(sys.argv[2]) if len(sys.argv) > 2 else 1; k = sys.argv[3] if len(sys.argv) > 3 else 'w'
    if k == 's': print(cstr(a)); sys.exit()
    sz = {'w': 4, 'p': 4, 'h': 2, 'b': 1}[k]; fmt = {'w': '<I', 'p': '<I', 'h': '<H', 'b': '<B'}[k]
    for i in range(n):
        v, = struct.unpack(fmt, rb(a + i * sz, sz)); s = ''
        if k == 'p': s = '  ' + repr(cstr(v)) if cstr(v) and cstr(v).isprintable() and len(cstr(v)) > 2 else ''
        print('%08X: %0*X%s' % (a + i * sz, sz * 2, v, s))
