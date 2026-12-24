#!/usr/bin/env python3
"""match_cycle_test.py - one game process plays a list of 1v1 matches, each forfeited, as a player who keeps changing fighters does.

  match_cycle_test.py --work W --out O --mods M --pairs 24:9,13:4,... [--secs 6] [--env K=V]

Fails on a failed effect pool allocation, a refused distance stand-in ("no guest memory") or a model over the budget, and prints the
frame cost of every match ([PERF] lines) so a slow-down from match to match shows. PSPRECOMP_TEST_FB_PAIRS drives it (tagteam_menu.cpp)."""
import argparse, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import battle_test as bt  # noqa: E402

BAD = re.compile(r'effect pool alloc\(\d+\) FAILED|no guest memory|exceeds the game\'s model budget|DUP id')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True); ap.add_argument('--out', required=True); ap.add_argument('--mods')
    ap.add_argument('--pairs', required=True); ap.add_argument('--secs', type=float, default=6); ap.add_argument('--fps', type=int, default=60)
    ap.add_argument('--env', action='append', default=[])
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    pairs = a.pairs.split(','); p, c = pairs[0].split(':')
    env = bt.fast_boot_env(cpu=int(c), stage=12)
    env.update({'PSPRECOMP_TEST_PLAYER_CHAR': p, 'PSPRECOMP_TEST_FB_PAIRS': ','.join(pairs[1:]), 'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_CLOUD': '0'})
    if a.mods: env['PSPRECOMP_MODS'] = a.mods
    env.update(kv.split('=', 1) for kv in a.env)
    own = None
    if not os.environ.get('BT_DISPLAY'): own, disp = bt.start_xvfb()
    else: disp = os.environ['BT_DISPLAY']
    g = bt.Game(os.path.abspath(a.work), a.fps, os.path.abspath(a.out), disp, bt.free_port(), extra_env=env)
    text, pos, bad, done = '', 0, [], 0

    def pump():
        nonlocal pos
        with open(g.log, 'rb') as f:
            f.seek(pos); d = f.read()
        d = d[:d.rfind(b'\n') + 1]; pos += len(d)
        return d.decode(errors='replace')

    def wait(rx, timeout, press=None, every=2.0):
        """the text from now to the first match of rx"""
        got, end, t = '', time.time() + timeout, time.time()
        while time.time() < end and g.alive():
            got += pump()
            if re.search(rx, got): return got
            if press and time.time() - t > every: g.press(press); t = time.time()
            time.sleep(0.2)
        raise RuntimeError('no /%s/ in %d s' % (rx, timeout))
    try:
        g.start(); g.wait_log(r'Debug socket listening', 60); g.cmd('FF 60000 4')
        for i, pr in enumerate(pairs):
            seg = wait(r'battle phase 3', 90, press='cross' if i else None, every=.7)
            g.cmd('FF 0')
            time.sleep(a.secs); seg += pump()
            g.cmd('S ' + os.path.join(os.path.abspath(a.out), 'm%02d.tga' % i))
            perf = re.findall(r'\[PERF\][^\n]*', seg)
            hits = [l for l in seg.splitlines() if BAD.search(l)]
            bad += hits
            print('match %2d %-6s %s%s' % (i + 1, pr, perf[-1][:230] if perf else 'no [PERF] line', ''.join('\n   BAD ' + h[:200] for h in hits[:4])), flush=True)
            done += 1
            if i + 1 == len(pairs): break
            for tries in range(4):
                for k in ('start', 'down', 'down', 'cross', 'left', 'cross'):   # pause > Forfeit > YES
                    if k == 'cross': g.cmd('S ' + os.path.join(os.path.abspath(a.out), 'forfeit.tga'))
                    g.press(k); time.sleep(0.9)
                g.cmd('FF 60000 4')                                        # the result pages and the next intro
                try: seg = wait(r'\[FASTBOOT\] next pair', 20, press='cross', every=.5); break
                except RuntimeError: seg = None
            if seg is None: raise RuntimeError('match %d never ended' % (i + 1))
    except Exception as e:  # noqa: BLE001
        bad.append('the run broke: %s' % e); print('BAD', e)
    finally:
        g.stop()
        if own: own.terminate()
    print('RESULT: %s  %d of %d matches, %d bad line(s)' % ('FAIL' if bad else 'ok', done, len(pairs), len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
