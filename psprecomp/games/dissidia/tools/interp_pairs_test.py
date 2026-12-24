#!/usr/bin/env python3
"""Stage pieces keep their in-between pictures at 120 fps while the camera turns (docs/frame-rate.md "30 Hz logic"): copies of one mesh are paired by place, so a
copy that enters the view does not freeze the others for a gameplay frame.
  interp_pairs_test.py --work W --out O [--stages 21,16]     about 30 s; --env PSPRECOMP_INTERP_PAIR_OLD=1 fails it"""
import argparse, os, re, shutil, sys, time
from concurrent.futures import ThreadPoolExecutor
import hdr_check as h
import battle_test as bt


def one(work, out, stage, extra):
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    with open(out + '/script.txt', 'w') as f:   # a script is what makes the runtime report the start of the battle
        f.write('60000 mark end\n')
    env = dict(h.ENV, **bt.fast_boot_env(stage=stage))
    env.update({'PSPRECOMP_INTERP_LOG': '100000', 'PSPRECOMP_LOGIC30': '1', 'PSPRECOMP_TEST_NO_AI': '1',
                'PSPRECOMP_TEST_PLAYER_CHAR': str(bt.CHAR_ID['terra']), 'PSPRECOMP_TEST_DIRECT_BATTLE': bt.DIRECT_WALK}, **extra)
    xp, disp = bt.start_xvfb()
    g = bt.Game(work, 120, out, disp, bt.free_port(), script=out + '/script.txt', extra_env=env)
    try:
        g.start()
        bt.walk_direct(g)
        with open(g.log, errors='replace') as f:
            skip = len(f.read())
        g.cmd('A2 200 128 60000')
        time.sleep(10)
    finally:
        g.stop()
        xp.terminate()
    with open(g.log, errors='replace') as f:
        rows = re.findall(r'\[INTERP\] .*?: (\d+) 3D draws, (\d+) blended, \d+ no match, \d+ far \((\d+) of', f.read()[skip:])
    left = [(int(n) - int(b) - int(v), int(n)) for n, b, v in rows if int(n) > 200]
    left = [x for x, n in left if x < n / 2]   # more than half: a camera cut, meant to jump
    bad = sum(x > 10 for x in left)
    ok = len(left) > 200 and bad <= len(left) * 0.02
    print('%s stage %d: %d of %d frames have more than 10 pieces without an in-between position (worst %d)' % ('PASS' if ok else 'FAIL', stage, bad, len(left), max(left, default=0)), flush=True)
    return ok


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--stages', default='21,16')
    ap.add_argument('--env', action='append', default=[])
    a = ap.parse_args()
    with ThreadPoolExecutor(3) as p:
        r = list(p.map(lambda s: one(os.path.abspath(os.path.expanduser(a.work)), '%s/%s' % (os.path.abspath(a.out), s), int(s), dict(e.split('=', 1) for e in a.env)), a.stages.split(',')))
    sys.exit(0 if all(r) else 1)
