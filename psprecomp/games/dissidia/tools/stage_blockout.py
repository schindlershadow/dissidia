#!/usr/bin/env python3
"""stage_blockout.py - coarse ORIGINAL per-stage layouts for the spectator web viewer (spectator/web/public/stages/<id>.json).

Measured from the running game at development time, then hand-simplified to a few numbers per stage; nothing from the disc (no meshes,
textures, collision data) is committed: only floor levels, rounded boxes, bounds and the arena centre.

  stage_blockout.py probe STAGE [STAGE ...] [--work DIR] [--raw-dir DIR] [--half 90] [--step 2]
        boots the game headless into a tag 2v2 fight on that stage id (fast_start.py) and has the runtime (PSPRECOMP_STAGE_PROBE, tagteam.cpp
        stage_probe) drop the game's own movement sweep straight down on a grid of (x, z): one raw file per stage, one line "x z y0 y1 ..." per
        cell (every floor height found, top to bottom) and a header with the fighters' start positions. Raw files stay on the developer's disk.
  stage_blockout.py build RAW [RAW ...] [--replay REPLAY.json ...] --out DIR
        floor levels (height histogram) -> walkable levels (fighters stand there: start heights, and every grounded sample of the given replays;
        else any level with enough area that is not a roof) -> boxes per level (row runs merged vertically, then rounded to 0.5) -> bounds / centre / size.
  stage_blockout.py all STAGE... [--work DIR] [--replay ...] --out DIR      probe + build

The same units as the stream: metres, the game's absolute y (a floor is at y = 12 or -20 ...), x / z world axes."""
import argparse
import collections
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
STAGE_NAMES = {0: 'Order\'s Sanctuary', 1: 'Pandaemonium', 2: 'Lunar Subterrane', 3: 'Kefka\'s Tower', 4: 'Crystal World', 5: 'Rift', 6: 'Ruined Chaos', 7: 'Gaia Cliff', 8: 'Ultimecia\'s Castle', 9: 'Planet\'s Core', 10: 'Edge of Madness', 12: 'Cosmos Sanctum', 15: 'Pandaemonium Depths', 16: 'Mako Reactor', 17: 'Lunar Whale', 18: 'Phantom Train', 19: 'Dream\'s End', 20: 'Cosmos Altar', 21: 'Ruins'}
GROUND_SCRIPTS = set(list(range(1, 10)) + [100, 101, 102, 1100])   # standing / walking / running (the runtime's own "grounded" test)


def parse_raw(path):
    cells, header = {}, {'fighters': [], 'stage': None}
    for line in open(path):
        if line.startswith('# fighters'):
            header['fighters'] = [tuple(float(v) for v in t.split(',')) for t in line.split()[3:]]
        elif line.startswith('# stage'):
            header['stage'] = int(line.split()[2])
        elif line[0] != '#':
            p = line.split()
            cells[(float(p[0]), float(p[1]))] = [float(v) for v in p[2:]]
    return cells, header


def levels_of(cells, min_cells):
    """Peaks of the 1 m height histogram with at least min_cells cells, merged within 1.3 m."""
    hist = collections.Counter(round(y) for ys in cells.values() for y in ys)
    cand = sorted(((y, n) for y, n in hist.items() if n >= min_cells), key=lambda t: t[0])
    out = []
    for y, n in cand:
        if out and y - out[-1][0] <= 1.3:
            if n > out[-1][1]:
                out[-1] = (y, n)
        else:
            out.append((y, n))
    return [y for y, _ in out]


def grounded_samples(replays):
    pts = []
    for rp in replays:
        d = json.load(open(rp))
        for fr in d['frames']:
            for f in fr['f']:
                if f['s'] in GROUND_SCRIPTS and not f['fl'] & 128 and abs(f['x']) < 500 and abs(f['z']) < 500:
                    pts.append((f['x'], f['y'], f['z']))
    return pts


def boxes_of(cells, level, step):
    """Cells whose nearest level is `level` -> rectangles: runs along x merged across rows with the same span, then neighbours with a fill ratio > 0.8 unioned."""
    mine = {k for k, ys in cells.items() if any(abs(y - level) <= 0.75 for y in ys)}
    rows = collections.defaultdict(list)
    for (x, z) in sorted(mine, key=lambda k: (k[1], k[0])):
        rows[z].append(x)
    runs = []   # (z, x0, x1)
    for z, xs in rows.items():
        s = x0 = xs[0]
        for a, b in zip(xs, xs[1:] + [None]):
            if b is None or b - a > step + 1e-6:
                runs.append((z, x0, a)); x0 = b
    boxes = []   # [x0, z0, x1, z1] (cell centres)
    for z, x0, x1 in sorted(runs, key=lambda r: (r[1], r[2], r[0])):
        for bx in boxes:
            if bx[0] == x0 and bx[2] == x1 and abs(bx[3] + step - z) < 1e-6:
                bx[3] = z; break
        else:
            boxes.append([x0, z, x1, z])
    h = step / 2
    boxes = [[b[0] - h, b[1] - h, b[2] + h, b[3] + h] for b in boxes]
    merged = True
    while merged and len(boxes) > 1:   # union neighbours when the union is nearly full
        merged = False
        for i in range(len(boxes)):
            for j in range(i + 1, len(boxes)):
                a, b = boxes[i], boxes[j]
                u = [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])]
                ua = (u[2] - u[0]) * (u[3] - u[1]); sa = (a[2] - a[0]) * (a[3] - a[1]) + (b[2] - b[0]) * (b[3] - b[1])
                touch = not (a[2] < b[0] - 0.01 or b[2] < a[0] - 0.01 or a[3] < b[1] - 0.01 or b[3] < a[1] - 0.01)
                if touch and sa / ua >= 0.8:
                    boxes[i] = u; del boxes[j]; merged = True; break
            if merged:
                break
    r = lambda v: round(v * 2) / 2
    return [[r(b[0]), r(b[1]), r(b[2]), r(b[3])] for b in boxes if (b[2] - b[0]) * (b[3] - b[1]) >= 6 * step * step], len(mine)


def attested_levels(levels, pts, step):
    """Heights fighters stood at often (a replay) that the probe's sweep has no level for (parts of the stage the straight-down sweep misses): small levels around where they stood."""
    groups = collections.defaultdict(list)
    for x, y, z in pts:
        groups[round(y)].append((x, z))
    out = []
    for y, xz in sorted(groups.items()):
        if len(xz) < max(40, 0.02 * len(pts)) or any(abs(l['y'] - y) <= 1.6 for l in levels + out): continue
        cnt = collections.Counter((round(x / step) * step, round(z / step) * step) for x, z in xz)
        cells = {k: [float(y)] for k, n in cnt.items() if n >= 2}
        boxes, n = boxes_of(cells, float(y), step) if cells else ([], 0)
        if boxes: out.append({'y': float(y), 'boxes': boxes, 'walk': True, 'cells': n, 'evidence': len(xz)})
    return out


def tidy(levels, stand, starts, ncells):
    """Fewer, truer levels: snap each level to the median height fighters really stood at (the 1 m histogram rounds), merge levels closer than 2.6 m (unless both are separately well
    attested), drop tiny slabs nobody stood on."""
    for l in levels:
        near = sorted(s for s in stand if abs(s - l['y']) <= 1.2)
        if len(near) >= 4:
            l['y'] = round(near[len(near) // 2] * 4) / 4
    levels.sort(key=lambda l: l['y']); out = []
    for l in levels:
        if out and l['y'] - out[-1]['y'] <= 2.6:
            p = out[-1]; strong = stand and min(p['evidence'], l['evidence']) >= 0.08 * len(stand) and l['y'] - p['y'] > 1.4
            if not strong:
                if l['evidence'] > p['evidence']: p['y'] = l['y']
                p['boxes'] = p['boxes'] + [b for b in l['boxes'] if b not in p['boxes']]; p['cells'] += l['cells']; p['evidence'] += l['evidence']; p['walk'] = p['walk'] or l['walk']
                continue
        out.append(l)
    keep = []
    for l in out:
        near_start = any(abs(l['y'] - s) <= 1.0 for s in starts); attested = stand and l['evidence'] >= 0.02 * len(stand)
        if l['cells'] < 0.02 * ncells and not near_start and not attested: continue
        keep.append(l)
    return keep or out


def build(raw, replays, out_dir):
    cells, hdr = parse_raw(raw)
    sid = hdr['stage'] if hdr['stage'] is not None else int(os.path.basename(raw).split('stage')[1].split('.')[0])
    xs = sorted({k[0] for k in cells}); step = min(b - a for a, b in zip(xs, xs[1:])) if len(xs) > 1 else 2.0
    lv = levels_of(cells, max(8, int(len(cells) * 0.004)))
    starts = [f[1] for f in hdr['fighters']]
    pts = grounded_samples(replays) if replays else []; stand = [p[1] for p in pts]
    colmax = collections.Counter()
    for ys in cells.values():
        if ys:
            colmax[round(max(ys))] += 1
    levels = []
    for y in lv:
        near_start = any(abs(y - s) <= 1.0 for s in starts)
        evidence = sum(1 for s in stand if abs(s - y) <= 0.6)
        roof = (starts and y > min(starts) + 8) and colmax[round(y)] >= 0.9 * sum(1 for ys in cells.values() if any(abs(v - y) <= 0.75 for v in ys))
        boxes, n = boxes_of(cells, y, step)
        big = n >= 0.05 * len(cells)
        walk = (evidence >= 0.03 * len(stand)) if stand else (near_start or (big and not roof))
        if stand and not walk and near_start and evidence >= 5: walk = True
        if boxes:
            levels.append({'y': y, 'boxes': boxes, 'walk': bool(walk), 'cells': n, 'evidence': evidence})
    levels = tidy(levels + attested_levels(levels, pts, step), stand, starts, len(cells))
    walk = [l for l in levels if l['walk']] or levels
    cand = [l['y'] for l in walk if any(abs(l['y'] - st) <= 1.0 for st in starts)]
    mx = max([l['evidence'] for l in walk] + [0])
    ev = [l['y'] for l in walk if mx and l['evidence'] >= 0.25 * mx]
    base = min(ev) if ev else (min(cand) if cand else min(l['y'] for l in walk))   # the lowest floor fighters really stand on
    allb = [b for l in walk if l['y'] >= base - 0.5 for b in l['boxes']]
    minx, minz, maxx, maxz = min(b[0] for b in allb), min(b[1] for b in allb), max(b[2] for b in allb), max(b[3] for b in allb)
    j = {'id': sid, 'name': STAGE_NAMES.get(sid, 'Stage %d' % sid), 'step': step,
         'centre': [round((minx + maxx) / 4) * 2, round((minz + maxz) / 4) * 2], 'radius': round(max(maxx - minx, maxz - minz) / 2),
         'bounds': [minx, minz, maxx, maxz], 'base': base, 'floor': base, 'pit': min(l['y'] for l in levels) if levels else 0,
         'levels': [{'y': l['y'], 'walk': True, 'boxes': l['boxes']} for l in walk if l['y'] >= base - 0.5],
         'start': [[round(f[0], 1), round(f[1], 1), round(f[2], 1)] for f in hdr['fighters']], 'src': 'game sweep probe, hand-simplified'}
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, '%d.json' % sid)
    json.dump(j, open(path, 'w'), separators=(',', ':'))
    print('stage %d: %d level(s) %s, %d box(es), bounds %s -> %s' % (sid, len(levels), [(l['y'], l['walk']) for l in levels], sum(len(l['boxes']) for l in levels), j['bounds'], path))
    return j


def probe(stage, work, raw_dir, half, step, seconds=12):
    os.makedirs(raw_dir, exist_ok=True)
    raw = os.path.join(raw_dir, 'stage%d.txt' % stage); out = os.path.join(raw_dir, 'run%d' % stage); os.makedirs(out, exist_ok=True)
    env = 'PSPRECOMP_STAGE_PROBE=4:%s:%g:%g:-80:80' % (raw, half, step)
    subprocess.run([sys.executable, '-P', os.path.join(HERE, 'fast_start.py'), '2v2', '--work', work, '--stage', str(stage), '--seconds', str(seconds), '--out', out, '--env', env], check=False, timeout=400)
    return raw


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('cmd', choices=['probe', 'build', 'all']); ap.add_argument('items', nargs='+')
    ap.add_argument('--work', default=os.path.expanduser('~/dissidia/work')); ap.add_argument('--raw-dir', default=os.path.expanduser('~/dissidia/stage_blockout_raw'))
    ap.add_argument('--half', type=float, default=90); ap.add_argument('--step', type=float, default=2)
    ap.add_argument('--replay', action='append', default=[], help='replay JSON(s) of the stage: grounded fighter samples decide which levels are walkable')
    ap.add_argument('--out', default=os.path.join(HERE, '..', '..', '..', '..', 'spectator', 'web', 'public', 'stages'))
    a = ap.parse_args()
    if a.cmd == 'probe':
        for s in a.items:
            print(probe(int(s), a.work, a.raw_dir, a.half, a.step))
    elif a.cmd == 'build':
        for r in a.items:
            build(r, a.replay, a.out)
    else:
        for s in a.items:
            build(probe(int(s), a.work, a.raw_dir, a.half, a.step), a.replay, a.out)


if __name__ == '__main__':
    main()
