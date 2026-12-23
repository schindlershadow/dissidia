#!/usr/bin/env python3
"""HDR output check (docs/GRAPHICS.md "Highlight layer"), on any machine: PSPRECOMP_VK_TEST_HDR runs the HDR path without an HDR display.
  hdr_check.py --work <work folder>
1. boot: logos, title and menus with HDR Highlights High: no pixel may exceed paper white (text and logos were lifted unevenly before).
2. Terra's Meltdown: the blast must exceed 2x paper white, while the "Meltdown" name plate and the bare floor stay at or
   below it, and its fire must glow in colour, not only in white."""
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


def game(work, out, env, script=None):
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out + '/rec')
    xp, disp = bt.start_xvfb()
    return xp, bt.Game(os.path.abspath(os.path.expanduser(work)), 30, out, disp, bt.free_port(), script=script, extra_env=env)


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


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', default='/tmp/hdr_check')
    a = ap.parse_args()
    sys.exit(0 if all([boot(a.work, os.path.abspath(a.out) + '/boot'), meltdown(a.work, os.path.abspath(a.out) + '/meltdown')]) else 1)
