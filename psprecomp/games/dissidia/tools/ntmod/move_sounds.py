"""The sounds of NT's moves in 012: steps, sound effects and voice lines, as moves.timeline(sounds=...) meets them, and the sound bank they need.

NT's keyed event 0x082F: {bank, 1 = a step on the floor he is on, volume % << 16 | number, 0, kind, bone, .., pitch in octaves}. Every fighter has two banks of
his own: SE p_<code>.sed, and one id higher his voices p_<code>_voice.sed.
012's sound events have neither volume nor pitch: a slot of the bank does, and slots can share a clip. A bank has room for 100 (cue = 100 x bank id + slot);
the sounds of effects (FXSE) give bank and slot apart, so theirs can be behind that: what an attack sounds like when it hits (contacts())."""
import collections
import itertools
import struct

import numpy as np

from .sound import RATE, mixed, takes, varies
from .voices import _loud, _resampled

SHARED = {31: 'act_cmn01', 35: 'act_hit'}
STEP = 0xFFFFFFFF
STEPS = {0: 0, 1: 0, 2: 0, 3: 1}             # the last digit (the tens are NT's footwear, 012 has its own): soft, .., run, landing; the others: a body falls
FEET = {7: (0, 1), 8: (1, 0)}
VARIES = 30                                  # +0x19 of a slot, each time another pitch: with 30, 012's most common, -1 to +2 semitones
TAKE = 1 << 16
CLIP_RATE = 18000                            # Hz, as 012's own


def own(timelines):
    """-> the ids of his sound effects and of his voices"""
    n = collections.Counter(e['args'][0] for t in timelines for e in t['keyed'] if e['op'] == '0x082F' and not e['args'][1])
    pairs = [k for k in n if k + 1 in n and k not in SHARED and k + 1 not in SHARED]
    if not pairs:
        raise ValueError('no sound banks of his own')
    k = max(pairs, key=lambda k: n[k] + n[k + 1])
    return k, k + 1


class Sounds:
    """effects, voices: 012's banks for them, (bank id, free slots). slots, lines: which went where, {(NT's bank, number, volume, semitones): slot}.
    thrown: {NT's projectile: its cues} (moves.thrown_sounds). spoken: NT's voice bank; a line it has several recordings of gets a slot for each, one behind the other (the number of the
    k-th is number + k * TAKE), and runtime/nt_engine.cpp picks one each time. mix: {line: the lines to pick from}, for one with few recordings"""

    def __init__(self, timelines, code, effects, voices, thrown=None, spoken=None, mix=None):
        self.effects, self.voices = own(timelines)
        self.names = {**SHARED, self.effects: 'p_' + code, self.voices: 'p_%s_voice' % code}
        self.slots, self.lines, self.unknown = {}, {}, collections.Counter()
        self.room = [(effects[0], list(effects[1])), (voices[0], list(voices[1]))]
        self.moved, self.thrown, self.spoken, self.mix = {}, thrown or {}, spoken, mix or {}

    def _cue(self, slots, room, key):
        bank_id, free = room
        if key not in slots:
            if not free:
                raise ValueError("more sounds than 012's bank has room for")
            slots[key] = free.pop(0)
        return 100 * bank_id + slots[key]

    def throw(self, projectile):
        """what is heard when he throws it -> [(012's op, args)]"""
        return [(0x0303, [self._cue(self.slots, self.room[0], (*divmod(cue, 128), 100, 0)), 0, 0]) for cue in self.thrown.get(projectile, ())]

    def recordings(self, numbers):
        """slots for all recordings of these lines, one behind the other -> (the first cue, how many)"""
        own = numbers if len(numbers) > 1 else ()             # (a mixture has slots of its own, bank() lets them share the clips)
        first, *more = [self._cue(self.lines, self.room[1], (self.voices, n + k * TAKE, 100, 0, *own)) for n in numbers for k in range(takes(self.spoken, n) if self.spoken else 1)]
        return first, 1 + len(more)

    def says(self, plan, instead):
        """plan (voices.make): {slot of the lines the game itself calls: NT's line}, instead: {slot: better lines}. -> the says= tokens that give each all its recordings"""
        slots = collections.defaultdict(list)
        for i, n in sorted(plan.items()):
            slots[tuple(instead.get(i, (n,)))].append(i)
        found = [(at, *self.recordings(numbers)) for numbers, at in slots.items()]
        return ['says=%s,%d,%d' % ('/'.join(map(str, at)), first % 10000, n) for at, first, n in found if n > 1]

    def event(self, op, e):
        """a keyed NT event -> (012's op, args), or None"""
        a = e['args']
        if op != 0x082F:
            return None
        if a[1]:
            kind = STEPS.get((a[2] & 0xFFFF) % 10, 2)
            return 0x060F, [kind, 1, 0, *(FEET.get(a[5], (0, 0)) if kind < 2 else (0, 0)), 1]
        if a[0] == self.voices:
            number = a[2] & 0xFFFF
            first, n = self.recordings(self.mix.get(number, (number,)))
            return (0x0243, [first, n]) if n > 1 else (0x0315, [first, 0, 0])
        if a[0] not in self.names:
            self.unknown[a[0]] += 1
            return None
        pitch = a[7]['f'] if isinstance(a[7], dict) else a[7]
        return 0x0303, [self._cue(self.slots, self.room[0], (a[0], a[2] & 0xFFFF, a[2] >> 16, round(12 * pitch))), 0, 0]

    def contacts(self, package, sets, size):
        """once every timeline is in: slots behind the bank's own (`size`) for what hits sound like, `sets` {number: (NT's cue, ..) that sound together}, and for the sounds of the effects of
        `package` whose slots his attacks took -> (the package with those, {number: [slot, ..]} for Maker.contact)"""
        from charmod_fep import _fep
        p, bank_id, taken, free = _fep().EffectPackage.from_bytes(package), self.room[0][0], set(self.slots.values()), itertools.count(size)
        for r in p.fxse.records:
            for at in range(0, len(r), 20):
                own, slot = struct.unpack_from('<2I', r, at)
                if own == 100 * bank_id and slot in taken:
                    if slot not in self.moved:
                        self.moved[slot] = next(free)
                    struct.pack_into('<I', r, at + 4, self.moved[slot])
        rows = {}
        for number, cues in sets.items():
            for cue in cues:
                key = (*divmod(cue, 128), 100, 0)
                if key not in self.slots:
                    self.slots[key] = next(free)
                rows.setdefault(number, []).append(self.slots[key])
        return p.to_bytes(), rows

    def bank(self, retail, nt, language=None):
        """012's bank `retail` with the sounds met so far in their slots. language: the voice bank instead, '_e' English or '' Japanese"""
        import voice_bank as V
        slots = self.slots if language is None else self.lines
        bank = V.Bank.parse(retail)
        like = next(e['raw'] for e in bank.entries if e['kind'] == 'data')
        old = [_loud(V.decode_vag(e['blob'])[0]) * e['raw'][0xE] for e in bank.entries if e['kind'] == 'data']
        data = {b: nt.read('sound/se/%s%s.sed' % (n, language or '')) for b, n in self.names.items() if any(k[0] == b for k in slots)}
        clips = {}
        for b, n, *_ in slots:
            if (b, n) not in clips and (x := mixed(data[b], n % TAKE, wait=True, take=n // TAKE)) is not None:
                loud = np.flatnonzero(np.abs(x) > np.abs(x).max() / 300)
                clips[b, n] = _resampled(x[:loud[-1] + 1] if len(loud) else x, CLIP_RATE)
        gain = np.median(old) / np.median([_loud(clips[k[:2]]) * k[2] for k in slots if k[:2] in clips])     # one for all: NT's own balance stays
        moved = self.moved if language is None else {}
        while len(bank.entries) <= max((*slots.values(), *moved.values())):
            bank.entries.append({'raw': bytearray(32), 'kind': 'empty', 'owner': None, 'blob': None})
            bank.entries[-1]['raw'][2] = 0x20
        for i, j in moved.items():
            e = bank.entries[i]
            bank.entries[j] = {**e, 'raw': bytearray(e['raw'])} if e['kind'] != 'data' else {'raw': bytearray(e['raw']), 'kind': 'alias', 'owner': i, 'blob': None}
        taken = {i for k, i in slots.items() if k[:2] in clips}
        for i in taken:                                       # a clip that a slot of 012's own shares moves to that slot
            heirs = [j for j, e in enumerate(bank.entries) if e['kind'] == 'alias' and e['owner'] == i and j not in taken]
            for j in heirs[1:]:
                bank.entries[j]['owner'] = heirs[0]
            if heirs:
                bank.entries[heirs[0]].update(kind='data', owner=None, blob=bank.entries[i]['blob'])
        owner = {}
        for (b, n, volume, pitch, *_), i in sorted(slots.items(), key=lambda x: x[1]):
            if (b, n) not in clips:
                continue
            e = bank.entries[i] = {'raw': bytearray(like), 'kind': 'data', 'owner': None, 'blob': None}
            if (b, n) in owner:
                e['kind'], e['owner'] = 'alias', owner[b, n]
            else:
                x = clips[b, n] * gain
                e['blob'], owner[b, n] = V.encode_vag([int(v) for v in np.clip(np.rint(x * min(1, 32000 / max(1., np.abs(x).max()))), -32768, 32767)]), i
            e['raw'][0x19] = VARIES if varies(data[b], n % TAKE) else 0
            struct.pack_into('<HB', e['raw'], 0xC, int(CLIP_RATE * 2 ** (pitch / 12)), max(1, min(100, volume)))
        return bank.to_bytes()
