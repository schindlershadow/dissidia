"""ntmod/voices.py: which slot of a fighter's bank an assist's slot is (made-up banks): python3 test_nt_voices.py"""
import os
import tempfile

import voice_bank as vb
from ntmod import voices
from ntmod.voices import common, japanese, same_clip
from test_voice_bank import synthetic_bank


class Bank:
    def __init__(self, *entries):
        self.entries = [{'kind': 'data', 'blob': bytes([v]) * (32 + 16 * n)} if n else {'kind': 'empty', 'blob': None} for v, n, _ in entries]
        self.rates = [r for *_, r in entries]

    def rate(self, i):
        return self.rates[i]


first = Bank((1, 400, 16000), (0, 0, 1), (2, 800, 16000), (3, 100, 16000))
assist = Bank((3, 100, 16000), (4, 50, 16000), (5, 700, 14000), (6, 700, 14000), (7, 10, 14000))
assert [same_clip(assist, i, first) for i in range(5)] == [3, None, 2, None, None]      # moved; empty there; same length at a lower rate; another length; no such slot

with tempfile.TemporaryDirectory() as pack:                     # 012's own clips in the Japanese bank come from the Japanese pack
    en, jp = synthetic_bank(), synthetic_bank()
    assert japanese(pack, 'b.scd', vb.Bank.parse(en)) is None      # no pack: the caller warns
    open(os.path.join(pack, 'b.scd'), 'wb').write(jp)
    assert japanese(pack, 'b.scd', vb.Bank.parse(en)) == jp
    other = vb.Bank.parse(en)
    other.entries.pop()
    assert japanese(pack, 'b.scd', other) is None                  # other slots: not the same bank
# an added fighter: the jump's slot stays the jump's where the 012 fighter's own attacks and Burst use it too, and a hurt that picks one of several slots makes all of them hurts
link = {'kind': 'link', 'raw': bytes(4) + (1).to_bytes(4, 'little') + (2).to_bytes(4, 'little') + bytes(20)}
bank = Bank((1, 9, 1), (2, 9, 1), (3, 9, 1), (4, 9, 1), (5, 9, 1))
bank.entries += [link]
voices.uses = lambda _: {0: {(100, ''), (240, ''), (8102, '')}, 3: {(10001, '')}, 4: {(410, '')}, 5: {(700, '')}}
assert common(None, bank) == {0: (5,), 1: (1,), 2: (1,), 4: (5,), 5: (1,)}
print('ok')
