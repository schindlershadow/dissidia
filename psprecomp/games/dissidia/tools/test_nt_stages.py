#!/usr/bin/env python3
"""ntmod/stages.py, ntmod/skies.py and `nt_mod.py stages` without NT: the tables, the picture sums, where 012's pictures come from, and what the command leaves alone."""
import contextlib
import io
import os
import sys
import tempfile
import types

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nt_mod
import pydeps
from ntmod import skies, stages

rng = np.random.default_rng(1)

# the tables: every picture once in its stage, every material known, the stage file's sum for every sky
for stage, d in stages.TABLE.items():
    ids = [i for v in d.values() for i in v.split()]
    assert len(ids) == len(set(ids)) and all(len(i) == 16 and int(i, 16) for i in ids), stage
    assert all(m.rstrip('!') in stages.MATERIALS for m in d), stage
assert {m for m, *_ in stages.MOON.values()} <= set(stages.MATERIALS) and stages.BARE | stages.TURNED <= set(stages.MATERIALS)
assert set(skies.STAGES) == set(skies.FILES) and all(len(x) == 64 for x in skies.FILES.values())
assert len(skies.LINE) == len(skies.RING) == 4 and set(skies.PANELS) == set(range(17))

# a surface: 012's colours and mean light, NT's structure; what is clear keeps its colour
im = np.zeros((64, 64, 4), np.uint8)
im[..., :3], im[..., 3] = (120, 90, 70), 255
im[32:] = 20, 200, 40, 0
im = Image.fromarray(im)
log = stages.structure(rng.integers(60, 200, (256, 256, 4)).astype(np.uint8), .1, 40, 1)
new = stages.surface(im, 'fiv00', 'stone', log)
old = stages.enlarge(im, (1024, 1024))
assert new.shape == (1024, 1024, 4) and abs(new[..., :3].mean((0, 1)) - old[..., :3].mean((0, 1))).max() < .01 and new[:400, :, 0].std() > .01
m = stages.moon(im, log, log, .55, 14, 'top')
assert np.allclose(m[600:, :, :3], old[600:, :, :3], atol=.01) and m[900, 5, 1] > .7                      # not black under the clear part
a, b = (np.asarray(stages.shape(im, stages.picture(new), bare)) for bare in (False, True))
assert a.shape == (64, 64, 3) and a[:30].std() < b[:30].std()                                        # the shape is 012's own; bare rock takes some of NT's

with tempfile.TemporaryDirectory() as t:
    # 012's picture: the pack in the work folder, else the download, else the disc's own, and then no more tries
    pack = os.path.join(t, 'mods', 'texpacks', 'recomp-hd')
    os.makedirs(pack)
    im.save(os.path.join(pack, 'aa.png'))
    asked = []

    def fetch(url):
        asked.append(url)
        if 'bb' in url:
            f = io.BytesIO()
            im.save(f, 'PNG')
            return f.getvalue()
        raise OSError('no network')
    base = stages.Base(t, None, fetch)
    base.own['x'] = {k: np.zeros((8, 8, 4), np.uint8) for k in ('cc', 'dd')}
    with contextlib.redirect_stdout(io.StringIO()):
        sizes = [base.image('x', k).size for k in ('aa', 'bb', 'cc', 'dd')]
    assert sizes == [(64, 64), (64, 64), (32, 32), (32, 32)] and len(asked) == 2 and base.small == {'cc', 'dd'}

    # a stage file of another edition is not touched
    try:
        skies.Sky('vni00', types.SimpleNamespace(read=lambda p: b'other'), None)
        raise SystemExit('taken')
    except ValueError:
        pass

    # the command, with makers of its own
    mods = os.path.join(t, 'mods')
    pydeps.require = lambda: None
    nt_mod.find_nt = lambda given: '/nt'
    fake = {'charmod': types.SimpleNamespace(Disc=lambda d: None), 'discdir': types.SimpleNamespace(disc_dir=lambda w: w)}
    sys.modules.update(fake)
    from ntmod import archive
    archive.NTArchive = lambda d: None
    fail = set()

    def maker(module, name):
        def write(nt, base, folder, source, progress):
            os.makedirs(folder)
            if name in fail:
                raise OSError('broken')
            progress(1)
            stages.write_mod(folder, name, module.VERSION, source, '')
            return 1
        module.write = write
    maker(stages, 'nt-stages')
    maker(skies, 'nt-sky')

    def run(*args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            assert nt_mod.main(['stages', '--work', t, *args]) == 0
        return out.getvalue()
    mod = lambda n: nt_mod.read_json(os.path.join(mods, n, 'mod.json'))
    run('--if-outdated')
    assert not mod('nt-stages')                                    # an update adds nothing where NT was never chosen
    said = run()
    assert mod('nt-stages')['source'] == mod('nt-sky')['source'] == 'Dissidia NT install (/nt)' and 'PROGRESS 100' in said and not os.path.exists(os.path.join(mods, '.ntsrc'))
    assert run().count('up to date') == 2
    # an older one is made again and stays switched off; one that fails stays as it was, and the other is made
    for n in ('nt-stages', 'nt-sky'):
        nt_mod.write_json(os.path.join(mods, n, 'mod.json'), {**mod(n), 'version': 1, 'enabled': False})
    fail.add('nt-stages')
    said = run()
    assert 'NOTE: NT stage surfaces were left out: broken' in said and mod('nt-stages')['version'] == 1
    assert mod('nt-sky')['version'] == skies.VERSION and mod('nt-sky')['enabled'] is False
    # the new one cannot be renamed into its place: the old one is back; also after a run that was killed there, or inside held()
    fail.clear()
    real = os.rename
    nt_mod.os.rename = lambda s, d: (_ for _ in ()).throw(PermissionError(13, 'in use')) if s.endswith('.ntsrc/nt-stages') else real(s, d)
    said = run()
    nt_mod.os.rename = real
    assert 'in use' in said and mod('nt-stages')['version'] == 1
    os.makedirs(os.path.join(mods, '.ntsrc', 'x')), real(os.path.join(mods, 'nt-stages'), os.path.join(mods, '.ntsrc', 'x', 'nt-stages.old'))
    nt_mod.drop(mods, 'nt-sky')
    assert mod('nt-stages')['version'] == 1 and not os.path.exists(os.path.join(mods, 'nt-sky')) and not os.path.exists(os.path.join(mods, '.ntsrc'))
    real(os.path.join(mods, 'nt-stages'), os.path.join(mods, 'nt-stages.moving'))
    nt_mod.clear_scratch(mods)
    assert mod('nt-stages')['version'] == 1
    # the run in a venv of its own is over (pydeps, Windows): nothing is said to be left out
    import pydeps
    have, pydeps.require = pydeps.require, lambda: sys.exit(0)
    try:
        run()
        raise AssertionError('went on')
    except SystemExit as e:
        assert e.code == 0
    pydeps.require = have
    # the sounds: a build that fails leaves the old ones, switched off as they were
    import types
    from ntmod import hits
    os.makedirs(os.path.join(mods, 'nt-hits'))
    nt_mod.write_json(os.path.join(mods, 'nt-hits', 'mod.json'), {'source': nt_mod.SOURCE, 'version': 1, 'enabled': False})
    a = types.SimpleNamespace(work=t, nt='/nt')
    good = hits.write

    def bad(nt, disc, folder, source):
        os.makedirs(folder)
        raise OSError('broken')
    hits.write = bad
    with contextlib.redirect_stdout(io.StringIO()) as out:
        nt_mod.write_sounds(a, 'nt-hits', 'hits', 'hits')
    assert 'broken' in out.getvalue() and mod('nt-hits') == {'source': nt_mod.SOURCE, 'version': 1, 'enabled': False}
    hits.write = lambda nt, disc, folder, source: os.makedirs(folder) or nt_mod.write_json(os.path.join(folder, 'mod.json'), {'source': source, 'version': hits.VERSION, 'enabled': True}) or 1
    with contextlib.redirect_stdout(io.StringIO()):
        nt_mod.write_sounds(a, 'nt-hits', 'hits', 'hits')
    assert mod('nt-hits')['version'] == hits.VERSION and mod('nt-hits')['enabled'] is False
    hits.write = good
    # a mod of the player's own under that name
    nt_mod.write_json(os.path.join(mods, 'nt-stages', 'mod.json'), {'name': 'mine'})
    fail.clear()
    run()
    run('--off')
    assert mod('nt-stages') == {'name': 'mine'} and not os.path.exists(os.path.join(mods, 'nt-sky'))
print('test_nt_stages: ok')
