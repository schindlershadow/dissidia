#!/usr/bin/env python3
"""In the game: do the arms that strike after a blow (Armiger) hit a foe whom that blow has pinned to a wall or sent to the floor, and does he stay there? Exit 1 if not.

  test_nt_pinned.py --work W --mods MODS [--char 35] [--commands 0xA3,0xA9] [--floor: in the middle of the stage, moves that leave him on the floor] --source MOD/moveset/p_nct200"""
import argparse
import json
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sweep_strings as sweep                # noqa: E402

p = argparse.ArgumentParser()
for name, value in (('work', None), ('mods', None), ('source', None), ('char', '35'), ('commands', '0xA3,0xA9'), ('air', '0xA9,0xAA,0xAC')):
    p.add_argument('--' + name, default=value, required=value is None)
p.add_argument('--floor', action='store_true')
o = p.parse_args()
if not o.floor:
    sweep.SPOT = '33 0'                      # 10 m from a wall of stage 12
mods = tempfile.mkdtemp(prefix='pinned_', dir='/var/tmp')
try:
    shutil.copytree(o.mods, mods, dirs_exist_ok=True, ignore=shutil.ignore_patterns('.merged*'))
    for d, _, files in os.walk(mods):
        if 'roster.txt' in files:            # Armiger's moves from the start, at any HP
            text = open(os.path.join(d, 'roster.txt')).read()
            open(os.path.join(d, 'roster.txt'), 'w').write(re.sub(r'ntmoves=\d+', 'ntmoves=100', text))
    moves = [(c['id'], [s['action'] for s in c['steps']]) for c in json.load(open(os.path.join(o.source, 'moves.json')))['commands'] if c['id'] in o.commands.split(',')]
    tasks = list(sweep.trials(moves, o.air.split(','), [3.0], ['early'], []))
    logs = sweep.run((0, tasks, argparse.Namespace(work=o.work, mods=mods, char=int(o.char), foe=13, height=9, keep='')))[1]
finally:
    shutil.rmtree(mods)
bad = 0
for (number, *_), log in zip(tasks, logs):
    pinned = arms = 0
    for line in (log or '').split('\n'):
        if m := re.search(r'\[FIGHTER\] .* cur=(-?\d+)', line):
            pinned = 2 if m[1] in (('700', '701', '702', '750', '751', '752') if o.floor else ('704', '754')) else max(0, pinned - 1)      # (two fighters, a line each)
        arms += '[APPLY]' in line and pinned > 0
    ok = arms >= (2 if o.floor else 3)       # the blow on the wall itself is one
    bad += not ok
    print('%s %s: %d hits while he is %s' % ('ok  ' if ok else 'FAIL', number, arms, 'sent to the floor' if o.floor else 'pinned'))
sys.exit(bool(bad))
