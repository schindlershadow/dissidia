#!/usr/bin/env python3
"""camera_stick_phase.py - the right-stick camera per battle phase (camera.cpp stick_phase_ok): fast_start.py with the right stick held (debug socket A2)
from the moment the battle overlay loads, so the intro / VS card / banters are covered, then the per-phase yaw of the [CAMF] lines.

  camera_stick_phase.py MODE [fast_start.py options]     e.g.  camera_stick_phase.py 1v1 --work W --out DIR --script quit60.txt --env PSPRECOMP_CAMF_LOG=1000000
  (RX=<0..255> the stick's x; add --env PSPRECOMP_CAM_STICK_PHASE_OLD=1 to see the old behaviour: yaw in every phase)

Expect max|yaw| 0 in phases 0-2 (loading / intro / VS card / banters) and 4+ (finish, victory / defeat, result), and a turn in phase 3 (the fight)."""
import os, re, sys, threading, time, collections
tool = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, tool)
import battle_test as bt, fast_start as fs
orig = bt.walk_direct
def patched(g, **kw):
    def inj():
        while g.alive():
            try:
                if os.path.exists(g.log) and 'ownership hooks' in open(g.log, errors='replace').read():
                    break
            except OSError: pass
            time.sleep(0.2)
        t0 = time.time()
        while g.alive():
            try: g.cmd('A2 %s 128 60000' % os.environ.get('RX', '255'))
            except Exception: pass
            time.sleep(20)
    threading.Thread(target=inj, daemon=True).start()
    return orig(g, **kw)
bt.walk_direct = patched
sys.argv = ['fast_start.py'] + sys.argv[1:]
fs.main()
out = sys.argv[sys.argv.index('--out') + 1] if '--out' in sys.argv else None
fps = sys.argv[sys.argv.index('--fps') + 1] if '--fps' in sys.argv else '30'
if out:
    path = os.path.join(out, 'run_%s.log' % fps)
    import collections
    rows = collections.OrderedDict()
    for l in open(path, errors='replace'):
        m = re.match(r'\[CAMF\] t=\S+ ph=(\d+) age=(\S+) yaw=(\S+) pitch=(\S+) hold=(\d)', l)
        if m:
            ph = int(m.group(1)); a = rows.setdefault(ph, [0, 1e9, -1e9, 0.0, 0.0])
            a[0] += 1; a[1] = min(a[1], float(m.group(2))); a[2] = max(a[2], float(m.group(2))); a[3] = max(a[3], abs(float(m.group(3)))); a[4] = max(a[4], abs(float(m.group(4))))
    print('phase  updates  age_from  age_to   max|yaw|  max|pitch|')
    for ph, a in rows.items(): print('%5d %8d %9.1f %7.1f %9.3f %10.3f' % (ph, a[0], a[1], a[2], a[3], a[4]))
    for l in open(path, errors='replace'):
        if '[CAMGATE]' in l or '[KOCAM]' in l or 'battle ended' in l: print(l.rstrip()[:150])
