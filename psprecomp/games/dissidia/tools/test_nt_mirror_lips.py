#!/usr/bin/env python3
"""In the game: does an added fighter's mouth move in the entrance scene when his foe is the same fighter, in both voices? Exit 1 if not (the two share the mouth copies).

  test_nt_mirror_lips.py --work W --mods MODS [--char 35] [--look 4]"""
import argparse
import os
import re
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sweep_strings                         # noqa: E402

bt = sweep_strings.bt
p = argparse.ArgumentParser()
for name, value in (('work', None), ('mods', None), ('char', '35'), ('look', '4')):
    p.add_argument('--' + name, default=value, required=value is None)
o = p.parse_args()
bad = 0
for voice in ('en', 'jp'):
    with tempfile.TemporaryDirectory(dir='/var/tmp') as d:
        env = bt.fast_boot_env(cpu=int(o.char), stage=12)
        env.update(PSPRECOMP_TEST_PLAYER_CHAR=o.char, PSPRECOMP_NO_SAVE='1', PSPRECOMP_CLOUD='0', PSPRECOMP_TEST_NO_AI='1', PSPRECOMP_TAGTEAM_OFF='1', PSPRECOMP_MODS=os.path.abspath(o.mods),
                   PSPRECOMP_TEST_FB_LOOK='%s:%s' % (o.char, o.look), PSPRECOMP_DRAW_VARIANT_LOG='1', PSPRECOMP_NT_SCENES_LOG='1', PSPRECOMP_VOICE=voice)
        g = bt.Game(o.work, 60, d, bt.start_xvfb()[1], bt.free_port(), script=None, extra_env=env)
        try:
            g.start()
            g.wait_log(r'NT sounds', 60)
            g.wait_log(r'script 1110', 40)     # the scene is over: the "vs" shot
        except RuntimeError as e:
            print(e)
        finally:
            g.stop()
        n = len(re.findall(r'\[DRAW_VARIANT\] shape', open(g.log, errors='replace').read()))
    bad += n < 10
    print('%s %s: %d changes of the mouth' % ('ok  ' if n >= 10 else 'FAIL', voice, n))
sys.exit(bool(bad))
