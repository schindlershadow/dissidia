#!/usr/bin/env python3
"""The game's text under FXAA, and what "Restart now" hands to the new game (26 Dec, Deck: fuzzy text).
  text_restart_check.py --work W --out DIR
1. The start menu at a 2x render scale with Anti-Aliasing off and with FXAA: the text rows may differ only a little.
2. The settings menu's restart, with PSPRECOMP_RESTART_CMD writing down its environment instead of starting a game: the variables that the
   saved settings became must not be in it, the player's own must be.
PSPRECOMP_FXAA_OLD=1 / PSPRECOMP_RESTART_ENV_OLD=1 in the environment fail 1 / 2."""
import argparse, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import battle_test as bt
ap = argparse.ArgumentParser()
ap.add_argument('--work', required=True); ap.add_argument('--out', required=True)
a = ap.parse_args()
out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
base = dict(os.environ, MENU_WORK=os.path.abspath(a.work), BT_GPU='1', BT_WINDOW='1280x800', BT_RENDER_SCALE='2', PSPRECOMP_RENDERER='vulkan',
            SDL_AUDIODRIVER='dummy')
shots = os.path.join(HERE, 'menu_shots.py')
runs = [subprocess.Popen([sys.executable, shots, 'start', os.path.join(out, 'aa%d' % n), '--nav', 'down'], stdout=subprocess.DEVNULL,
                         env=dict(base, BT_SETTINGS_EXTRA='post_aa=%d;upscale=bilinear;sharpen=0;soft_focus=0' % n)) for n in (0, 1)]
dump = os.path.join(out, 'env.txt')
if os.path.exists(dump): os.remove(dump)
work, ini, ms0 = os.path.abspath(a.work), os.path.join(out, 'settings.ini'), os.path.join(out, 'ms0')
os.makedirs(ms0, exist_ok=True)
with open(ini, 'w') as f: f.write('fps=30\nquality=auto\nnet_mode=lan\n')   # no render scale saved: the preset gives it
# straight, not through run.sh (which sets its own PSPRECOMP_RESTART_CMD)
runs.append(subprocess.Popen([os.path.join(work, 'build', 'psprecomp_runtime')], cwd=work, stdout=subprocess.DEVNULL, stderr=open(os.path.join(out, 'restart.log'), 'w'),
                             env=dict(base, **bt.gpu_env(), PSPRECOMP_DISC0=os.path.join(work, 'disc0'), PSPRECOMP_MS0=ms0, PSPRECOMP_SETTINGS=ini,
                                      PSPRECOMP_NO_SAVE='1', PSPRECOMP_CLOUD='0', PSPRECOMP_ADHOC_SERVER='127.0.0.1:9', PSPRECOMP_TEST_OPEN_PAGE='gfx:4',
                                      PSPRECOMP_TEST_SETTINGS_KEYS='restart', PSPRECOMP_RESTART_CMD='env > "%s"' % dump, PSPRECOMP_TEST_OWN='kept')))
for r in runs: r.wait(timeout=300)

from PIL import Image, ImageChops, ImageStat
BOX = (615, 200, 800, 285)   # "Story Mode", "Battle Mode": no cursor, no moving background light
off, on = (Image.open(os.path.join(out, 'aa%d' % n, 'battle_list.png')).convert('L').crop(BOX) for n in (0, 1))
diff = ImageStat.Stat(ImageChops.difference(off, on)).rms[0]
env = open(dump).read().split('\n') if os.path.exists(dump) else []
names = {l.split('=', 1)[0] for l in env}
LIMIT = 7.0   # measured: 4.4 now, 11.0 with the old reach
ok = True
for good, what in ((diff < LIMIT, 'text with FXAA differs little from without (rms %.1f, limit %g)' % (diff, LIMIT)),
                   ('PSPRECOMP_TEST_OWN' in names, "the restart keeps the player's own variables"),
                   (bool(env) and 'PSPRECOMP_RENDER_SCALE' not in names, 'the exported render scale is not handed on')):
    print('PASS' if good else 'FAIL', what)
    ok &= good
sys.exit(0 if ok else 1)
