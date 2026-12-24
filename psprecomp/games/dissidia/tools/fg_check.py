#!/usr/bin/env python3
"""Frame generation checks (Vulkan renderer), on an Xvfb display of its own.
  fg_check.py hud --work <work folder> [--out DIR] [--scale N] [--wide] [--mode 2v2] [--script FILE]
The same direct battle at fixed game times with PSPRECOMP_FG_SPLIT=0 and =1:
  (a) the presented pictures are identical (in one of --tries pairs: the fight is not the same in every boot);
  (b) scene * (1 - hud.a) + hud.rgb equals the presented picture within 3 per channel (stacked 8-bit rounding). Only where an
      additive HUD draw saturated the 8-bit picture may the composite be brighter, on at most 0.01 % of the pixels (0.05 % in a
      shot whose name ends in _dmg: one with damage numbers). A darker composite fails;
  (c) the split is usable ([FGSPLIT] usable N / M) on at least 95 % of the presented frames.
--script: another test script (framerate.cpp "Test driver"); its `shot NAME` lines (bare names) are the pictures compared.
Each shot is written to <out>/split{0,1}/NAME.tga, with NAME.tga.scene.tga / .hud.tga next to the split=1 one."""
import argparse, os, re, shutil, sys, tempfile, threading, time
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# a fight on the spot: the player stands close to the frozen dummy and attacks (damage numbers, gauges, lock-on)
SCRIPT = """14000 home 3 -8 8
14600 tap CIRCLE
15100 tap CIRCLE
15500 shot a
15800 tap SQUARE
16400 shot b
17000 home 2 -8 8
17200 tap CIRCLE
17600 shot c
18200 tap SQUARE
18900 shot d
20000 tap CIRCLE
20500 shot e
23000 quit
"""


def rgba(path):
    return np.asarray(Image.open(path).convert('RGBA'), np.int32)


def play(a, split, names, res):
    import battle_test as bt
    out = os.path.join(a.out, 'split%d' % split)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    script = os.path.join(out, 'script.txt')
    with open(a.script) if a.script else tempfile.TemporaryFile('w+') as f:
        if not a.script:
            f.write(SCRIPT)
            f.seek(0)
        text = f.read()
    with open(script, 'w') as f:
        f.write(re.sub(r'(?m)^(\+?\d+ shot )(\S+)$', lambda m: m.group(1) + os.path.join(out, m.group(2) + '.tga'), text))
    env = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_RUMBLE': '0', 'PSPRECOMP_NO_DEVICE_RUMBLE': '1',
           'PSPRECOMP_AUTO_DESYNC': '0', 'SDL_AUDIODRIVER': 'dummy', 'PSPRECOMP_RENDERER': 'vulkan', 'PSPRECOMP_VSYNC': '0',
           'PSPRECOMP_SHOT_FULL': '1', 'PSPRECOMP_FIXED_TIME': '1', 'PSPRECOMP_VCLOCK': '1', 'PSPRECOMP_FG_SPLIT': str(split), 'PSPRECOMP_FG_DUMP': '1',
           'PSPRECOMP_TEST_GO': '/dev/null',   # the clock starts with the battle, not when the harness sees the HUD (wall-clock timed)
           'PSPRECOMP_TEST_DIRECT_BATTLE': os.path.abspath(bt.DIRECT_WALK)}
    if a.mode:
        import fast_start
        env.update(fast_start.build_env(argparse.Namespace(mode=a.mode, player='squall', cpu=None, partner=None, enemy2=None, stage=None,
                                                           stage_index=None, rules=None, judge=None, strength=None, party_save=False, boot='direct', env=[])))
    env.update(kv.split('=', 1) for kv in a.env)
    xp, disp = bt.start_xvfb()
    g = bt.Game(os.path.abspath(os.path.expanduser(a.work)), a.fps, out, disp, bt.free_port(), script=script, extra_env=env)
    try:
        g.start()
        end = time.time() + a.timeout
        while g.alive() and time.time() < end:
            time.sleep(0.5)
        if g.alive():
            raise RuntimeError('the script did not finish within %d s' % a.timeout)
    finally:
        g.stop()
        xp.terminate()
    res[split] = (out, open(g.log, errors='replace').read())


def pair(a, names):
    res = {}
    runs = [threading.Thread(target=play, args=(a, s, names, res)) for s in (0, 1)]
    for t in runs:
        t.start()
    for t in runs:
        t.join()
    return res


def differ(res, names):   # the shots whose presented pictures are not identical
    out = []
    for n in names:
        p0, p1 = (os.path.join(res[s][0], n + '.tga') for s in (0, 1))
        if not (os.path.exists(p0) and os.path.exists(p1) and np.array_equal(rgba(p0)[..., :3], rgba(p1)[..., :3])):
            out.append(n)
    return out


def hud(a):
    text = open(a.script).read() if a.script else SCRIPT
    names = re.findall(r'(?m)^\+?\d+ shot (\S+)$', text)
    # The game rolls the CPU fighter's build afresh in some boots (his max HP on the HUD differs), so two runs are not always the
    # same fight: a pair whose pictures differ is played again. A split that changes the picture differs in every pair.
    for attempt in range(a.tries):
        res = pair(a, names)
        if len(res) != 2:
            print('FAIL: a run did not finish')
            return 1
        if not differ(res, names):
            break
        print('pair %d / %d: pictures differ (%s)' % (attempt + 1, a.tries, ' '.join(differ(res, names))))
    bad = []
    log = res[1][1]
    if 'NVIDIA' in log or 'AMD' in log:
        print(next(l for l in log.splitlines() if l.startswith('[VK] device: ')))
    for n in names:
        off, on = (os.path.join(res[s][0], n + '.tga') for s in (0, 1))
        if not os.path.exists(off) or not os.path.exists(on):
            bad.append('%s: no picture' % n)
            continue
        p0, p1 = rgba(off)[..., :3], rgba(on)[..., :3]
        same = p0.shape == p1.shape and np.array_equal(p0, p1)
        if not same:
            bad.append('(a) %s: the split changed the presented picture (%s pixels)' % (n, p0.shape != p1.shape or int((p0 != p1).any(2).sum())))
        if not os.path.exists(on + '.scene.tga'):
            bad.append('(b) %s: no split' % n)
            print('%-8s (a) %s  (b) no scene / HUD layer' % (n, 'identical' if same else 'DIFFERENT'))
            continue
        s, h = rgba(on + '.scene.tga'), rgba(on + '.hud.tga')
        comp = np.clip((s[..., :3] * (255 - h[..., 3:]) + 127) // 255 + h[..., :3], 0, 255)
        if comp.shape != p1.shape:
            bad.append('(b) %s: layers %s, picture %s' % (n, comp.shape, p1.shape))
            continue
        d = np.abs(comp - p1).max(2)
        dark = (p1 - comp > 3).any(2)
        bright = (comp - p1 > 3).any(2) & ~dark
        allowed = int(dark.size * (0.0005 if n.endswith('_dmg') else 0.0001))
        covered = (h[..., 3] > 0) | (h[..., :3].max(2) > 0)
        print('%-8s (a) %s  (b) max difference %d, %d pixels darker, %d brighter (allowed %d); HUD layer covers %.1f %%' %
              (n, 'identical' if same else 'DIFFERENT', d.max(), dark.sum(), bright.sum(), allowed, 100 * covered.mean()))
        if dark.any() or bright.sum() > allowed:
            bad.append('(b) %s: %d pixels darker, %d brighter (max difference %d)' % (n, dark.sum(), bright.sum(), d.max()))
            Image.fromarray(((d > 3) * 255).astype(np.uint8)).save(on + '.diff.png')
        if not covered.any():
            bad.append('(b) %s: the HUD layer is empty' % n)
        Image.fromarray(comp.astype(np.uint8)).save(on + '.composite.png')
    # (c): the counters from the first line after the fight began to the last
    fight = log[log.find(' home: dummy at'):]
    c = [tuple(map(int, m)) for m in re.findall(r'\[FGSPLIT\] usable (\d+) / (\d+) \((\d+) presents without a mark', fight)]
    if len(c) < 2:
        bad.append('(c) no [FGSPLIT] usable lines in the fight')
    else:
        usable, marked, unmarked = (c[-1][i] - c[0][i] for i in range(3))
        share = 100.0 * usable / max(1, marked + unmarked)
        print('(c) usable %d / %d presented frames in the fight (%d of them without a mark) = %.1f %%' % (usable, marked + unmarked, unmarked, share))
        if share < 95:
            bad.append('(c) usable only %.1f %%' % share)
    for l in bad:
        print('FAIL', l)
    print('PASS' if not bad else 'FAIL (%d)' % len(bad))
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('check', choices=['hud'])
    p.add_argument('--work', required=True)
    p.add_argument('--out', default=tempfile.mkdtemp(prefix='fg_check_', dir='/var/tmp'))
    p.add_argument('--scale', type=float, default=1)
    p.add_argument('--wide', action='store_true', help='widescreen on, in a 21:9 window')
    p.add_argument('--mode', help='fast_start.py mode (2v2, ffa4, ...); default: the 1v1')
    p.add_argument('--script')
    p.add_argument('--tries', type=int, default=10, help='pairs of runs to get two runs of the same fight')
    p.add_argument('--fps', type=int, default=60)
    p.add_argument('--timeout', type=int, default=300)
    p.add_argument('--env', action='append', default=[], metavar='K=V')
    a = p.parse_args()
    a.out = os.path.abspath(a.out)
    os.environ.update(BT_RENDER_SCALE='%g' % a.scale, BT_WIDESCREEN='1' if a.wide else '0',
                      BT_WINDOW=os.environ.get('BT_WINDOW', '1280x544' if a.wide else '960x544'))
    os.environ.pop('BT_GPU', None)
    print('out:', a.out)
    return hud(a)


if __name__ == '__main__':
    sys.exit(main())
