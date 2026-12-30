#!/usr/bin/env python3
"""test_music_merge.py DISC0/PSP_GAME/USRDIR/DATA: runtime/ability_merge.cpp music_merge gives the tables tools/bgm_extra.py gives, and stops at 256 rows"""
import os
import subprocess
import sys
import tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'tools'))
import bgm_extra as be  # noqa: E402
import package_extract as pe  # noqa: E402

data = sys.argv[1]
pk = pe.Package(data) if hasattr(pe, 'Package') else pe.open_package(data)
unpack, _ = be.mpk()
main, lang = bytes(pk.read(be.MAIN)), bytes(pk.read(be.LANG % 'en'))
with tempfile.TemporaryDirectory() as t:
    p = lambda n: os.path.join(t, n)
    subprocess.run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-o', p('cli'), HERE + '/music_merge_cli.cpp', HERE + '/../runtime/ability_merge.cpp'], check=True)
    open(p('m'), 'wb').write(main)
    open(p('l'), 'wb').write(lang)

    def cpp(lines):
        open(p('a'), 'w', encoding='utf-8').write('\n'.join(lines))
        out = subprocess.run([p('cli'), p('m'), p('l'), p('a'), p('om'), p('ol')], check=True, capture_output=True, text=True).stdout
        return out, open(p('om'), 'rb').read(), open(p('ol'), 'rb').read()

    member = lambda b, n: next(bytes(e[2]) for e in unpack(b)[1] if e[0] == n)
    rows = [be.bent_parse(member(main, 'bgm_entry.bin'))[1]]
    first = max(int.from_bytes(e[:2], 'little') for e in rows[0]) + 1
    names = ['FFVII - Let the Battles Begin! (NT)', 'FFXV - Apocalypsis Noctis é']
    out, cm, cl = cpp(['# tracks', '%d NT1.AT3 63 1 %s' % (first, names[0]), 'broken line', '%d NT2.AT3 70 1 %s' % (first + 1, names[1])])
    pm, pl = be.apply(main, {'en': lang}, [dict(file='NT%d.AT3' % (i + 1), vol=v, cat=1, flags=1, name=n) for i, (v, n) in enumerate(zip((63, 70), names))], log=lambda *_: None)
    assert '2 added' in out and 'broken line' in out, out
    assert member(cm, 'bgm_entry.bin') == member(pm, 'bgm_entry.bin')
    assert member(cl, 'bgm_name.bin') == member(pl['en'], 'bgm_name.bin')
    for a, b in ((cm, main), (cl, lang)):   # nothing else changed
        assert [(e[0], bytes(e[2])) for e in unpack(a)[1] if not e[0].startswith('bgm_')] == [(e[0], bytes(e[2])) for e in unpack(b)[1] if not e[0].startswith('bgm_')]
    out, cm, _ = cpp(['%d NT1.AT3 63 1:0 FFI - x' % first, '%d NT2.AT3 63 1 y' % (first + 1), '%d NT3.AT3 63 1:999 z' % (first + 2), '%d NT4.AT3 63 1: q' % (first + 3)])
    got = {int.from_bytes(e[:2], 'little'): bytes(e) for e in be.bent_parse(member(cm, 'bgm_entry.bin'))[1]}
    assert got[first][16:28] == got[0][16:28] != bytes(12) and got[first + 1][16:28] == got[first + 2][16:28] == bytes(12)      # drawn where the disc's track 0 is; never; no such track
    assert first + 3 not in got and 'bad line' in out
    out, cm, _ = cpp(['%d F%d.AT3 63 1 x' % (first + i, i) for i in range(140)])
    n = len(be.bent_parse(member(cm, 'bgm_entry.bin'))[1])
    assert n == 256 and '%d added' % (256 - len(rows[0])) in out, (n, out[-200:])
print('ok')
