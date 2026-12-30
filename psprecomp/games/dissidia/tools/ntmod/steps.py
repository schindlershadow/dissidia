"""NT's footsteps in place of 012's, read from the player's own NT install: one mod for all fighters.

    python3 -m ntmod.steps NT_FOLDER DISC OUT_FOLDER

012 plays a floor sound from the bank of the ground's material, snd_<material>.scd, inside map_se_<map>-msnd.mpk inside map/maparc_<map>_2.mpk (_1 for the
world map stages). A material bank has six clips: three steps, a landing, a second impact and an impact; its other slots are the same clips at a lower and a
higher pitch (heavy and light footwear) and random picks among the three steps (docs/audio.md "Footsteps").
The game keeps playing its own sample. The mod holds NT's whole clip at NT's rate as long_sounds/<bank id>-<hash of 012's sample>-<012's rate>.wav, and the
speakers get that instead (runtime/src/hle/psp_hle_sas.cpp): nothing the game can read changes.
NT's banks are sound/se/step_<ground>.sed; their sounds 0-2 are steps, 4 a landing, 5 a heavy landing.
"""
import json
import os
import struct
import sys
import wave

import numpy as np

from .sound import RATE, sound

VERSION = 2
# 012's material -> (NT's ground, or None: 012's stays; why)
TABLE = {
    'stone': ('stone', 'same ground'),
    'bright_stone': ('stone', 'stone'),
    'black_stone': ('stone', 'stone'),
    'white_stone': ('stone', 'stone'),
    'floating_stone': ('stone', 'stone'),
    'rock': ('rock', 'same ground'),
    'petrifaction': ('rock', 'turned to stone'),
    'sand': ('sand', 'same ground'),
    'wood': ('wood', 'same ground'),
    'grass': ('grass', 'same ground'),
    'steel': ('steel_plate', "NT's steel bank has one placeholder sound, its plate is the steel floor"),
    'cloth': ('cloth', 'same ground'),
    'glass': ('glass', 'same ground'),
    'clear_magic_floor': ('glass', 'a see-through floor'),
    'magic_floor': ('crystal', 'a floor that rings'),
    'orgamic': ('bio', 'living ground'),
    'tiling_red': ('tile', 'tiles'),
    'water': ('water_shallow', 'fighters stand on it'),
    'wire_net': (None, "NT's wire net bank has one placeholder sound"),
    'black_cloud': (None, 'NT has no cloud ground'),
}
# 012's slot -> (NT's sound, what it is). NT's sound 1, its soft step, stays 8-12 dB under 012's at full peak: its two other takes serve 012's three.
SLOTS = {0: (0, 'step'), 1: (2, 'step'), 2: (0, 'step'), 15: (4, 'landing'), 20: (4, 'second impact'), 25: (5, 'impact')}


def _rms(x):
    return float(np.sqrt(np.mean(np.square(np.asarray(x, float))))) if len(x) else 0.0


def _onset(x):
    a = np.abs(np.asarray(x, float))
    return int(np.argmax(a > 0.1 * a.max()))


def full(old, new, rate):
    """NT's whole clip `new` (at 44100 Hz) as what is heard for 012's `old` (at `rate`): as loud over 012's length (RMS, as far as the peak allows) and it
    begins no later"""
    x = np.asarray(new, float)
    x = x[max(0, _onset(x) - _onset(old) * RATE // rate):].copy()
    fade = min(len(x), RATE // 500)
    x[len(x) - fade:] *= np.linspace(1, 0, fade)
    x *= min(_rms(old) / max(_rms(x[:len(old) * RATE // rate]), 1.0), 32000 / max(float(np.abs(x).max()), 1.0))
    return np.clip(np.rint(x), -32768, 32767).astype(np.int16)


def key(bank_id, blob):
    """the name the runtime looks a sample up by (long_key, psp_hle_sas.cpp): its bank's id and FNV-1a of its bytes"""
    h = 1469598103934665603
    for b in blob:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return '%d-%016x' % (bank_id, h)


def clips(retail, nt_bank):
    """a material bank of 012 -> (file name, NT's samples at 44100 Hz) for each of its six clips"""
    import voice_bank as V
    bank, bank_id = V.Bank.parse(retail), struct.unpack_from('<H', retail, 0x12)[0]
    for i, (number, _) in SLOTS.items():
        e = bank.entries[i]
        new = sound(nt_bank, number)
        if e['kind'] != 'data' or new is None:
            raise ValueError('slot %d / NT sound %d: not the layout the table is made for' % (i, number))
        old = V.decode_vag(e['blob'])[0]
        yield '%s-%d.wav' % (key(bank_id, e['blob']), bank.rate(i)), full(old, new, bank.rate(i))


def members(data, base=0):
    """an 'MPK ' package -> (name, place, size) of each member"""
    for k in range(struct.unpack_from('<I', data, base + 8)[0]):
        name, place, size = struct.unpack_from('<3I', data, base + 16 + 16 * k)
        yield bytes(data[base + name:base + name + 64]).split(b'\0')[0].decode('latin1'), base + place, size


def banks(package):
    """a stage's sound package -> (material, place, size) of each floor bank"""
    for name, place, _ in members(package):
        if name.endswith('-msnd.mpk'):
            for inner, at, size in members(package, place):
                material = inner[4:-4] if inner.startswith('snd_') and inner.endswith('.scd') else ''
                if material in TABLE:
                    yield material, at, size


STAGES = (['map/maparc_%s_2.mpk' % m for m in ('one00 one01 one02 two00 two05 thr00 for00 fiv00 six00 sev00 eht00 nin00 ten00 ele00 twe00 thn00 vsi00 vni00 '
                                               'vth00 vtw00 org00 org20 org50').split()]
          + ['map/maparc_wld%02d_1.mpk' % k for k in range(1, 8)])


def complete(folder):
    try:
        with open(os.path.join(folder, 'mod.json'), encoding='utf-8') as f:
            return json.load(f).get('version') == VERSION
    except (OSError, ValueError):
        return False


def write(nt, disc, folder, source='Dissidia NT install'):
    """the mod `folder` (mod.json + install/long_sounds/) -> how many clips it has. mod.json is written last: it says that all is there"""
    out, seen = os.path.join(folder, 'install', 'long_sounds'), set()
    made = set()
    for path in STAGES:
        retail = disc.try_read(path)
        if not retail:
            continue
        for material, at, size in banks(retail):
            ground = TABLE[material][0]
            old = bytes(retail[at:at + size])
            if not ground or old in seen:
                continue
            seen.add(old)
            os.makedirs(out, exist_ok=True)
            for name, x in clips(old, nt.read('sound/se/step_%s.sed' % ground)):
                with wave.open(os.path.join(out, name), 'wb') as w:
                    w.setparams((1, 2, RATE, 0, 'NONE', ''))
                    w.writeframes(x.astype('<i2').tobytes())
                made.add(name)
    if not made:
        raise ValueError('no stage sound package on this disc')
    with open(os.path.join(folder, 'mod.json'), 'w', encoding='utf-8') as f:
        json.dump({'name': 'Dissidia NT footsteps', 'enabled': True, 'version': VERSION, 'source': source,
                   'description': "NT's footsteps and landings on each kind of ground, for every fighter."}, f, indent=1)
    return len(made)


def main(argv):
    import charmod
    from .archive import NTArchive
    print('%d clips' % write(NTArchive(argv[0]), charmod.Disc(argv[1]), argv[2]))


if __name__ == '__main__':
    main(sys.argv[1:])
