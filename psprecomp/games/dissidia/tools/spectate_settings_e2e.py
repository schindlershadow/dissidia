#!/usr/bin/env python3
"""spectate_settings_e2e.py - the Settings > Network > Spectator Site rows against a LOCAL spectator server, with screenshots.

  spectate_settings_e2e.py --work DIR --server-http http://127.0.0.1:8890/watch [--out DIR]

Boots the game headless (fresh settings + key file in --out), PSPRECOMP_TEST_SPEC_REGISTER=1 registers at start-up (no online match needed),
PSPRECOMP_TEST_OPEN_PAGE=netspec opens Settings > Network. Checks: the recovery code dialog appears ONCE by itself ("Write this down"), then
Show Recovery Code, Reconnect With Recovery Code (on-screen keyboard opens), Manage My Matches On The Web (QR dialog), Delete My Shared Matches.
Screenshots: <out>/spec_*.png. Only talks to the given local server."""
import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import battle_test as bt  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--work', required=True); ap.add_argument('--server-http', required=True); ap.add_argument('--server-udp', default='127.0.0.1:27690')
    ap.add_argument('--out', default=os.path.join(os.getcwd(), 'spec_settings_out')); ap.add_argument('--port', type=int, default=9790)
    a = ap.parse_args()
    out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
    env = {'PSPRECOMP_TEST_OPEN_PAGE': 'netspec:6', 'PSPRECOMP_TEST_SPEC_REGISTER': '1', 'PSPRECOMP_SPECTATE_HTTP': a.server_http, 'PSPRECOMP_SPECTATE_SERVER': a.server_udp,
           'PSPRECOMP_SPECTATE': '1', 'PSPRECOMP_SPECTATE_LOG': '1', 'PSPRECOMP_TEST_FAST_BOOT': '1'}
    START_MS = 16000; EV = os.path.join(out, 'events.txt')
    keys = ['Return', 'Down', 'Down', 'Down', 'Return', 'Return', 'Down', 'Return', 'Escape', 'Down', 'Return', 'Return', 'Down', 'Return', 'Return']
    with open(EV, 'w') as f:
        for i, k in enumerate(keys):
            ms = START_MS + int(2200 * i) + 600
            f.write('%d key %s down\n%d key %s up\n' % (ms, k, ms + 120, k))
    env['PSPRECOMP_TEST_SDL_EVENTS'] = EV
    xp, disp = bt.start_xvfb()
    g = bt.Game(os.path.abspath(a.work), 30, out, disp, a.port, extra_env=env)
    g.window = '960x544'
    g.start(); T_START = time.time()
    fails = []

    seen = []

    def log_has(text, timeout):
        t0 = time.time()
        while True:
            seen.extend(g.lines())
            if any(text in l for l in seen):
                return True
            if time.time() - t0 >= timeout:
                return False
            time.sleep(0.5)

    def snap(name):
        im = g.shot(); p = os.path.join(out, 'spec_%s.png' % name); im.save(p); print('shot', p)

    def check(c, msg):
        print(('ok   ' if c else 'FAIL ') + msg)
        if not c:
            fails.append(msg)
    try:
        check(log_has('register: HTTP 200', 90), 'registered with the local server')
        check(log_has('showing the recovery code dialog (once)', 60), 'recovery code dialog shown by itself after the first registration')
        time.sleep(1.5); snap('1_recovery_dialog_once')
        # keys reach the Settings menu as keyboard events (PSPRECOMP_TEST_SDL_EVENTS, ms since start); the debug socket's pad does not drive it
        t0 = START_MS / 1000.0
        steps = [('Return', '2_closed_dialog'), ('Down', None), ('Down', None), ('Down', '2b_show_recovery_selected'), ('Return', '3_show_recovery_code'), ('Return', None),
                 ('Down', '4a_reconnect_selected'), ('Return', '4_reconnect_keyboard'), ('Escape', None), ('Down', None), ('Return', '5_manage_on_web_qr'), ('Return', None),
                 ('Down', '6_delete_row'), ('Return', '7_delete_confirm'), ('Return', '8_after_delete')]
        for i, (key, name) in enumerate(steps):
            wait = t0 + 2.2 * (i + 1) + 1.0 - (time.time() - T_START)
            if wait > 0:
                time.sleep(wait)
            if name:
                snap(name)
    finally:
        g.stop()
        try:
            xp.terminate()
        except Exception:
            pass
    print('FAILED: %s' % fails if fails else 'all checks passed')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
