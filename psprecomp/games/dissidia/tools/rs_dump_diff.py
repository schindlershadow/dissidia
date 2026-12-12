#!/usr/bin/env python3
"""Compare a resync's host snapshot with the guest's patched memory of the same frame (PSPRECOMP_ROLLBACK_RS_DUMP=<dir>).

  rs_dump_diff.py <dir> [frame] [--words N]

Lists the 64-byte lines that still differ after the patch, grouped by why the resync left them (the guest's categories:
noise line, foreign, asset, presentation, stack / GE list, checked structure, written in the fight, learned by-design words),
and per 64 KB block, plus up to N differing words (pointer words marked). Pages only one copy holds hot are counted.
"""
import os, re, struct, sys
from collections import Counter, defaultdict

CAT = [(1, 'noise'), (2, 'foreign'), (4, 'asset'), (8, 'pres'), (16, 'stack/gelist'), (32, 'struct'), (64, 'written'), (128, 'bdwords')]


def load(path):
    out = {}
    with open(path, 'rb') as f:
        data = f.read()
    rec = 4 + 4096 + 64
    for i in range(0, len(data) - rec + 1, rec):
        pg = struct.unpack_from('<I', data, i)[0]
        out[pg] = (data[i + 4:i + 4 + 4096], data[i + 4 + 4096:i + rec])
    return out


def is_ptr(w):
    return 0x08800000 <= w < 0x10000000


def cats(c):
    return '+'.join(n for b, n in CAT if c & b) or 'plain'


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    nwords = 40
    if '--words' in sys.argv:
        nwords = int(sys.argv[sys.argv.index('--words') + 1])
    d = args[0]
    frames = sorted({int(m.group(1)) for f in os.listdir(d) for m in [re.match(r'rsdump_guest_(\d+)\.bin', f)] if m})
    if len(args) > 1:
        frames = [int(args[1])]
    for fr in frames:
        hp, gp = os.path.join(d, f'rsdump_host_{fr}.bin'), os.path.join(d, f'rsdump_guest_{fr}.bin')
        if not os.path.exists(hp):
            print(f'frame {fr}: no host dump'); continue
        h, g = load(hp), load(gp)
        only_h = set(h) - set(g); only_g = set(g) - set(h)
        bycat = Counter(); byblk = Counter(); words = []
        ptr_only = 0
        for pg in sorted(set(h) & set(g)):
            hm, hc = h[pg]; gm, gc = g[pg]
            if hm == gm:
                continue
            for l in range(64):
                a, b = hm[l * 64:(l + 1) * 64], gm[l * 64:(l + 1) * 64]
                if a == b:
                    continue
                addr = 0x08000000 + (pg * 64 + l) * 64
                c = gc[l]
                hw = struct.unpack('<16I', a); gw = struct.unpack('<16I', b)
                diffs = [(k, hw[k], gw[k]) for k in range(16) if hw[k] != gw[k]]
                allptr = all(is_ptr(x) or is_ptr(y) for _, x, y in diffs)
                if allptr:
                    ptr_only += 1
                key = 'g:' + cats(c) + ' h:' + cats(hc[l]) + (' ptr-only' if allptr else '')
                bycat[key] += 1
                byblk[(addr >> 16, key)] += 1
                for k, x, y in diffs:
                    words.append((addr + 4 * k, y, x, key, is_ptr(x) or is_ptr(y)))
        print(f'== frame {fr}: {sum(bycat.values())} lines differ after the patch ({ptr_only} pointer-only); pages hot on the host only {len(only_h)}, guest only {len(only_g)}')
        for k, v in bycat.most_common():
            print(f'   {v:6d}  {k}')
        print('   by 64 KB block:')
        for (blk, k), v in sorted(byblk.items(), key=lambda t: -t[1])[:25]:
            print(f'     {blk << 16:08X}  {v:5d}  {k}')
        sw = [w for w in words if 'g:' in w[3] and 'struct' in w[3].split(' h:')[0]]
        print(f'   checked-structure words still differing (incl. pointers): {len(sw)}')
        for a, y, x, k, p in sw[:60]:
            print(f'     {a:08X}  {y:08X} -> {x:08X}  {"ptr" if p else ""}')
        shown = [w for w in words if not w[4] and 'noise' not in w[3] and 'foreign' not in w[3]][:nwords]
        print('   words (non-pointer, not noise / foreign): guest -> host')
        for a, y, x, k, p in shown:
            print(f'     {a:08X}  {y:08X} -> {x:08X}  [{k}]')


if __name__ == '__main__':
    main()
