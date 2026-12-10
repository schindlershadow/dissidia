#!/usr/bin/env python3
"""fn_view.py ADDR [ADDR...] [--gen DIR] [--calls]
Compact pseudo-C view of a generated recompiled function (reading aid only).
Strips labels/tracing, folds `r[x]` to register names, shows loads/stores as [reg+off],
calls as `call FUN_xxx(a0..a3)`.  Default gen dir: $DISSIDIA_GEN or ~/dissidia/work_tsgen6/output/generated.
"""
import os, re, sys, glob
REG = "zr at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra".split()
def rn(m): return REG[int(m.group(1))]
def clean(l):
    l = l.strip()
    l = re.sub(r'\(int32_t\)|\(uint32_t\)|\(uint8_t\)|\(int8_t\)|\(int16_t\)|\(uint16_t\)', '', l)
    l = re.sub(r'ctx->r\[(\d+)\]', rn, l)
    l = re.sub(r'ctx->fi\[(\d+)\]', r'f\1', l)
    l = re.sub(r'ctx->f\[(\d+)\]', r'F\1', l)
    l = re.sub(r'MEM_(W|H|B|HU|BU)\(rdram, ([^)]*?)(?: \+ (-?\d+))?\)', lambda m: f"{m.group(1).lower()}[{m.group(2)}{('%+d'%int(m.group(3))) if m.group(3) else ''}]", l)
    l = re.sub(r'MEM_(W|H|B)_WRITE\(rdram, ([^,]*?)(?: \+ (-?\d+))?, (.*)\);', lambda m: f"{m.group(1).lower()}[{m.group(2)}{('%+d'%int(m.group(3))) if m.group(3) else ''}] = {m.group(4)};", l)
    l = re.sub(r'RECOMP_LOOKUP\((0x[0-9A-Fa-f]+)\)\(rdram, ctx\);', r'call FUN_\1(a0,a1,a2,a3) -> v0', l)
    return l
_IDX = {}
def find(addr, gen):
    a = int(addr, 16); tag = "/* 0x%08X */" % a
    files = sorted(glob.glob(gen + '/*.cpp'))
    for f in files:
        t = open(f, errors='replace').read()
        i = t.find(tag)
        if i < 0: continue
        s = t.rfind('RECOMP_FUNC', 0, i); e = t.find('\nRECOMP_FUNC', i)
        return t[s:e if e > 0 else len(t)]
def main():
    args = sys.argv[1:]; gen = os.environ.get('DISSIDIA_GEN', os.path.expanduser('~/dissidia/work_tsgen6/output/generated'))
    if '--gen' in args: i = args.index('--gen'); gen = args[i+1]; del args[i:i+2]
    callsonly = '--calls' in args; args = [a for a in args if a != '--calls']
    for a in args:
        src = find(a, gen)
        if not src: print("// not found", a); continue
        print("//", "=" * 60)
        out = []
        for ln in src.splitlines():
            s = ln.strip()
            if not s or s.startswith('psp_trace') or s in ('{', '}') or s.startswith('RECOMP_FUNC'):
                if s.startswith('RECOMP_FUNC'): out.append("// " + s.split('{')[0])
                continue
            m = re.match(r'L_([0-9A-F]+):$', s)
            if m: out.append(f"@{m.group(1)}"); continue
            if re.search(r'ctx->r\[31\] = .*0x[0-9A-F]+u\)', s) and 'RECOMP' not in s: continue
            out.append("    " + clean(s))
        targets = set(re.findall(r'goto L_([0-9A-F]+)', '\n'.join(out)))
        out = [o for o in out if not (o.startswith('@') and o[1:] not in targets)]
        out = [o.replace('goto L_', 'goto ') for o in out]
        out = [o.replace('(0 | ', '(').replace('call FUN_0x', 'call FUN_') for o in out]
        if callsonly:
            print('\n'.join(sorted(set(re.findall(r'FUN_[0-9A-Fa-f]{8}', '\n'.join(out))))))
        else: print('\n'.join(out))
main()
