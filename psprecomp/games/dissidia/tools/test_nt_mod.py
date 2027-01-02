#!/usr/bin/env python3
"""nt_mod.py install / update / remove with a stand-in for the build: what is built, what is left alone, the shared lighting manifest."""
import collections
import contextlib
import io
import json
import os
import re
import struct
import sys
import tempfile
import types

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import nt_mod as N  # noqa: E402
import pydeps  # noqa: E402

sys.modules['pydeps'] = types.SimpleNamespace(require=lambda: None, gpu=lambda download=False: True, venv_dir=pydeps.venv_dir, libs_dir=pydeps.libs_dir)
N.free_memory = lambda: 64 << 30
card_gain = N.card_gain
N.speed_test, N.card_gain = lambda: N.SPEED * 1000, lambda: 20.0       # a slow computer: the card pays for one fighter already
N.DISK_BYTES = N.SCRATCH_BYTES = 0
ALL = sorted(N.RECIPE_FOLDERS)
assert len(ALL) == 28 and set(N.ADDED) == {'noctis'}
built, broken, cards, light = [], {}, [], []


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(data if isinstance(data, str) else json.dumps(data))


def fake_build(a, nt, recipe, out, on_progress, gpu=True, wide=1):
    wides[recipe] = wide
    on_progress(50)
    built.append(recipe)
    cards.append(gpu)
    if recipe in broken and (gpu or broken[recipe] != 'card'):
        return 1, [broken[recipe]]
    n = N.RECIPE_FOLDERS[recipe]
    if recipe in a.light:
        light.append(recipe)
        put(out + '/%s/mod.json' % n, {'installed_version': N.version(recipe), 'source': N.SOURCE + ' (x)', 'animations_only': True})
        put(out + '/%s/scenes/obj/a.gmo' % n, 'new')
        return 0, []
    put(out + '/%s/mod.json' % n, {'installed_version': N.version(recipe), 'source': N.SOURCE + ' (x)'})
    put(out + '/%s/install/obj/a.gmo' % n, 'new')
    put(out + '/%s/install/fx_shaders/manifest.json' % n, {'draws': [{'name': 'lit/%s/0' % n, 'frag': N.LIT_FRAG}]})
    put(out + '/%s/install/fx_shaders/%s' % (n, N.LIT_FRAG), 'shader')
    put(out + '/%s/install/fx_shaders/lit/%s/m.png' % (n, n), 'png')
    if recipe == 'lightning':
        put(out + '/%s-looks/mod.json' % n, {'kind': 'dlc'})
    return 0, []


wides = {}
real_build_one, N.build_one = N.build_one, fake_build
with tempfile.TemporaryDirectory(prefix='nt mod ') as t:
    nt, work = t + '/NT Free Edition', t + '/My Game'
    mods = work + '/mods'
    put(nt + '/COMMON/' + N.INDEX_PREFIX, '')
    has = lambda p: os.path.exists(os.path.join(mods, p))
    man = lambda: [d['name'] for d in json.load(open(mods + '/fx_shaders/manifest.json'))['draws']]
    marker = lambda: open(mods + '/.nt_models').read()

    def run(*args):
        built.clear(), light.clear()
        return N.main([args[0], '--work', work] + (['--nt', nt] if args[0] == 'install' else []) + list(args[1:]))

    # the player's own things, one of them named like ours
    put(mods + '/fx_shaders/manifest.json', {'version': 1, 'textures': {}, 'draws': [{'name': 'mine/0', 'frag': 'mine.frag'}]})
    put(mods + '/fan-nt/mod.json', {'name': 'fan'})
    # one fighter on its own, from an older version: an update rebuilds it, adds none, and the installer does not call it "all fighters"
    put(mods + '/cloud-nt/mod.json', {'installed_version': N.MOD_VERSION - 1, 'source': N.SOURCE, 'enabled': False})
    assert run('install', '--if-outdated') == 0 and built == ['cloud'] and not has('.nt_models')
    assert json.load(open(mods + '/cloud-nt/mod.json'))['enabled'] is False                    # still switched off
    assert run('install', '--if-outdated') == 0 and not built
    # all of them; one fails: the others are there, and the next run builds only that one
    broken['kefka'], broken['tifa'] = 'OSError: Dissidia NT file missing: x', 'card'         # Tifa: only with the graphics card
    assert run('install') == 1 and sorted(built + ['cloud']) == sorted(ALL + ['tifa']) and cards.count(False) == 1 and has('tifa-nt') and marker() == 'part' and not has('kefka-nt') and has('kuja-nt')
    broken.clear()
    assert run('install') == 0 and built == ['kefka'] and marker() == 'all' and not has('.ntsrc')
    assert sorted(man()) == sorted(['mine/0'] + ['lit/%s/0' % n for n in N.RECIPE_FOLDERS.values()])
    assert has('lightning-nt-looks') and has('fx_shaders/lit/kuja-nt/m.png') and not has('kuja-nt/install/fx_shaders')
    assert run('install') == 0 and not built and run('install', '--recipe', 'cloud') == 0 and built == ['cloud']
    # an update that fails for one: the old model stays, and the installer builds it the next time
    N.MOD_VERSION += 1
    broken['cloud'] = 'numpy: Unable to allocate 1 GiB'
    assert run('install', '--if-outdated') == 1 and has('cloud-nt/install/obj/a.gmo') and marker() == 'part'
    assert built.count('cloud') == 2                                                           # out of memory: once more, alone
    # no NT: nothing changes
    assert N.main(['install', '--work', work, '--nt', t]) == 2 and marker() == 'part'
    # a folder that cannot be put in place: the old model is back, also when the run was killed there
    N.MOD_VERSION += 1
    real = os.rename

    def busy(src, dst, bad=('/cloud-nt',)):
        if '.ntsrc' in src and src.endswith(bad) and dst.endswith('cloud-nt') and '.ntsrc' not in dst:
            raise PermissionError(13, 'in use')
        real(src, dst)
    broken.clear()
    put(mods + '/cloud-nt/grip.json', {'mine': 1})
    was = marker()
    N.os.rename = busy
    assert run('install', '--if-outdated') == 1
    N.os.rename = real
    assert has('cloud-nt/grip.json') and N.installed_version(mods + '/cloud-nt') < N.MOD_VERSION and not has('.ntsrc') and marker().startswith('part')
    real(mods + '/cloud-nt', mods + '/x'), os.makedirs(mods + '/.ntsrc/cloud-1'), real(mods + '/x', mods + '/.ntsrc/cloud-1/cloud-nt.old')
    N.clear_scratch(mods)
    assert has('cloud-nt/grip.json') and not has('.ntsrc')
    # files in use are found before the shared lighting changes
    N.os.rename = lambda s, d: (_ for _ in ()).throw(PermissionError(13, 'in use')) if s.endswith('mods/cloud-nt') else real(s, d)
    assert run('install', '--only', 'tifa') == 1 and has('cloud-nt/grip.json') and 'lit/cloud-nt/0' in man() and run('remove') == 1
    N.os.rename = real
    # a damaged shader list is named and left alone; a BOM is no damage
    good = open(mods + '/fx_shaders/manifest.json').read()
    put(mods + '/fx_shaders/manifest.json', good[:-9])
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        assert run('install', '--if-outdated') == 1
    assert N.BAD_MANIFEST in out.getvalue() and open(mods + '/fx_shaders/manifest.json').read() == good[:-9]
    put(mods + '/fx_shaders/manifest.json', '\ufeff' + good)
    assert run('install') == 0 and marker() == 'all'
    # stopped before it starts (no NT, no memory): offered again
    N.MOD_VERSION += 1
    assert N.main(['install', '--work', work, '--nt', t]) == 2 and marker() == 'part'
    # removed: every NT model with its looks and lighting, nothing else
    assert run('remove') == 0
    assert sorted(os.listdir(mods)) == ['fan-nt', 'fx_shaders'] and man() == ['mine/0'] and os.listdir(mods + '/fx_shaders') == ['manifest.json']
    assert run('remove') == 0
    broken.clear()
    # some of them: the others of ours go, a cancelled or outdated one is built again, and only theirs
    assert run('install', '--only', 'cloud,tifa,nobody') == 0 and sorted(built) == ['cloud', 'tifa'] and marker() == 'all\ncloud,tifa'
    assert run('install', '--only', 'tifa,kuja') == 0 and built == ['kuja'] and not has('cloud-nt') and has('tifa-nt') and has('fan-nt')
    assert sorted(man()) == ['lit/kuja-nt/0', 'lit/tifa-nt/0', 'mine/0'] and run('install', '--only', 'tifa,kuja') == 0 and not built
    N.MOD_VERSION += 1
    broken['kuja'] = 'OSError: Dissidia NT file missing: x'
    assert run('install', '--if-outdated') == 1 and marker().startswith('part\n')
    broken.clear()
    assert run('install', '--if-outdated') == 0 and built == ['kuja'] and sorted(marker()[4:].split(',')) == ['kuja', 'tifa']
    assert run('install', '--only', 'nobody') == 2 and has('kuja-nt') and run('install', '--only', 'tifa', '--no-gpu') == 0 and not built
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        assert run('estimate', '--no-gpu') == 0
    out = out.getvalue().splitlines()
    assert out[0].startswith('ESTIMATE jobs=') and out[0].endswith('gpu=0') and len(out) == 29
    assert 'FIGHTER tifa 0 Tifa' in out and any(re.fullmatch(r'FIGHTER cloud-of-darkness [1-9]\d* Cloud of Darkness', x) for x in out)
    assert run('remove') == 0
    # only the animations: no lighting, no looks. Another kind of install builds a fighter again, an update keeps each one's kind
    assert run('install', '--only', 'lightning,tifa') == 0 and not light and has('lightning-nt-looks') and 'lit/tifa-nt/0' in man()
    put(mods + '/tifa-nt/mod.json', {**json.load(open(mods + '/tifa-nt/mod.json')), 'enabled': False})
    broken['lightning'] = 'numpy: Unable to allocate 1 GiB'
    assert run('install', '--only', 'lightning,tifa', '--animations') == 1 and set(light) == {'tifa'} and marker().startswith('part') and has('lightning-nt-looks')
    broken.clear()
    assert run('install', '--only', 'lightning,tifa', '--animations') == 0 and light == built == ['lightning'] and marker().startswith('all') and not has('lightning-nt-looks')
    assert man() == ['mine/0'] and has('tifa-nt/scenes') and not has('tifa-nt/install') and 'enabled' not in json.load(open(mods + '/tifa-nt/mod.json'))
    assert run('install', '--only', 'lightning,tifa', '--animations') == 0 and not built
    assert run('install', '--recipe', 'tifa') == 0 and not light and marker().startswith('all')
    N.MOD_VERSION += 1
    assert run('install', '--if-outdated') == 0 and light == ['lightning'] and sorted(built) == ['lightning', 'tifa'] and marker().startswith('all')
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        assert run('estimate', '--animations') == 0
    assert 'FIGHTER lightning 0 Lightning' in out.getvalue() and 'FIGHTER tifa 0 Tifa' not in out.getvalue() and ' gpu=0' in out.getvalue()
    assert run('remove') == 0
    # an added fighter has a version of his own: an update of him builds no other, one of the models not him; for the animations he stays as he is, and "all" is still all
    assert run('install', '--only', 'noctis,tifa') == 0 and sorted(built) == ['noctis', 'tifa'] and has('noctis/install') and 'lit/noctis/0' in man()
    assert wides['noctis'] == min(N.OUTFITS, max(1, (os.cpu_count() or 2) - 1))       # his outfits side by side
    N.ADDED['noctis'] += 1
    assert run('install', '--if-outdated') == 0 and built == ['noctis'] and run('install', '--if-outdated') == 0 and not built
    N.MOD_VERSION += 1
    assert run('install', '--if-outdated') == 0 and built == ['tifa']
    assert run('install', '--only', 'noctis,tifa', '--animations') == 0 and built == light == ['tifa'] and has('noctis/install') and marker().startswith('all')
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        assert run('estimate', '--animations') == 0
    assert 'noctis' not in out.getvalue() and run('install', '--only', 'tifa', '--animations') == 0 and not has('noctis') and run('remove') == 0
    # a mod of the player's own in the place of a fighter is never replaced
    put(mods + '/cloud-nt/mod.json', {'name': 'mine'})
    assert run('install') == 0 and 'cloud' not in built and json.load(open(mods + '/cloud-nt/mod.json')) == {'name': 'mine'}
    assert run('remove') == 0
    os.remove(mods + '/fx_shaders/manifest.json')                                              # nothing of the player's in it: no empty folder stays
    assert run('install', '--recipe', 'kuja') == 0 and has('fx_shaders') and run('remove') == 0 and not has('fx_shaders')

# the card only where it saves a minute: not for the desktop's 27, a slower computer's yes, its two fighters no, a weak or no card never
assert not N.gpu_pays(ALL, 5, 1) and N.gpu_pays(ALL, 3, 2.6) and not N.gpu_pays(['tifa', 'cloud'], 2, 2.6) and not N.gpu_pays([], 1, 9)
assert not N.gpu_pays(ALL, 3, 2.6, 2) and not N.gpu_pays(ALL, 3, 2.6, 0)
assert N.pick_gpu(ALL, 3)
for N.card_gain in (lambda: 0.0, lambda: 1.5):
    assert not N.pick_gpu(ALL, 3)
run_was, N.subprocess.run = N.subprocess.run, lambda *a, **k: types.SimpleNamespace(stdout='a driver message\nGAIN 12.50\n')
assert card_gain() == 12.5
N.subprocess.run = lambda *a, **k: types.SimpleNamespace(stdout='')                        # it crashed
assert card_gain() == 0
N.subprocess.run = run_was
G = 1 << 30
assert [N.jobs_for(f * G, c, n) for f, c, n in ((32, 12, 27), (5, 12, 27), (1, 12, 27), (64, 2, 27), (64, 12, 1))] == [N.MAX_JOBS, 5 * G // N.BUILD_BYTES, 1, 1, 1]
assert N.jobs_for(None, 12, 27) == 1 and N.reason(-9, []) == N.reason(1, ['concurrent.futures.process.BrokenProcessPool: ..']) == 'not enough memory' and N.reason(1, ['OSError: [Errno 28] No space left on device']) == 'the drive is full'
# little disk space: fewer builds at a time, not none
with tempfile.TemporaryDirectory() as t:
    put(t + '/NT/COMMON/' + N.INDEX_PREFIX, '')
    got, was = [], (N.DISK_BYTES, N.SCRATCH_BYTES, N.cmd_install, N.shutil.disk_usage)
    N.DISK_BYTES, N.SCRATCH_BYTES, N.cmd_install = 120 << 20, 400 << 20, lambda a, todo, nt, jobs, gpu, wide=1: got.append(jobs) or 0
    N.shutil.disk_usage = lambda p: types.SimpleNamespace(free=int(4.2 * G))
    assert N.main(['install', '--work', t, '--nt', t + '/NT', '--no-gpu']) == 0 and 1 <= got[0] <= 2, got
    N.shutil.disk_usage = lambda p: types.SimpleNamespace(free=1 * G)
    assert N.main(['install', '--work', t, '--nt', t + '/NT', '--no-gpu']) == 2 and len(got) == 1
    N.DISK_BYTES, N.SCRATCH_BYTES, N.cmd_install, N.shutil.disk_usage = was
# a lock whose owner was killed is taken over, a held one stays young
with tempfile.TemporaryDirectory() as t:
    os.mkdir(t + '/x.lock'), os.utime(t + '/x.lock', (1, 1))
    pydeps._unlock(pydeps._lock(t + '/x'))
    assert not os.path.exists(t + '/x.lock') and not pydeps._held
# an NT file of the right length with wrong content
from ntmod import archive as A  # noqa: E402
with tempfile.TemporaryDirectory() as t:
    nta = A.NTArchive.__new__(A.NTArchive)
    nta.common, nta.by_path = t, {'p': {'name': 'x/f', 'csize': 40, 'dsize': 900, 'flags': A.COMPRESSED}}
    open(t + '/f', 'wb').write(b'\x10\0\0\0\x78' + b'?' * 35)
    try:
        nta.read('p')
        raise AssertionError('passed')
    except OSError as e:
        assert 'Dissidia NT file damaged' in str(e)
cp = 'cp%d%d' % sys.version_info[:2]
assert not pydeps.wheel_fits('numpy-2.3.4-cp39-cp39-win_amd64.whl') and not pydeps.wheel_fits('numpy-2.3.4-%s-%s-musllinux_1_2_x86_64.whl' % (cp, cp))
assert pydeps.wheel_fits('pycparser-3.12-py3-none-any.whl') and not pydeps.wheel_fits('wgpu-1-py3-none-sunos_sparc.whl')
# a held weapon stays in the hands of a body with other arms, wherever NT holds it along the shaft (Kain's spear, 70 cm from its bone)
import numpy as np  # noqa: E402
from ntmod import scenes as SC  # noqa: E402

# a hand turned 0 to 230 degrees against a bent forearm: the forearm takes half, 45 at most, without a flip past 180, and its axis stays


def turn(axis, deg):
    from scipy.spatial.transform import Rotation
    return Rotation.from_rotvec(np.outer(np.radians(np.atleast_1d(deg)), axis)).as_matrix()


arm = types.SimpleNamespace(names={'l_foarm': 0, 'l_hand': 1}, bind=np.stack([np.eye(4)] * 2))
arm.bind[1][:3, 3] = 0.6, 0, 0.8
bent, deg = turn([0, 1, 0], 50), np.linspace(0, 230, 24)
got = SC.Retarget._forearms(arm, {0: np.tile(bent, (24, 1, 1)), 1: bent @ turn([0.6, 0, 0.8], deg)}, [24])[0]
assert np.allclose(got, bent @ turn([0.6, 0, 0.8], np.minimum(deg / 2, 45)))
# a weapon lies as its blade does, however its tassel hangs
from ntmod import weapons as WP  # noqa: E402
knife = WP.Slots.__new__(WP.Slots)
knife.M = lambda bone: np.eye(4)
pts = np.array([[0., 0, 0], [80, 0, 0], [80, 9, 0], [0, 9, 1], [0, -5, 0], [-9, -30, 0], [9, -30, 2]])
way = turn([0, 0, 1], 40)[0]
lies = WP.Mesh(pts @ way.T * .01, [[0, 1, 2], [0, 2, 3], [4, 5, 6]], np.zeros((3, 3, 2)), weights=[{'r_wep': 1.}] * 4 + [{'r_wep2': 1.}] * 3)
knife.model, knife.new = {'wep0': WP.Mesh(pts, lies.tri, lies.uv)}, {'wep0': lies}
straight = knife.placed('wep0')[0]
lies.co[4:] = lies.co[4:] @ turn([1, 0, 0], 80)[0].T                   # hung as retail's
assert np.allclose(knife.placed('wep0')[0], straight) and np.allclose(knife.placed('wep0')[1], 0) and np.linalg.norm(np.subtract(*knife.long('wep0'))) < 82
# a scene shows the weapons its file names and no other, each on NT's bone for it (a prop is not one)
rec = lambda name, bone: name.encode().ljust(32, b'\0') + name.encode().ljust(32, b'\0') + struct.pack('<4i', 0, 0, bone, 0)
assert SC.hangs(b'\0' * 16 + rec('p_two100_1p1c', 0xFFFF) + rec('w_two100_01', 64) + rec('w_two100_03_3p1c', 0xFFFF)) == {'w_two100_01': 64, 'w_two100_03': None}
his = {'weapons': {'items': {'sword': 'item/w_ten200_00.gmpk', 'other': 'item/w_ten200_02_3p1c.gmpk', 'ball': 'item/w_ten200_01.gmpk'}}, 'item': {'path': 'item/w_ten200_01.gmpk'}}
bones = {n: 100 + n for n in (21, 22, 64)}
hang = lambda parts, items: {b: v.tolist() for b, v in SC.hung(his, items, parts, bones).items()}
assert hang([({}, 1), ({'w_ten200_00': 22}, 2), ({'w_ten200_01': 22}, 1)], {'r_wep': 'w_ten200_00', 'l_wep': 'w_ten200_03'}) == {'r_wep': [-1, 122, 122, -1], 'l_wep': [-1] * 4}
assert hang([({'w_ten200_00': 64}, 1), ({'w_ten200_00': None}, 1)], {'r_wep': 'w_ten200_00'}) == {'r_wep': [164, 122]}     # worn; on a clip of its own, which is the hand's
assert hang([({'w_ten200_00': None}, 3, {21: None, 22: np.array([True, False, True])})], {'r_wep': 'w_ten200_00'}) == {'r_wep': [-1, 122, -1]}     # its own clip has it under the floor
vals, SC._values = SC._values, lambda c, bone, kind, frames: np.array([(c.x, c.y[f], 0.) for f in frames])
item = lambda x, *y, more={}: types.SimpleNamespace(frames=3, bones={1: {'pos': 0}, **more}, x=x, y=y)
assert SC.parked([item(5., 0, 0, 0, more={0: {}}), item(30., 0, 0, 0), item(6., -380, 99, -380)], [3], np.array([(5., 100., 0)] * 3)).tolist() == [True, False, True]      # (before it: somebody who stands by, the other hand's)
SC._values = vals
assert hang([({'w_ten200_02': 22}, 1)], {'r_wep': 'w_ten200_00'}) == {'r_wep': [122]}                 # the scene of his other form (Cecil): what he has here
# cloth hung from the chest goes with the hips the lower it hangs; what hangs from the head or the hips does not
cape = SC.Retarget.__new__(SC.Retarget)
cape.names, cape.map = {'chest': 1}, {0: 0, 1: 0, 2: 0}
cape.ch = types.SimpleNamespace(bones=[types.SimpleNamespace(name=x, parent=q) for x, q in
                                       (('pelvis', -1), ('chest', 0), ('head', 1), ('mant1', 1), ('mant2', 3), ('hair', 2), ('skirt', 0))])
stand = np.tile(np.eye(4), (7, 1, 1))
stand[:, 1, 3] = 1, 1.2, 1.6, 1.4, 1.2, 1, .5
assert {k: round(v, 6) for k, v in cape._hang(stand, 0).items()} == {3: .25, 4: .75}
assert np.allclose(SC._between(turn([1, 0, 0], [90, 0]), turn([1, 0, 0], [0, 20]), .75), turn([1, 0, 0], [22.5, 15]))
cape.springs = [4, 5, 6]                                          # (the hair hangs from the head, the skirt from the hips)
assert cape._anchors() == {3}
assert np.allclose(SC._facing(turn([0, 1, 0], [30, 30, 30]) @ turn([1, 0, 0], [40, 85, 120])), turn([0, 1, 0], [30, 30, 30]))
rt = SC.Retarget.__new__(SC.Retarget)
rt.idx, rt.names, rt.k = {'LeftHand': 0, 'RightHand': 1, 'bone_21': 2, 'bone_22': 3}, {'l_hand': 0, 'r_hand': 1}, 0.01
rt.sk = types.SimpleNamespace(bones=[types.SimpleNamespace(parent=q) for q in (-1, -1, 0, 1)])
rt.palm = {h: ([h], h, np.array([0., 0, 0, 1])) for h in (0, 1)}
rt.reach, rt.held, rt.hung, rt.points = {}, {}, {}, []
rt.weapons = {'l_wep': (None, None, (np.array([-140., 0, 0]), np.array([190., 0, 0])))}
nt, ours = np.tile(np.eye(4), (4, 4, 1, 1)), np.tile(np.eye(4), (4, 2, 1, 1))
nt[:, 2, :3, 3] = 0, 100, 0
nt[:, 0, :3, 3], nt[:, 1, :3, 3] = [(0, 100, 0), (70, 100, 0), (70, 160, 0), (70, 160, 0)], [(0, 0, 0), (120, 100, 0), (120, 100, 0), (120, 0, 0)]
ours[:, :, :3, 3] = nt[:, :2, :3, 3] * 0.01 + [[0, -.1, 0], [0, -.2, .05]]
more, at = rt._grip(nt, ours, 'l_wep')
off = lambda f, h: np.linalg.norm(np.cross(ours[f, h, :3, 3] - at[f], more[f] @ [1., 0, 0]))
assert np.allclose(at[0], [0, .9, 0]) and max(off(1, 0), off(1, 1), off(2, 1)) < 1e-9 and np.allclose(at[3], [0, 1, 0]), (at, more)
moved = rt.reach[1].copy()                                        # (a second weapon on the same NT bone moves the other hand no further)
rt.weapons['l_wep4'] = rt.weapons['l_wep']
rt._grip(nt, ours, 'l_wep4')
assert np.abs(moved).max() > 0.01 and np.array_equal(rt.reach[1], moved), (moved, rt.reach[1])
# a cape of two chains fixed at his shoulders: it hangs behind him, then falls down his side as he lies down on the floor, and keeps its size
from ntmod import drape as DR  # noqa: E402
bn = lambda n, q: types.SimpleNamespace(name=n, parent=q)
man = types.SimpleNamespace(bones=[bn('hip', -1), bn('chest', 0), bn('l_mant1b', 1), bn('l_mant1a', 2), bn('r_mant1b', 1), bn('r_mant1a', 4), bn('hair', 1)])
assert DR.chains(man, [2, 3, 4, 5, 6]) == [[2, 3], [4, 5]]
bd = np.tile(np.eye(4), (7, 1, 1)); bd[:, :3, 3] = [(0, 1, 0), (0, 1.3, 0), (.2, 1.4, -.2), (.2, 1, -.2), (-.2, 1.4, -.2), (-.2, 1, -.2), (0, 1.5, 0)]
bd[2:6, :3, :3] = np.array([[0, 1, 0], [-1, 0, 0], [0, 0, 1.]])               # (x down)
corner = np.array([[x, y, z] for x in (-.15, .15) for y in (.1, 1.5) for z in (-.1, .1)])
from scipy.spatial import ConvexHull  # noqa: E402
hull = ConvexHull(corner); ft = np.array([t if np.cross(*(corner[t[1:]] - corner[t[0]])) @ e[:3] > 0 else t[::-1] for t, e in zip(hull.simplices, hull.equations)])
flesh = DR.body_skin(corner, ft, np.zeros((8, 1), int), np.ones((8, 1)), np.zeros(8, bool))
par = [b.parent for b in man.bones]; near = np.stack([np.linalg.inv(bd[q]) @ m if q >= 0 else m for q, m in zip(par, bd)])
loc = np.tile(near, (60, 1, 1, 1)); fell = np.eye(4); fell[:3, :3], fell[1, 3] = turn([0, 0, 1], [90])[0], .25
loc[30:, 0] = fell; W_ = loc.copy()
for i, q in enumerate(par):
    if q >= 0: W_[:, i] = W_[:, q] @ loc[:, i]
sheet = DR.Sheet(bd, [[2, 3], [4, 5]], 1, 0, {2: 1, 4: 1})
got = DR.hang(sheet, flesh, np.linalg.inv(bd), bd, W_, loc, par, lambda f: near.copy(), {30})
assert sorted(got) == [2, 3, 4, 5] and np.allclose(got[2][:, :3, 3], W_[:, 2, :3, 3])
assert np.abs(got[3][29, :3, 3] - bd[3, :3, 3]).max() < .05 and np.degrees(np.arccos(-got[3][29, 1, 0])) < 10, got[3][29]
tip = got[3][59, :3, 3] + .4 * got[3][59, :3, 0]
assert .3 < np.linalg.norm(got[3][59, :3, 3] - got[2][59, :3, 3]) < .42 and got[3][59, 1, 3] > 0 and tip[1] > -.02, (got[3][59], tip)
from ntmod import joints as JT  # noqa: E402
# Zidane's tail: 012's three bones and their joints lie on NT's curve, however fine its chain is
tail = SC.Retarget.__new__(SC.Retarget)
tail.recipe, tail.names, tail.idx, tail.joints = {'scene_strand': (('a', 'b', 'c'), 'n0')}, {'a': 0, 'b': 1, 'c': 2}, {'n0': 0}, {}
tail.bind = np.tile(np.eye(4), (3, 1, 1)); tail.bind[:, 2, 3] = 0, -.4, -.8
tail.sk = types.SimpleNamespace(bones=[types.SimpleNamespace(parent=i - 1) for i in range(13)])
tail.rest = np.tile(np.eye(4), (13, 1, 1)); tail.rest[:, 2, 3] = -10. * np.arange(13)
tail._strand_joints()
bow = np.radians(7.5) * np.arange(13)
w = tail.rest[None].copy(); w[0, :, 1, 3], w[0, :, 2, 3] = 5 + 76.4 * (1 - np.cos(bow)), -76.4 * np.sin(bow)      # a quarter of a circle, 120 cm long
got = tail._tail(w)
assert {k: v[0][0][0] for k, v in tail.joints.items()} == {'a': 'a_00', 'b': 'b_00', 'c': 'c_00'} and np.allclose(got[0][2], 0)
assert all(abs(np.hypot(p[0, 1] - .764, p[0, 2]) - .764) < .005 for _, _, p in got.values()) and np.allclose(got[2][1][0], [0, np.sin(np.radians(75)), -np.cos(np.radians(75))], atol=.02), got
assert JT.ours('tail3_02') and JT.ours('l_fing3b_31') and JT.ours('l_cloak_00') and not JT.ours('tail3') and not JT.ours('l_shoulder')

# what hangs on a weapon: Tidus's one bone with its new joints, Yuna's chain on a bone that holds it; not a sprung hair, not a second weapon
from ntmod import strands as ST  # noqa: E402
sn = ['root', 'r_wep', 'r_wep2', 'strand0_00', 'strand0_01', 'chain_c', 'chain', 'hair', 'l_wep', 'l_wep1']
sp_ = [-1, 0, 1, 2, 3, 1, 5, 0, 0, 8]
assert ST.chains(sn, sp_, {2, 6, 7}) == [(1, [2, 3, 4]), (5, [6])]
line = np.c_[np.zeros(71), np.zeros(71), -np.arange(71) / 100]
C = ST.points(line, np.zeros(3))
assert ST.points(line[:12], np.zeros(3)) is None and len(C) == 9 and np.allclose(C[0], 0) and .6 < -C[-1][2] <= .7
w = JT.share(line, [C])[:, 0]
assert {g: len(f[0][0]) for g, f in JT.strands({'a': C, 'b': C[:4]}, 9).items()} == {'a': 8} and len(JT.strands({'a': C}, 3)['a'][0][0]) == 3
assert w.shape == (71, 8) and np.allclose(w.sum(1), 1) and w[0, 0] == 1 and w[-1, 7] == 1 and (np.count_nonzero(w > 0, axis=1) <= 2).all() and JT.ours('strand0_07')
assert np.allclose(JT.share([[0, 0, .05], [0, 0, .5]], [np.c_[np.zeros((4, 2)), [0, .1, .2, .3]]])[:, 0], [[1, 0, 0], [0, 0, 1]])

# Golbez's cloth over the arm: along with a hanging arm or one swung back, on the chest with one crossed in front; wherever the arm's joint has gone
cn = {'chest': 0, 'l_uparm': 1, 'l_foarm': 2, 'l_cloak_00': 3}
cb = np.tile(np.eye(4), (4, 1, 1)); cb[1, :3, 3] = cb[3, :3, 3] = .3, 0, 0; cb[2, :3, 3] = .5, -.2, 0
from scipy.spatial.transform import Rotation as Ro  # noqa: E402
about = lambda axis, deg: Ro.from_euler(axis, deg, degrees=True).as_matrix()
cp = np.tile(cb, (3, 1, 1, 1)); cp[1, 1, :3, :3], cp[2, 1, :3, :3] = about('y', 60), about('y', -120)     # back, across the front
cp[1:, 1, 2, 3] += .06
cg = SC._cloak(cp, cb, cn, 'l')
assert np.allclose(cg[:2, :3, :3], cp[:2, 1, :3, :3], atol=1e-6) and np.allclose(cg[2, :3, :3], np.eye(3)) and np.allclose(cg[:, 2, 3], [0, .06, 0])

# 012's list of the waist and all under it has 100 places
def _waist(n):
    import types
    from unittest import mock
    bones = [types.SimpleNamespace(name='root', parent=-1), types.SimpleNamespace(name='waist', parent=0)] + [types.SimpleNamespace(name='b', parent=i) for i in range(1, n)]
    with mock.patch('ntmod.body.Character.load', return_value=types.SimpleNamespace(bones=bones)):
        return JT.fits(b'gmo')


assert _waist(100) == b'gmo'
try:
    _waist(101)
    raise SystemExit('101 bones from the waist up were taken')
except ValueError:
    pass
# every model's fingers: 4 and a thumb per hand, joints and tips at a length a finger has
from ntmod import hands as HD  # noqa: E402
for name, row in HD.REST.items():
    for h in 'lr':
        C = np.array([*row[h][0], row[h][1]], float).reshape(5, 3, 3)
        size = np.linalg.norm(np.diff(np.concatenate([np.zeros((5, 1, 3)), C], 1), axis=1), axis=2)
        assert size.min() > 5 and size.max() < 160, (name, h, size)
# an empty hand's fingers bend at all their joints; a weapon some motion shows is hidden in the others
from ntmod import curl as CU  # noqa: E402
assert CU.bend(0)[0] == 15 and 60 < CU.bend(68)[0] < 95 and CU.bend(-40)[0] == 8
ev = lambda op, part, a, b: {'op': op, 'part': part, 'start': a, 'end': b}
of = CU.shown({0: [], 1: [ev('show_part', 5, 10, 20), ev('hide_part', 6, 10, 65535)]}, [5, 6])
assert {p: x.tolist() for p, x in of(0, np.array([0, 15])).items()} == {5: [False, False], 6: [True, True]}
assert {p: x.tolist() for p, x in of(1, np.array([0, 15, 30])).items()} == {5: [False, True, False], 6: [True, False, False]}
assert CU.shown({0: [ev('show_part', 5, 0, 9)], 1: [ev('hide_part', 5, 0, 9)]}, [5])(2, np.array([0]))[5][0]
assert np.allclose(np.sort(CU._edges(np.array([[0., 0, 0], [.06, 0, 0], [.06, .001, 0]]), np.array([[0, 1, 2]]))[1][:3, 0]), [0, .03, .06])
# a finger's skin goes to the segment it lies on, all of it
chain = np.array([[0., 0, 0], [1, 0, 0], [2, 0, 0], [3, 0, 0]])
got = JT.share([[.2, .1, 0], [1.5, .1, 0], [2.9, .1, 0], [1.5, 4.9, 0]], [chain, chain + [0, 5, 0]])
assert np.allclose(got.sum((1, 2)), 1) and np.allclose([got[0, 0, 0], got[1, 0, 1], got[2, 0, 2], got[3, 1, 1]], 1), got


# a weapon held whole and cut in two slots: each half's model has its own triangles (Garland's build stopped); a slot kept as retail's on NT's sheet
class Held(WP.Slots):
    def __init__(self):
        box = np.array([[x, y, z] for x in (1., 9) for y in (-.5, .5) for z in (-.2, .2)])
        self.slots, self.new, self.model = {'wep0': (0, box, [{'r_wep': 1.}] * 8), 'wep1': (1, box, [{'r_wep': 1.}] * 8)}, {}, {}
        uv = np.linspace(2, 2.9, 16).reshape(8, 2) - [0, 2]
        self.ch = types.SimpleNamespace(parts=[types.SimpleNamespace(meshes=[0])] * 2, mesh_geometry=lambda p, m: [
            {'positions': box, 'tris': [[0, 1, 2], [5, 6, 7]], 'uvs': uv}])

    def M(self, bone):
        return np.eye(4)


blade = np.array([[x, y, z] for x in (.5, 9.) for y in (-.5, .5) for z in (-.2, .2)])
tris = [[0, 1, 2], [1, 2, 3], [4, 5, 6], [5, 6, 7], [0, 4, 5], [2, 6, 7]]
sheet = np.zeros((4, 2, 4), np.uint8)
sword = WP.Mesh(np.r_[blade * [-.2, 1, 1], blade], [*tris, *(np.array(tris) + 8)], np.zeros((12, 3, 2)), None, None, None, [sheet], [True])
S = Held()
S.hold('wep0', sword, 'r_wep', 'wep1', log=lambda *a: None)
assert [len(S.model[s].co) for s in ('wep0', 'wep1')] == [8, 8] and all(S.model[s].tri.max() == 7 and S.surface(s, 50).shape == (50, 3) for s in S.model)
S.retail('wep1')
uv = S.new['wep1'].uv
assert S.new['wep1'].images[0] is S.new['wep0'].images[0] and -.01 <= uv.min() and uv[..., 0].max() < 1 and uv[..., 1].max() <= .5, uv
from ntmod import build as BD  # noqa: E402
sets = BD.weapon_sets({'mod': {'code': 'x'}, 'rig': 'r', 'weapons': {'items': {'a': 1, 'b': 2}, 'slots': [1], 'costumes': {'2p': {'items': {'b': 3}}}}})
assert [(c, r['weapons']['items'], r['rig']) for c, r in sets] == [(None, {'a': 1, 'b': 2}, 'r'), ('2p', {'a': 1, 'b': 3}, 'models/p_x_2p.gmo')], sets
# a strand's weights: all of it, half and half at each joint, one bone alone past the bend
got = BD._bends([0, .25, .5, 1, 1.45, 2], np.array([0, .5, 1, 1.5]), .1)
assert np.allclose(got.sum(1), 1) and np.allclose(got[[0, 1, 5]], [[1, 0, 0], [1, 0, 0], [0, 0, 1]]) and np.allclose(got[2], [.5, .5, 0]) and np.allclose(got[3], [0, .5, .5]), got
# a ring at the wrist stays whole on one bone, the skin of the arm keeps its blend (Cloud's cuff)
from ntmod import fit as FT  # noqa: E402
ring = np.array([[.24, y, z] for y, z in ((.03, 0), (0, .03), (-.03, 0), (0, -.03))])
arm = np.array([[x, y, 0] for x in (0., .1, .24) for y in (.02, -.02)])
wt = [{'l_foarm': .6, 'l_hand': .4}] * 4 + [{'l_foarm': .7, 'l_hand': .3}] * 6
got = list(wt)
assert FT.hard_pieces(np.r_[ring, arm], [[0, 1, 2], [0, 2, 3], [4, 5, 6], [5, 6, 7], [6, 7, 8], [7, 8, 9]], got, [{'l_hand': 1.}] * 10, 'l') == 1
assert got == [{'l_hand': 1.}] * 4 + wt[4:], got
import charmod  # noqa: E402
with tempfile.TemporaryDirectory() as t:                  # Windows calls every file executable: a data file of an unknown type passes, a program does not
    for name in ('lids.npz', 'x.exe'):
        put(os.path.join(t, 'm', name), {})
    was, access = (os.name, charmod.MODS_SRC), os.access
    charmod.MODS_SRC, os.access = t, lambda *a, **k: True
    try:
        for system, bad in (('nt', 'x.exe'), ('posix', 'lids.npz')):
            os.name = system
            try:
                charmod.check_mod_files('m')
                raise AssertionError('x.exe passed')
            except SystemExit as e:
                assert bad in str(e) and ('lids.npz' in str(e)) == (system == 'posix')
    finally:
        (os.name, charmod.MODS_SRC), os.access = was, access
# the seams, holes and skin under clothes of the built bodies, on made-up meshes
from ntmod import build as BU, fit as FI, scenes as SC  # noqa: E402
from ntmod.mesh import Mesh, to_world  # noqa: E402
quiet = lambda *a: None
pic = np.zeros((64, 64, 4), np.uint8)
pic[16:48, 16:48] = (200, 100, 50, 255)
square = np.array([[(.25, .25), (.75, .25), (.75, .75)], [(.25, .25), (.75, .75), (.25, .75)]])
FI.pad(pic, square)
assert (pic[..., :3] == (200, 100, 50)).all() and not pic[0, 0, 3]                 # the island's colour goes on outside it, its outline stays

a = np.linspace(0, 2 * np.pi, 12, endpoint=False)
ring = lambda y: np.c_[0.3 * np.cos(a), np.full(12, y), 0.3 * np.sin(a)]
wall = [t for k in range(12) for t in ((k, 12 + k, (k + 1) % 12), ((k + 1) % 12, 12 + k, 12 + (k + 1) % 12))]
tube = Mesh(to_world(np.r_[ring(1.0), ring(2.0)]), wall, np.full((24, 3, 2), .5), weights=[{'chest': 1.0} for _ in range(24)],
            attrs={'part': np.full(24, 7)}, images=[pic])
BU._plug(tube, [(7, 2.0)], quiet)
edges = collections.Counter(tuple(t[[k, (k + 1) % 3]]) for t in tube.tri for k in range(3))
assert len(tube.tri) == 36 and max(edges.values()) == 1                            # one lid, the same way round as the wall
assert sorted({y for e in edges if e[::-1] not in edges for y in e}) == list(range(12))     # the other rim is still open
try:
    BU._plug(tube, [(7, 2.0)], quiet)
    raise SystemExit('a rim that is not there was closed')
except ValueError:
    pass
BU._covered(tube, {7: ('chest', 0.5, 1.5)}, quiet)                                 # up to a height: the wall reaches past it, the whole triangles stay
assert len(tube.tri) == 36
BU._covered(tube, {7: ('chest', 0.5)}, quiet)
assert not len(tube.tri)

# a hair part with its own back faces behind the fronts (Noctis' suit) keeps the fronts; a buttoned jacket is no open coat
from ntmod import fighters, prep
card = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0]], float)
both = Mesh(np.r_[card + [0, 0, .01], card], [(3, 4, 5), (2, 1, 0)], np.arange(12).reshape(2, 3, 2), weights=[{'a': 1.0}] * 3 + [{'b': 1.0}] * 3, attrs={'part': np.arange(6)})
prep.fronts(both)
assert np.array_equal(both.co[both.tri[0]], card) and both.weights == [{'b': 1.0}] * 3 and both.attrs['part'].tolist() == [3, 4, 5] and len(both.uv) == len(both.mat) == 1
suit = fighters.NOCTIS['costumes']['4p'][0]
assert set(suit['own_backs']) == set(suit['double_sided']) and not suit.get('coat') and not fighters.NOCTIS['costumes']['3p'][0]['own_backs']

grid = lambda z, n=9: np.array([(x, y, z) for x in np.linspace(-.05, .05, n) for y in np.linspace(-.1, .1, n)])
cell = np.array([t for i in range(8) for j in range(8) for t in ((9 * i + j, 9 * i + 9 + j, 9 * i + j + 1), (9 * i + j + 1, 9 * i + 9 + j, 9 * i + 10 + j))])
co = np.r_[grid(0.05), grid(0.07) * [1, .5, 1] - [0, .05, 0]]                                    # a scarf 2 cm before the lower half of a neck
W = [{'neck': 1.0} for _ in range(81)] + [{'chest': 1.0} for _ in range(81)]
BU._tuck(co, np.r_[cell, cell + 81], W, np.array([0, -.05, 0.]), np.array([0, .1, 0.]), quiet)
under, bare = (co[:81, 1] < -0.02) & (abs(co[:81, 0]) < .03), co[:81, 1] > 0.08
assert all(w.get('chest', 0) > 0.9 for w, u in zip(W, under) if u) and all(w.get('neck', 0) > 0.9 for w, u in zip(W, bare) if u)

E3 = np.eye(3)
bone = lambda name, parent: types.SimpleNamespace(name=name, parent=parent)
r = types.SimpleNamespace(recipe={'scene_dress': {'train': (1, 0.3, 0.1)}}, names={'hip': 0, 'train': 1}, ch=types.SimpleNamespace(bones=[bone('hip', -1), bone('train', 0)]),
                          map={0: 0}, cape=[], bind=np.stack([np.eye(4)] * 2))
r.bind[0, 1, 3], r.bind[1, :3, 3] = 1.0, (0, .6, -.2)
r.bind[1, :3, :3] = np.array([(0, -.6, -.8), (0, .8, -.6), (1, 0, 0)]).T             # its x axis: down and back
out = np.tile(r.bind, (120, 1, 1, 1))
drop = np.interp(np.arange(120), [20, 50], [0, .75])[:, None]
out[:, :, 1, 3] -= drop
SC.Retarget._dress(r, out, out.copy(), 0, [])
hem = lambda f: (out[f, 1] @ [1, 0, 0, 1])[:3]
assert abs(hem(0) - (0, 0, -1.0)).max() < 0.02 and r.cape == [1]                   # she stands: as it was made
assert -0.01 < hem(119)[1] < 0.12 and out[119, 1, 1, 3] > 0.1 and hem(119)[2] < -1.1        # she kneels: on the floor behind her
assert np.linalg.norm(out[119, 1, :3, 1]) < 0.25                       # and flat

# a hair tail that lies off its bone's x axis hangs down by where the hair is, bowed or not, and does not go into the head
r = types.SimpleNamespace(recipe={'scene_braid': 'tail'}, names={'chest': 0, 'head': 1, 'tail': 2}, ch=types.SimpleNamespace(bones=[bone('chest', -1), bone('head', 0), bone('tail', 1)]),
                          cape=[], bind=np.stack([np.eye(4)] * 3), tail=np.array([0, -0.6, -0.8]))
r.bind[2, :3, :3] = np.array([(0, -1, 0), (1, 0, 0), (0, 0, 1)]).T
out = np.tile(r.bind, (150, 1, 1, 1))
bow = np.radians(np.interp(np.arange(150), [20, 60], [0, 95]))
for f, a in enumerate(bow):
    out[f, 1:, :3, :3] = np.array([(1, 0, 0), (0, np.cos(a), -np.sin(a)), (0, np.sin(a), np.cos(a))]) @ out[f, 1:, :3, :3]
SC.Retarget._braid(r, out, out.copy(), [])
hair = out[:, 2, :3, :3] @ r.bind[2, :3, :3].T @ r.tail
assert hair[0, 1] < -0.9 and hair[:, 1].max() < 0.1 and hair[149, 1] < -0.2, hair[::10, 1]
assert np.degrees(np.arccos(np.clip((hair[1:] * hair[:-1]).sum(1), -1, 1))).max() < 15 and r.cape == [2]

# shoulder armour stays over the arm's joint however it is turned
move, spin = np.tile(np.eye(4), (2, 1, 1)), np.stack([np.eye(3), np.array([(0, -1, 0), (1, 0, 0), (0, 0, 1.0)])])
move[1, :3, 3] = 0, 0, 1
pad, joint = np.array([0.2, 2.3, 0]), np.array([0.4, 2.2, 0])
at = SC._seat(spin, move, pad, joint)
assert np.allclose(at[0], pad) and np.allclose(at + spin @ (joint - pad), [joint, joint + [0, 0, 1]]), at

# a cape between its part inside the shoulder armour and the hanging one: even steps, the kept points as they were, two points at one place as one
P = np.array([[0, 4.0, 0], [1, 4, 0], [0, 3, 5], [1, 3, -5], [0, 2, 0], [1, 2, 0], [0, 1, 9], [0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 2, 0]])
T = np.array([[0, 1, 2], [1, 3, 2], [2, 3, 4], [3, 5, 4], [10, 5, 6], [5, 9, 6], [6, 9, 7], [9, 8, 7]])
Q = BU._smooth_band(P, T, P[:, 1] % 4 == 0, P)
assert np.allclose(Q[:, 2], 0) and np.allclose(Q[4], Q[10]) and np.allclose(Q[[0, 1, 7, 8]], P[[0, 1, 7, 8]]) and 1.5 < Q[4, 1] < 2.5, Q

# effects: NT's records, and the cards they move
import types
from ntmod import effects as FX
def rec(name, pos, q, lead, bone, at, long):
    d = bytearray(0x30 + 0x80)
    struct.pack_into('<3f', d, 0, *pos); struct.pack_into('<4f', d, 0x10, *q); d[0x30:0x30 + len(name) + 3] = b'EV_' + name
    struct.pack_into('<4i', d, 0x80, lead, 0, bone, 65535); struct.pack_into('<2f', d, 0xA0, at, long)
    return bytes(d)
got = FX.records(rec(b'a_space', (1, 2, 3), (0, -0.7071, 0, 0.7071), 30, 21, 4, 60) + rec(b'a_end', (0, 0, 0), (0, 0, 0, 0), -1, -1, 0, 0) + rec(b'a_flash', (5, 0, 0), (0, 0, 0, 0), 0, -1, 10, 20))
assert [(g[0], *g[2:]) for g in got] == [('a_space', 21, 4, 60, 30, False), ('a_flash', None, 10, 20, 0, False)]
assert abs(got[0][1][:3, 2] - (-1, 0, 0)).max() < 1e-3 and (got[0][1][:3, 3] == (1, 2, 3)).all() and (got[1][1][:3, :3] == np.eye(3)).all()
soft = FX._picture('dot', {2: np.full((8, 8, 4), 255, np.uint8)})[..., 3]
assert soft.max() < 128 and 1 - (1 - soft.max() / 255) ** FX.LAYERS['dot'] > 0.8       # see-through each, bright together
fx = types.SimpleNamespace(slots=[('rift', 'rift', 0, 0), ('flash', 'flash', 0, 0), ('dot', 'dots', 0, 0), ('dot', 'dots', 0, 0)])
out, f, P = np.zeros((4, 60, 4, 4)), np.arange(10, 50), np.tile(got[0][1], (40, 1, 1))
for kind in ('rift', 'flash', 'dots'):
    FX.Effects._lay(fx, kind, out, f, P, f - 10, 50 - f, np.tile(np.eye(3), (40, 1, 1)), True)
size = np.linalg.norm(out[..., :3, 0], axis=-1)
assert (size[:, :10] == 0).all() and (size[:, 50:] == 0).all()            # nothing before or after
assert size[0, 10] < 0.1 and size[0, 38] > 0.95 and size[0, 49] < 0.2 and size[1, 12] == 1 and size[1, 30] == 0     # opens, closes; the flash is short
assert (size[2:, 10] < 0.5).all() and size[2:].max() > 0.5 and np.isfinite(out).all()
fx.slots = [(c[0], 'sparks', i, 0) for i, c in enumerate(FX.KINDS['sparks']) for _ in range(c[1])]
out = np.zeros((len(fx.slots), 60, 4, 4))
FX.Effects._lay(fx, 'sparks', out, f, P, f - 10, 50 - f, np.tile(np.eye(3), (40, 1, 1)), True)
size = np.linalg.norm(out[..., :3, 0], axis=-1)
assert np.isfinite(out).all() and (size[:, :10] == 0).all() and (size[:, 50:] == 0).all() and (size[:, 12:45].max(0) > 0.3).all()       # always some of them, only in its time

fx.slots = [(c[0], 'polar', i, 0) for i, c in enumerate(FX.KINDS['polar']) for _ in range(c[1])]
out = np.zeros((len(fx.slots), 60, 4, 4))
FX.Effects._lay(fx, 'polar', out, f, P, f - 10, 50 - f, np.tile(np.eye(3), (40, 1, 1)), True)
assert np.allclose(out[:, 9, :3, 3], P[0, :3, 3])                         # it grows on its place, not from the middle of the stage
size = np.linalg.norm(out[..., :3, 0], axis=-1)
for c, z in zip(out, size):                                               # the picture between two frames is a blend: a card on its way out is far away in it
    go = np.flatnonzero(z)[-1]
    assert z[go] == z[go - 1] and c[go, 1, 3] < c[go - 1, 1, 3] - 9e4
    z[go] = 0
assert (size[:, :10] == 0).all() and (size[:, 10] > 0).all() and (np.diff((size[:, 10:] > 0).sum(0)) <= 0).all() and (size[:, 34:] == 0).all() and size[3, 32] > size[3, 11]      # opens, fades card by card, leaves nothing

# G1T format 0x01: 4 bytes a texel, blue first
from ntmod import g1t
raw = struct.pack('<4s4sIII', b'GT1G', b'0060', 0, 24, 1) + bytes(4) + struct.pack('<I', 4) + bytes([0x10, 0x01, 0x11, 0, 0, 0, 0, 0]) + bytes([1, 2, 3, 4] * 3 + [9, 8, 7, 6])
got = g1t.decode(raw, 0)
assert got.shape == (2, 2, 4) and got[0, 0].tolist() == [3, 2, 1, 4] and got[1, 1].tolist() == [7, 8, 9, 6]
# (no fighter may run out of bones by his effects: Golbez's model is full)
from ntmod.cast import CAST
assert CAST['for200']['summon']['bones'] + sum(CAST['for200']['effect_sets'].get(k, 1) * sum(c[1] for c in FX.KINDS[k]) for k in dict.fromkeys(CAST['for200']['effects'].values())) == 36

# NT's ways of moving on 012's time
from ntmod import poses as PO
assert np.allclose(PO.pace(5, 5), range(5)) and PO.pace(44, 30)[-1] == 29 and abs(PO.pace(44, 30)[1] - 1) < .05 and (np.diff(PO.pace(44, 30)) > 0).all()
ring = lambda n, turn: np.stack([np.cos(turn + np.arange(n) * 2 * np.pi / (n - 1)), np.sin(turn + np.arange(n) * 2 * np.pi / (n - 1))], 1)
k = PO.looped(ring(17, 1.0), ring(33, 0.0), 17, 60)
assert np.linalg.norm(ring(33, 0.0)[np.round(k).astype(int)] - ring(17, 1.0), axis=1).max() < .15 and k[0] == k[-1]
assert (np.diff(PO.looped(ring(33, 0.0), ring(33, 0.0), 33, 60)) < 0).sum() == 2              # (a loop half as long goes round twice)
# an attack of NT's motions in pieces: each from its own first tick on, out of the one before it; Kefka's keep NT's speed, a frame a tick
got = PO.pieces((('a', 10, 30, 20), ('b', 0, 40, 40)), 31)
assert got[0] == (0, 10, 1) and got[9] == (0, 28, 1) and got[10] == (1, 0, 0) and got[12] == (1, 4, .4) and got[15][2] == 1 and got[30] == (1, 40, 1)
got, shot = (PO.pieces(PO.ATTACKS['six200'][k], n) for k, n in (('701A', 146), ('702A', 56)))
assert got[10][:2] == (0, 20) and got[29][0] == 1 and abs(got[29][1] - 19) < 1e-9 and shot[0][:2] == (0, 21) and shot[4][:2] == (0, 29)       # (NT's shot leaves at its frame 29: 012's tick 8 of the second motion)
q = PO.between(np.array([[[0, 0, 0, 1, 0, 0, 0]], [[0, 0, 0, -1, 2, 0, 0]]], float), np.array([0, .5, 1]))
assert np.allclose(q[1, 0], [0, 0, 0, 1, 1, 0, 0])

# a bone without a parent is written as what it is off 012's: with the full height he floated 1 m up; in the air the hips stay where 012 has them
W2 = np.tile(np.eye(4), (1, 2, 1, 1)); W2[0, 0, :3, 3], W2[0, 1, :3, 3] = (0, 1, 0), (0, 1.5, .2)
half = .5 ** .5
def off(air):
    q = np.array([[[0, 0, half, half, 0, .8, 0], [0, 0, 0, 1, 0, .1, 0]]]); PO.off_own(q, W2, [0, 1], [-1, 0], 1, air); return q[0]
assert np.allclose(off(False)[0, 4:], [0, -.2, 0]) and np.allclose(off(False)[1, 4:], [0, .1, 0])
assert np.allclose(off(True)[0, 4:], 0) and np.allclose(off(True)[1, 4:], [.5, 0, .2])

# Kuja's orbs stay at 012's glows; other fighters' weapons go with their hands
assert PO.free(['root', 'm_wep0_c', 'wep0', 'wep1']) == [1, 2]
# the glow: clear where the ball is, bright right outside of it
from ntmod import glow
g = glow.rim(np.full((64, 128, 4), 255, np.uint8), 16)
assert g.shape == (128, 256, 4) and g[127, 127, 0] < 30 and g[127, 127 - 36, 0] > 120 and not g[:, 128:, :3].any()

# the extras: one that fails is said and leaves the others
import contextlib
import io
import tempfile
import charmod
from ntmod import archive, cloth, creature, move_effects, portraits, sparks, strands, voices
with tempfile.TemporaryDirectory() as t, contextlib.redirect_stdout(io.StringIO()):      # every fighter is asked for a cape, but for those that say no
    os.makedirs(os.path.join(t, 'install', 'obj'))
    open(os.path.join(t, 'install', 'obj', 'p_one100_1p.gmo'), 'wb').close()
    old, cloth.bake = cloth.bake, lambda *a, **k: b'x'
    assert [cloth.write(0, 0, {'mod': {'code': 'one100'}, **k}, t) for k in ({}, {'cloth': False})] == [['p_one100_1p.cloth'], []]
    cloth.bake = old
# the cape's collision skin: a hanging point goes with the bone 012 swings the drawn piece with; one of the body, or far from any vertex, stays
_sk = (np.array([[0, 1, 0], [0, 1, 0], [0, 3, 0.]]), np.zeros((3, 3)), np.zeros((3, 3), int), np.tile([1., 0, 0], (3, 1)), np.array([True, False, True]))
(_, _, _b, _w, _), _n = cloth.swung(_sk, np.array([[0, 1.01, 0]]), np.array([[7, 2, 0, 0]]), np.array([[0.6, 0.4, 0, 0]]), [7])
assert _n == 1 and _b.tolist() == [[7, 2, 0], [0, 0, 0], [0, 0, 0]] and np.allclose(_w[0], [0.6, 0.4, 0]), (_n, _b, _w)
def fails(*a):
    raise ValueError('no such cape')
real = [(m, n, getattr(m, n)) for m, n in ((charmod, 'Disc'), (archive, 'NTArchive'), (voices, 'make'), (portraits, 'make'), (portraits, 'Pictures'),
                                           (PO, 'write'), (cloth, 'write'), (strands, 'write'), (creature, 'write'), (sparks, 'write'), (move_effects, 'write'))]
for m, n, _ in real:
    setattr(m, n, lambda *a: None)
ran = []
voices.make, portraits.make, cloth.write = lambda *a: ({'install/v.scd': b'x'}, 0), lambda *a: {}, fails
# Golbez's dragon: NT pulls its body out to kilometres or pushes it together as it comes and goes; ours keeps its length, in one piece, and is gone at both ends
rest_ = np.linspace(0, 700, 50)
line_ = lambda k: np.c_[np.tile([0.0, 0, 0, 1], (50, 1)), np.zeros((50, 2)), rest_ * k]
def body_(k, t):
    b, s = creature.drawn(line_(k), rest_, t, 6, 60)
    return np.c_[b[:, :4] * s[:, None], b[:, 4:] / 100]
way_ = np.stack([body_(np.interp(t, (6, 16, 50, 60), (90, 1, 1, .4)), t) for t in np.clip(np.arange(0, 70, 2), 6, 60)])
assert creature.faults(way_) == [] and (np.linalg.norm(way_[14, :, :4], axis=1) > .99).all() and abs(way_[14, -1, 6] - 7.0) < .01
assert np.linalg.norm(way_[..., 4:], axis=-1).max() < 8.1
bad_ = way_.copy(); bad_[14, 20:30, :4] = 0
assert creature.faults(bad_) == ['in pieces']
assert [f.split()[0] for f in creature.faults(np.stack([np.c_[line_(k)[:, :4], line_(k)[:, 4:] / 100] for k in (1, 9, 1)]))] == ['there', 'torn:', 'jumps']
for name_, (packs_, keys_) in creature.STRIKES.items():                       # (6: the one before has gone by then)
    assert keys_[0][0] >= 6 and all(a[0] < b[0] and a[1] < b[1] for a, b in zip(keys_, keys_[1:])) and keys_[-1][0] - keys_[0][0] > 2 * creature.SLIDE, name_

PO.write, strands.write, creature.write, sparks.write, move_effects.write = (lambda *a, x=x: ran.append(x) for x in ('poses', 'strands', 'summons', 'effects', 'shapes'))
with tempfile.TemporaryDirectory() as t, contextlib.redirect_stdout(io.StringIO()) as said:
    N.extras('', '', t, {'mod': {'code': 'one100'}})
    assert os.path.isfile(t + '/install/v.scd')
assert ran == ['poses', 'strands', 'summons', 'effects', 'shapes'] and said.getvalue() == 'WARNING: cloth: ValueError: no such cape\n', (ran, said.getvalue())
for m, n, f in real:
    setattr(m, n, f)

# what a build left out is said on the installer's last page, in words; a fighter that is not ready is not named there
N.LEFT_OUT.update({'tidus': ['cloth', 'voices'], 'golbez': ['voices'], 'kefka': ['cloth']})
note = N.left_out_note(['tidus', 'golbez'])
assert note.startswith('NOTE: ') and 'NT voices: Golbez, Tidus' in note and 'cloth: Tidus' in note and 'Kefka' not in note, note
assert not N.left_out_note(['cloud'])

# ... collected from the build's own lines
real_popen = N.subprocess.Popen
cards = []                                                                         # (what each build is told of the graphics card)
N.subprocess.Popen = lambda *a, **k: cards.append(k['env'].get('NTMOD_GPU')) or types.SimpleNamespace(stdout=['WARNING: cloth: ValueError: x\n', 'WARNING: one100: no Japanese voices\n'], wait=lambda: 0)
with tempfile.TemporaryDirectory() as t, contextlib.redirect_stdout(io.StringIO()):
    real_build_one(types.SimpleNamespace(work=t, light=set()), '', 'kain', t + '/out', None)
    real_build_one(types.SimpleNamespace(work=t, light=set()), '', 'noctis', t + '/out', None)
N.subprocess.Popen = real_popen
assert cards == [os.environ.get('NTMOD_GPU'), '0'], cards                          # an added fighter never on the card: his files are compared with the game's list
assert N.LEFT_OUT['kain'] == ['cloth'], N.LEFT_OUT

# the NT music: a missing program is said (exit 0, nothing made); --off takes ours out, never a mod of the player's own
from ntmod import music
with tempfile.TemporaryDirectory() as t:
    folder, have = t + '/mods/nt-music', (music.programs, N.find_nt)
    music.programs = lambda: ('ff', None, ['atracdenc'])
    with contextlib.redirect_stdout(io.StringIO()) as said:
        assert N.main(['music', '--work', t]) == 0
    assert said.getvalue().startswith('NOTE: Dissidia NT music was left out') and 'Not found: atracdenc (' in said.getvalue() and not os.path.exists(folder)
    music.programs, N.find_nt = lambda: ('ff', 'enc', []), lambda given=None: 'nt'
    music.convert, real_convert = lambda nt, f, *a, **k: len(music.TRACKS) - 2, music.convert
    archive.NTArchive, real_archive = lambda nt: nt, archive.NTArchive
    with contextlib.redirect_stdout(io.StringIO()) as said:
        assert N.main(['music', '--work', t, '--if-outdated']) == 0 and not said.getvalue()      # never chosen: an update adds nothing
        assert N.main(['music', '--work', t]) == 0
    assert 'NOTE: 2 of %d' % len(music.TRACKS) in said.getvalue()
    music.convert, archive.NTArchive = real_convert, real_archive
    put(folder + '/mod.json', {'source': N.SOURCE})
    with contextlib.redirect_stdout(io.StringIO()):
        assert N.main(['music', '--work', t, '--off']) == 0 and not os.path.exists(folder)
    put(folder + '/mod.json', {'source': 'mine'})
    with contextlib.redirect_stdout(io.StringIO()):
        assert N.main(['music', '--work', t, '--off']) == 0 and os.path.exists(folder)
    music.programs, N.find_nt = have
# a stopped or damaged conversion: the finished tracks are kept and listed, the next run makes the others; a list without a track in it is no error
with tempfile.TemporaryDirectory() as t:
    folder, made = t + '/nt-music', []

    def at3(data, out, encoder, ffmpeg):
        if data == 'stop' and len(made) >= 5:
            raise KeyboardInterrupt
        if data == 'odd':
            raise struct.error('short')
        made.append(out)
        open(out, 'w').close()
        return 90
    real_at3, music.at3 = music.at3, at3
    nt = lambda d: type('NT', (), {'read': lambda self, p: d})()
    assert music.convert(nt('odd'), folder, 'enc', 2, log=lambda s: None) == 0 and not music.complete(folder)
    try:
        music.convert(nt('stop'), folder, 'enc', 1, log=lambda s: None)
        raise AssertionError
    except KeyboardInterrupt:
        pass
    assert len(made) == 5 and N.ours(t, 'nt-music') and len(open(folder + '/bgm/music.add').readlines()) == 6
    assert music.convert(nt(''), folder, 'enc', 4, log=lambda s: None) == len(music.TRACKS) == len(made) and music.complete(folder)
    music.at3 = real_at3

# a second body's own scene (Cecil's Paladin): its script carries the body, and the file says which motion it is, counted from the model's last
from ntmod import cast, scenes
import numpy as np
import struct
key = 1200 | 1 << 16
shots = scenes.shot_table({key: (np.zeros((2, 3)), np.tile(np.eye(3), (2, 1, 1)), np.ones(2), np.zeros((2, 3)), [1])}, forms=[(key, 1)])
assert struct.unpack_from('<4sIII', shots) == (b'NTSH', 1, key, 2) and shots[-16:] == b'FORM' + struct.pack('<III', 1, key, 1)
assert b'FORM' not in scenes.shot_table({}) and cast.CAST['for100']['form_scenes'] == {1: (1200,)}
assert set(cast.CAST['for100']['form_scenes']) <= set(cast.CAST['for100']['ex']) and set(cast.CAST['for100']['form_scenes'][1]) <= set(scenes.EVENTS)

# the release's own programs win over $ATRACDENC and the PATH
with tempfile.TemporaryDirectory() as t:
    exe = '.exe' if sys.platform == 'win32' else ''
    for n in ('ffmpeg', 'atracdenc'):
        put(t + '/' + n + exe, '')
        os.chmod(t + '/' + n + exe, 0o755)
    old, music.BUNDLED, os.environ['ATRACDENC'] = music.BUNDLED, t, '/elsewhere/atracdenc'
    assert music.programs()[2] == [] and [os.path.dirname(p) for p in music.programs()[:2]] == [t, t], music.programs()
    music.BUNDLED = t + '/none'
    assert music.programs()[1] == '/elsewhere/atracdenc'
    music.BUNDLED = old
    del os.environ['ATRACDENC']

# the release carries every module and data file the build reads
sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'release')))
if os.path.isdir(sys.path[0]):
    from assemble import game_keep
    here = os.path.dirname(os.path.abspath(__file__))
    for f in os.listdir(here + '/ntmod'):
        if f.endswith(('.py', '.json')):
            assert game_keep('tools/ntmod/' + f), f

print('ok')
