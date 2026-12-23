#!/usr/bin/env python3
"""Before / after pictures of ray-traced stage lights (docs/VULKAN_PORT.md "Stage looks and stage lights"): one run and one frozen camera per
stage, only stage_lights.txt changes between the two pictures. Needs a GPU with ray query.
  stage_lights_ab.py --work W --out O --stages 9,16 --lights NEW.txt [--before OLD.txt]   sheet per stage: before | after, a row per view
  stage_lights_ab.py --work W --out O --stages 9 --lights NEW.txt --fps                   the same + frames/s and GPU ms, 3 alternating pairs
Without --before the left side is the lights the game ships with. A lights file may hold several stages. --views FILE: one view per line
(`<stage> <eye x y z> <target x y z> [zoom]`, or `<stage> home <x> <z> [y]`: the game's own camera with the fighters put there), else four views
around the fighters. The game leaves out what its own camera does not see, glowing pieces too: judge those with `home` views. --rt 0: ray tracing off (nothing may change)."""
import argparse, glob, math, os, re, statistics, sys, time
from concurrent.futures import ThreadPoolExecutor
os.environ.setdefault('BT_WINDOW', '1280x720')
os.environ.setdefault('BT_RENDER_SCALE', '3')
os.environ.setdefault('BT_WIDESCREEN', '1')
import numpy as np
from PIL import Image, ImageDraw
import battle_test as bt

ENV = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_RUMBLE': '0', 'PSPRECOMP_NO_DEVICE_RUMBLE': '1', 'PSPRECOMP_NO_PADS': '1', 'PSPRECOMP_TEST_NO_AI': '1', 'SDL_AUDIODRIVER': 'dummy',
       'PSPRECOMP_RENDERER': 'vulkan', 'PSPRECOMP_VSYNC': '0', 'PSPRECOMP_SHOT_FULL': '1', 'PSPRECOMP_VK_PASSPROF': '1', 'PSPRECOMP_GLOW_LOG': '1'}
HELP = '# Controls: written by stage_lights_ab.py\n'   # without this word the game rewrites the file with its help text


def around(p, q):
    """four views of the middle between the fighters, from 9 away and a little above"""
    c = [(a + b) / 2 for a, b in zip(p, q)]
    return [(c[0] + 9 * math.cos(a), c[1] + 2.5, c[2] + 9 * math.sin(a), c[0], c[1] + 0.3, c[2], 1.0) for a in (math.pi / 2, 0, -math.pi / 2, math.pi)]


def stage(a, sid):
    out = os.path.join(a.out, 'run%d' % sid)
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(out + '/run_*.log') + glob.glob(out + '/go*[0-9]'):
        os.remove(f)   # an earlier run's marks would be taken for this one's
    live, script = out + '/lights.txt', out + '/script.txt'

    def use(path):
        text = open(path).read() if path else ''
        with open(live + '.tmp', 'w') as f:
            f.write(HELP + text)
        os.replace(live + '.tmp', live)
        time.sleep(2.5)   # the game looks at the file once a second
    with open(script, 'w') as f:
        f.write('600 tap CROSS 100\n1000 waitidle 6000\n+0 home 3.0\n+500 where\n+0 mark ready\n+0 batch %s/go0\n' % out)
    env = dict(ENV, **bt.fast_boot_env(stage=sid))
    env.update(PSPRECOMP_STAGE_LIGHTS=live, PSPRECOMP_TEST_PLAYER_CHAR=str(bt.CHAR_ID['terra']), PSPRECOMP_TEST_DIRECT_BATTLE=bt.DIRECT_WALK,
               PSPRECOMP_CONTACT_SHADOWS='3', PSPRECOMP_FPS='240')
    if a.rt:
        env['PSPRECOMP_VK_RT'] = str(a.rt)   # off = not set, as the settings menu does it (with 0 the game crashes, testing.md)
    env.update(e.split('=', 1) for e in a.env)
    xp, disp = bt.start_xvfb()
    g = bt.Game(os.path.abspath(os.path.expanduser(a.work)), 240, out, disp, bt.free_port(), script=script, extra_env=env)
    log = lambda: open(g.log, errors='replace').read()
    try:
        use(a.before)
        g.start()
        bt.walk_direct(g)
        end = time.time() + 40
        while 'mark ready' not in log():
            if time.time() > end or not g.alive():
                raise RuntimeError('the fight did not get ready, see %s' % g.log)
            time.sleep(0.2)
        text = log()
        if a.rt and not re.search(r'\[VK\] device: .*\[ray query\]', text):
            raise RuntimeError('no ray query on this GPU: %s' % (re.findall(r'\[VK\] device: .*', text) or 'no Vulkan')[0])
        where = {int(m[0]): tuple(map(float, m[1:])) for m in re.findall(r'\[TEST\] where (\d) (\S+) (\S+) (\S+)', text)}
        views = [v[1:] for v in a.views if v[0] == sid] or around(where[0], where[1])
        g.cmd('DCAM 1')
        time.sleep(3)   # its toast goes away

        def picture(name, i):
            p = '%s/%s%d.tga' % (out, name, i)
            g.cmd('S ' + p)
            return Image.open(p).convert('RGB')

        def look(v):
            g.cmd('DCAM LOOK ' + ' '.join('%.4f' % x for x in v))
            time.sleep(0.6)

        def home(*at):   # x z [y]
            nonlocal n_go
            g.cmd('DCAM 0')
            with open(out + '/go.tmp', 'w') as f:
                f.write('+0 home 3.0 %s\n+1500 where\n+0 mark placed%d\n+0 batch %s/go%d\n' % (' '.join('%g' % v for v in at), n_go, out, n_go + 1))
            os.replace(out + '/go.tmp', '%s/go%d' % (out, n_go))
            g.wait_log('mark placed%d' % n_go, 20)
            n_go += 1
            g.cmd('DCAM 1')
            time.sleep(3)
        n_go = 0
        before, after = [None] * len(views), [None] * len(views)
        fixed = [i for i, v in enumerate(views) if v[0] != 'home']
        for i in fixed:
            look(views[i])
            before[i] = picture('before', i)
        if fixed:
            use(a.lights)
        for i in fixed:
            look(views[i])
            after[i] = picture('after', i)
        for i, v in enumerate(views):
            if v[0] == 'home':
                use(a.lights)   # first, so that the pieces it marks are known when the camera has turned away from them
                home(*v[1:])
                after[i] = picture('after', i)
                use(a.before)
                before[i] = picture('before', i)
        times = {'before': [], 'after': []}
        for _ in range(3 if a.fps else 0):
            for side, path in (('before', a.before), ('after', a.lights)):
                use(path)
                n = len(log())
                time.sleep(7)
                t = log()[n:]
                times[side].append([statistics.median(map(float, re.findall(rx, t))) for rx in (r'\[FPS\] ([\d.]+) GE frames/s', r'GPU ([\d.]+) ms/frame')])
    finally:
        g.stop()
        xp.terminate()
    w, h = before[0].size
    sheet = Image.new('RGB', (2 * w, h * len(views)))
    lines = []
    for i, (b, c) in enumerate(zip(before, after)):
        sheet.paste(b, (0, h * i))
        sheet.paste(c, (w, h * i))
        x, y = (np.asarray(p).astype(int) for p in (b, c))
        lines.append('  view %d: mean %.1f -> %.1f, pixels changed %.2f%%, blown out %.2f%% -> %.2f%%' % (
            i, x.mean(), y.mean(), 100 * (np.abs(x - y).max(2) > 0).mean(), 100 * (x.max(2) == 255).mean(), 100 * (y.max(2) == 255).mean()))
    ImageDraw.Draw(sheet).text((w - 60, 6), 'stage %d: before | after' % sid, fill=(255, 255, 0))
    sheet.save('%s/stage%d.png' % (a.out, sid))
    for side, t in times.items():
        if t:
            lines.append('  %s: %.1f frames/s, GPU %.3f ms' % (side, statistics.median(x[0] for x in t), statistics.median(x[1] for x in t)))
    return '\n'.join(['stage %d' % sid] + lines + sorted(set('  ' + l for l in re.findall(r'\[GLOW\].*', log()))))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--stages', default=','.join(map(str, sorted(bt.STAGE_INDEX))))
    ap.add_argument('--lights')
    ap.add_argument('--before')
    ap.add_argument('--views')
    ap.add_argument('--fps', action='store_true')
    ap.add_argument('--rt', type=int, default=3)
    ap.add_argument('--env', action='append', default=[])
    ap.add_argument('--jobs', type=int, default=2)
    a = ap.parse_args()
    a.out = os.path.abspath(os.path.expanduser(a.out))
    os.makedirs(a.out, exist_ok=True)
    a.views = [(int(f[0]), *(x if x == 'home' else float(x) for x in f[1:])) for f in (l.split() for l in open(a.views)) if f and f[0] != '#'] if a.views else []
    failed = False

    def one(s):
        try:
            return True, stage(a, s)
        except Exception as e:
            return False, 'stage %d: FAILED %r' % (s, e)
    with ThreadPoolExecutor(1 if a.fps else a.jobs) as p:   # timing needs the GPU to itself
        for ok, r in p.map(one, [int(s) for s in a.stages.split(',')]):
            failed |= not ok
            print(r, flush=True)
    sys.exit(failed)
