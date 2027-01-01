"""NT's hit sounds in place of 012's, read from the player's own NT install: one mod for all fighters.

    python3 -m ntmod.hits NT_FOLDER DISC OUT_FOLDER

What NT plays on a hit is in its hit table ecb/atkp_p_<code>.ecb: every hit has up to three sounds that play together (the weapon or element, an extra, the
body) and the names of its effects (slash, fire, ...) and its strength. A sound there is bank * 128 + number: bank 35 is act_hit.sed, 36 act_hit2.sed, others a
fighter's own. What 012 plays is the sound row of the contact effect a hit sets off: slots of the fighter's own bank snd_ in obj/p_<code>.objx.
TABLE pairs them (docs/audio.md "Hit sounds"). The files are long_sounds, as steps.py's: the game keeps playing its own sample, only the speakers differ.
"""
import json
import os
import struct
import sys
import wave

import numpy as np

from .sound import RATE, adpcm
from .steps import _onset, _rms, key

VERSION = 3
BANKS = {35: 'act_hit', 36: 'act_hit2', 450: 'p_for100', 210: 'p_six200'}      # NT's sound banks TABLE uses
OWN, KIND = 'same fighter', 'same kind'
# 012's fighter -> {slot of its bank: (NT's sounds of one hit, whose they are, what the clip is)}. OWN: NT plays them on a like hit of the same fighter;
# KIND: on a hit of the same element or weapon of another. Not here = 012's stays: clips that also serve other things (casting, a glow, two elements at
# once), EX bursts, and hits NT has nothing close to. All of Kain's: NT has no spear sound, his thrusts play the hit every sword plays (docs/audio.md).
TABLE = {
    'one100': {24: ((4538, 4594), OWN, 'slash'), 52: ((4482, 4595), OWN, 'heavy hit'), 65: ((4550, 4549), KIND, 'fire'), 37: ((4587, 4593), KIND, 'thunder')},
    'one200': {58: ((4534, 4594), OWN, 'slash'), 70: ((4588, 4595), OWN, 'HP hit')},
    'two100': {34: ((4487, 4594), OWN, 'slash'), 32: ((4498, 4596), OWN, 'blunt')},
    'two200': {0: ((4577, 4591), OWN, 'explosion')},
    'thr100': {3: ((4490, 4594), OWN, 'slash'), 22: ((4491, 4594), OWN, 'slash'), 29: ((4492, 4595), OWN, 'heavy slash'), 8: ((4546, 4545), OWN, 'ice'),
               24: ((4587, 4593), OWN, 'thunder'), 63: ((4585, 4550, 4549), OWN, 'fire')},
    'thr200': {10: ((4567, 4596), OWN, 'blunt'), 19: ((4588, 4595), OWN, 'HP hit')},
    'for100': {0: ((4494, 4594), OWN, 'slash'), 1: ((4495, 4594), OWN, 'slash'), 30: ((4494, 4594), OWN, 'slash'), 23: ((4497, 4595), OWN, 'HP hit'),
               9: ((4496, 4595), OWN, 'heavy slash'), 31: ((4496, 4595), OWN, 'heavy slash'), 26: ((4590, 57626), OWN, 'holy'), 8: ((4590, 4591), OWN, 'dark')},
    'for200': {12: ((4590, 4591), OWN, 'heavy magic'), 4: ((4590, 4591), OWN, 'heavy magic'), 7: ((4590, 4596), OWN, 'heavy magic')},
    'fiv100': {0: ((4501, 4594), OWN, 'slash'), 3: ((4502, 4594), OWN, 'slash'), 1: ((4500, 4594), OWN, 'light hit'), 7: ((4498, 4596), OWN, 'blunt'),
               14: ((4614, 4613), KIND, 'holy'), 114: ((4505, 4595), OWN, 'HP hit')},
    'fiv200': {0: ((4506, 4594), OWN, 'slash'), 62: ((4507, 4594), OWN, 'slash'), 10: ((4624, 4623), KIND, 'wind')},
    'six100': {4: ((4611, 4610), OWN, 'ice'), 0: ((4615, 4593), OWN, 'thunder'), 26: ((4614, 4613), OWN, 'holy'), 23: ((4616, 4591), OWN, 'fire'),
               1: ((4588, 4595), OWN, 'HP hit'), 111: ((4588, 4595), OWN, 'HP hit')},
    'six200': {5: ((4592,), OWN, 'ice'), 12: ((4587, 4593), OWN, 'thunder'), 50: ((4577, 4591), OWN, 'explosion'), 51: ((4604, 4591), OWN, 'explosion'),
               36: ((4588, 4595), OWN, 'HP hit')},
    'sev100': {15: ((4507, 4594), OWN, 'slash'), 16: ((4508, 4595), OWN, 'heavy slash')},
    'sev110': {0: ((4684, 4596), OWN, 'blunt'), 1: ((4682, 4596), OWN, 'blunt'), 16: ((4683, 4596), OWN, 'blunt'), 17: ((4683, 4596), OWN, 'blunt'),
               12: ((4671,), OWN, 'HP hit'), 18: ((4671,), OWN, 'HP hit'), 13: ((4585, 4596), OWN, 'explosion'), 43: ((4570, 4596), OWN, 'heavy blunt'),
               11: ((4611, 4592), OWN, 'ice')},
    'sev200': {23: ((4480, 4594), OWN, 'slash'), 30: ((4481,), OWN, 'slash'), 22: ((4481, 4594), OWN, 'slash'), 34: ((4483, 4595), OWN, 'HP hit'),
               26: ((4604, 4591), KIND, 'explosion')},
    'eht100': {11: ((4511, 4594), OWN, 'slash'), 12: ((4512, 4595), OWN, 'heavy slash'), 14: ((4546, 4545), KIND, 'ice'), 19: ((4558, 4593), OWN, 'thunder')},
    'eht200': {0: ((4530, 4594), OWN, 'light hit'), 1: ((4531, 4594), OWN, 'slash'), 43: ((4530, 4594), OWN, 'light hit'), 23: ((4588, 4595), OWN, 'HP hit'),
               28: ((4588, 4595), OWN, 'HP hit')},
    'nin100': {45: ((4514, 4594), OWN, 'slash'), 43: ((4515, 4594), OWN, 'slash'), 22: ((4587, 4593), KIND, 'thunder'), 32: ((4633, 4632), KIND, 'water')},
    'nin200': {6: ((4590, 4659), OWN, 'holy'), 2: ((4577, 4660), OWN, 'fire'), 3: ((4588, 4595), OWN, 'HP hit')},
    'ten100': {0: ((4518, 4594), OWN, 'slash'), 1: ((4599, 4596), OWN, 'blunt'), 2: ((4519, 4594), OWN, 'slash'), 5: ((4561, 4596), OWN, 'ball'),
               19: ((4561, 4596), OWN, 'ball'), 15: ((4588, 4595), OWN, 'HP hit'), 66: ((4583, 4595), OWN, 'HP hit')},
    'ten200': {0: ((4599, 4596), OWN, 'blunt'), 2: ((4599, 4596), OWN, 'blunt'), 1: ((4508, 4595), OWN, 'heavy slash'), 3: ((4507, 4595), OWN, 'slash'),
               72: ((4570, 4596), KIND, 'heavy blunt')},
    'gst100': {58: ((4629, 4628), OWN, 'fire'), 29: ((4633, 4632), OWN, 'water'), 32: ((4633, 4632), OWN, 'water'), 19: ((4624, 4623), OWN, 'wind'),
               44: ((4625, 4607), OWN, 'stone'), 25: ((4621, 4619), OWN, 'ice'), 27: ((4620, 4619), OWN, 'ice'), 14: ((4635, 4593), OWN, 'thunder')},
    'gst110': {71: ((4682, 4596), KIND, 'blunt'), 56: ((4683, 4596), KIND, 'blunt'), 61: ((4570, 4596), KIND, 'heavy blunt'), 36: ((4614, 4613), KIND, 'holy'),
               47: ((4614, 4613), KIND, 'holy')},
    'gst120': {51: ((4522, 4594), OWN, 'slash'), 58: ((4524, 4595), OWN, 'heavy slash'), 62: ((4498, 4596), KIND, 'blunt'), 47: ((4633, 4632), KIND, 'water'),
               72: ((4577, 4591), OWN, 'fire')},
    'gst130': {16: ((4526, 4594), OWN, 'slash'), 17: ((4527, 4594), OWN, 'slash'), 18: ((4528, 4595), OWN, 'heavy slash'), 19: ((4528, 4595), OWN, 'heavy slash'),
               25: ((4640, 4594), OWN, 'thunder'), 42: ((4633, 4632), KIND, 'water'), 11: ((4529, 4595), OWN, 'HP hit')},
    'gst200': {0: ((4480, 4594), OWN, 'slash'), 1: ((4483, 4595), OWN, 'HP hit')},
}

# A move's own sounds, for one that has NT's motion too (poses.py ATTACKS), so they fall where NT has them: 012's fighter -> {slot of its bank: [(NT's sound, its
# ticks after 012's)]}. Only slots no other move plays; the assists keep 012's motion and so 012's sounds. When NT plays what: the move's timeline (docs/audio.md "NT move sounds")
MOVES = {'six200': {28: [(210 * 128 + 16, 0), (210 * 128 + 4, 11), (210 * 128 + 4, 36), (210 * 128 + 56, 60)], 29: [],       # Hyperdrive: the charge (012 has two layers, NT one),
                    31: [(210 * 128 + 57, 0)], 30: [(210 * 128 + 1, 0), (210 * 128 + 24, 5)]}}                                # charged to the full, the shot


def cue(bank, number):
    """one sound of an NT bank as NT plays it -> float samples at RATE. A record has 1..n waves of 172 bytes from +0x34 (layout: sound.py): they play together,
    each with its volume, pitch and wait; flag 0x20 in byte 0: one of them. The random parts of volume and pitch are at their middle.
    Words 5, 7, 9 are times in ms: how long it plays (0: to its end), the fade in (part of that), the fade out after it (docs/audio.md "NT hit sounds").
    shortcut: one take of a sound with several, more when the runtime can pick among files"""
    k = bank.find(b'KWB2', 0, 0x200)
    if k < 0 or number >= struct.unpack_from('<H', bank, k + 6)[0] or not (o := struct.unpack_from('<I', bank, k + 0x18 + 4 * number)[0]):
        raise ValueError('NT sound %d is not in its bank' % number)
    o += k
    data, parts = struct.unpack_from('<I', bank, 0x34)[0] + 12, []
    for w in range(1 if bank[o] & 0x20 else bank[o + 3]):
        at = o + 0x34 + 172 * w
        rate, codec, channels, block = struct.unpack_from('<HBBH', bank, at)
        n, start, size = struct.unpack_from('<3I', bank, at + 12)
        volume, volume_more, pitch, pitch_more = struct.unpack_from('<4f', bank, at + 32)
        wait, = struct.unpack_from('<I', bank, at + 64)
        if codec != 0x10 or channels != 1 or block < 8 or rate < 4000 or not 0 <= volume <= 8 or abs(pitch) > 4 or wait > 2000:
            raise ValueError('NT sound %d: not the layout expected' % number)
        x = adpcm(bank[data + start:data + start + size], block)[:n]
        step = rate * 2.0 ** (pitch + pitch_more / 2) / RATE
        x = np.interp(np.arange(int(len(x) / step)) * step, np.arange(len(x)), x) * (volume + volume_more / 2)
        parts.append(np.concatenate([np.zeros(wait * RATE // 1000), x]))
    x = mix(parts)
    plays, fade_in, fade_out = (t * RATE // 1000 for t in struct.unpack_from('<5I', bank, o + 20)[::2])
    x[:fade_in] *= np.arange(min(fade_in, len(x))) / max(fade_in, 1)
    if plays:
        x = x[:plays + fade_out]
        x[plays:] *= 1 - np.arange(max(len(x) - plays, 0)) / max(fade_out, 1)
    return x


def mix(parts):
    out = np.zeros(max(map(len, parts), default=0))
    for x in parts:
        out[:len(x)] += x
    return out


def loud(old, new, rate):
    """an NT hit `new` (at RATE) as what is heard for 012's `old` (at `rate`): it begins no later and is as loud over 012's length (RMS). 012's hits are
    clipped at full scale, so an NT one that would pass it is rounded off there (tanh), by 6 dB of extra gain at most"""
    x = np.asarray(new, float)
    x = x[max(0, _onset(x) - _onset(old) * RATE // rate):]
    fade = min(len(x), RATE // 500)
    x = np.concatenate([x[:len(x) - fade], x[len(x) - fade:] * np.linspace(1, 0, fade)])
    x *= 32000 / max(float(np.abs(x).max()), 1.0)
    head, want = x[:len(old) * RATE // rate], _rms(old)
    gain = want / max(_rms(head), 1.0)
    if gain > 1:
        def rounded(v, g):
            return 32000 * np.tanh(g * v / 32000)
        low, high = 0.5, 2.0
        for _ in range(12):
            gain = (low + high) / 2
            low, high = (gain, high) if _rms(rounded(head, gain)) < want else (low, gain)
        x = rounded(x, gain)
    else:
        x = x * gain
    return np.clip(np.rint(x), -32768, 32767).astype(np.int16)


# assist banks (obj/p_<code>_a.objx) keep the fighter's slot numbers and hold its sounds shorter and at a lower rate. These three are other sounds:
OTHER_ASSIST = {('six100', 23), ('six200', 50), ('ten200', 1)}


def clips(retail, slots, new):
    """a bank of 012 -> (file name, slot, NT's samples) for each of `slots` it holds; `new(slot)`: the NT hit"""
    import voice_bank as V
    bank = V.Bank.parse(retail)
    bank_id = struct.unpack_from('<H', retail, 0x12)[0] or struct.unpack_from('<I', retail, 0x14)[0]      # 012's new cast: too big for 16 bits
    for i in slots:
        if i < len(bank.entries) and bank.entries[i]['kind'] == 'data':
            blob, rate = bank.entries[i]['blob'], bank.rate(i)
            yield '%s-%d.wav' % (key(bank_id, blob), rate), i, loud(V.decode_vag(blob)[0], new(i), rate)


def bank_of(disc, stem):
    import charmod_objx
    d = disc.try_read('obj/p_%s.objx' % stem)
    return next((bytes(b) for _, tag, b in charmod_objx.arc_read(d)[1] if tag == b'snd_'), None) if d else None


def complete(folder):
    try:
        with open(os.path.join(folder, 'mod.json'), encoding='utf-8') as f:
            return json.load(f).get('version') == VERSION
    except (OSError, ValueError):
        return False


def build(nt, disc):
    """-> (fighter, slot, file name, NT's samples) for every sample of 012 with an NT one, the assists' banks included"""
    banks, made = {}, {}

    def nt_hit(sounds):
        if sounds not in made:
            for s in sounds:
                if s // 128 not in banks:
                    banks[s // 128] = bytes(nt.read('sound/se/%s.sed' % BANKS[s // 128]))
            made[sounds] = mix([cue(banks[s // 128], s % 128) for s in sounds])
        return made[sounds]

    def nt_move(sounds):
        return mix([np.concatenate([np.zeros(wait * RATE // 60), nt_hit((s,))]) for s, wait in sounds]) if sounds else np.zeros(RATE // 100)

    for code, slots in TABLE.items():
        retail = bank_of(disc, code)
        if not retail:
            continue
        def new(slot):
            return nt_hit(slots[slot][0])
        found = list(clips(retail, slots, new))
        if len(found) != len(slots):
            raise ValueError('%s: not the bank the table is made for' % code)
        assist = bank_of(disc, code + '_a')
        for name, slot, x in found + list(clips(assist, [i for i in slots if (code, i) not in OTHER_ASSIST], new) if assist else ()):
            yield code, slot, name, x
        moves = MOVES.get(code, {})
        for name, slot, x in clips(retail, moves, lambda slot: nt_move(moves[slot])):
            yield code, slot, name, x


def write(nt, disc, folder, source='Dissidia NT install'):
    """the mod `folder` (mod.json + install/long_sounds/) -> how many clips it has. mod.json is written last: it says that all is there"""
    out, made = os.path.join(folder, 'install', 'long_sounds'), set()
    os.makedirs(out, exist_ok=True)
    for _, _, name, x in build(nt, disc):
        with wave.open(os.path.join(out, name), 'wb') as w:
            w.setparams((1, 2, RATE, 0, 'NONE', ''))
            w.writeframes(x.astype('<i2').tobytes())
        made.add(name)
    if not made:
        raise ValueError('no fighter on this disc')
    with open(os.path.join(folder, 'mod.json'), 'w', encoding='utf-8') as f:
        json.dump({'name': 'Dissidia NT hit sounds', 'enabled': True, 'version': VERSION, 'source': source,
                   'description': "NT's sounds when an attack hits, where NT has one of the same kind."}, f, indent=1)
    return len(made)


def main(argv):
    import charmod
    from .archive import NTArchive
    print('%d clips' % write(NTArchive(argv[0]), charmod.Disc(argv[1]), argv[2]))


if __name__ == '__main__':
    main(sys.argv[1:])
