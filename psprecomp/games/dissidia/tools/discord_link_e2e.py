#!/usr/bin/env python3
"""discord_link_e2e.py - Link My Discord in the real game against a LOCAL spectator server, on an install that never played online.

  discord_link_e2e.py --work DIR [--out DIR]

Three games at once (Xvfb, about a minute): `web` no Discord app: the row registers the install and shows the link + QR code; `app` a mock
Discord id: the same link, the claimed id alone links nothing, and once the server has the proof the game says so; `offer` the one-time popup: the highlight moves, and Back declines without linking.
Checks the server's database; look at <out>/<case>_*.png for the dialogs. Never talks to the live server."""
import argparse, os, sqlite3, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.abspath(os.path.join(HERE, '..', '..', '..', 'tools'))
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'spectate_server')]
import battle_test as bt  # noqa: E402
import test_spectate as TS  # noqa: E402

DID = '445566778899001122'
ROW = 'down,down,down,down,down,enter,right,right,back'   # from the Spectator section's first row to Link My Discord; then Back closes the recovery code
CASES = {'web': ({}, ROW), 'app': ({'PSPRECOMP_SPECTATE_DISCORD_ID': DID}, ROW),
         'offer': ({'PSPRECOMP_SPECTATE_DISCORD_ID': DID, 'PSPRECOMP_TEST_SPEC_REGISTER': '1'}, None)}


def play(name, a, res):
    extra, keys = CASES[name]
    srv = TS.Srv(); out = os.path.join(a.out, name); os.makedirs(out, exist_ok=True)
    env = dict(extra, PSPRECOMP_TEST_OPEN_PAGE='netspec:6', PSPRECOMP_SPECTATE='1', PSPRECOMP_TEST_FAST_BOOT='1', PSPRECOMP_DISCORD='0',
               PSPRECOMP_SPECTATE_HTTP='http://127.0.0.1:%d' % srv.http, PSPRECOMP_SPECTATE_SERVER='127.0.0.1:%d' % srv.udp,
               PSPRECOMP_TEST_SETTINGS_KEYS=keys or 'enter,right,right,back')      # offer: close the recovery code, move to the last button, Back
    xp, disp = bt.start_xvfb()
    g = bt.Game(os.path.abspath(a.work), 30, out, disp, a.port + list(CASES).index(name), extra_env=env); g.window = '960x544'
    try:
        g.start(); t0 = time.time(); log = []
        while time.time() - t0 < 70:
            log += g.lines()
            if any('register: HTTP 200' in l for l in log): break
            time.sleep(0.2)
        for i in range(12):                                   # one picture a second: the dialogs come and go with the keys
            g.shot().save(os.path.join(a.out, '%s_%02d.png' % (name, i))); time.sleep(0.8)
        log += g.lines()
        db = sqlite3.connect(srv.tmp + '/t.db', isolation_level=None)
        n = db.execute("SELECT COUNT(*) FROM pub_ident WHERE proven!=''").fetchone()[0]; said = lambda: any('[SPECSITE] Discord linked' in l for l in log)
        early = said()
        if name == 'app':                                     # what a finished Discord sign-in writes; the game asks every 20 s
            t0 = time.time()
            while not db.execute("UPDATE pub_ident SET proven='x' WHERE discord!=''").rowcount and time.time() - t0 < 40: time.sleep(0.5)
            while not said() and time.time() - t0 < 80: log += g.lines(); time.sleep(0.2)
        res[name] = (db.execute('SELECT COUNT(*) FROM pubs').fetchone()[0], n, early, said(),
                     [l for l in log if 'SPECSITE' in l])
    finally:
        g.stop(); xp.terminate(); srv.stop()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--work', required=True); ap.add_argument('--out', default=os.path.join(os.getcwd(), 'discord_link_out')); ap.add_argument('--port', type=int, default=9810)
    a = ap.parse_args(); a.out = os.path.abspath(a.out); os.makedirs(a.out, exist_ok=True)
    res = {}; ts = [threading.Thread(target=play, args=(n, a, res)) for n in CASES]
    for t in ts: t.start(); time.sleep(1)
    for t in ts: t.join()
    bad = 0
    for name, linked in (('web', False), ('app', True), ('offer', False)):
        r = res.get(name); good = r is not None and r[:4] == (1, 0, False, linked); bad += not good
        print('%s %s: installs, proven, game said linked before / after the proof, log = %s' % ('ok  ' if good else 'FAIL', name, r))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
