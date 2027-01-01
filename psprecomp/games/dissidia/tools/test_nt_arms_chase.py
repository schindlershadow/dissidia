#!/usr/bin/env python3
"""In the game: Armiger's arms and the chase. Exit 1 if an arm takes it away.

  test_nt_arms_chase.py --work W --mods MODS [--char 35]

His launching blow (Cumbersome Swing) in the second set of moves, then:
  window  Cross only after arms have hit: the chase starts
  spare   the same with a foe an arm would break: no break, which would hold the fight for a second and swallow the button
  running he would be broken in the chase: it goes on, and his own blow breaks the foe
  up / straight / down: each chase bravery attack (811 / 810 / 812) calls its arms, and the chase hears nothing of them"""
import argparse
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import battle_test as bt                    # noqa: E402

TRIALS = {                                  # Cross at, Circle at, the stick then, his foe's Bravery set to 5 at (ms after the trial's start)
    'window': (2200, (), None, 0), 'spare': (1900, (), None, 1650), 'running': (1800, (2250, 2400, 2550), None, 1900),
    'up': (1800, (2150, 2300, 2450, 2600), '128 0', 0), 'straight': (1800, (2250, 2400, 2550), None, 0), 'down': (1800, (2150, 2300, 2450, 2600), '128 255', 0)}


def script():
    out = ['1000 mark start', '+0 waitidle 6000']
    for name, (cross, circles, stick, poke) in TRIALS.items():
        todo = [(0, 'home 3 14 0'), (400, 'mark trial ' + name), (450, 'action 4006 player'), (cross, 'set CROSS'), (cross + 80, 'set -')]
        todo += [(450 + 160 * k, 'set CIRCLE') for k in range(1, 15) if 450 + 160 * k < cross - 100] + [(530 + 160 * k, 'set -') for k in range(1, 15) if 450 + 160 * k < cross - 100]
        held = ' ' + stick if stick else ''
        todo += [(t - 60, 'set -' + held) for t in circles if stick] + [(t, 'set CIRCLE' + held) for t in circles] + [(t + 80, 'set -' + held) for t in circles]
        todo += [(circles[-1] + 200, 'set -')] if circles else []
        todo += [(poke, 'poke cpu 52C>14 5')] if poke else []
        todo += [(t, 'where') for t in range(60, 5000, 60)]
        out += ['+%d %s' % x for x in sorted(todo, key=lambda x: x[0])] + ['+6500 mark end ' + name, '+0 waitidle 1200']
    return '\n'.join(out + ['+500 quit']) + '\n'


def read(log):
    """{trial: [(ms, what)]}: scripts of his ('P810'), small hits ('arm'), 'chase', 'spared', 'broke' (the log's own order)"""
    out, name, now, last = {}, None, 0, None
    for line in log.split('\n'):
        if m := re.search(r'gt=(\d+)', line):
            now = int(m[1])
        if m := re.search(r'mark (trial|end) (\w+)', line):
            name, last = (m[2], None) if m[1] == 'trial' else (None, None)
            if name:
                out[name] = []              # (the script can have begun before in a fight that was left again)
        if not name:
            continue
        new = lambda x: out[name].append((now, x))
        if m := re.search(r'\[FIGHTER\] .* scr=\d+ cur=(8\d\d)\b', line):
            if m[1] != last:
                new('P' + m[1])
            last = m[1]
        elif m := re.search(r'\[APPLY\] .* amount (\d+) .*foe brv (-?\d+) -> (-?\d+)', line):
            new('arm' if int(m[1]) < 40 else 'blow')
        elif '[CHASE]' in line and 'start: ctl' in line:
            new('chase')
        elif '[NTARM]' in line and 'would break' in line:
            new('spared' if 'not in a chase' in line else 'broke')
    return out


def main():
    p = argparse.ArgumentParser()
    for name, value in (('work', None), ('mods', None), ('char', '35')):
        p.add_argument('--' + name, default=value, required=value is None)
    o = p.parse_args()
    d = tempfile.mkdtemp(prefix='armchase_', dir='/var/tmp')
    try:
        shutil.copytree(o.mods, d + '/mods', ignore=shutil.ignore_patterns('.merged*'))
        for folder, _, files in os.walk(d + '/mods'):
            if 'roster.txt' in files:       # Armiger's moves from the start, at any HP
                path = os.path.join(folder, 'roster.txt')
                text = open(path).read()
                open(path, 'w').write(re.sub(r'ntmoves=\d+', 'ntmoves=100', text))
        open(d + '/s.txt', 'w').write(script())
        env = bt.fast_boot_env(cpu=13, stage=12)
        env.update(PSPRECOMP_TEST_PLAYER_CHAR=o.char, PSPRECOMP_NO_SAVE='1', PSPRECOMP_CLOUD='0', PSPRECOMP_TEST_NO_AI='1', PSPRECOMP_TAGTEAM_OFF='1', PSPRECOMP_TAGTEAM_DMGLOG='1', PSPRECOMP_NT_LOG='1', PSPRECOMP_MODS=d + '/mods')
        g = bt.Game(os.path.expanduser(o.work), 60, d, bt.start_xvfb()[1], bt.free_port(), script=d + '/s.txt', extra_env=env)
        try:
            g.start()
            bt.walk_direct(g)
            g.wait_log('mark trial window', 90)
            g.cmd('FF 120000')
            g.wait_log('mark end ' + list(TRIALS)[-1], 120)
        finally:
            g.stop()
        seen = read(open(g.log, errors='replace').read())
    finally:
        shutil.rmtree(d)
    bad = 0
    for name in TRIALS:
        events = seen.get(name, [])
        what = [x for _, x in events]
        start = what.index('chase') if 'chase' in what else None
        ok = start is not None and 'arm' in what[:start] and 'broke' not in what
        if name in ('spare', 'running'):
            ok = ok and 'spared' in what
        if name == 'window':
            ok = ok and what[:start].count('arm') >= 8        # all of them: no window of time is left without one
        attack = {'up': 'P811', 'down': 'P812'}.get(name, 'P810')
        if TRIALS[name][1]:
            ok = ok and attack in what and 'blow' in what[what.index(attack):]
            after = what[what.index(attack):] if ok else []
            ok = ok and after[after.index('blow'):].count('arm') >= 8
        bad += not ok
        print('%s %s: %s' % ('ok  ' if ok else 'FAIL', name, ' '.join(what)))
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
