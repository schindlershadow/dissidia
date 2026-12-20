#!/usr/bin/env python3
"""Three-copy online soak played like a person (20 Dec, user: "im just playing the game normally and finding all these issues you should be able to
automatically find"). The user's setup: Deck + desktop on the LAN, RP6 on mobile data, free-for-all with tag-ins, rollback on.

Copies A / B / C through mp_menus --mode ffa --n 3 --tag --battle. Every copy plays a seeded random script (PSPRECOMP_TEST_SCRIPT, game time): the stick
walks in directions that turn while held (the camera-relative heading changes every frame, as when a person walks), attacks, jumps, guards, L switches,
and a tag-in (SELECT + Triangle) every ~40 s. C is "the phone": it gets --lag on everything it receives, A and B lag only C's packets
(PSPRECOMP_NET_SIMLAG_FROM). Passes when no copy logs a NETSYNC DESYNC / mismatch and every copy fought --secs.

  mp_soak3.py --work W --out DIR [--n 3] [--mode ffa|teams] [--lagged K,..] [--slot N] [--secs 240] [--seed S] [--lag 120,60,8] [--env "K=V ..."]
  10-player custom teams (the stress test): --n 10 --mode teams --lagged 4,9
Exit 0 = clean, 1 = a desync (first lines printed), 2 = the run did not reach the fight."""
import argparse, os, random, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def script(seed, secs):
    r = random.Random(seed)
    L = []
    t = 6000.0   # past the intro banters
    next_tag = 30000 + r.uniform(0, 20000)
    while t < secs * 1000:
        if t >= next_tag:   # tag-in: hold SELECT, then Triangle (the tag-in menu's first bench place)
            L += ['%d set SELECT' % t, '%d set SELECT+TRIANGLE' % (t + 350), '%d set -' % (t + 500)]
            t += 900; next_tag = t + r.uniform(30000, 50000); continue
        k = r.random()
        if k < 0.45:   # walk with a turning stick
            a0, turn, dur = r.uniform(0, 6.283), r.uniform(-2.5, 2.5), r.uniform(500, 2200)
            n = int(dur / 100)
            import math
            for i in range(n):
                a = a0 + turn * i / max(1, n)
                L.append('%d analog %d %d' % (t + 100 * i, 128 + int(120 * math.cos(a)), 128 + int(120 * math.sin(a))))
            L.append('%d analog 128 128' % (t + dur))
            t += dur + r.uniform(50, 250)
        elif k < 0.70:
            L.append('%d tap %s %d' % (t, r.choice(['CIRCLE', 'SQUARE', 'CIRCLE', 'SQUARE', 'CROSS', 'TRIANGLE']), r.choice([80, 100, 160])))
            t += r.uniform(150, 600)
        elif k < 0.80:
            L.append('%d tap L 100' % t); t += r.uniform(300, 900)
        elif k < 0.90:
            d = r.uniform(200, 900); L += ['%d set R' % t, '%d set -' % (t + d)]; t += d + 100
        else:
            t += r.uniform(300, 1500)   # idle
    return '\n'.join(L) + '\n'


def copy_port(slot, k):   # mp_menus: copy k's first UDP port (SPAN 4: the next three too)
    return 49600 + 64 * slot + 8 * k if k < 8 else 56000 + 64 * slot + 8 * (k - 8)


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--work', required=True); ap.add_argument('--out', required=True)
    ap.add_argument('--slot', type=int, default=40); ap.add_argument('--secs', type=int, default=240)
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--lag', default='120,60,8')
    ap.add_argument('--n', type=int, default=3, help='copies (2-16)')
    ap.add_argument('--mode', choices=['ffa', 'teams'], default='ffa', help='ffa: free-for-all with tag-ins; teams: custom teams, copies alternate team 0 / 1 (20 Dec: 10 players = the stress test)')
    ap.add_argument('--lagged', default='', help='comma list of the "phone" copies (lag on everything they receive; the others lag only their packets); default: the last copy')
    ap.add_argument('--env', default='')
    a = ap.parse_args(argv)
    out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
    names = 'ABCDEFGHIJKLMNOP'[:a.n]
    lagged = [int(x) for x in a.lagged.split(',') if x != ''] if a.lagged else [a.n - 1]
    sc = {}
    for k, c in enumerate(names):
        p = os.path.join(out, 'script_%s.txt' % c); open(p, 'w').write(script(a.seed * 10 + k, a.secs)); sc[c] = p
    lag_from = ','.join(str(copy_port(a.slot, k) + i) for k in lagged for i in range(4))
    base = ['PSPRECOMP_CLOUD=0', 'PSPRECOMP_RUMBLE=0', 'PSPRECOMP_NO_DEVICE_RUMBLE=1', 'PSPRECOMP_ROLLBACK=1', 'PSPRECOMP_TTROLLBACK=1', 'PSPRECOMP_TAGTEAM_FFA_ROLLBACK=1',
            'PSPRECOMP_TAGTEAM_TAGMENU_FREE=1', 'PSPRECOMP_TAGTEAM_LOG=1', 'PSPRECOMP_NET_SIMLAG=' + a.lag, 'PSPRECOMP_NET_SIMLAG_FROM=' + lag_from] + a.env.split()
    cmd = [sys.executable, os.path.join(HERE, 'mp_menus.py'), '--work', os.path.abspath(a.work), '--mode', a.mode, '--battle', '--n', str(a.n), '--secs', str(a.secs),
           '--slot', str(a.slot), '--out', out, '--env', ' '.join(base)]
    if a.mode == 'ffa': cmd += ['--tag']
    else: cmd += ['--cpus', '0', '--ffa-teams', '12' if a.n > 6 else '6', '--my-team', ','.join('%s:%d' % (c, k % 2) for k, c in enumerate(names))]
    for k, c in enumerate(names):   # (the phones' own SIMLAG_FROM is empty: lag on everything)
        cmd += ['--env-k', '%d:PSPRECOMP_TEST_SCRIPT=%s%s' % (k, sc[c], ' PSPRECOMP_NET_SIMLAG_FROM=' if k in lagged else '')]
    rc = subprocess.run(cmd, stdout=open(os.path.join(out, 'mp_menus.out'), 'w'), stderr=subprocess.STDOUT, timeout=a.secs + 900 + 60 * a.n).returncode
    bad, fought = [], {}
    for c in names:
        p = os.path.join(out, 'run_%s.log' % c)
        ls = open(p, errors='replace').read().splitlines() if os.path.exists(p) else []
        d = [l for l in ls if '[NETSYNC] DESYNC' in l]
        mm = [int(m.group(1)) for l in ls for m in [re.search(r'\[NETSYNC\] so far: frames compared \d+, mismatched (\d+)', l)] if m]
        fought[c] = max([int(m.group(1)) for l in ls for m in [re.search(r'\[NETSYNC\] so far: frames compared (\d+)', l)] if m] or [0])
        tags = sum('tags in' in l and '[TAGMENU]' in l and 'toast' not in l for l in ls)
        rbs = [l for l in ls if l.startswith('[ROLLBACK] running:')]
        print('%s: frames %d, mismatched %s, desync lines %d, tag-ins %d | %s' % (c, fought[c], mm[-1] if mm else '-', len(d), tags, rbs[-1][19:140] if rbs else 'no rollback line'))
        if d or (mm and mm[-1]): bad.append((c, d[0] if d else 'mismatched %d' % mm[-1]))
    if bad:
        for c, l in bad: print('DESYNC %s: %s' % (c, l.strip()[:220]))
        return 1
    if rc != 0 or min(fought.values()) < 600:
        print('NOFIGHT rc %d frames %s' % (rc, fought)); return 2
    print('CLEAN'); return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
