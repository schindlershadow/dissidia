"""ntmod/voices.py: which slot of a fighter's bank an assist's slot is (made-up banks): python3 test_nt_voices.py"""
from ntmod.voices import same_clip


class Bank:
    def __init__(self, *entries):
        self.entries = [{'kind': 'data', 'blob': bytes([v]) * (32 + 16 * n)} if n else {'kind': 'empty', 'blob': None} for v, n, _ in entries]
        self.rates = [r for *_, r in entries]

    def rate(self, i):
        return self.rates[i]


first = Bank((1, 400, 16000), (0, 0, 1), (2, 800, 16000), (3, 100, 16000))
assist = Bank((3, 100, 16000), (4, 50, 16000), (5, 700, 14000), (6, 700, 14000), (7, 10, 14000))
assert [same_clip(assist, i, first) for i in range(5)] == [3, None, 2, None, None]      # moved; empty there; same length at a lower rate; another length; no such slot
print('ok')
