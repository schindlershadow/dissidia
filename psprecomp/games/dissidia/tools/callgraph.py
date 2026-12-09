#!/usr/bin/env python3
"""callgraph.py build|callers ADDR|callees ADDR|tree ADDR [depth]  - static call graph of the generated code (direct calls only).
Index cached in $DISSIDIA_CG (default /tmp/dissidia_cg.json)."""
import os, re, sys, glob, json
GEN = os.environ.get('DISSIDIA_GEN', os.path.expanduser('~/dissidia/work_tsgen6/output/generated'))
CG = os.environ.get('DISSIDIA_CG', '/tmp/dissidia_cg.json')
def build():
    g = {}; size = {}
    for f in sorted(glob.glob(GEN + '/*.cpp')):
        cur = None; n = 0
        for ln in open(f, errors='replace'):
            m = re.match(r'RECOMP_FUNC void FUN_[0-9a-f]+\(.*/\* 0x([0-9A-F]{8}) \*/', ln)
            if m: cur = m.group(1); g[cur] = set(); n = 0; continue
            if cur:
                for c in re.findall(r'RECOMP_LOOKUP\(0x([0-9A-Fa-f]{8})\)', ln): g[cur].add(c.upper())
    json.dump({k: sorted(v) for k, v in g.items()}, open(CG, 'w'))
def load(): return json.load(open(CG))
def norm(a): return a.lower().replace('0x', '').replace('fun_', '').upper().zfill(8)
if __name__ == '__main__':
    c = sys.argv[1]
    if c == 'build': build(); print('ok'); sys.exit()
    g = load(); a = norm(sys.argv[2])
    if c == 'callees': print(' '.join(g.get(a, [])))
    elif c == 'callers': print(' '.join(k for k, v in g.items() if a in v))
    elif c == 'tree':
        d = int(sys.argv[3]) if len(sys.argv) > 3 else 2; seen = set()
        def t(x, l):
            print('  ' * l + x + ('' if x in g else ' (ext)'))
            if l >= d or x in seen: return
            seen.add(x)
            for y in g.get(x, []): t(y, l + 1)
        t(a, 0)
