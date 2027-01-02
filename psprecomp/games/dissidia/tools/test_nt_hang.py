#!/usr/bin/env python3
"""build._hang unturned on a bone retail skins nothing on (Kain's traveller strip on f_hair1b): the part takes the bone, swung forward.
python3 test_nt_hang.py [<built kain-nt folder>: its outfit 3 models carry the strip on the spring bone]"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import build, weapons  # noqa: E402

weapons.rig_parts = lambda rig, keep: ({}, None)                    # a rig with no mesh on the bone
co = np.array([[0.1, 1.9, 0.0], [0.1, 1.6, 0.0], [0.1, 1.92, 0.0]])  # the strip's top and end, the knot
W = [{'head': 1.0}, {'head': 1.0}, {'head': 1.0}]
build._hang(co, W, W, np.array([10, 10, 5]), [{'part': 10, 'bone': 'f_hair1b', 'turn': False, 'out': 6}], None,
            {'f_hair1b': np.array([0.0, 1.9, 0.0])}, lambda *a: None)
assert W[1] == {'f_hair1b': 1.0} and W[0] == {'head': 1.0}, W
assert 0.025 < co[1, 2] < 0.04 and np.allclose(co[0], [0.1, 1.9, 0.0]), co      # forward, about its top

if len(sys.argv) > 1:
    from ntmod import motion
    for stem in ('p_for110_3p', 'p_for110_3p_a'):
        ch, P, _T, B, X, _part = motion.load(open(os.path.join(sys.argv[1], 'install', 'obj', stem + '.gmo'), 'rb').read())
        bone = [b.name for b in ch.bones].index('f_hair1b')
        n = int((((B == bone) * X).sum(1) > 0.7).sum())
        assert n > 100, '%s: %d vertices of the temple strip on f_hair1b' % (stem, n)
print('ok: hang')
