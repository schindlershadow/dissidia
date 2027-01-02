#!/usr/bin/env python3
"""An added fighter in the offline Tag Team, through the real menus: picked in the game's Player Select he is in the field it was opened for, and he fights with his own moves, as the tag-in once he is in (the screens took numbers up to 33 only).
  test_nt_tagteam.py --work WORK --mods MODS [--char 35] [--nav KEYS]    MODS: a folder with the fighter; KEYS: from the first tile of Player Select to his (Noctis alone: down,down,down,right,right,right)"""
import argparse, os, re, shutil, subprocess, sys, tempfile

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('--work', required=True); ap.add_argument('--mods', required=True); ap.add_argument('--char', type=int, default=35); ap.add_argument('--nav', default='down,down,down,right,right,right')
a = ap.parse_args()
here = os.path.dirname(os.path.abspath(__file__)); out = tempfile.mkdtemp(prefix='nttag_')
runs = {}
for name, mode, ev, field in (('main', 'ffa', '', 1), ('tag', '2v2', 'tt.char main 15', 3)):
    o = os.path.join(out, name)
    runs[name] = field, o, subprocess.Popen([sys.executable, os.path.join(here, 'sps_menus.py'), o, '--work', os.path.abspath(a.work), '--mode', mode, '--ev', ev, '--pick', name, '--nav', a.nav, '--fight', '5',
                                             '--env', 'PSPRECOMP_MODS=' + os.path.abspath(a.mods), 'PSPRECOMP_TAGTEAM_TAGMENU_FREE=1'] + ['--tag'] * (name == 'tag'), stdout=subprocess.PIPE, text=True)
bad = 0
for name, (field, o, p) in runs.items():
    said = p.communicate(timeout=600)[0]; log = open(os.path.join(o, 'run_30.log'), errors='replace').read()
    team = re.search(r'setup block:.*?team0:n\d+ ([\d ]+)', log)
    for what, ok in (('Player Select fills %s' % name, 'back from Player Select: field %d = %d\n' % (field, a.char) in log),
                     ('he is in the battle', bool(team) and a.char in map(int, team[1].split())), ('the fight runs', '[FIGHTER] gt=' in log),
                     ('he has his own moves', bool(re.search(r'\[TEXTLOG\] ablt %02X[0-9A-F]{2} from' % a.char if name == 'main' else r'(?s)his own [^\n]* tags in.*cur=1\d{4}\b', log)))):
        print('%s %s: %s' % ('ok  ' if ok else 'FAIL', name, what)); bad += not ok
    if bad: print(said[-1500:], o)
if not bad: shutil.rmtree(out)
sys.exit(bool(bad))
