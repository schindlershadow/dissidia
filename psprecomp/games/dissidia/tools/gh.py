#!/usr/bin/env python3
"""gh.py ADDR [ADDR..] | gh.py -g REGEX   print Ghidra-decompiled functions from $DISSIDIA_GHIDRA_OUT (default ~/dissidia/ghidra_out).
-g greps the whole export and lists matching function addresses (use to find who touches an offset/global, e.g. -g 'iRam089d6a10 \\+ 0x4c')."""
import os, re, sys, glob
D = os.environ.get('DISSIDIA_GHIDRA_OUT', os.path.expanduser('~/dissidia/ghidra_out'))
def funcs(path):
    t = open(path, errors='replace').read()
    parts = re.split(r'(?m)^// ===== ', t)
    for p in parts[1:]:
        yield int(p[:8], 16), '// ===== ' + p
def get(a):
    b = a & ~0xFFFF
    for ad, txt in funcs('%s/%08x.c' % (D, b)):
        if ad == a: return txt
if __name__ == '__main__':
    if sys.argv[1] == '-g':
        rx = re.compile(sys.argv[2])
        for f in sorted(glob.glob(D + '/*.c')):
            for ad, txt in funcs(f):
                n = len(rx.findall(txt))
                if n: print('%08X  %d hit(s)' % (ad, n))
    else:
        for x in sys.argv[1:]:
            a = int(x.replace('FUN_', '').replace('0x', ''), 16)
            print(get(a) or '// not found %08X' % a)
