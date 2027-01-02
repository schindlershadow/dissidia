#!/usr/bin/env python3
"""In the game: what a spectator is told of an added fighter's attacks (flag bit 15, docs/spectator.md). Every ability, EX Mode's attack, the chase, his L + R skill, moving, guarding and being hit, in
one recorded fight: the bit is on in every tick of an HP attack from its first script on, off in all others, and never on for the 012 fighter he meets. Exit 1 if not.

  test_nt_hpflag.py --work W --mods MODS [--char 35]"""
import argparse
import glob
import os
import re
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import charmod_objx as co                    # noqa: E402
import spectate_sink as sink                 # noqa: E402
import sweep_strings as sweep                # noqa: E402

HPATK = 0x8000
FOE, FOE_ACTS = 13, {'hit by a Bravery attack': 1470, 'hit by an HP attack': 1480}   # Cloud's (with little Bravery: nobody falls)
LAUNCH = 4006                                # the launching blow of Noctis the chase follows
p = argparse.ArgumentParser()
for name, value in (('work', None), ('mods', None), ('char', '35')):
    p.add_argument('--' + name, default=value, required=value is None)
o = p.parse_args()
attack = lambda s: 10000 <= s < 20000 or 810 <= s <= 821


def abilities():
    """(name, first action, 'hp' or 'brv') of every command of the package: its type is the ability's, EX Mode's attack has none and is an HP attack"""
    root, = [d for d in glob.glob(o.mods + '/*/install') if os.path.exists(d + '/abilities.add')]
    text = open(root + '/abilities.add', encoding='utf-8').read()
    code = re.search(r'^\* (\w+)', open(root + '/roster.txt').read(), re.M)[1]
    types = {struct.unpack_from('<H', r, 12)[0]: ('brv', 'hp')[r[22]] for r in map(bytes.fromhex, re.findall(r'^ablt (\w+)', text, re.M))}
    comb = next(e[-1] for e in co.arc_read(open('%s/obj/p_%s.objx' % (root, code), 'rb').read())[1] if b'comb' in e)
    for at in struct.unpack_from('<%dI' % struct.unpack_from('<H', comb, 2), comb, 4):
        command, _, _, _, action = struct.unpack_from('<5H', comb, at)
        yield 'command %03X' % command, action, types.get(command, 'hp')


def keys(*downs):
    return [(t, 'set ' + k) for t, k in downs]


taps = lambda button, first=450, n=14: [(first + 160 * k + d, 'set ' + b) for k in range(1, n + 1) for d, b in ((0, button), (70, '-'))]
chase = lambda button: [(0, 'action %d player' % LAUNCH)] + taps('CIRCLE', 0, 7) + keys((1400, 'CROSS'), (1480, '-'), (1850, button), (1930, '-'), (2000, button), (2080, '-'), (2150, button), (2230, '-'))
TRIALS = [(n, kind, [(0, 'action %d player' % a)] + taps('SQUARE' if kind == 'hp' else 'CIRCLE', 0)) for n, a, kind in abilities()]
TRIALS += [('chase Bravery', 'brv', chase('CIRCLE')), ('chase HP', 'chase hp', chase('SQUARE')), ('L + R', 'brv', keys((0, 'L+R'), (130, '-'))),
           ('jump', '', keys((0, 'CROSS'), (100, '-'))), ('dash', '', keys((0, 'R'), (70, 'R+TRIANGLE'), (600, '-'))), ('dodge', '', keys((0, 'R'), (70, 'R+CROSS 0 128'), (200, '-'))),
           ('guard', '', keys((0, 'R'), (900, '-')))] + [(n, '', [(0, 'action %d cpu' % a), (50, 'poke cpu 52C>14 100')]) for n, a in FOE_ACTS.items()]


def script(tasks, _):
    out = ['1000 mark start', '+0 waitidle 6000']    # (each trial from full HP, enough Bravery and no summon left: a break's or a summon's cut-in holds the fight, which the harness takes for its end)
    for i, (_, _, todo) in enumerate(tasks):
        out += ['+0 waitidle 3000', '+0 home 3 ' + sweep.SPOT, *('+0 poke %s %s' % (who, x) for who in ('cpu', 'player') for x in ('52C>8 0', '52C>14 3000', '10CC 0')), '+400 mark trial %d' % i] + ['+%d %s' % (450 + t, x) for t, x in todo] + ['+4500 mark end %d' % i]    # (all of them in the three minutes a fight has)
    return '\n'.join(out + ['+5000 quit']) + '\n'


def recording(path):
    """every tick's fighter states"""
    data, at = open(path, 'rb').read(), 8
    while at + 4 <= len(data):
        n, = struct.unpack_from('<I', data, at)
        d, at = data[at + 4:at + 4 + n], at + 4 + n
        if len(d) == n and d[5] == 3:    # (the game is stopped in the fight: the last message can be cut off)
            yield list(sink.dec_full(sink.R(d[39:-8]))['f'].values())        # (39: the datagram's head and the TICKS message's)


sweep.script = script
with tempfile.TemporaryDirectory(prefix='hpflag_', dir='/var/tmp') as d:
    os.environ['PSPRECOMP_SPECTATE_RECORD'] = d + '/r.dspcrec'
    logs = sweep.run((0, TRIALS, argparse.Namespace(work=os.path.expanduser(o.work), mods=o.mods, char=int(o.char), foe=FOE, height=9, keep='')))[1]
    ticks = [f for t in recording(d + '/r.dspcrec') for f in t]
mine, foe = ([f for f in ticks if bool(f['flags'] >> 13 & 1) == cpu] for cpu in (False, True))
me = re.search(r'action \d+ on (\w+) \(player\)', ''.join(filter(None, logs)))[1]
bad, want = 0, {}                            # script -> may the bit be on
for (name, kind, _), log in zip(TRIALS, logs):
    ran = [int(x) for x in re.findall(r'\[FIGHTER\] gt=\d+ t=\d+ %s scr=\d+ cur=(\d+)' % me, log or '')]
    seen = [x for x in dict.fromkeys(ran) if attack(x)]
    hp = {x: kind == 'hp' or kind == 'chase hp' and x in (813, 821) for x in seen}
    ok = bool(seen) == bool(kind) and all(want.setdefault(x, v) == v for x, v in hp.items()) and (kind != 'chase hp' or any(hp.values())) and ('chase' not in name or any(x < 10000 for x in seen))
    for x in seen:
        bits = {f['flags'] & HPATK for f in mine if f['script'] == x}
        ok = ok and bits == {HPATK * hp[x]}
    bad += not ok
    print('%s %-24s %-8s %s' % ('ok  ' if ok else 'FAIL', name, kind or 'none', ' '.join('%d%s' % (x, '+' if any(f['flags'] & HPATK for f in mine if f['script'] == x) else '') for x in (seen or dict.fromkeys(ran)))))
for name, ok in (('no bit outside his HP attacks', not any(f['flags'] & HPATK and not want.get(f['script']) for f in mine)),
                 ('never on the 012 fighter', any(10090 <= f['script'] < 10100 for f in foe) and not any(f['flags'] & HPATK for f in foe))):
    bad += not ok
    print('ok  ' if ok else 'FAIL', name)
print('%d ticks' % len(mine))
sys.exit(bool(bad))
