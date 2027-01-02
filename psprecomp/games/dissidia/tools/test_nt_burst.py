"""ntmod/burst.py: turns that go on without a jump, the arms' slow spin and curved flight, when a blade's trail runs, the black wall, and the hits of the two ends. The second half needs a built fighter: NT_FIGHTER_SRC=<mods src>/<name>/moveset/p_<code>/timelines"""
import json
import os
import sys
from types import SimpleNamespace

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
from ntmod import burst, glass  # noqa: E402

# an arm that turns about itself: every matrix is a turn, its point stays where it is, and the angles never jump (012 draws the pictures between two ticks: half a turn a tick is no arm at all)
d = burst.unit(np.array((.6, -.3, .5)))
R = np.array([burst.down_to(d, np.radians(2.2 * k)) for k in range(400)])
assert np.allclose(R @ np.swapaxes(R, 1, 2), np.eye(3)) and np.allclose(-R[:, :, 1], d)
assert np.abs(np.diff(burst.turns(R), axis=0)).max() < 15

# an arm's flight: through every place on its tick, on a curve, no jump; its point leads
K = [(0, (-3, 2, 0)), (14, (0, 1, 0)), (30, (3, 0, 1.5))]
way = burst.flight(K)
P = np.array([way(k) for k in np.arange(0, 30.1, .5)])
assert np.allclose([way(k) for k, _ in K], [p for _, p in K], atol=.01)
line = burst.unit(P[-1] - P[0])
assert np.linalg.norm(np.cross(P - P[0], line), axis=1).max() > .2 and np.linalg.norm(np.diff(P, axis=0), axis=1).max() < .3
assert np.dot(-burst.steered(way, 14.)[:, 1], burst.unit(way(14.4) - way(13.6))) > .999

# the black wall of the lead-in: whole until it breaks (its pieces cover it, none twice), and within what the game has room for
cuts = [(21, glass.slit((4.9, .3), 16, 24, .55)), (38, glass.slit((4.4, .5), -31, 22, .6))]
wall = glass.wall((28, 16), (-5.6, 3.), cuts, 96, 250)
pieces, times = glass.shapes_of(wall)
assert abs(sum(glass.area(P) for P, _ in pieces) - 56 * 32) < 1 and len(pieces) <= glass.PIECES
assert max(np.abs(P[:, 0]).max() for P, _ in pieces) >= 27.9 and min(a for a, _ in times) == 21, times

# the trail of a blade: only while it is quick, not in the first frames of a script nor the last, begun anew after a warp
n, bone = 60, next(iter(burst.WEAPONS.values()))[0]
S = SimpleNamespace(N={b: i for i, b in enumerate(['hip'] + sorted({b for b, _ in burst.WEAPONS.values()}))}, blade=lambda w: (np.array((0, 1., 0)), 0))
W = np.tile(np.eye(4), (n, len(S.N), 1, 1))
W[:, S.N[bone], 0, 3] = .3 * np.minimum(np.arange(n), 45)
W[30:, S.N['hip'], 0, 3] = 5
first = next(iter(burst.WEAPONS))
beat = SimpleNamespace(stage=S, n=n, W=W, cam=np.tile(np.eye(4), (n, 1, 1)), held=[(first,)] * n, plain=[])
runs = lambda: [(e['start'], e['end']) for e in burst.bands(beat, {0: 7})]
assert runs() == [(6, 56), (62, 2 * 48 + 2)], runs()          # (not in the two frames before the warp either)
beat.plain.append((first, 0, 30))
assert runs() == [(62, 2 * 48 + 2)], runs()

# a line of his: its recordings, one slot behind the other; a second set of the same line does not count
T = 1 << 16
assert burst.lines([[7, 695, 42, 100, 0], [8, 695, 42 + T, 100, 0], [9, 695, 45, 100, 0, 42, 45], [10, 695, 42, 100, 0, 1, 42]]) == {42: (burst.VOICES + 7, 2), 45: (burst.VOICES + 9, 1)}

# the burst built again on a model that has it: the same motions, and never a name twice
M = lambda *names: [SimpleNamespace(name=x) for x in names]
made = dict(enumerate(M('_nb8000', '_nb8107', '_nb8501'), 1))
once = burst.with_burst(M('_000A', '_800A'), made)
assert [m.name for m in once] == ['_000A', '_nb8000', '_nb8107', '_nb8501'] == [m.name for m in burst.with_burst(once, made)]
for bad in (M('_000A', '_800A', '_810A', '_850A', '_nb8107', '_901A'), []):
    try:
        burst.with_burst(bad, made)
    except ValueError:
        continue
    raise AssertionError('a wrong list of motions went through')

# Beat.blend: a bone turned far round between two clips keeps its length on the way, and the turn is even
from scipy.spatial.transform import Rotation  # noqa: E402


def two_bones(angle):
    W = np.tile(np.eye(4), (2, 1, 1))
    W[0, :3, 3], M = (0, 1, 0), np.eye(4)
    M[:3, :3], M[:3, 3] = Rotation.from_euler('Z', angle, degrees=True).as_matrix(), (1, 0, 0)
    W[1] = W[0] @ M
    return W


b = burst.Beat.__new__(burst.Beat)
b.stage, b.W = SimpleNamespace(ch=SimpleNamespace(bones=[SimpleNamespace(parent=-1), SimpleNamespace(parent=0)])), np.stack([two_bones(0)] + [two_bones(170)] * 4)
b.blend(1, 3)
assert np.allclose([np.linalg.norm(w[1, :3, 3] - w[0, :3, 3]) for w in b.W], 1) and np.allclose([np.degrees(np.arctan2(w[1, 1, 0], w[1, 0, 0])) for w in b.W], [0, 42.5, 85, 127.5, 170])

src = os.environ.get('NT_FIGHTER_SRC')
if not src or not os.path.exists(os.path.join(src, '..', 'motion_map.json')):
    print('ok; the fighter skipped: NT_FIGHTER_SRC is not set')
    sys.exit()
rj = lambda *p: json.load(open(os.path.join(src, *p)))
motion = {r['script']: r['motion'] for r in rj('..', 'motion_map.json')['rows']}
power = {h['name']: h['power'] for h in rj('..', 'hits.json')['hits']}
if 'NCT_BURST_S' not in power:
    print('ok; this fighter has no burst')
    sys.exit()


def rattles(times):
    """a sound started again and again: four times in half a second, or four times at one and the same distance"""
    t = sorted(times)
    return any(d - a < 30 or b - a == c - b == d - c for a, b, c, d in zip(t, t[1:], t[2:], t[3:]))


assert rattles([2, 20, 38, 56, 74]) and rattles([0, 2, 5, 9]) and not rattles([14, 32, 48, 66])
for script in (burst.CALL, burst.CAGE, burst.PERFECT, burst.NORMAL):
    heard = {}
    for e in rj('%03d.json' % motion[script])['keyed']:
        if e['op'] in ('sound', '0x0303'):
            heard.setdefault(e.get('sound', (e.get('args') or [0])[0]), []).append(e['frame'])
    bad = {n: t for n, t in heard.items() if rattles(t)}
    assert not bad, (script, bad)
for script, bravery in ((burst.PERFECT, 12), (burst.NORMAL, 0)):
    t = rj('%03d.json' % motion[script])
    hits = sorted((e['frame'] if 'frame' in e else e['start'], e['hit']) for e in t['keyed'] + t['ranged'] if 'hit' in e)
    names = [n for _, n in hits]
    assert sum(power[n] for n in names if n.startswith('NCT_BURST')) == bravery, (script, hits)
    assert names.count('LIMIT_ATK10') == 1 and names[-2:] == ['LIMIT_ATK10', 'NCT_BURST_Z'], (script, names)          # the HP hit is the last blow, then he is thrown off
    free, gone = (next(e.get('start', e.get('frame')) for e in t['ranged'] + t['keyed'] if e['op'] == op) for op in ('exburst_free_victim', 'fade_foe_out'))
    assert free <= gone, script

# he is never left in a still pose while the arms do the work: up to his warp his hands move in every second of the end
body = os.path.join(os.path.dirname(os.environ.get('NT_FIGHTER_OBJX', '')), 'p_nct200_1p.gmo')
if os.path.exists(body):
    from ntmod import motion as gm
    from ntmod.body import Character
    ch = Character.load(open(body, 'rb').read())
    N = {b.name: i for i, b in enumerate(ch.bones)}
    for script, frames in ((burst.PERFECT, 120), (burst.NORMAL, 72)):
        P = gm.poses(ch, next(m for m in ch.motions if m.name == '_nb%d' % script), np.arange(frames))[:, :, :3, 3]
        hand = P[:, N['r_hand']] - P[:, N['hip']]
        least = min(np.linalg.norm(np.diff(hand[k:k + 30], axis=0), axis=1).sum() for k in range(frames - 30))
        assert least > .3, (script, 'stands still, his hand goes %.2f m in a second' % least)
print('ok')
