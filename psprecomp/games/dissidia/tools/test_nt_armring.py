"""ntmod/armring.py: the ring's bones and part in a model. Needs a fighter built by nt_fighter.py: NT_FIGHTER_OBJX=<package>/install/obj/p_<code>.objx"""
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
from ntmod.body import Character  # noqa: E402

objx = os.environ.get('NT_FIGHTER_OBJX')
if not objx:
    print('skipped: NT_FIGHTER_OBJX is not set')
    sys.exit()
roster = open(os.path.join(os.path.dirname(objx), '..', 'roster.txt')).read()
pivot, _, _, draw, _ = map(int, re.search(r'armiger=(\S+)', roster)[1].split(','))
first, many = map(int, re.search(r'exarms=(\S+)', roster)[1].split(','))
for x in ('1p', '2p', '3p'):
    ch = Character.load(open(objx[:-5] + '_%s.gmo' % x, 'rb').read())
    assert len(ch.bones) <= 128 and many == 13 and first == pivot + 1
    for b in ch.bones[pivot:first + many]:
        assert np.allclose(b.scale, 1), 'a bone of size 0: roster.cpp cannot learn where the arms stand'
    assert sorted(ch.bones[draw].blend_bones) == list(range(first, first + many)), 'the part on the EX Mode bone is not the ring'
    assert np.ptp([b.translate for b in ch.bones[first:first + many]], 0)[[0, 2]].min() > 2
print('ok')
