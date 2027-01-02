#!/usr/bin/env python3
"""In the game, a Free-for-all of four (the tag team code hooks some of the same functions as ours): an added fighter's L + R starts his skill, and his EX Burst runs on his weapon wheel. Exit 1 if not.

  test_nt_ffa.py --work W --mods MODS [--char 35]"""
import argparse, os, re, shutil, subprocess, sys, tempfile

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('--work', required=True); p.add_argument('--mods', required=True); p.add_argument('--char', default='35')
a = p.parse_args()
d = tempfile.mkdtemp(prefix='ntffa_', dir='/var/tmp')
try:
    shutil.copytree(a.mods, d + '/mods', ignore=shutil.ignore_patterns('.merged*'))
    open(d + '/s.txt', 'w').write('6000 set 0x300 128 128\n6150 set 0x0 128 128\n24000 quit\n')
    env = ['PSPRECOMP_MODS=%s/mods' % d, 'PSPRECOMP_WARPDASH_LOG=1', 'PSPRECOMP_NT_LOG=1', 'PSPRECOMP_NO_SAVE=1', 'PSPRECOMP_TEST_NO_AI=1', 'PSPRECOMP_TAGTEAM_LOG=1', 'PSPRECOMP_TAGTEAM_TEST_FFAP1=%s,15' % a.char,
           'PSPRECOMP_TAGTEAM_TEST_FFACFG=31,255;3,255;26,255', 'PSPRECOMP_TAGTEAM_EXBAT=s0:25']
    out = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'fast_start.py'), 'ffa4', '--work', os.path.abspath(a.work), '--out', d + '/out', '--fps', '30', '--seconds', '23',
                          '--player', a.char, '--script', d + '/s.txt'] + [x for e in env for x in ('--env', e)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=300).stdout
    log = open(d + '/out/run_30.log', errors='replace').read()
finally:
    shutil.rmtree(d)
bad = 0                                      # (EXBAT's clock has the intro in it, ~15 s: the burst comes after the press)
for what, rx in (('he is in the fight', r'slotH:%s ' % a.char), ('L + R starts the skill', r'\[WARPDASH\] dash skill of actor \w+: action \d+ started'),
                 ('he bursts', r'EX Burst: slotH \w+ \(char %s\)' % a.char), ('the burst is on his wheel', r'\[NTBURST\] round 0: ')):
    ok = bool(re.search(rx, log)); bad += not ok; print('ok  ' if ok else 'FAIL', what)
if bad: print(out[-800:])
sys.exit(bool(bad))
