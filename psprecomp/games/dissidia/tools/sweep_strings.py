#!/usr/bin/env python3
"""Do all hits of a fighter's strings connect? Every command of a moveset source (moves.json), begun at several distances and with early and late
presses, against a foe who only reacts to hits. Prints the steps of each trial with a * for every bravery hit and an H for one without (HP attacks): a step with neither has missed.

  sweep_strings.py --work W --mods M --char 35 --source MOD/moveset/p_nct200 [--air 0xAA,0xAC] [--far 1.5,3,5,8] [--jobs 4]"""
import argparse
import concurrent.futures
import json
import os
import re
import shutil
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.setdefault('BT_NO_AI_ONLY', '1')   # the foe reacts to hits (battle_test freezes it otherwise: nothing moves it, later hits miss)
os.environ.setdefault('BT_GPU', '1')
import battle_test as bt                     # noqa: E402

SPOT = '14 0'                                # flat ground of stage 12 (its middle is a raised round: a fighter who runs at it from outside is held up by its edge)
LONG = 6500                                  # ms a trial has: a foe who was blown away must stand again before the next (lying down nobody can be hit)


def trials(commands, air, fars, presses, hp):
    for number, steps in commands:
        for far in fars:
            for press in presses:
                yield number, steps, far, press, number in air, 'SQUARE' if number in hp else 'CIRCLE'


def script(tasks, height):
    """the pad script of these trials. The first step is started by its action, the next ones by Circle (Square for the moves of --hp): 'early' taps from the start on, a number: only that long after each step began"""
    out = ['1000 mark start', '+0 waitidle 6000', '+0 action -1 player', '+0 home 9 %s' % SPOT]
    for i, (number, steps, far, press, air, button) in enumerate(tasks):
        out += ['+0 waitidle 1200', '+0 home %g %s%s' % (far, SPOT, ' %g' % height if air else ''), '+%d mark trial %d' % (50 if air else 400, i), '+%d action %d player' % (60 if air else 450, steps[0])]
        if press == 'early':
            for k in range(1, 15):
                out += ['+%d set %s' % (450 + 160 * k, button), '+%d set -' % (520 + 160 * k)]
        else:
            for _ in steps[1:]:
                out += ['+%d sync 2500' % (62 if air else 452), '+%d set %s' % (press, button), '+%d set -' % (press + 70)]
        out += ['+%d where' % t for t in range(100, 2400, 100)] if press != 'early' else []
        out.append('+%d mark end %d' % (LONG if press == 'early' else LONG - 900, i))
    return '\n'.join(sorted_blocks(out) + ['+500 quit']) + '\n'


def sorted_blocks(lines):
    """lines between two syncs / waits / marks of an end in the order of their time (the driver plays them in file order)"""
    out, block = [], []
    for x in lines:
        block.append(x)
        if re.search(r' (sync|waitidle|mark end|home)\b', x):
            out += sorted(block, key=lambda s: float(s.split()[0].lstrip('+'))) if len(block) > 1 else block
            block = []
    return out + block


def run(job):
    n, tasks, a = job
    d = tempfile.mkdtemp(prefix='sweep%d_' % n, dir='/var/tmp/claude-1000' if os.path.isdir('/var/tmp/claude-1000') else None)
    p = os.path.join(d, 's.txt')
    open(p, 'w').write(script(tasks, a.height))
    env = bt.fast_boot_env(cpu=a.foe, stage=12)
    env.update(PSPRECOMP_TEST_PLAYER_CHAR=str(a.char), PSPRECOMP_NO_SAVE='1', PSPRECOMP_CLOUD='0', PSPRECOMP_TEST_NO_AI='1', PSPRECOMP_TAGTEAM_OFF='1', PSPRECOMP_TAGTEAM_DMGLOG='1')
    if a.mods:
        own = d + '/mods'                    # a folder of its own: two copies of the game that write .merged in one spoil it
        shutil.copytree(a.mods, own, copy_function=os.link, ignore=shutil.ignore_patterns('.merged*'))
        env['PSPRECOMP_MODS'] = own
    g = bt.Game(a.work, 60, d, bt.start_xvfb()[1], bt.free_port(), script=p, extra_env=env)
    try:
        g.start()
        bt.walk_direct(g)
        g.wait_log('mark trial 0', 90)
        g.cmd('FF 120000')
        g.wait_log('mark end %d' % (len(tasks) - 1), 60 + len(tasks) * 6)
    except RuntimeError as e:
        print('copy %d: %s' % (n, e), file=sys.stderr)     # the trials it got through still count
    finally:
        g.stop()
    log = open(g.log, errors='replace').read()
    if a.keep:
        shutil.copy(g.log, '%s_%d.log' % (a.keep, n))
    shutil.rmtree(d)
    return n, [log.split('mark trial %d\n' % i, 1)[1].split('mark end %d\n' % i)[0] if 'mark end %d\n' % i in log else None for i in range(len(tasks))]


def events(t):
    """one trial's log -> each step's script, * for a bravery hit, H for a blow the foe reacts to without one (HP attacks)"""
    out, was = [], (0, 0.0)
    fighters = re.findall(r'\[FIGHTER\] gt=\d+ t=\d+ (\w+) scr=\d+ cur=(\d+)', t)
    foe = next((a for a in dict.fromkeys(a for a, _ in fighters) if not any(b == a and 10000 <= int(c) < 65535 for b, c in fighters)), None)
    for kind, a, cur, mt, scr in re.findall(r'\[(?:(APPLY)\]|FIGHTER\] gt=\d+ t=\d+ (\w+) scr=\d+ cur=(\d+) mt=(\S+)|TEST\] gt=\d+ scr -?\d+ -> (\d{5}))', t):
        if kind:
            out = out[:-1] + ['*'] if out[-1:] == ['H'] else out + ['*']
        elif scr:
            out.append(scr)
        elif a == foe:
            now = int(cur), float(mt)
            if 500 <= now[0] <= 700 and (now[0] != was[0] or now[1] < was[1]) and out:
                out.append('H')
            was = now
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--work', required=True)
    p.add_argument('--mods')
    p.add_argument('--source', required=True)
    p.add_argument('--char', type=int, required=True)
    p.add_argument('--foe', type=int, default=13)
    p.add_argument('--air', default='')
    p.add_argument('--hp', default='', help='commands of HP attacks')
    p.add_argument('--only', default='')
    p.add_argument('--far', default='1.5,3,5,8')
    p.add_argument('--press', default='early,350,550')
    p.add_argument('--height', type=float, default=9, help='of the air trials; the foe falls from there')
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--keep')
    a = p.parse_args()
    commands = [(c['id'], [s['action'] for s in c['steps']]) for c in json.load(open(os.path.join(a.source, 'moves.json')))['commands']]
    commands = [c for c in commands if not a.only or c[0] in a.only.split(',')]
    T = list(trials(commands, a.air.split(','), [float(x) for x in a.far.split(',')], [x if x == 'early' else int(x) for x in a.press.split(',')], a.hp.split(',')))
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for n, logs in pool.map(run, [(i, T[len(T) * i // a.jobs:len(T) * (i + 1) // a.jobs], a) for i in range(a.jobs)]):
            for (number, steps, far, press, *_), t in zip(T[len(T) * n // a.jobs:len(T) * (n + 1) // a.jobs], logs):
                if t is None:
                    print(number, 'far %g' % far, press, 'NOT RUN')
                    continue
                print(number, 'far %g' % far, press, ' '.join(events(t)))

if __name__ == '__main__':
    main()
