"""A page to pick NT's battle voices by ear, for the player's own computer only (it has the game's clips: never publish it).

    python3 -m ntmod.voice_page NT_FOLDER DISC TALK_FOLDER

TALK_FOLDER/<code>/ has the clips as old_<en|jp>_<slot>.wav (012) and nt_<en|jp>_<number>.wav, words.json what the English ones say ({file: [words, ..]}).
Writes TALK_FOLDER/index.html. Its Save button gives voice_choices.json, which goes beside voices.py (`voices.CHOSEN`)."""
import hashlib
import json
import os
import re
import sys

from . import voices
from .portraits import ID, NT_CODE
from .sound import RATE, sound

KIND = {(0,): 'small hurt', (1,): 'thrown', (2,): 'big hurt', (5,): 'jump', (6,): 'dodge', voices.HP: 'HP attack', voices.BRAVERY: 'Bravery attack',
        voices.HP + voices.LINES: 'EX Burst', (*voices.SHOUTS, 72): 'dash, chase or guard'}
NT_KIND = {0: 'small hurt', 1: 'thrown', 2: 'big hurt', 3: 'defeated', 4: 'back in the fight', 5: 'jump', 6: 'dodge', 72: 'effort', 80: 'break'}


def kind(n):
    return NT_KIND.get(n) or ('shout' if n < 23 else 'Bravery attack' if n < 40 else 'HP attack' if n < 54 else 'line')


def fighter(nt, disc, code, words):
    import voice_bank as V
    bank = V.Bank.parse(disc.try_read('voice/en/battle/voice_p_%s_00.scd' % code))
    objx = disc.try_read('obj/p_%s.objx' % code)
    said = nt.read('sound/se/p_%s_voice_e.sed' % NT_CODE.get(code, code))
    have = {n: len(s) / RATE for n in range(81) if (s := sound(said, n)) is not None and len(s) > RATE // 20}
    text = lambda f: (words.get('%s/%s.wav' % (code, f)) or [''])[0]
    use, role = voices.shared(voices.uses(objx), bank), voices.roles(objx, bank)
    ko = voices.KO.get(code, 4)
    plan = voices.assign(bank, role, have, ko, voices.LARGEST[''] / 16 * 28 / voices.CLEAR)
    slots = []
    for i, n in sorted(plan.items()):
        long = voices._seconds(bank, i)
        fits = (3,) if i == ko else role.get(i, ())
        names = sorted({re.sub('_+', ' ', x).strip().lower() for _, u in use.get(i, ()) for x in u.split()})
        order = sorted(have, key=lambda m: (m != n, m not in fits, abs(have[m] - long)))
        slots.append({'slot': i, 'use': 'defeated' if i == ko else KIND.get(role.get(i), 'the game itself (guard line, EX Mode ..)'), 'moves': names[:6], 'long': round(long, 1),
                      'words': text('old_en_%02d' % i), 'now': n, 'order': order})
    return {'slots': slots, 'nt': {n: {'long': round(s, 1), 'words': text('nt_en_%02d' % n), 'kind': kind(n)} for n, s in have.items()}}


def main(argv):
    import charmod
    from .archive import NTArchive
    nt, disc, folder = NTArchive(argv[0]), charmod.Disc(argv[1]), argv[2]
    with open(os.path.join(folder, 'words.json')) as f:
        words = json.load(f)
    data = {c: fighter(nt, disc, c, words) for c in ID if os.path.isdir(os.path.join(folder, c))}
    chosen = json.load(open(voices.CHOSEN)) if os.path.exists(voices.CHOSEN) else {}
    key = hashlib.md5(json.dumps(chosen, sort_keys=True).encode()).hexdigest()[:8]
    from .build import RECIPES
    names = {r['mod']['code']: r['name'] for r in RECIPES.values()}
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'voice_page.html')) as f:
        page = f.read()
    blob = json.dumps({'names': {c: names.get(c, c) for c in data}, 'data': data, 'chosen': chosen, 'key': key}).replace('</', '<\\/')
    with open(os.path.join(folder, 'index.html'), 'w') as f:
        f.write(page.replace('/*DATA*/', 'const D = %s;' % blob))
    print(len(data), 'fighters,', sum(len(d['slots']) for d in data.values()), 'slots')


if __name__ == '__main__':
    main(sys.argv[1:])
