#!/usr/bin/env python3
"""ntmod/steps.py on made-up banks: the table is complete, a bank keeps its size and only its six clips change, the new clip is no later and as loud."""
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

# fit: 012's length, its level, and no later
old = np.zeros(2000, np.int16)
old[100:600] = rng.integers(-3000, 3000, 500)
new = np.zeros(44100, np.int16)
new[20000:30000] = rng.integers(-30000, 30000, 10000)
x = steps.fit(old, new, RATE)
assert len(x) == len(old)
assert steps._onset(x) <= steps._onset(old)
assert abs(steps._rms(x) / steps._rms(old) - 1) < .02, steps._rms(x) / steps._rms(old)


# fill: a bank of six clips, the NT sounds handed over in place of NT's bank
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
out = steps.fill(retail, b'')
assert len(out) == len(retail) and out[:len(head)] == head
a, b = V.Bank.parse(retail), V.Bank.parse(out)
for i in blobs:
    assert b.entries[i]['blob'] != a.entries[i]['blob'] and len(b.entries[i]['blob']) == len(a.entries[i]['blob'])
    assert b.entries[i]['blob'].endswith(V.SENTINEL)
print('OK')
