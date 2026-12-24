#!/usr/bin/env python3
"""HDR output check (docs/GRAPHICS.md "Highlight layer"), on any machine: PSPRECOMP_VK_TEST_HDR runs the HDR path without an HDR display.
  hdr_check.py --work <work folder>
1. boot: logos, title and menus with HDR Highlights High: no pixel may exceed paper white (text and logos were lifted unevenly before).
2. Terra's Meltdown: the blast must exceed 2x paper white, while the "Meltdown" name plate and the bare floor stay at or
   below it, and its fire must glow in colour, not only in white.
3. Stage 5: gradient smoothing (PSPRECOMP_HDR_DEBAND=2 puts the unsmoothed green into alpha) removes part of the
   banding in smooth areas and never moves a pixel by more than 2 of 255 steps.
4. Crystal World: a crystal marked in stage_lights.txt glows, unmarked it does not.
5. Pandaemonium, Top Floor: a glowing ice spike behind the battle HUD does not shine through the portrait."""
import argparse, glob, os, shutil, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
W, H, PAPER = 960, 544, 203.0
os.environ.update(BT_WINDOW='%dx%d' % (W, H), BT_RENDER_SCALE='2')
import battle_test as bt

ENV = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_RUMBLE': '0', 'PSPRECOMP_NO_DEVICE_RUMBLE': '1', 'SDL_AUDIODRIVER': 'dummy',
       'PSPRECOMP_RENDERER': 'vulkan', 'PSPRECOMP_VSYNC': '0', 'PSPRECOMP_HDR': '1', 'PSPRECOMP_VK_TEST_HDR': '1', 'PSPRECOMP_HDR_BOOST': '3',
       'PSPRECOMP_HDR_GAMUT': '0', 'PSPRECOMP_HDR_PAPER': '%d' % PAPER}


def pictures(d):   # each frame, 1.0 = paper white, top row first
    for f in sorted(glob.glob(d + '/*.f32')):
        if os.path.getsize(f) != W * H * 16:   # still being written
            continue
        yield np.fromfile(f, np.float32).reshape(H, W, 4)[::-1, :, :3] * 80 / PAPER


def frames(d):   # each frame's brightest channel per pixel
    return (a.max(2) for a in pictures(d))


def wait_pictures(out, n, limit=90):   # until n whole pictures are recorded: the frame they are due at comes later on a busy PC
    end = time.time() + limit
    while time.time() < end and sum(os.path.getsize(f) == W * H * 16 for f in glob.glob(out + '/rec/*.f32')) < n:
        time.sleep(0.1)


def game(work, out, env, script=None):
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out + '/rec')
    xp, disp = bt.start_xvfb()
    return xp, bt.Game(os.path.abspath(os.path.expanduser(work)), 30, out, disp, bt.free_port(), script=script, extra_env=env)


def box(a, n):   # mean over n x n pixels
    c = np.pad(a.astype(np.float64), ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    return (c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]) / (n * n)


def smoothing(d):   # each raw frame: share of the banding left in smooth areas, largest change (in 8-bit steps), number of smooth pixels
    for f in sorted(glob.glob(d + '/*.f32')):
        a = np.fromfile(f, np.float32).reshape(H, W, 4) * 80 / PAPER
        enc = lambda v: np.where(v <= 0.0031308, v * 12.92, 1.055 * np.maximum(v, 1e-9) ** (1 / 2.4) - 0.055) * 255
        on, off = enc(a[..., 1]), enc(a[..., 3])
        dark = a[..., :3].max(2) < 1.0   # not lifted by the highlights
        n = 17
        var = box(off * off, n) - box(off, n) ** 2
        ok = (var > 0.02) & (var < 0.5) & (box(dark, n) > 0.999)   # one or two steps in the window, nothing else
        band = [np.abs(box(x, 3)[7:-7, 7:-7] - box(x, n))[ok].mean() if ok.any() else 1.0 for x in (on, off)]
        yield band[0] / band[1], float(np.abs(on - off)[dark].max()), int(ok.sum())


def boot(work, out):
    xp, g = game(work, out, ENV)
    n, worst = 0, 0.0
    try:
        g.start()
        g.wait_log(r'Debug socket listening', 60)
        t0 = time.time()
        while time.time() - t0 < 35 and g.alive():
            g.cmd('REC 1 %s/rec' % out)
            if time.time() - t0 > 22:
                g.press('cross')
            time.sleep(0.4)
            for a in frames(out + '/rec'):
                n, worst = n + 1, max(worst, float(a.max()))
            for f in glob.glob(out + '/rec/*'):
                os.remove(f)
    finally:
        g.stop()
        xp.terminate()
    ok = n >= 30 and worst <= 1.01
    print('%s boot: %d frames, brightest %.2fx paper white' % ('PASS' if ok else 'FAIL', n, worst))
    return ok


def meltdown(work, out):
    s = out + '.txt'
    with open(s, 'w') as f:
        f.write('600 tap CROSS 100\n1000 action 1496 player\n1100 rec 1 %s/rec\n1300 rec 1 %s/rec\n4000 mark end\n' % (out, out))
    env = dict(ENV, **bt.fast_boot_env())
    env.update(PSPRECOMP_TEST_PLAYER_CHAR=str(bt.CHAR_ID['terra']), PSPRECOMP_TEST_DIRECT_BATTLE=bt.DIRECT_WALK)
    xp, g = game(work, out, env, s)
    try:
        g.start()
        bt.walk_direct(g)
        time.sleep(6)
    finally:
        g.stop()
        xp.terminate()
    fr = list(frames(out + '/rec'))
    blast = min((float(a[160:440].max()) for a in fr), default=0.0)
    plate = max((float(a[28:66, 390:570].max()) for a in fr), default=9.0)
    floor = max((float((a[300:400, 20:200] > 1.01).mean()) for a in fr), default=1.0)   # a spark or two may fly past
    colour = max((int(((a.max(2) > 1.2) & (a.min(2) < 0.6 * a.max(2))).sum()) for a in pictures(out + '/rec')), default=0)
    ok = len(fr) == 2 and blast > 2 and plate <= 1.01 and floor < 0.005 and colour > 1000
    print('%s Meltdown: %d frames, blast %.2fx, name plate %.2fx paper white, %.2f%% of the floor and %d coloured pixels above it' % ('PASS' if ok else 'FAIL', len(fr), blast, plate, 100 * floor, colour))
    return ok


def gradients(work, out):   # stage 5 has large smooth areas
    s = out + '.txt'
    with open(s, 'w') as f:
        f.write('600 tap CROSS 100\n1100 rec 1 %s/rec\n1500 rec 1 %s/rec\n4000 mark end\n' % (out, out))
    env = dict(ENV, **bt.fast_boot_env(stage=5))
    env.update(PSPRECOMP_HDR_DEBAND='2', PSPRECOMP_TEST_PLAYER_CHAR=str(bt.CHAR_ID['terra']), PSPRECOMP_TEST_DIRECT_BATTLE=bt.DIRECT_WALK)
    for _ in range(6):   # the start spot is random, and from one of them the camera sees only bricks: nothing smooth to measure, so another fight
        xp, g = game(work, out, env, s)
        try:
            g.start()
            bt.walk_direct(g)
            wait_pictures(out, 2)
        finally:
            g.stop()
            xp.terminate()
        sm = list(smoothing(out + '/rec'))
        if len(sm) < 2 or min(n for _, _, n in sm) > 2000:
            break
    ok = len(sm) >= 2 and all(left < 0.85 and most <= 2.0 and n > 2000 for left, most, n in sm)
    print('%s gradients: %s' % ('PASS' if ok else 'FAIL', ', '.join('%.0f%% of the banding left, largest change %.2f steps, %d smooth pixels' % (100 * l, m, n) for l, m, n in sm)))
    return ok


def shine(work, out):   # Crystal World's crystals glow when marked, and only then
    lights = out + '.lights'
    s = out + '.txt'
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(s, 'w') as f:
        f.write('600 tap CROSS 100\n1100 rec 1 %s/rec\n4100 rec 1 %s/rec\n6000 mark end\n' % (out, out))
    line = '# Controls\nstage 9\nshine 61edd277 0000011a %d\n'
    with open(lights, 'w') as f:
        f.write(line % 0)
    env = dict(ENV, **bt.fast_boot_env(stage=9))
    env.update(PSPRECOMP_STAGE_LIGHTS=os.path.abspath(lights), PSPRECOMP_TEST_PLAYER_CHAR=str(bt.CHAR_ID['terra']), PSPRECOMP_TEST_DIRECT_BATTLE=bt.DIRECT_WALK)
    xp, g = game(work, out, env, s)
    try:
        g.start()
        bt.walk_direct(g)
        wait_pictures(out, 1)   # marked once the first picture is there
        with open(lights, 'w') as f:
            f.write(line % 3)
        wait_pictures(out, 2)
    finally:
        g.stop()
        xp.terminate()
    n = [int((a > 1.2).sum()) for a in frames(out + '/rec')]
    ok = len(n) >= 2 and n[-1] > 200 and n[0] < n[-1] / 2   # (a summon's beam can be in the first picture)
    print('%s stage pieces: %s pixels above paper white, unmarked and marked' % ('PASS' if ok else 'FAIL', n))
    return ok


def portrait(work, out):   # a marked ice spike stands behind Terra's portrait
    from stage_shine import views
    os.makedirs(os.path.dirname(out), exist_ok=True)
    lights = out + '.lights'
    with open(lights, 'w') as f:
        f.write('# Controls\nstage 21\nshine c86e487f 0000011a 1\nshine 35b8281c 0000011a 1\n')
    pics, _ = views(work, out, 21, {'PSPRECOMP_STAGE_LIGHTS': os.path.abspath(lights)}, (2200, 3400))
    # only the solid face and bust: beside the hair and under the frame the ice is in plain sight
    n = [(int((p.max(2) > 1.2).sum()), int((p[460:515, 45:95].max(2) > 1.01).sum())) for p in pics]
    ok = len(n) >= 2 and all(glow > 5000 and through < 20 for glow, through in n)
    print('%s portrait: %s pixels above paper white, in the picture and in the portrait' % ('PASS' if ok else 'FAIL', n))
    return ok


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', default='/tmp/hdr_check')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor() as p:
        r = [p.submit(f, a.work, '%s/%s' % (os.path.abspath(a.out), f.__name__)) for f in (boot, meltdown, gradients, shine, portrait)]
    sys.exit(0 if all(x.result() for x in r) else 1)
