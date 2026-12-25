#!/usr/bin/env python3
"""x11_gone_test.py --work DIR [--env K=V]: the display server dies during a fight (the desktop session ends): the game ends at once by itself.

Xlib's own answer is exit(), which destroys the globals under the running threads: std::terminate, a crash report, or stuck for good (psp_event_loop.cpp x11_gone).
--env PSPRECOMP_X11EXIT_OLD=1 = that: FAIL. Exit 0 = PASS, 1 = FAIL, 2 = no fight."""
import argparse
import glob
import os
import re
import signal
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))


def proc(pid, what):
    try:
        with open('/proc/%s/%s' % (pid, what), 'rb') as f:
            return f.read().decode(errors='replace').split('\0')
    except OSError:
        return []


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--work', required=True)
    p.add_argument('--out')
    p.add_argument('--env', action='append', default=[])
    a = p.parse_args()
    out = tempfile.mkdtemp(prefix='x11_gone_', dir=a.out)   # new each time: an old log would answer for this run
    log = os.path.join(out, 'run_60.log')
    env = dict(os.environ, PSPRECOMP_ADHOC_SERVER='127.0.0.1:9', SDL_AUDIODRIVER='dummy')
    cmd = [sys.executable, os.path.join(HERE, 'fast_start.py'), '1v1', '--work', a.work, '--out', out, '--fps', '60', '--seconds', '60']
    for kv in a.env:
        cmd += ['--env', kv]
    run = subprocess.Popen(cmd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    text = lambda: open(log, errors='replace').read() if os.path.exists(log) else ''
    end = time.time() + 90
    while time.time() < end and run.poll() is None and 'battle started' not in text():
        time.sleep(0.5)
    time.sleep(3)
    pids = [d[6:] for d in glob.glob('/proc/[0-9]*')]
    game = next((q for q in pids if proc(q, 'cmdline')[0:1] and proc(q, 'cmdline')[0].endswith('psprecomp_runtime') and any('=%s/' % out in e for e in proc(q, 'environ'))), None)
    disp = next((e[8:] for e in proc(game, 'environ') if e.startswith('DISPLAY=')), None) if game else None
    x = next((q for q in pids if disp and re.search(r'/bt_x_[^/]+/x[0-9a-f]{8}$', (proc(q, 'cmdline') + [''])[0]) and proc(q, 'cmdline')[1:2] == [disp]), None)   # battle_test.py's own Xvfb
    if 'battle started' not in text() or not x:
        run.terminate()
        print('no fight (game %s, display %s, X server %s): %s' % (game, disp, x, out))
        return 2
    os.kill(int(x), signal.SIGKILL)
    t0 = time.time()
    alive = lambda: proc(game, 'cmdline')[0:1] not in ([], [''])
    while alive() and time.time() - t0 < 10:
        time.sleep(0.2)
    took, stuck = time.time() - t0, alive()
    if stuck:
        os.kill(int(game), signal.SIGKILL)
    run.wait(30)
    ok = not stuck and '[RT] the X server is gone: ending the game' in text() and 'terminate called' not in text()
    print('%s  the display server went away: the game %s (%s)' % ('PASS' if ok else 'FAIL', 'was stuck after 10 s' if stuck else 'ended after %.1f s' % took, log))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
