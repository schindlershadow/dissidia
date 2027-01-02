#!/usr/bin/env python3
"""In the game: L + R is the dash skill of an added fighter (dashskill=), R + Triangle his dash, also with L still down from a lock change. Exit 1 if not.

  test_nt_dashskill.py --work W --mods MODS [--char 35]"""
import argparse
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sweep_strings as sweep                # noqa: E402

p = argparse.ArgumentParser()
for name, value in (('work', None), ('mods', None), ('char', '35')):
    p.add_argument('--' + name, default=value, required=value is None)
o = p.parse_args()
TRIALS = [                                   # what is down from which ms on, and what comes of it
    ('L + R together', [(0, 'L+R'), (130, '-')], 'skill'), ('L, R just after', [(0, 'L'), (40, 'L+R'), (170, '-')], 'skill'), ('R + Triangle', [(0, 'R'), (70, 'R+TRIANGLE'), (200, '-')], 'dash'),
    ('L held, then R + Triangle', [(0, 'L'), (270, 'L+R'), (340, 'L+R+TRIANGLE'), (470, '-')], 'dash'),
    ('L still down, then R + Triangle', [(0, 'L'), (70, 'L+R'), (110, 'R+TRIANGLE'), (270, '-')], 'dash'),
    ('a tap on L while R is held', [(0, 'R'), (400, 'L+R'), (500, 'R'), (700, '-')], ''),
]


def script(tasks, height):
    out = ['1000 mark start', '+0 waitidle 6000', '+0 action -1 player', '+0 home 9 %s' % sweep.SPOT]
    for i, (_, keys, _) in enumerate(tasks):
        out += ['+0 waitidle 1200', '+0 home 9 %s' % sweep.SPOT, '+400 mark trial %d' % i] + ['+%d set %s' % (450 + t, k) for t, k in keys] + ['+2400 mark end %d' % i]
    return '\n'.join(out + ['+500 quit']) + '\n'


sweep.script = script
mods = tempfile.mkdtemp(prefix='dashskill_', dir='/var/tmp')
try:
    shutil.copytree(o.mods, mods, dirs_exist_ok=True, ignore=shutil.ignore_patterns('.merged*'))
    for d, _, files in os.walk(mods):
        if 'roster.txt' in files:            # all its uses are there at the start
            text = open(os.path.join(d, 'roster.txt')).read()
            open(os.path.join(d, 'roster.txt'), 'w').write(re.sub(r'(dashskill=\d+,\d+,(\d+),[\d.]+,)\d+', r'\g<1>\2', text))
    logs = sweep.run((0, TRIALS, argparse.Namespace(work=o.work, mods=mods, char=int(o.char), foe=13, height=9, keep='')))[1]
finally:
    shutil.rmtree(mods)
bad = 0
for (name, _, want), log in zip(TRIALS, logs):
    ids = {int(x) for x in re.findall(r'\[FIGHTER\] .* cur=(\d+)', log or '')}
    got = 'skill' if any(10000 <= x < 65535 for x in ids) else 'dash' if ids & set(range(240, 250)) else ''
    ok = log is not None and got == want
    bad += not ok
    print('%s %s: %s' % ('ok  ' if ok else 'FAIL', name, got or 'neither'), '' if ok else sorted(ids))
sys.exit(bool(bad))
