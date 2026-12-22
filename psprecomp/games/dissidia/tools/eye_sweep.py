#!/usr/bin/env python3
"""eye_sweep.py - short fights, one change each, and what the stuck-eye detector says about each (framerate.cpp [EYESTUCK]).

  eye_sweep.py --work DIR --out DIR [--only NAME,..] [--chars 0-32] [--seconds 60] [--jobs 4]

Without --chars it runs the trigger cases below; with it, one fight per character (the player attacks, enters EX Mode, bursts, summons).
Pausing: sps_menus.py --pauses (the script's clock stops in the pause menu).
Prints one row per fight: the number of [EYESTUCK] lines and the first one."""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def mash(sec, start=5000):
    """Forward + attacks, with EX Mode, a summon and an assist now and then."""
    L, t, n = [], start, 0
    while t < sec * 1000:
        L += ['%d set - 128 0' % t, '%d tap CIRCLE' % (t + 500), '%d tap SQUARE' % (t + 1100), '%d tap CROSS' % (t + 1500)]
        n += 1
        if n % 4 == 0:
            L += ['%d gauge 0 10000' % (t + 1700), '%d tap %s 200' % (t + 1800, ('R+SQUARE', 'L+CIRCLE', 'R+CIRCLE')[n // 4 % 3])]
        t += 2100
    return L


def cases(sec):
    c = {'fps_%s' % f: ('plain', f, [], mash(sec)) for f in (30, 60, 90, 120, 1000)}
    c.update({
        'idle': ('plain', 60, [], []),
        'logic30_off': ('plain', 60, ['PSPRECOMP_LOGIC30=0'], mash(sec)),
        'exburst': ('plain', 60, [], mash(sec) + ['%d exburst %s' % (t, w) for t, w in ((12000, 'player'), (30000, 'cpu'), (45000, 'player'))]),
        'ko': ('plain', 60, ['PSPRECOMP_TAGTEAM_DEBUG_LOWHP=10'], mash(sec)),
        'tag_2v2': ('2v2', 60, [], mash(sec)),
        'tag_ko': ('2v2', 60, ['PSPRECOMP_TAGTEAM_DEBUG_LOWHP=10'], mash(sec)),
        'ffa4': ('ffa4', 60, [], mash(sec)),
        'slow_ge': ('plain', 60, ['PSPRECOMP_GE_SLOW=20:3'], mash(sec)),
    })
    return c


def run(a, name, mode, fps, env, script, extra=()):
    out = os.path.join(a.out, name)
    os.makedirs(out, exist_ok=True)
    sp = os.path.join(out, 'case.txt')
    key = lambda l: int(l.split()[0])
    with open(sp, 'w') as f:
        f.write('\n'.join(sorted(script, key=key) + ['%d quit' % (a.seconds * 1000)]) + '\n')
    cmd = [sys.executable, os.path.join(HERE, 'fast_start.py'), mode, '--work', a.work, '--out', out, '--fps', str(fps), '--script', sp] + list(extra)
    for kv in env:
        cmd += ['--env', kv]
    r = subprocess.run(cmd, capture_output=True, text=True)
    lg = os.path.join(out, 'run_%d.log' % fps)
    hits = [l.strip() for l in open(lg, errors='replace') if '[EYESTUCK]' in l] if os.path.exists(lg) else []
    if r.returncode and not (os.path.exists(lg) and '[FIGHTER] gt=' in open(lg, errors='replace').read()):
        return name, -1, (r.stdout + r.stderr)[-200:].replace('\n', ' ')
    # (a fight that ends before the script's `quit` stops the game clock: the run times out, its lines still count)
    return name, len(hits), hits[0] if hits else ''


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--work', required=True)
    p.add_argument('--out', required=True)
    p.add_argument('--only', default='')
    p.add_argument('--chars', default='')
    p.add_argument('--seconds', type=int, default=60)
    p.add_argument('--jobs', type=int, default=4)
    a = p.parse_args()
    a.work, a.out = os.path.abspath(a.work), os.path.abspath(a.out)
    if a.chars:
        ids = [i for part in a.chars.split(',') for lo, hi in [(part.split('-') * 2)[:2]] for i in range(int(lo), int(hi) + 1)]
        todo = [('char_%02d' % i, 'plain', 60, [], mash(a.seconds) + ['40000 exburst player'], ('--player', str(i), '--cpu', str(ids[(k + 1) % len(ids)]))) for k, i in enumerate(ids)]
    else:
        todo = [(n,) + v for n, v in cases(a.seconds).items() if not a.only or n in a.only.split(',')]
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for name, n, first in ex.map(lambda t: run(a, *t), todo):
            print('%-14s %s %s' % (name, 'did not run' if n < 0 else '%d line(s)' % n, re.sub(r'^\[EYESTUCK\] ', '', first)), flush=True)
            bad += n != 0
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
