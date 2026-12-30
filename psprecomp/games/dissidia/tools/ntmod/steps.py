"""NT's footsteps in place of 012's, read from the player's own NT install: one mod for all fighters.

    python3 -m ntmod.steps NT_FOLDER DISC OUT_FOLDER

012 plays a floor sound from the bank of the ground's material, snd_<material>.scd, inside map_se_<map>-msnd.mpk inside map/maparc_<map>_2.mpk (_1 for the
world map stages). A material bank has six clips: three steps, a landing, a second impact and an impact; its other slots are the same clips at a lower and a
higher pitch (heavy and light footwear) and random picks among the three steps (docs/audio.md "Footsteps"). Only those six clips' samples are replaced, each
with as many samples at the same rate, so the bank, the package and the game's memory keep their sizes.
NT's banks are sound/se/step_<ground>.sed; their sounds 0-2 are steps, 4 a landing, 5 a heavy landing.
"""
import json
import os
import struct
import sys

import numpy as np

from .sound import RATE, sound
from .voices import _resampled

VERSION = 1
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


# shortcut: 012's length and rate (13 kHz, 0.1-0.9 s), so nothing in the stage package moves; longer or crisper clips need the package rebuilt and its memory tested
def fit(old, new, rate):
    """NT's samples `new` (at 44100 Hz) as the clip that replaces 012's `old` (at `rate`): as long, as loud (RMS, as far as the peak allows), and it begins no
    later"""
    old = np.asarray(old, float)
    x = _resampled(new, rate)
    start = max(0, _onset(x) - _onset(old))
    while _onset(x[start:start + len(old)]) > _onset(old):      # (the cut has its own peak, so its own beginning)
        start += _onset(x[start:start + len(old)]) - _onset(old)
    x = x[start:start + len(old)].copy()
    fade = min(len(x), rate // 100)
    x[len(x) - fade:] *= np.linspace(1, 0, fade)
    x = np.pad(x, (0, len(old) - len(x)))
    x *= min(_rms(old) / max(_rms(x), 1.0), 32000 / max(float(np.abs(x).max()), 1.0))
    return np.clip(np.rint(x), -32768, 32767).astype(np.int16)


def fill(retail, nt_bank):
    """a material bank of 012 with NT's clips: the same bytes but the six clips' samples"""
    import voice_bank as V
    bank, out, at = V.Bank.parse(retail), bytearray(retail), 0x20
    for i, (number, _) in SLOTS.items():
        e = bank.entries[i]
        new = sound(nt_bank, number)
        if e['kind'] != 'data' or new is None:
            raise ValueError('slot %d / NT sound %d: not the layout the table is made for' % (i, number))
        old = V.decode_vag(e['blob'])[0]
        n = (len(e['blob']) // 16 - 2) * 28                      # without the silent lead block and the end block
        blob = V.encode_vag([int(v) for v in fit(np.pad(old[:n], (0, max(0, n - len(old)))), new, bank.rate(i))])
        at = retail.find(e['blob'], at)                          # (the clips lie in slot order)
        if at < 0 or len(blob) != len(e['blob']):
            raise ValueError('slot %d: its clip is not where the bank says' % i)
        out[at:at + len(blob)] = blob
        at += len(blob)
    return bytes(out)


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
    """the mod `folder` (mod.json + install/map/...) -> how many stages have NT's steps. mod.json is written last: it says that all is there"""
    made, count = {}, 0
    for path in STAGES:
        retail = disc.try_read(path)
        if not retail:
            continue
        out = bytearray(retail)
        for material, at, size in banks(retail):
            ground = TABLE[material][0]
            if not ground:
                continue
            old = bytes(retail[at:at + size])
            if (material, old) not in made:
                made[material, old] = fill(old, nt.read('sound/se/step_%s.sed' % ground))
            out[at:at + size] = made[material, old]
        if out != retail:
            p = os.path.join(folder, 'install', path)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'wb') as f:
                f.write(out)
            count += 1
    if not count:
        raise ValueError('no stage sound package on this disc')
    with open(os.path.join(folder, 'mod.json'), 'w', encoding='utf-8') as f:
        json.dump({'name': 'Dissidia NT footsteps', 'enabled': True, 'version': VERSION, 'source': source,
                   'description': "NT's footsteps and landings on each kind of ground, for every fighter."}, f, indent=1)
    return count


def main(argv):
    import charmod
    from .archive import NTArchive
    print('%d stages' % write(NTArchive(argv[0]), charmod.Disc(argv[1]), argv[2]))


if __name__ == '__main__':
    main(sys.argv[1:])
