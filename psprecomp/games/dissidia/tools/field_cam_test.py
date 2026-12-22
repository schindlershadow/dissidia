#!/usr/bin/env python3
"""field_cam_test.py - the camera on the Story mode world map (Main Scenario 000 overworld): the game's own camera follows the walker, and the right stick turns it.

  field_cam_test.py --work DIR [--out DIR] [--fps N] [--walk] [--env K=V ...]
  --walk: only walk straight for 1.5 s and print how far the game's camera went ("WALK <m>"; tagteam_test.py sp_field_fps compares frame rates)

Regression check `sp_field_camera` of tools/tagteam_test.py (--baseline). Two bugs of v0.1.36 (11 Dec):
  - the right stick did nothing on the world map: camera.cpp's "fight phase only" gate (9 Dec) also held it there (flow phase 0). PSPRECOMP_CAM_STICK_FIELD_OLD=1: FAIL.
  - "the camera came off the walker for good as he touched a forest" (000 overworld, Android): the walker counts as the player's fighter there and never has a lock target, so once the
    arming time ran out the battle's free hold froze the game's last view and slid it along with him (no terrain pull-in, none of the game's area / event shots). PSPRECOMP_CAM_HOLD_FIELD_OLD=1: FAIL.
How: the menus from the title (the work folder's save: Story Mode > Main Scenario 000, Vaan leads) to the overworld, PSPRECOMP_CAM_HOLD_ARM=1 (the hold would arm at once), three stick walks
against the cliffs with PSPRECOMP_CAMF_LOG lines (one per camera update: hold flag, our eye, the game's eye): no update may hold and our eye must be the game's; then the right stick for 1.5 s
must turn the camera (the CAMF yaw). Exit 0 = PASS, 1 = FAIL, 2 = could not run (never reached the overworld)."""
import argparse
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import battle_test as bt  # noqa: E402

# (button, seconds to wait after it): title > load the save > Story Mode > Main Scenario 000 (two scenarios to the right) > party select (Vaan in the 1st row) > OK > Depart
ROUTE = [('cross', 6), ('cross', 4), ('cross', 8), ('right', 3), ('right', 3), ('cross', 6), ('cross', 6), ('cross', 15), ('cross', 8), ('start', 3), ('cross', 4), ('cross', 10),
         ('cross', 8), ('circle', 2), ('circle', 2), ('cross', 2), ('cross', 2), ('right', 1.5), ('cross', 2), ('start', 2), ('cross', 3), ('circle', 1.5), ('circle', 1.5),
         ('down', 0.6), ('down', 0.6), ('down', 0.6), ('down', 0.6), ('down', 0.6), ('cross', 3), ('cross', 3)]
CAMF = re.compile(r'\[CAMF\] .* hold=(\d) eye=([-\d.]+),([-\d.]+),([-\d.]+) game=([-\d.]+),([-\d.]+),([-\d.]+)')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', default=None)
    ap.add_argument('--fps', type=int, default=30)
    ap.add_argument('--walk', action='store_true')
    ap.add_argument('--env', action='append', default=[], metavar='K=V')
    a = ap.parse_args()
    out = os.path.abspath(a.out or os.path.join('/tmp', 'field_cam_%d' % os.getpid()))
    os.makedirs(out, exist_ok=True)
    work = os.path.abspath(a.work)
    env = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_SAVEDATA_AUTO': '0', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_CAM_HOLD_ARM': '1', 'PSPRECOMP_CAMF_LOG': '1000000'}
    for kv in a.env:
        k, v = kv.split('=', 1)
        env[k] = v
    os.environ['BT_NO_FREEZE'] = '1'
    xp, disp = bt.start_xvfb()
    g = bt.Game(work, a.fps, out, disp, bt.free_port(), script=None, extra_env=env)
    lines, ok = [], True

    def check(cond, msg):
        nonlocal ok
        lines.append(('PASS  ' if cond else 'FAIL  ') + msg)
        ok = ok and bool(cond)

    def log_text():
        try:
            return open(g.log, errors='replace').read()
        except OSError:
            return ''

    def field_reached():
        t = log_text()
        return '[CAMGATE] on the field' in t or 'battle phase 0: the right stick does not turn the camera' in t

    try:
        g.start()
        time.sleep(25)
        for btn, wait in ROUTE:
            g.press(btn)
            time.sleep(wait)
        end = time.time() + 30
        while time.time() < end and not field_reached():
            time.sleep(1)
        if not field_reached():
            print('could not run: never reached the 000 overworld (no [CAMGATE] line)')
            return 2
        time.sleep(4)
        mark = len(log_text())
        if a.walk:
            g.cmd('A 128 0 1500')
            time.sleep(3.5)
            eyes = [[float(m.group(5 + i)) for i in range(3)] for m in CAMF.finditer(log_text()[mark:])]
            if len(eyes) < 20:
                print('could not run: %d camera updates while walking' % len(eyes))
                return 2
            print('WALK %.3f (%d updates)' % (sum((eyes[-1][i] - eyes[0][i]) ** 2 for i in range(3)) ** 0.5, len(eyes)))
            return 0
        for x, y in ((128, 0), (255, 128), (0, 60)):   # walk against the cliffs (the game's camera pulls in / turns there)
            g.cmd('A %d %d 5000' % (x, y))
            time.sleep(5.3)
        rows = [m for m in CAMF.finditer(log_text()[mark:])]
        held = sum(1 for m in rows if m.group(1) == '1')
        dist = [sum((float(m.group(2 + i)) - float(m.group(5 + i))) ** 2 for i in range(3)) ** 0.5 for m in rows]
        check(len(rows) > 100, 'camera updates logged on the field while walking (%d)' % len(rows))
        check(held == 0, 'no free hold on the field (%d of %d updates held; PSPRECOMP_CAM_HOLD_FIELD_OLD=1 holds)' % (held, len(rows)))
        check(not dist or max(dist) < 0.05, "our eye is the game's on the field (max distance %.2f m)" % (max(dist) if dist else 0.0))
        mark = len(log_text())
        g.cmd('A2 255 128 1500')
        time.sleep(2.0)
        yaws = [abs(float(m.group(1))) for m in re.finditer(r'\[CAMF\] .* yaw=([-\d.]+) ', log_text()[mark:])]
        check(yaws and max(yaws) > 0.3, 'the right stick turns the camera on the field (largest yaw %.2f rad, need > 0.3; PSPRECOMP_CAM_STICK_FIELD_OLD=1 holds it)' % (max(yaws) if yaws else 0.0))
    finally:
        g.stop()
        if xp:
            xp.terminate()
    print('\n'.join(lines))
    print('PASS' if ok else 'FAIL')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
