#!/usr/bin/env python3
"""ntmod/hits.py on made-up banks: the table is complete, an NT sound is put together as its record says, a fighter's samples get NT's hit as loud as 012's."""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import voice_bank as V
from ntmod import hits
from ntmod.steps import _onset, _rms

RATE = hits.RATE
rng = np.random.default_rng(1)

# the table: NT's sounds are in the banks it reads, 128 in act_hit and 79 in act_hit2
GUARDED = {4545, 4549, 4591, 4593, 4594, 4595, 4596, 4607, 4610, 4613, 4619, 4623, 4628, 4632, 4660}      # what NT plays when a hit is guarded
for code, slots in hits.TABLE.items():
    for slot, (sounds, whose, what) in slots.items():
        assert sounds and whose in (hits.OWN, hits.KIND) and what and len(set(sounds)) == len(sounds), (code, slot)
        assert all(s // 128 in hits.BANKS and s < 36 * 128 + 79 or s // 128 == 452 for s in sounds), (code, slot)
        assert not GUARDED & set(sounds), (code, slot)
assert all(slot in hits.TABLE[code] for code, slot in hits.OTHER_ASSIST)
for code, slots in hits.MOVES.items():                 # (a slot has one sound; the first of a move's begins with 012's)
    assert not set(slots) & set(hits.TABLE[code])
    assert all(s // 128 in hits.BANKS for sounds in slots.values() for s, _ in sounds) and all(sounds[0][1] == 0 for sounds in slots.values() if sounds)
assert not hits.loud(np.full(900, 5000, np.int16), np.zeros(441), 14000).any()                    # a layer NT does not have: silence


# cue: a bank with one sound of two waves; hits.adpcm is replaced by one that gives the wave its first byte says
def bank(flag, waves, times=(0, 0, 0)):
    records = bytearray(0x34)
    records[0], records[3] = flag, len(waves)
    struct.pack_into('<5I', records, 20, times[0], 0, times[1], 0, times[2])
    data = b''
    for k, (rate, volume, pitch, wait) in enumerate(waves):
        w = bytearray(172)
        struct.pack_into('<HBBH', w, 0, rate, 0x10, 1, 256)
        struct.pack_into('<3I', w, 12, 1000, len(data), 256)
        struct.pack_into('<4f', w, 32, volume, 0, pitch, 0)
        struct.pack_into('<I', w, 64, wait)
        records += w
        data += bytes([k]) * 256
    head = bytearray(0x5C) + b'KWB2' + struct.pack('<HH', 0, 1) + bytes(16) + struct.pack('<I', 0x1C) + records
    struct.pack_into('<I', head, 0x34, len(head))
    return bytes(head) + bytes(12) + data


hits.adpcm = lambda data, block: np.full(1000, 1000 * (data[0] + 1), np.int16)
x = hits.cue(bank(0, [(RATE, 1.0, 0.0, 0), (RATE, 0.5, 0.0, 10)]), 0)
assert len(x) == 441 + 1000 and x[0] == 1000 and x[500] == 1000 + 1000 and x[1200] == 1000      # layers: volume and wait of each
assert len(hits.cue(bank(0x20, [(RATE, 1.0, 0.0, 0), (RATE, 0.5, 0.0, 10)]), 0)) == 1000         # "one of them": the first
assert len(hits.cue(bank(0, [(RATE, 1.0, 1.0, 0)]), 0)) == 500                                   # an octave up
assert len(hits.cue(bank(0, [(RATE // 2, 1.0, 0.0, 0)]), 0)) == 2000
x = hits.cue(bank(0, [(RATE, 1.0, 0.0, 0)], (10, 5, 10)), 0)                                       # plays 10 ms, the first 5 of them fading in, then out over 10
assert len(x) == 882 and x[0] == 0 and abs(x[110] - 500) < 5 and x[221] == x[440] == 1000 and abs(x[661] - 500) < 5 and x[-1] < 5
x = hits.cue(bank(0, [(RATE, 1.0, 0.0, 0)], (0, 5, 0)), 0)                                         # a fade in alone does not end it
assert len(x) == 1000 and x[0] == 0 and x[-1] == 1000
try:
    hits.cue(bank(0, [(RATE, 1.0, 0.0, 0)]), 1)
    raise SystemExit('a sound the bank does not have was taken')
except ValueError:
    pass

# loud: as loud as 012's, which is clipped at full scale, without passing it; no later; not cut to 012's length
old = np.clip(rng.normal(0, 8000, 8000), -32768, 32767)
old[:50] = 0
new = np.concatenate([np.zeros(3000), rng.normal(0, 3000, 60000) * np.exp(-np.arange(60000) / 12000)])
x = hits.loud(old, new, 16000)
assert abs(20 * np.log10(_rms(x[:8000 * RATE // 16000]) / _rms(old))) < .1 and np.abs(x).max() <= 32000
assert _onset(x) / RATE <= _onset(old) / 16000 + 1e-4 and len(x) > 50000
quiet = hits.loud(old / 20, new, 16000)
assert abs(20 * np.log10(_rms(quiet[:8000 * RATE // 16000]) / _rms(old / 20))) < .1


# clips: a bank of 012's first cast (id in 16 bits at 0x12) and of the new one (32 bits at 0x14)
def fighter(bank_id, blobs):
    head = bytearray(V.HDR + V.ENT * len(blobs))
    head[:8] = V.SSCF_MAGIC + bytes((0x10, 2, 7, 2))
    struct.pack_into('<H' if bank_id < 65536 else '<I', head, 0x12 if bank_id < 65536 else 0x14, bank_id)
    body = b''
    for i, blob in enumerate(blobs):
        rec = bytearray(V.DEFAULT_ENTRY)
        rec[4:14] = struct.pack('<IIH', len(head) + len(body), len(blob), 16000)
        head[V.HDR + V.ENT * i:V.HDR + V.ENT * (i + 1)] = rec
        body += blob
    struct.pack_into('<II', head, 8, len(head) + len(body), len(blobs))
    return bytes(head) + body


blobs = [V.encode_vag([int(v) for v in rng.integers(-8000, 8000, 280 + 28 * k)]) for k in range(3)]
for bank_id in (10000, 210000):
    made = list(hits.clips(fighter(bank_id, blobs), {0: 0, 2: 0, 9: 0}, lambda slot: new))
    assert [(name, slot) for name, slot, _ in made] == [('%s-16000.wav' % hits.key(bank_id, blobs[i]), i) for i in (0, 2)]
print('OK')
