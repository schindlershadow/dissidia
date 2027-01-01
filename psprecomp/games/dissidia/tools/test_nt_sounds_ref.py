"""What a recorded NT match has (31 Dec, found by waveform) is in the built fighter: Noctis's sounds at their ticks, and a sound of NT's hit table for each of his hits.
Needs NT_FIGHTER_OBJX=<package>/install/obj/p_<code>.objx and NT_FIGHTER_SRC=<out>/src/<name>/moveset/p_<code>/timelines"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
import charmod_objx as co  # noqa: E402
import voice_bank as VB  # noqa: E402
from dfx import fep  # noqa: E402

objx, src = os.environ.get('NT_FIGHTER_OBJX'), os.environ.get('NT_FIGHTER_SRC')
if not objx or not src:
    sys.exit(print('SKIP: NT_FIGHTER_OBJX and NT_FIGHTER_SRC are not set') or 0)
SEEN = [('610A', {0: 0, 4: 20, 5: 20}), ('620B', {11: 0, 10: 2, 8: 3, 52: 5}), ('640B', {0: 0, 6: 29, 10: 33}), ('650A', {0: 0, 11: 1}), ('700A', {50: 0, 51: 0, 0: 7}),
        ('700B', {35: 0, 77: 4, 76: 10}), ('850A', {0: 0, 30: 18, 31: 19}), ('850B', {33: 12})]      # {his sound: tick}; 850B: the flying sword, 20 of 25 warps
rj = lambda *p: json.load(open(os.path.join(src, *p)))
N = rj('..', '..', '..', 'nt_contacts.json')
parts = {t: x for t, _, x in co.arc_read(open(objx, 'rb').read())[1]}
bank = VB.Bank.parse(parts[14])
number = {i: (b, n) for i, b, n, _, _ in N['slots']}
own = max(b for b, _ in number.values())
moves = []
for name in sorted(os.listdir(src)):
    t = rj(name)
    if 'keyed' in t:
        moves.append({(number[e['args'][0] % 100][1], e['frame']) for e in t['keyed'] if e['op'] == '0x0303' and number.get(e['args'][0] % 100, (0,))[0] == own})
for clip, want in SEEN:
    first = min(want.values())
    assert any(
        all((n, at - first + s) in m for n, at in want.items()) for m in moves for s in {x for _, x in m}), clip

pack = fep.EffectPackage.from_bytes(parts[4])
of = {}
for i, r in enumerate(pack.fepa.records):
    if not r[0x48] and not r[0xC8]:
        for bit in range(64):
            if struct.unpack_from('<Q', r, 0x3C)[0] >> bit & 1:
                of.setdefault(bit, []).append([c[1] for c in pack.fxse.cues(pack.fepa.rec_effect(i))])
for h in rj('..', 'hits.json')['hits']:
    if h['name'].startswith('NT_') and h['hit_effect_bit'] in [c[0] for c in N['contacts'] if c[1]]:
        slots, = of[h['hit_effect_bit']]
        assert slots and all(number[i][0] == 35 and bank.entries[i]['kind'] != 'empty' for i in slots), (h['name'], slots)


def loud(slot):
    """how loud a slot is in its first 100 ms"""
    e = bank.entries[slot]
    blob = (e if e['blob'] else bank.entries[e['owner']])['blob']
    x = np.asarray(VB.decode_vag(blob)[0], float)[:1800]
    return float(np.sqrt((x ** 2).mean())) * e['raw'][0xE]


# no hit is silent, but for those NT itself gives no light on the foe and a clip without a sound; and the blows of moves made here (159xx) are heard under his own swing, as loud as half of it at least
sounds_of = {c[0]: (c[1], [i for _, i in c[2]]) for c in N['contacts']}
swing = max(loud(i) for i, (b, n) in number.items() if (b, n) in ((31, 48), (694, 0), (694, 3)) and bank.entries[i]['kind'] != 'empty')
for h in rj('..', 'hits.json')['hits']:
    if h['name'].startswith('NT_'):
        look, slots = sounds_of[h['hit_effect_bit']]
        assert slots, (h['name'], 'no contact sound')
        assert look == '' or max(map(loud, slots)) > 0, (h['name'], 'a silent contact sound')
        if h['name'].startswith('NT_159'):
            assert max(map(loud, slots)) >= swing / 2, (h['name'], slots, max(map(loud, slots)), swing)
for bit, rows in of.items():                                  # and no effect plays a slot that one of his attacks took
    assert all(i < len(bank.entries) and number.get(i, (35,))[0] == 35 for row in rows for i in row), (bit, rows)
print('ok')
