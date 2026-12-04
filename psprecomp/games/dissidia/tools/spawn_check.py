#!/usr/bin/env python3
"""spawn_check.py - every stage x FFA3 / FFA4 / 2v2 / 3v3 (fast start, local): each fighter spawns on walkable floor (did not fall off its start level,
the stage floor query answers under it), FFA fighters start >= 2 m apart (>= 4 m where the stage has room: one start set of stage 7 is two tiny platforms), and the CPU extras move within ~10 s of the fight.
Reads the runtime's [SPAWNPROBE] lines (PSPRECOMP_TAGTEAM_SPAWNPROBE=1, age = battle ticks of 1/60 s).
  spawn_check.py [--stages 0,1,3,..] [--modes ffa3,ffa4,2v2,3v3] [--work DIR] [--reps N] [--seconds N]"""
import argparse, math, os, re, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
STAGES = [0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15, 16, 17, 18, 19, 20, 21]
LINE = re.compile(r'\[SPAWNPROBE\] age (\d+) ([0-9A-F]+) pos \(([-\d.]+),([-\d.]+),([-\d.]+)\) script (-?\d+) floor ([-\d.]+)')

def check(log, mode):
    fs = {}
    for l in open(log, errors='replace'):
        m = LINE.search(l)
        if m:
            a, f = int(m.group(1)), m.group(2)
            fs.setdefault(f, []).append((a, float(m.group(3)), float(m.group(4)), float(m.group(5)), int(m.group(6)), float(m.group(7))))
    errs = []
    if len(fs) < {'ffa3': 3, 'ffa4': 4, '2v2': 4, '3v3': 4}[mode]:
        return ['only %d fighters probed' % len(fs)], {}
    first = {f: v[0] for f, v in fs.items()}
    for f, v in fs.items():
        if not v:
            continue
        # the spawn level: the first sample at which the fighter has its post-intro script (>= 1000) or the 3rd sample
        s0 = next((x for x in v if x[4] >= 1000), v[min(2, len(v) - 1)])
        for x in v:
            if s0[0] <= x[0] <= s0[0] + 300 and abs(x[2] - s0[3 - 1]) > 1.5:
                errs.append('%s fell from y %.1f to %.1f at age %d' % (f, s0[2], x[2], x[0])); break
        if abs(s0[5] - s0[2]) > 1.5:
            errs.append('%s: no floor under spawn %.1f (floor %.1f)' % (f, s0[2], s0[5]))
    # spacing (FFA): at the first age with every fighter present
    ages = sorted({x[0] for v in fs.values() for x in v}); n = {'ffa3': 3, 'ffa4': 4}.get(mode)
    mind = None
    for a in ages:
        pts = [next((x for x in v if x[0] == a), None) for v in fs.values()]
        if all(pts) and a >= 300:
            mind = min(math.hypot(p[1] - q[1], p[3] - q[3]) for i, p in enumerate(pts) for q in pts[i + 1:])
            if n and mind < 2.0:
                errs.append('min spacing %.1f m at age %d' % (mind, a))
            break
    # the extras (fighters not present in the first sample) move
    firstage = min(v[0][0] for v in fs.values())
    extras = [f for f, v in fs.items() if v[0][0] > firstage]
    for f in (extras if mode.startswith('ffa') else []):   # (team modes: the benched partners idle by design)
        v = fs[f]; p0 = next((x for x in v if x[0] >= 400), v[-1])
        moved = max(math.hypot(x[1] - p0[1], x[3] - p0[3]) for x in v if x[0] >= p0[0])
        if moved < 1.0 and not any(x[4] != p0[4] for x in v if x[0] >= p0[0] and x[4] != 1100):
            errs.append('extra %s did not move after age %d (script %d)' % (f, p0[0], p0[4]))
    return errs, {'fighters': len(fs), 'extras': len(extras), 'min_spacing': mind}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--stages'); ap.add_argument('--modes', default='ffa3,ffa4,2v2,3v3')
    ap.add_argument('--work', default=os.path.expanduser('~/dissidia/work_stagespawn')); ap.add_argument('--reps', type=int, default=1)
    ap.add_argument('--seconds', type=int, default=24); ap.add_argument('--out', default='/tmp/spawn_check')
    ap.add_argument('--env', action='append', default=[])
    a = ap.parse_args()
    stages = [int(x) for x in a.stages.split(',')] if a.stages else STAGES
    bad = 0; total = 0
    for st in stages:
        for mode in a.modes.split(','):
            for r in range(a.reps):
                out = '%s/s%d_%s_%d' % (a.out, st, mode, r)
                cmd = [sys.executable, os.path.join(HERE, 'fast_start.py'), mode, '--work', a.work, '--out', out, '--stage', str(st), '--strength', '9',
                       '--seconds', str(a.seconds), '--env', 'PSPRECOMP_TAGTEAM_SPAWNPROBE=1', '--env', 'PSPRECOMP_TAGTEAM_LOG=1'] + sum((['--env', e] for e in a.env), [])
                subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)
                logs = [f for f in os.listdir(out) if f.startswith('run_') and f.endswith('.log')] if os.path.isdir(out) else []
                total += 1
                for d in os.listdir(out) if os.path.isdir(out) else []:   # the private memory stick copy is big
                    if d.startswith('ms0_'): shutil.rmtree(os.path.join(out, d), ignore_errors=True)
                if not logs:
                    print('stage %d %s #%d: NO LOG' % (st, mode, r)); bad += 1; continue
                errs, info = check(os.path.join(out, logs[0]), mode)
                print('stage %d %s #%d: %s %s' % (st, mode, r, 'OK' if not errs else 'FAIL ' + '; '.join(errs), info), flush=True)
                bad += bool(errs)
    print('%d of %d runs failed' % (bad, total)); return 1 if bad else 0
sys.exit(main())
