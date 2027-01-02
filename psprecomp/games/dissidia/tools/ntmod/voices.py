"""NT's battle voices in 012's voice banks, read from the player's own NT install.

    python3 -m ntmod.voices NT_FOLDER DISC OUT_FOLDER [CODE ...]

makes OUT/<code>/install/voice/en/battle/voice_p_<code>[_a]_00.scd (English) and OUT/<code>/voice_jp/voice/en/battle/... (Japanese, served while the
game's voice setting is Japanese). Slots that keep 012's clip have the Japanese one there, from the player's voice pack: the folder voice_jp beside DISC, or
NTMOD_VOICE_JP.

NT numbers a fighter's clips the same way for everyone (sound/se/p_<code>_voice_e.sed, _voice.sed): 0 small hurt, 1 thrown, 2 big hurt, 3 defeated,
4 back in the fight, 5 jump, 6 dodge, 20-22 light to strong shout, 23-39 lines of Bravery attacks, 40-53 of HP attacks, 70 and 71 short lines, 72 effort,
80 break, 81-87 calls to a summon.
012 has its own order per fighter: the moves' timelines name the clip they play (`voice` = bank id * 100 + slot), which gives a slot its role. The few
slots no timeline names are the program's own: the smallest hurts, the defeat, the lines of a guard and of EX Mode. EVERY slot gets a clip of NT: with some
left out, two actors would take turns.
"""
import collections
import json
import math
import os
import struct
import sys

import numpy as np

from .portraits import NT_CODE
from .sound import RATE, sound

SHOUTS, BRAVERY, HP, LINES = (20, 21, 22), tuple(range(20, 40)), tuple(range(40, 54)), (4, 70, 71, *range(23, 40))
CLEAR = 18_000           # Hz: the disc's own clips have 14 to 22 kHz
CHOSEN = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'voice_choices.json')    # {code: {slot: NT's clip, or null: 012's own stays}}, picked by ear (voice_page.py)
SHORT = .5               # seconds: below it a clip is an effort, not words
LARGEST = {'': 300_000, '_a': 60_000}        # bytes: about the largest banks of the disc, so NT's fit where the game loads them
VOICE = '0x0315'         # the event that plays a clip
# the slot of the defeat (found by ear: it is the program's own)
KO = {'one100': 38, 'one200': 36, 'two100': 45, 'two200': 7, 'fiv100': 2, 'eht100': 38, 'eht200': 33, 'nin100': 43, 'nin200': 36, 'gst100': 3, 'gst200': 2,
      'for110': 48, 'sev110': 45, 'ten110': 35, 'gst120': 48, 'gst130': 43}


def role(script, name):
    """the clips of NT that fit what a script of 012 shows"""
    if script >= 10000:
        return HP if name.startswith('HP_') or 'FINISH' in name else BRAVERY
    if 500 <= script < 600:
        return (0,)
    if 600 <= script < 700:
        return (2,)
    if 700 <= script < 800:
        return (1,)
    if script in (103, 220, 901, 911):
        return (5,)
    if script in (300, 822, 3000):
        return (6,)
    if 8000 <= script < 9000:
        return HP + LINES                      # the EX Burst
    if script in (813, 821):
        return BRAVERY
    return (*SHOUTS, 72)                       # dashes, chases, guards


def uses(objx):
    """a moveset -> {slot: {(script, the names of the attacks on its motion)}}"""
    import charmod_objx as X
    part, scripts, names, used = {}, collections.defaultdict(set), collections.defaultdict(str), collections.defaultdict(list)
    for kind, tag, data in X.arc_read(objx)[1]:
        part.setdefault(tag if kind == 1 else kind, data)
    for k in range(struct.unpack_from('<I', part[7], 4)[0]):                    # script -> motion
        script, motion = struct.unpack_from('<HH', part[7], 8 + 8 * k)
        scripts[motion].add(script)
    for k in range(struct.unpack_from('<I', part.get(b'plya', bytes(8)), 4)[0]):              # the attacks' names
        r = part[b'plya'][8 + 116 * k:124 + 116 * k]
        names[struct.unpack_from('<H', r, 0x1C)[0]] += r[100:].split(b'\0')[0].decode('latin1') + ' '
    at = [*struct.unpack_from('<%dI' % struct.unpack_from('<I', part[8], 4), part[8], 8), len(part[8])]
    for a, b in zip(at, at[1:]):
        t = X.ev_decode(part[8][a:b])
        for e in t['ranged'] + t['keyed'] if t else ():
            if e['op'] == VOICE:
                used[t['motion']].append(e['args'][0])
    banks = collections.Counter(v // 100 for vs in used.values() for v in vs)
    out = collections.defaultdict(set)
    for motion, vs in used.items():
        for v in vs:
            if v // 100 == banks.most_common(1)[0][0]:
                out[v % 100] |= {(s, names[s].strip()) for s in scripts[motion]}
    return {i: u for i, u in out.items() if u}


def shared(use, bank):
    out = collections.defaultdict(set)
    for i, us in use.items():
        e = bank.entries[i] if bank and i < len(bank.entries) else {'kind': ''}
        out[e['owner'] if e['kind'] == 'alias' else i] |= us
    return out


def roles(objx, bank=None):
    """a moveset -> {slot: the clips of NT that fit}, a slot that shares its clip counted with the one it follows (bank); the most telling use first: a cry of pain must never be a line, nor a line a cry"""
    order = [(0,), (2,), (1,), HP, BRAVERY, HP + LINES, (6,), (5,), (*SHOUTS, 72)]
    return {i: min((role(*u) for u in us), key=order.index) for i, us in shared(uses(objx), bank).items()}


def common(objx, bank):
    """roles() for an added fighter, whose attacks and Burst are his own: only what the game's own actions use a slot for counts. A link (one number, several slots at random: the hurts) counts for
    the slots it picks from, and the jump and the dodges say 5 as in NT"""
    order, use = [(0,), (2,), (1,), (5,), (6,)], {i: {u for u in us if u[0] < 8000} for i, us in uses(objx).items()}
    for i, first, n in links(bank):
        for j in range(first, first + n):
            use[j] = use.get(j, set()) | use.get(i, set())
    said = lambda u: (5,) if u[0] == 100 or 400 <= u[0] < 470 else role(*u)
    return {i: min(map(said, us), key=lambda r: order.index(r) if r in order else len(order)) for i, us in shared(use, bank).items() if us}


def links(bank):
    """[(slot, the first one it picks from, how many)]"""
    return [(i, *struct.unpack_from('<2I', e['raw'], 4)) for i, e in enumerate(bank.entries) if e['kind'] == 'link']


def _seconds(bank, i):
    e = bank.entries[i]
    return max(0, len(e['blob']) - 32) // 16 * 28 / max(1, bank.rate(i))


def assign(bank, use, have, ko, room):
    """{slot with a clip: number of NT's clip}. have = {number: seconds} of NT's fighter; a clip comes back more often where all of them would take
    more than `room` seconds"""
    for new in (.8, .4, .2, .1, 0):
        plan = _assign(bank, use, have, ko, new)
        if sum(have[n] for n in set(plan.values())) <= room:
            break
    return plan


def _assign(bank, use, have, ko, new):
    slots = [i for i, e in enumerate(bank.entries) if e['kind'] == 'data']
    taken, out = collections.Counter(), {}
    wanted = {i: (3,) if i == ko else use[i] if i in use else (0,) if _seconds(bank, i) < SHORT else LINES for i in slots}
    for i in sorted(slots, key=lambda i: (len(wanted[i]), i)):
        long = _seconds(bank, i)
        can = [n for n in wanted[i] if n in have]
        if len(wanted[i]) > 4 and long >= SHORT:                      # words stay words
            can = [n for n in can if n not in SHOUTS] or can
        can = can or [n for n in (2, 1, 0, 20) if n in have]
        out[i] = min(can, key=lambda n: (abs(math.log(max(have[n], .05) / max(long, .05))) + new * taken[n], n))
        taken[out[i]] += 1
    return out


def _loud(x):
    """the level of a clip's louder half"""
    p = np.sort(np.asarray(x[:len(x) // 256 * 256], float).reshape(-1, 256).std(1)) if len(x) >= 256 else np.array([1.])
    return max(1., float(np.sqrt(np.mean(p[len(p) // 2:] ** 2))))


def _resampled(x, rate):
    n = int(len(x) * rate / RATE)
    f = np.fft.rfft(np.pad(np.asarray(x, float), (0, -len(x) % RATE)))
    whole = (len(x) + -len(x) % RATE) // RATE
    return np.fft.irfft(f[:whole * rate // 2 + 1], whole * rate)[:n] * rate / RATE


def fill(retail, clips, plan, largest):
    """the retail bank with NT's `clips` {number: samples} in the slots of `plan`; its size stays at or under `largest`"""
    import voice_bank as V
    bank = V.Bank.parse(retail)
    one = {}                                                      # NT has a shout under several numbers
    same = {n: one.setdefault(clips[n].tobytes(), n) for n in sorted(set(plan.values()))}
    long = sum(len(clips[n]) for n in set(same.values())) / RATE
    rate = int(min(RATE, (max(largest, len(retail)) - 0x20 * (len(bank.entries) + 1) - 48 * len(plan)
                          - sum(len(e['blob']) for i, e in enumerate(bank.entries) if e['kind'] == 'data' and i not in plan)) / 16 * 28 / long) // 50 * 50)
    old = {i: _loud(V.decode_vag(bank.entries[i]['blob'])[0]) for i in plan}
    gain = float(np.median([old[i] / _loud(clips[n]) for i, n in plan.items()]))         # one for all: NT's own balance between them stays
    first = {}
    for i, n in sorted(plan.items()):
        e, n = bank.entries[i], same[n]
        if n in first:
            e['kind'], e['owner'], e['blob'] = 'alias', first[n], None
        else:
            x = _resampled(clips[n], rate)
            x = x * min(gain, 32000 / max(1., float(np.abs(x).max())))
            e['blob'] = V.encode_vag([int(v) for v in np.clip(np.rint(x), -32768, 32767)])
            first[n] = i
        bank.set_rate(i, rate)
    for e in bank.entries:                                        # an alias of the disc whose slot is one itself now
        if e['kind'] == 'alias' and bank.entries[e['owner']]['kind'] == 'alias':
            e['owner'] = bank.entries[e['owner']]['owner']
    for e in bank.entries:
        if e['kind'] == 'alias':
            struct.pack_into('<I', e['raw'], 8, len(bank.entries[e['owner']]['blob']))
            struct.pack_into('<H', e['raw'], 0xC, bank.rate(e['owner']))      # (012's own clip keeps its rate)
    return bank.to_bytes(), rate


def same_clip(bank, i, first):
    """the slot of a fighter's bank that has the clip of slot i of the assist's: often moved, or in the same place at a lower rate"""
    blob = bank.entries[i]['blob']
    for j, e in enumerate(first.entries):
        if e['kind'] == 'data' and e['blob'] == blob:
            return j
    if i < len(first.entries) and first.entries[i]['kind'] == 'data' and abs(_seconds(first, i) - _seconds(bank, i)) < .03:
        return i


def japanese(pack, path, bank):
    """the player's Japanese bank `path`, if it has its clips where the English one has them"""
    import voice_bank as V
    f = os.path.join(pack, path)
    if not os.path.isfile(f):
        return None
    with open(f, 'rb') as o:
        data = o.read()
    kinds = lambda b: [e['kind'] for e in b.entries]
    return data if kinds(V.Bank.parse(data)) == kinds(bank) else None


def make(nt, disc, code, plans=None, like=None):
    """{path in the mod's folder: bank}, and what went where. plans: gets {'' or '_a': {slot: NT's clip}}, with the slots that share a clip and the links.
    like: an added fighter's 012 fighter, whose bank and common moves he has"""
    out, notes = {}, []
    chosen = json.load(open(CHOSEN)).get(code, {}) if os.path.exists(CHOSEN) else {}
    paths = {lang: 'sound/se/p_%s_voice%s.sed' % (NT_CODE.get(code, code), end) for lang, end in (('en', '_e'), ('jp', ''))}
    said = {lang: nt.read(p) for lang, p in paths.items() if p in nt.by_path}
    clips = {lang: {n: s for n in range(81) if (s := sound(b, n)) is not None and len(s) > RATE // 20} for lang, b in said.items()}
    first, pack = None, os.environ.get('NTMOD_VOICE_JP') or os.path.join(os.path.dirname(os.path.abspath(disc.path)), 'voice_jp')
    for part in ('', '_a'):
        path = 'voice/en/battle/voice_p_%s%s_00.scd' % (code, part)
        retail, objx = disc.try_read(path), disc.try_read('obj/p_%s%s.objx' % (code, part))
        if not retail or not objx or 'en' not in clips:
            continue
        import voice_bank as V
        bank = V.Bank.parse(retail)
        first = first or bank
        # shortcut: an alias of the disc follows its owner, so the two keep one clip
        plan = assign(bank, common(objx, bank) if like else roles(objx, bank), {n: len(s) / RATE for n, s in {s.tobytes(): (n, s) for n, s in reversed(clips['en'].items())}.values()}, None if part else KO.get(like or code, 4),
                      LARGEST[part] / 16 * 28 / CLEAR)
        for i in [*plan] if chosen else ():
            j = same_clip(bank, i, first)
            if j is None and first.entries[i]['kind'] == 'empty':
                j = i                                                 # (a line only the assist has: its number is its own)
            n = chosen.get(str(j), plan[i] if plan[i] in (0, 1, 2) or not part else None)      # (an assist's line nobody listened to stays 012's)
            if n is None:
                del plan[i]
            elif n in clips['en']:
                plan[i] = n
        if plans is not None:
            plans[part] = {i: plan[o] for i, e in enumerate(bank.entries) if (o := e['owner'] if e['kind'] == 'alias' else i) in plan}
            plans[part].update({i: plans[part][first] for i, first, _ in links(bank) if first in plans[part]})
        if not plan:
            continue                                              # all of it is 012's: the game's own bank
        for lang, have in clips.items():
            mine = {i: n if n in have else min(have, key=lambda m: abs(m - n)) for i, n in plan.items()}
            base = retail
            if lang == 'jp':
                base = japanese(pack, 'voice/en/battle/voice_p_%s%s_00.scd' % (like or code, part), bank) or retail      # (the pack knows 012's fighters only)
                if base is retail and any(e['kind'] == 'data' and i not in plan for i, e in enumerate(bank.entries)):
                    print('WARNING: %s%s: no Japanese voices of 012 in %s: some lines stay English' % (code, part, pack))
            data, rate = fill(base, have, mine, LARGEST[part])
            out[('install/' if lang == 'en' else 'voice_jp/') + path] = data
            notes.append('%s%s %s: %d slots, %d clips of NT, %d Hz, %d bytes (the disc: %d)' % (code, part, lang, len(mine), len(set(mine.values())), rate, len(data), len(retail)))
        notes.append('  ' + ' '.join('%d:%d' % x for x in sorted(plan.items())))
    return out, notes


def _one(job):
    nt, disc, out, code = job
    import charmod
    from .archive import NTArchive
    got, notes = make(NTArchive(nt), charmod.Disc(disc), code)
    for path, data in got.items():
        p = os.path.join(out, code, path)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(data)
    return notes


def main(argv):
    from concurrent.futures import ProcessPoolExecutor
    from .portraits import ID
    nt, disc, out = argv[:3]
    with ProcessPoolExecutor(min(6, os.cpu_count() or 1)) as pool:
        for notes in pool.map(_one, [(nt, disc, out, c) for c in argv[3:] or ID]):
            print('\n'.join(notes), flush=True)


if __name__ == '__main__':
    main(sys.argv[1:])
