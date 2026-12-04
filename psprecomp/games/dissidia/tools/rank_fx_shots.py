#!/usr/bin/env python3
"""rank_fx_shots.py - screenshots of the rank-change effects (rank_fx.cpp, issue #179) with the fake-server test switch, in a fast-start fight.

  rank_fx_shots.py --work W --out DIR            # up at 0.3 / 1.0 / 2.0 s, ranked at 2.0 s, top 3 (1st, 3rd) at 0.6 / 1.6 / 3.5 s
One fast_start run per picture (PSPRECOMP_TEST_RANK fakes the answer, PSPRECOMP_TEST_RANK_FX=1 shows the effect in the fight, PSPRECOMP_TEST_RANK_FREEZE=<s>
renders that one moment). BT_GPU=1 renders on the GPU without Xvfb (docs/testing.md). Output: DIR/<name>.png."""
import argparse, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = [('up_030', 0.3, 'up:12:9'), ('up_100', 1.0, 'up:12:9'), ('up_200', 2.0, 'ranked:0:7'),
         ('top_060', 0.6, 'top3:5:1'), ('top_160', 1.6, 'top3:5:1'), ('top_350', 3.5, 'top3:9:3')]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--work', required=True); ap.add_argument('--out', required=True)
    a = ap.parse_args()
    from PIL import Image
    os.makedirs(a.out, exist_ok=True)
    env = dict(os.environ, BT_GPU=os.environ.get('BT_GPU', '1'))
    for name, t, fake in CASES:
        d = os.path.join(a.out, name)
        subprocess.run([sys.executable, '-I', os.path.join(HERE, 'fast_start.py'), 'plain', '--work', a.work, '--out', d, '--seconds', '12', '--shots', '10',
                        '--env', 'PSPRECOMP_TEST_RANK=' + fake, '--env', 'PSPRECOMP_TEST_RANK_FX=1', '--env', 'PSPRECOMP_TEST_RANK_AT=0.5',
                        '--env', 'PSPRECOMP_TEST_RANK_FREEZE=%g' % t], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
        src = os.path.join(d, 'battle_gl_010.tga')
        Image.open(src).convert('RGB').save(os.path.join(a.out, name + '.png'))
        print(name, 'ok')


if __name__ == '__main__':
    main()
