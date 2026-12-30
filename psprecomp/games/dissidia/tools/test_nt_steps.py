#!/usr/bin/env python3
"""ntmod/steps.py on made-up banks: the table is complete, each of a bank's six clips gets NT's whole clip, no later and as loud."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import voice_bank as V
from ntmod import steps

RATE = 13000
rng = np.random.default_rng(1)

# the table: every ground of NT it names is one of NT's banks with sounds
GROUNDS = {'bio', 'brick', 'cloth', 'crystal', 'glass', 'grass', 'rock', 'sand', 'snow', 'steel_plate', 'stone', 'tile', 'water_deep', 'water_shallow', 'wood'}
assert all((g is None or g in GROUNDS) and why for g, why in steps.TABLE.values())

# full: NT's whole clip from where it begins, 012's level over 012's length, and no later
old = np.zeros(2000, np.int16)
old[100:600] = rng.integers(-3000, 3000, 500)
new = np.zeros(44100, np.int16)
new[20000:30000] = rng.integers(-30000, 30000, 10000)
x = steps.full(old, new, RATE)
assert len(x) > 20000                                   # not cut to 012's length
assert steps._onset(x) / steps.RATE <= steps._onset(old) / RATE + 1e-4
window = x[:len(old) * steps.RATE // RATE]
assert abs(steps._rms(window) / steps._rms(old) - 1) < .02, steps._rms(window) / steps._rms(old)

# the name the runtime looks up (FNV-1a's offset basis for no bytes; test_sas_keyon tests the runtime's side)
assert steps.key(50000, b'') == '50000-%016x' % 1469598103934665603


# clips: a bank of six clips, the NT sounds handed over in place of NT's bank
def clip(n):
    return V.encode_vag([int(v) for v in rng.integers(-8000, 8000, n)])


blobs = {i: clip(280 + 28 * k) for k, i in enumerate(steps.SLOTS)}
count = 28
head = bytearray(V.HDR + V.ENT * count)
head[:4] = V.SSCF_MAGIC
head[4:8] = bytes((0x10, 2, 7, 2))
body = bytearray()
for i in range(count):
    rec = bytearray(V.DEFAULT_ENTRY)
    if i in blobs:
        rec[4:12] = (len(head) + len(body)).to_bytes(4, 'little') + len(blobs[i]).to_bytes(4, 'little')
        rec[12:14] = RATE.to_bytes(2, 'little')
        body += blobs[i]
    else:
        rec[2] = 0x20
    head[V.HDR + V.ENT * i:V.HDR + V.ENT * (i + 1)] = rec
head[8:16] = (len(head) + len(body)).to_bytes(4, 'little') + count.to_bytes(4, 'little')
retail = bytes(head + body)
steps.sound = lambda bank, number: rng.integers(-20000, 20000, 30000).astype(np.int16)
made = dict(steps.clips(retail, b''))
assert len(made) == len(steps.SLOTS) and all(n.endswith('-%d.wav' % RATE) and len(x) > 29000 for n, x in made.items())
print('OK')
