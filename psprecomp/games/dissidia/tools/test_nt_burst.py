"""ntmod/burst.py: turns that go on without a jump, the arms' slow spin, and the hits of the two ends. The second half needs a built fighter: NT_FIGHTER_SRC=<mods src>/<name>/moveset/p_<code>/timelines"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
from ntmod import burst  # noqa: E402

# an arm that turns about itself: every matrix is a turn, its point stays where it is, and the angles never jump (012 draws the pictures between two ticks: half a turn a tick is no arm at all)
d = burst.unit(np.array((.6, -.3, .5)))
R = np.array([burst.down_to(d, np.radians(2.2 * k)) for k in range(400)])
assert np.allclose(R @ np.swapaxes(R, 1, 2), np.eye(3)) and np.allclose(-R[:, :, 1], d)
assert np.abs(np.diff(burst.turns(R), axis=0)).max() < 15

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
for script, bravery in ((burst.PERFECT, 12), (burst.NORMAL, 0)):
    t = rj('%03d.json' % motion[script])
    hits = sorted((e['frame'] if 'frame' in e else e['start'], e['hit']) for e in t['keyed'] + t['ranged'] if 'hit' in e)
    names = [n for _, n in hits]
    assert sum(power[n] for n in names if n.startswith('NCT_BURST')) == bravery, (script, hits)
    assert names.count('LIMIT_ATK10') == 1 and names[-2:] == ['LIMIT_ATK10', 'NCT_BURST_Z'], (script, names)          # the HP hit is the last blow, then he is thrown off
    free, gone = (next(e.get('start', e.get('frame')) for e in t['ranged'] + t['keyed'] if e['op'] == op) for op in ('exburst_free_victim', 'fade_foe_out'))
    assert free <= gone, script
print('ok')
