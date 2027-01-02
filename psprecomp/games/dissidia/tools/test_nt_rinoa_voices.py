"""python3 tools/test_nt_rinoa_voices.py - Rinoa's lines in Yuna's slots and her scenes. The second half reads the user's own files: DISSIDIA_NT=<NT install> DISSIDIA_DISC=<disc>"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import fighters, scenes, voices

ANGEL_WING = {7, 8, 10, 12, 13, 25, 26, 27, *range(37, 44), *range(50, 54), 73, 74, 75, *range(88, 96)}     # NT's numbers only that form says
chosen = {int(k): v for k, v in json.load(open(voices.CHOSEN))['rin200'].items()}
# Yuna's slots: 0 to 35 have a clip in her bank (36 picks one of 18 and 19), 37 only in her assist's
assert set(chosen) == {*range(36), 37}, sorted({*range(36), 37} ^ set(chosen))
# the lines the game itself calls (her record, chrp +0x7C): defeat 35, EX Mode 23, comeback 24, called as an assist 37
assert [chosen[i] for i in (35, 23, 24, 37)] == [3, 15, 4, 70]
assert {i: n for i, n in chosen.items() if n in ANGEL_WING} == {}                       # (15, EX Mode's start, is a line of the other form but not one of these)
assert fighters.FIGHTERS['rinoa']['recipe']['scene_events'] == {scenes.INTRO: (('10100',), ('30100',))}

nt_dir, disc_dir = os.environ.get('DISSIDIA_NT'), os.environ.get('DISSIDIA_DISC')
if not nt_dir or not disc_dir:
    sys.exit(print('ok; her files skipped: DISSIDIA_NT and DISSIDIA_DISC are not set') or 0)
import charmod
import voice_bank as vb
from ntmod.archive import NTArchive

disc = charmod.Disc(disc_dir)
charmod.Disc.like = {'rin200': 'ten110'}
voices.NT_CODE['rin200'] = 'eht110'
plans = {}
asked, real = [], voices.japanese
voices.japanese = lambda pack, path, bank: asked.append(path) or real(pack, path, bank)
made = voices.make(NTArchive(nt_dir), disc, 'rin200', plans, 'ten110')[0]
assert asked == ['voice/en/battle/voice_p_ten110%s_00.scd' % x for x in ('', '_a')], asked      # (the Japanese pack has Yuna's, none of an added fighter)
for part, slots in (('', {*range(37)}), ('_a', {37})):
    yuna = vb.Bank.parse(disc.read('voice/en/battle/voice_p_ten110%s_00.scd' % part))
    speaks = {i for i, e in enumerate(yuna.entries) if e['kind'] != 'empty'}
    assert slots <= speaks and slots <= set(plans[part]), (part, sorted(slots - set(plans[part])))
    assert all(plans[part][i] == chosen[18 if i == 36 else i] for i in slots), part
    for root in ('install/', 'voice_jp/'):
        bank = vb.Bank.parse(made[root + 'voice/en/battle/voice_p_rin200%s_00.scd' % part])
        for i in slots - {36}:
            e = bank.entries[i]
            e = bank.entries[e['owner']] if e['kind'] == 'alias' else e
            assert e['blob'] and e['blob'] != yuna.entries[i]['blob'], (root, part, i)       # never Yuna's left over, never silence
assert vb.Bank.parse(disc.read('voice/en/battle/voice_p_ten110_00.scd')).entries[37]['kind'] == 'empty'
print('ok')
