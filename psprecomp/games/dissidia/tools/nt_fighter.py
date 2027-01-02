#!/usr/bin/env python3
"""python3 nt_fighter.py NAME --nt NT_FOLDER --disc DISC0 --out OUT [--source FOLDER] [--moves-only]
An NT fighter 012 has not as an added fighter with his own NT moves, body, scenes and voice: ntmod/fighters.py says what NT's files do not.

nt_mod.py runs this for the installer. --source: an edited mod folder to start from instead of a fresh one (the moveset of the 012 fighter he is like). It is only read.
OUT/src/NAME is the finished mod source, OUT/NAME the package to put into mods/. Both hold NT's data: never publish them. --moves-only: 012's body, no NT model (a minute)."""
import os
import platform

if platform.machine().lower() in ('x86_64', 'amd64'):        # the same file from every PC (two players' games compare them): numpy rounds otherwise with AVX-512 than without. Before numpy is read
    os.environ['NPY_DISABLE_CPU_FEATURES'] = 'AVX512F AVX512CD AVX512_SKX AVX512_CLX AVX512_CNL AVX512_ICL AVX512_SPR'
    os.environ['OPENBLAS_CORETYPE'] = 'Haswell'
os.environ['NTMOD_SAME'] = '1'                               # the same for sine, powers, LAPACK: ntmod/same.py

import argparse
import copy
import glob
import json
import re
import shutil
import struct
import sys
import textwrap

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]

FIRST_MAGIC, FIRST_AIMED, FIRST_HIT, FIRST_GROUP, FIRST_ACTION = 4000, 4200, 0x7000, 100, 4000     # numbers no 012 fighter uses
NONE = 0xFFFF
FIRST_CONTACT = 32                                           # of 64 contact effects; 012's own hits use the first 28
BUTTONS = {'\u25b3': 0x2E, '\u25cb': 0x2F}                    # triangle and circle: a letter of the game's button font (0x28..0x2B are the directions, 0x2C and 0x2D L and R)


def glyphs(text):
    """`text` as the disc's fight texts have it: U+001C, then glyph numbers as 7-bit varints, low bits first. Drawn with the game's own letters; plain text gets others."""
    out = bytearray()
    for c in text:
        if c in BUTTONS:
            out += bytes((0x1E, 0, 1, BUTTONS[c]))
            continue
        o = ord(c)
        g = {' ': 0x20, '-': 0x159, "'": 0x131, '!': 0x12D}.get(c) or (o + 31 if 'A' <= c <= 'Z' else o + 25 if 'a' <= c <= 'z' else o + 38 if '0' <= c <= '9' else None)
        if g is None:                        # shortcut: other signs' glyphs are not known; add them when a fighter's name has one
            return text
        out += bytes([g & 127 | 128, g >> 7]) if g > 127 else bytes([g])
    out += b'\0' * (len(out) % 2)
    return '\x1c' + ''.join(chr(a | b << 8) for a, b in zip(out[::2], out[1::2]))       # not decode(): a hyphen can make half of a surrogate pair


def add_texts(data, new):
    """a moveset's texts ('mlng': a table for each of six languages, as text/<lang>/mess_*.bin has them) with `new` behind the others -> (bytes, the first one's number)"""
    import mess_text
    n, = struct.unpack_from('<I', data, 4)
    at, size = struct.unpack_from('<%dI' % n, data, 8), struct.unpack_from('<%dI' % n, data, 8 + 4 * n)
    tables = [mess_text.records(data[a:a + s]) for a, s in zip(at, size)]
    if data[:4] != b'mlng' or len({len(t) for t in tables}) != 1:
        raise ValueError('not a moveset text section')
    made = [mess_text.build(t + [glyphs(x) for x in new]) for t in tables]
    starts = [8 + 8 * n + sum(map(len, made[:i])) for i in range(n)]
    return b'mlng' + struct.pack('<%dI' % (1 + 2 * n), n, *starts, *map(len, made)) + b''.join(made), len(tables[0])


SCENES = 1100, 1110, 1200, 1210                              # 012's scripts of the long and the quick banter, victory, defeat
EX_KIND = b'\0\x44'                                       # +14 of the action record: the attack of EX Mode
CHASE_BLOW = 998, 4, 0, 1, 0, 5., 90., 0, 0, 0, 0, 140., 140., 0      # NT volume for the chase of a fighter of 012 whose summon strikes for him: 2.3 m in front of him, hips high
LANDING = 102                                             # 012's script
JUMP = 100                                                # 012's script; it ends by itself


class Action:
    """a row of NT's playerattack (212 bytes)"""
    def __init__(self, r):
        self.id, self.script, self.charge = struct.unpack_from('<3H', r)
        self.ex = False
        self.air, self.hp, self.later = r[46] == 1, r[48] == 1, r[50] == 1
        self.reach = struct.unpack_from('<4f', r, 71)                # nearest, farthest, lowest, highest
        self.after, self.land = struct.unpack_from('<2H', r, 111)    # the script that follows by itself, the one at touchdown


def raw_action(number, script, after, name, air, hp, later=False, reach=(0, 0, 0, 0), like=None, label=0xFF, thrown=False, ex=False, unhit=False):
    """012's action record (plya, 116 bytes). like: a record whose tags for the computer it keeps. thrown: the computer uses it as a throw from afar. label: the record of the moveset's texts
    the banner shows (HP moves), 255 none. ex: the attack of EX Mode, from the floor and the air.
    unhit: a later step that starts although the one before has not hit (012 asks for a hit)"""
    b = bytearray(like or 116)
    struct.pack_into('<H4B', b, 0, number, 0, int(later), 0, (1 if air else 2) if not later else int(air and hp))
    b[8:14], b[16:20] = b'\xff' * 6, b'\xff' * 4
    b[14:16] = b'\4\2' if hp else bytes((thrown, 1))
    if ex:
        b[5], b[14:16] = 0, EX_KIND
    struct.pack_into('<I2H', b, 24, 0x10002 | 0x10 * hp | 0x100 * unhit, script, after)
    if not like:
        b[96:100] = b'\xff' * 4
    b[32:36] = bytes((0, label, 0, 0))
    struct.pack_into('<4f', b, 36, *(reach if not later else (0, 0, 0, 0)))
    b[52:56] = bytes.fromhex('0000803f' if later else '32318d24')
    struct.pack_into('<9f', b, 56, 1, 16, 0, 0, 0, -1, -1, 0, 0)
    b[100:116] = name.encode()[:15].ljust(16, b'\0')
    return {'action': number, 'script': script, 'raw': b.hex()}


def computer_rows(data, like):
    """the computer's weights ('brat' section: a command without a row is one it never picks) with `like`, {command: the one whose weights it gets}"""
    n, = struct.unpack_from('<I', data, 16)
    at = 20 + 28 * n                                          # rows {command, 6 x {first weight, how many}}, how many weights, the weights
    rows = {struct.unpack_from('<I', data, i)[0]: data[i + 4:i + 28] for i in range(20, at, 28)}
    rows = {**rows, **{c: rows[k] for c, k in like.items()}}
    return data[:16] + struct.pack('<I', len(rows)) + b''.join(struct.pack('<I', c) + r for c, r in sorted(rows.items())) + data[at:]


def build_moves(f, nt, disc, mod):
    """the 012 moveset in the mod folder `mod` gets NT's moves behind its own -> ({012 motion: NT's clip}, the NT fighter, runtime tokens, a function that writes the voice bank)"""
    import charmod_magi as cm
    import charmod_objx as co
    import voice_bank as VB
    from ntmod import companion, move_lights, move_sounds, moves, poses
    code, base = f['code'], f['like'][0]
    mv = os.path.join(mod, 'moveset', 'p_' + code)
    rj, wj = lambda p: json.load(open(os.path.join(mv, p))), lambda p, v: co.wj(os.path.join(mv, p), v)
    m = moves.Moves.of(nt, f['nt'], f.get('own', ()))
    moves.retuned(m.hits, f.get('flight', {}))
    C = moves.clips(nt, f)
    names, form = list(C), f.get('form')
    table = lambda t: moves.ecb(bytes(nt.read('ecb/%s_p_%s.ecb' % (t, f['nt']))))
    acts = {a.id: a for a in map(Action, table('playerattack'))}
    combos = {r[0]: [acts[x] for x in r[3:] if x != NONE and x not in f.get('not_steps', ())] for r in (struct.unpack('<11H', x) for x in table('combo'))}
    for i, x in enumerate(f.get('own', ())):                  # (it follows no other move and falls after it, as an NT attack in the air)
        a = combos[i] = [copy.copy(next(a for a in acts.values() if a.script != NONE and a.air and a.hp and a.land == NONE))]
        a[0].script, a[0].later, a[0].reach, a[0].ex = x['script'], False, (0., 12., -4., 4.), True
    charge = moves.charges(moves.ecb(bytes(nt.read('ecb/chargeparam.ecb'))))
    by_script, clip = {s: (k, p) for s, k, p in m.scripts}, lambda s: by_script[s][0]
    magc = table('magc')
    g = lambda r, o: struct.unpack_from('<h', r, o)[0]
    dog = companion.Calls(m, disc) if f.get('companion') else None
    nt_rows = moves.without({g(r, 0): r for r in magc}, m.timelines, f.get('without', ()))

    M, A, V, S = rj('moves.json'), rj('actions.json'), rj('motion_map.json'), rj('bones.json')['bones']
    if f['recipe'].get('rig_plan'):                           # (its new bones are behind 012's)
        from ntmod import wings
        from ntmod.body import Character
        S = [b.name for b in Character.load(wings.prepared(nt, disc, f['recipe'], bytes(disc.read('obj/p_%s_1p.gmo' % code)))).bones]
    his = {r['script'] for r in V['rows']}
    number = lambda s: moves.free_script(s, his)
    commands, own = {int(c['id'], 16): c for c in M['commands']}, {a['action']: bytes.fromhex(a['raw']) for a in A['actions']}
    first_of = {k: own[c['steps'][0]['action']] for k, c in commands.items()}
    copied = {key: cmd for cmd, (key, *_) in f['moves'].items()}
    next_motion = 1 + max(r['motion'] for r in V['rows'])
    motion_of, magic_of, aimed_of, shots, hits, high, holds, groups, tokens = {}, {}, {}, {}, {}, set(), {}, {}, ['ntmoves=%d' % f.get('armiger', 0)]
    new_actions, P = [], {'_info': 'NT projectiles', 'version': cm.VERSION, 'pool': [], 'records': []}
    if os.path.exists(os.path.join(mv, 'projectiles.json')):
        P = rj('projectiles.json')
    else:                                                     # the 012 fighter he is like throws none (Yuna's aeons do): a table of his own, where the others have theirs
        arc = rj('arc.json')
        at = next(i for i, e in enumerate(arc['entries']) if e['file'] == 'hits.json')
        arc['entries'].insert(at + 1, {'type': 1, 'tag': b'magi'.hex(), 'file': 'projectiles.json'})
        wj('arc.json', arc)
    magi = cm.Magi.from_dict(P)
    snd = next(x for x in sorted(os.listdir(os.path.join(mv, 'sections'))) if '_snd__' in x)
    vo = bytes(disc.read('voice/en/battle/voice_p_%s_00.scd' % base))
    old, vb = open(os.path.join(mv, 'sections', snd), 'rb').read(), VB.Bank.parse(vo)
    bank, keep = VB.Bank.parse(old), set()
    for r in V['rows']:                                       # the scenes: what flashes and sounds there is the weapon of `like` (Bartz copies three), his own come from NT. Steps and dust stay
        if r['script'] in SCENES and os.path.exists(os.path.join(mv, p := 'timelines/%03d.json' % r['motion'])):
            t = rj(p)
            t['keyed'] = [e for e in t['keyed'] if not e['op'].startswith(('effect', 'sound'))]
            t['ranged'] = [e for e in t['ranged'] if e['op'] != 'summon_object'] + ([companion.summon(dog.rows, companion.INTRO)] if dog and r['script'] == 1100 else [])
            wj(p, t)
    for r in V['rows']:                                       # the sounds of what stays 012's: everything but its attacks
        p = 'timelines/%03d.json' % r['motion']
        if r['script'] < 10000 and r['script'] not in f['chase'] and os.path.exists(os.path.join(mv, p)):
            keep |= {v % 100 for e in rj(p)['keyed'] for k, v in e.items() if k == 'sound' and v // 100 == bank.bank_id}
    sounds = move_sounds.Sounds(m.timelines.values(), f['nt'], (bank.bank_id, [i for i in range(100) if i not in keep]), (vb.bank_id, range(len(vb.entries), 1000)), moves.thrown_sounds(list(nt_rows.values())),
                                nt.read('sound/se/p_%s_voice.sed' % f['nt']), f.get('mix'))
    nt_rows = {n: r for n, r in nt_rows.items() if not dog or n not in companion.HERS}      # (the throw can still be heard)
    sounds.names.setdefault(36, 'act_hit2')                   # shortcut: NT's second bank of hits belongs in move_sounds.SHARED; move it there with the next work on sounds
    weapons = {k: S.index(b) for k, b in f['weapons'].items() if b in S}
    if lost := sorted(set(f['weapons'].values()) - set(S)):
        print('the rig has no %s: what he holds there is not shown' % ', '.join(lost))

    def reached(events, rows=nt_rows):                        # the projectiles of these events with all they leave behind
        todo, found = [e['args'][0] for e in events if e['op'] == '0x020F'] + [e['args'][2] for e in events if e['op'] == '0x0823'], []
        while todo:
            x = todo.pop()
            if x in rows and x not in found:
                found.append(x)
                todo += [y for o in (moves.BORN, moves.WALL, moves.HIT, moves.END) if (y := g(rows[x], o)) != -1]
        return sorted(found)

    action_of = {}                                              # {NT's script: our action}

    def add_action(script, like=None, after=NONE, **kw):
        n = action_of[script] = FIRST_ACTION + len(new_actions)
        new_actions.append(raw_action(n, number(script), number(after), names[clip(script)], like=like, **kw))
        return n

    def shoots(n):
        t = rj(p := 'timelines/%03d.json' % n)
        return moves.shoots(t) and (wj(p, t) or True)

    SIGN = moves.COPY - 1                                     # the projectile that says a blow has landed (fighters.py `goes_on`)
    extra, m.extra = set(), {}                                # what an attack of 012 does besides its damage: {command: the lines of its help text}

    def add_combo(steps, like=None, skill=False, label=0xFF, second=False):
        """the steps of one NT command -> 012's steps. Its own copy of each projectile: ground and air throws share NT's, and the action a hit starts differs.
        second: in his second form, with the clips of that; what it shares with the first is there already"""
        steps = [copy.copy(a) for a in steps]
        old, had = (dict(action_of), set(motion_of)) if second else ({}, ())
        if second:
            up = lambda s: moves.second(s, {s: k for s, (k, _) in by_script.items()})
            for a in steps:
                a.script, a.after, a.land = up(a.script), up(a.after), up(a.land)
                if a.charge != NONE:
                    wait, most, levels, least = charge[a.charge]
                    a.charge += 20000
                    charge[a.charge] = up(wait), most, [(t, up(s)) for t, s in levels], least
        for a in steps:
            if a.charge != NONE and not a.hp and not skill and len(charge[a.charge][2]) == 1:       # 012 asks only the HP button and Triangle whether they are held: a bravery attack does not wait
                a.script, a.charge = charge[a.charge][2][0][1], NONE
        scripts = [moves.reached_levels(charge[a.charge]) if a.script == NONE else [a.script] for a in steps]
        falls = [s for a in steps for s in (a.after, a.land) if s >= 10000 and s != NONE]
        clips = list(dict.fromkeys(clip(s) for s in (*(s for x in scripts for s in x), *(charge[a.charge][0] for a in steps if a.charge != NONE), *falls)))
        clips = [k for k in clips if k not in had]
        T = {k: moves.goes_on(m.timelines[k], SIGN) if names[k] in f.get('goes_on', ()) else m.timelines[k] for k in clips}
        fired = [e['args'][0] for t in T.values() for e in t['keyed'] if e['op'] == '0x020F'] + [e['args'][2] for t in T.values() for e in t['ranged'] if e['op'] == '0x0823']
        rows, also, clones = moves.one_child({**nt_rows, SIGN: moves.marker(SIGN)}, [x for x in dict.fromkeys(fired) if x in nt_rows])
        rows.update({x: moves.raised_by(rows[x], up) for x, up in f.get('raise', {}).items()})
        T = {k: moves.thrown_with(t, also) for k, t in T.items()}
        ev = [e for t in T.values() for e in t['ranged'] + t['keyed']]
        magic = {x: FIRST_MAGIC + len(magic_of) + i for i, x in enumerate(reached(ev, rows))}
        magic_of.update({v: clones.get(k, k) for k, v in magic.items()})
        aimed = {x: FIRST_AIMED + len(aimed_of) + i for i, x in enumerate(x for x in f.get('aimed', ()) if x in magic)}
        aimed_of.update({v: k for k, v in aimed.items()})
        used = [e['args'][:2] for e in ev if e['op'] in ('0x0221', '0x0823')]
        for h in [a[0] for a in used] + [h for x in magic if (h := g(rows[x], 21)) != -1] + (dog.hits(clips) if dog else []):
            extra.update(moves.extra(m.hits[h]))
            hits.setdefault(h, FIRST_HIT + len(hits))
            if all(a.air for a in steps):
                high.add(h)
        for _, k in used:
            groups.setdefault(k, FIRST_GROUP + len(groups))
        made = moves.projectiles(magi, list(rows.values()), magic, {a: (b, m.hits[a]['level'] == moves.HP_LEVEL) for a, b in hits.items()}, {1: S.index('hip'), 2: S.index('chest')}, aimed, f.get('at_foe'))
        shots.update({n: clones.get(x, x) for n, x in made.items() if x in clones or x in nt_rows})        # (an unseen copy has no light either)
        flying = {n: [hits[h] for y in reached([{'op': '0x020F', 'args': [x]}], rows) if (h := g(rows[y], 21)) != -1] for x in magic for n in (magic[x], aimed.get(x))}
        for k in clips:
            phases = {p & 0xFFFF for _, c, p in m.scripts if c == k}
            twice = phases == {1, 2}                          # Armiger's set beside the normal one; charge levels are 1, 2, 3
            motion_of[k] = motion_of.get(k, next_motion + len(motion_of))
            t, _ = moves.timeline(T[k], motion_of[k], hits, groups, phase=None if len(phases) > 1 else max(phases), magic=magic, sets=twice, sounds=sounds, weapons=weapons, aimed=aimed, faces=f.get('faces'))
            moves.chase(t, {b for a, b in hits.items() if moves.chased(m.hits[a])}, flying)
            if dog:
                dog.add(t, k, hits, {b for a, b in hits.items() if moves.chased(m.hits[a])})
            if names[k] in f.get('floor', ()):
                moves.keep_down(t)
            if names[k] in f.get('aim', {}):
                moves.aim(t, *f['aim'][names[k]])
            wj('timelines/%03d.json' % motion_of[k], t)
            for s, c, p in m.scripts:
                if c == k and not any(r['script'] == number(s) for r in V['rows']):
                    V['rows'].append({'script': number(s), 'motion': motion_of[k], 'phase': 0 if twice or len(phases) == 1 else p & 0xFFFF})
        out, last = [], None
        for i, (a, ss) in enumerate(zip(steps, scripts)):
            # a foe he holds stays held until the next blow: of a follow-up, and all the way down of a dive (runtime/nt_engine.cpp, hold_hook)
            if i:
                holds.update({motion_of[clip(s)]: moves.last_blow(m.timelines[clip(s)]) for s in ss})
            if a.land != NONE:
                holds.update({motion_of[clip(s)]: 600 for s in (*ss, a.after) if s >= 10000 and s != NONE})
                holds[motion_of[clip(a.land)]] = moves.last_blow(m.timelines[clip(a.land)])
            kw = {'air': a.air, 'hp': a.hp, 'later': bool(i), 'reach': a.reach, 'after': a.after, 'label': label,
                  'thrown': not a.hp and a.reach[0] >= 8, 'ex': a.ex,
                  'unhit': bool(i) and not a.hp and not skill and all(shoots(motion_of[clip(s)]) for s in last)}
            if a.ex:
                holds[motion_of[clip(a.script)]] = moves.last_blow(m.timelines[clip(a.script)])
            if a.script != NONE and names[clip(a.script)] in f.get('floor', ()):
                kw['after'] = LANDING
            if a.script == NONE:                              # held to charge: the pose that waits is the step, the levels are started by the runtime
                wait = charge[a.charge][0]
                first = add_action(wait, like, **kw)
                lv = [old.get(s) or add_action(s, **{**kw, 'later': True}) for s in ss]
                tokens.append(moves.charge_token(motion_of[clip(wait)], charge[a.charge], lv, f.get('hold', {}).get(names[clip(wait)])) + ',1' * skill)              # (,1: held with Triangle)
            else:
                first = old.get(a.script) or add_action(a.script, None if i else like, **kw)
            if a.land != NONE:
                falling = [clip(a.script)] + [clip(a.after)] * (a.after >= 10000)
                tokens.append('landact=%d,%s' % (add_action(a.land, label=label, after=1, air=False, hp=a.hp, later=True), ','.join(str(motion_of[k]) for k in falling)))
            # an HP move or the warp goes on when its thrown weapon has arrived: the projectile that marks the place starts the next step
            thrown = last and (a.hp or skill) and a.script not in old and [x for k in {clip(s) for s in last} for x in reached([e for e in T[k]['keyed'] if e['op'] == '0x020F'], rows)]
            marks = {y for x in thrown or () for o in (moves.HIT, moves.END) if (y := g(rows[x], o)) != -1}
            marks |= {SIGN} & {e['args'][2] for s in last or () if clip(s) in T for e in T[clip(s)]['ranged'] if e['op'] == '0x0823'}
            tokens.extend('hitact=%d,%d' % (magic[y], first) for y in sorted(marks))
            out.append({'action': first, 'b': 0, 'c': NONE, 'flags': 0x100 if i else 0})
            last = ss
        return out

    said = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_text_' in x))
    hp = {cmd: name for cmd, (_, name, _, combo, *_) in f['moves'].items() if combos[combo][0].hp}
    if f.get('box'):
        plate = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_wind_' in x))
        if isinstance(f['box'][1], str):                      # a game 012 has fighters of: theirs
            open(plate, 'wb').write(next(x for _, tag, x in co.arc_read(bytes(disc.read('obj/p_%s.objx' % f['box'][1])))[1] if tag == b'wind'))
        else:
            name_box(plate, *f['box'][1:])
    texts, first_label = add_texts(open(said, 'rb').read(), list(hp.values()))
    open(said, 'wb').write(texts)
    effects = {}                                              # {NT combo: what it does besides its damage}
    for cmd, (key, name, help_, combo, *more) in f['moves'].items():
        extra.clear()
        extra.update(effects.get(combo, ()))
        steps = add_combo(combos[combo], first_of[copied[more[0]['copy']] if more and 'copy' in more[0] else cmd], label=first_label + list(hp).index(cmd) if cmd in hp else 0xFF,
                          second=bool(more) and more[0].get('forms') == 2)
        effects[combo] = set(extra)
        if cmd not in commands:
            M['commands'].append(commands.setdefault(cmd, {'id': '0x%02X' % cmd}))
        commands[cmd].update(prereq=[NONE, NONE], steps=steps)
        m.extra[cmd] = ['{effect:%s}' % x for x in sorted(extra)]
    M['commands'] = [c for c in M['commands'] if not any(x in f['moves'] for x in c['prereq'])]      # (what follows an attack of 012 that is gone)
    brat = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_brat_' in x))
    weights = computer_rows(open(brat, 'rb').read(), f['weights'])
    open(brat, 'wb').write(weights)
    if 'warp' in f:
        ground, air, uses, seconds, first, faster, back = f['warp']
        warp = [add_combo(combos[c], skill=True)[0]['action'] for c in (ground, air)]
        tokens.append('dashskill=%d,%d,%d,%g,%d,%g,%g' % (*warp, uses, seconds, first, faster, back))
    if dog:
        tokens.append(dog.token([add_combo([acts[x]])[0]['action'] for x in f['companion']['rush']]))
    if any('learn' in x for _, _, _, _, *more in f['moves'].values() for x in more):
        tokens.append('learns=level')
    if f.get('gear'):
        from ntmod import fighters
        tokens.append('gear=' + ','.join(str(fighters.GEAR[x]) for x in f['gear']))

    calls = {e['args'][2] for n in motion_of.values() for e in rj('timelines/%03d.json' % n)['ranged'] if e['op'] == '0x0743' and e.get('pad', 0) >> 8 == 2}
    arms = max(sorted(calls), key=lambda n: magi.param(magi.find(n), 'emit_count')[1], default=None)      # his second set: the blow that calls most arms down on the foe
    def contact_of(k):                                        # the hit of a clip: of its blow, else of what it throws
        t = m.timelines[k]
        blow = [e['args'][0] for e in t['ranged'] if e['op'] in ('0x0221', '0x0823')]
        return m.hits[(blow or [h for x in reached(t['keyed']) if (h := g(nt_rows[x], 21)) != -1])[0]]

    H = rj('hits.json')
    chase, struck = {}, {}                                    # 012's motions with their events, his clip and weapon
    for script, (name, hit) in f['chase'].items():
        own_motion = next(r['motion'] for r in V['rows'] if r['script'] == script)
        k, n, t = names.index(name), next_motion + len(motion_of) + len(chase), rj('timelines/%03d.json' % own_motion)
        if not any(e['op'].startswith('hit_window') for e in t['ranged']):
            m.volumes += [CHASE_BLOW] * (CHASE_BLOW[0] not in groups)
            t, own_hit = moves.own_chase(t, script, groups.setdefault(CHASE_BLOW[0], FIRST_GROUP + len(groups)))
            H['hits'].append(own_hit)
        blow = next(e['start'] for e in t['ranged'] if e['op'].startswith('hit_window'))
        shows = {weapons[e['args'][0]] for e in m.timelines[k]['keyed'] if e['op'] == '0x022A' and e['args'][0] in weapons}
        t['motion'] = n
        struck.update({e['hit']: contact_of(k) for e in t['ranged'] if e['op'].startswith('hit_window')})
        t['keyed'] = [e for e in t['keyed'] if e['op'] not in ('sound', 'voice')]
        for e in m.timelines[k]['keyed']:                     # NT's sounds, at the time of his clip there (moves.Timed)
            if heard := sounds.event(int(e['op'], 16), e):
                t['keyed'].append({'frame': round(e['frame'] * blow / hit) if e['frame'] < hit else e['frame'] - hit + blow, 'op': '0x%04X' % heard[0], 'args': heard[1]})
        t['ranged'] += [{'start': 0, 'end': 65535, 'op': '0x011B', 'args': [w]} for w in sorted(shows)]
        if arms is not None:                                  # the bravery blow of a chase calls them too (an HP one is a `hit_window_fire` of 012's own)
            moves.with_arms(t, arms)
        wj('timelines/%03d.json' % n, t)
        chase[n] = (k, name, own_motion, hit, blow)
        for r in V['rows']:
            if r['motion'] == own_motion:
                r['motion'] = n
    stands = {}                                               # how he stands and gets about in his second form: 012's events (no steps, he floats) with his clips of it at their own speed, under scripts of their own
    if form:
        import roster_mainbin as rb
        for script, (new, name) in form['motions'].items():
            row = next(r for r in V['rows'] if r['script'] == script)
            n, t = next_motion + len(motion_of) + len(chase) + len(stands), rj('timelines/%03d.json' % row['motion'])
            t['motion'], t['keyed'] = n, [e for e in t['keyed'] if e['op'] not in ('footstep_sound', 'ground_dust')]
            wj('timelines/%03d.json' % n, t)
            V['rows'].append({**row, 'script': new, 'motion': n})
            stands[n] = names.index(name), name, row['motion'], 1, 1, C[name].frames if script != JUMP else None
        for name in form['ends']:
            t = rj(p := 'timelines/%03d.json' % motion_of[names.index(name)])
            t['keyed'].append({'frame': 0, 'x': 2 << 16, 'op': '0x011E', 'args': [0]})
            wj(p, t)
        tokens += [rb.form_token(form['key'], rb.form_record(form['key'], [{}, {'remap': [(s, new) for s, (new, _) in form['motions'].items()]}]), form['names']),
                   'formdrain=%d,%d,%d,%d' % form['drain'], 'formparts=' + ','.join(':'.join(str(S.index(b)) for b in form[k] if b in S) or '-' for k in ('shown', 'hidden', 'glow') if k in form)]
        if 'glow' in form:
            tokens.append('formfeathers=' + ','.join(str(n) for n in (*sum(move_lights.EX_FEATHERS, ()), move_lights.EX_EVERY)))
    I = rj('timelines/index.json')                            # (a timeline that is not in it is not packed: the clip plays with no events)
    I['files'] += ['timelines/%03d.json' % k for k in sorted([*motion_of.values(), *chase, *stands])]
    wj('timelines/index.json', I)
    M['commands'].sort(key=lambda c: int(c['id'], 16))
    V['rows'].sort(key=lambda r: r['script'])
    if f.get('own'):                                          # 012 plays the first action of this kind in the table, whatever the command says: not the one of `like`
        A['actions'] = [a for a in A['actions'] if bytes.fromhex(a['raw'])[14:16] != EX_KIND]
    A['actions'] += new_actions
    contact = lambda h: (h['look'], h['sounds'])
    contacts = {x: FIRST_CONTACT + i for i, x in enumerate(sorted({contact(h) for h in (*(m.hits[a] for a in hits), *struck.values())}))}
    for h in H['hits']:
        if h['name'] in struck:
            h['hit_effect_bit'] = contacts[contact(struck[h['name']])]
    H['hits'] += [moves.hit(m.hits[a], b, 'NT_%d' % a, contacts[contact(m.hits[a])], a in high) for a, b in hits.items()]
    tokens += ['holdfoe=%d,%d' % x for x in sorted(holds.items()) if x[1]]
    tokens += ['ringscene=%d,%d' % f['scene_ring']] if 'scene_ring' in f else []
    tokens += ['ringstrike=%d,%s' % (motion_of[x['clip']], ','.join(map(str, x['blows']))) for x in f.get('own', ())]
    tokens += [t % motion_of[names.index(n)] for n, t in f.get('homing', {}).items()]
    thrown = {e['args'][0] for k in motion_of for e in m.timelines[k]['keyed'] if e['op'] == '0x020F'}      # (their timeline plays them, with what they leave at their birth)
    thrown |= {g(nt_rows[x], moves.BORN) for x in thrown if x in nt_rows}
    left_behind = {n: sounds.thrown[n] for n in sorted(set(magic_of.values()) - thrown) if sounds.thrown.get(n) and g(nt_rows[n], moves.BORN) == -1}
    effe = os.path.join(mv, 'sections', next(x for x in os.listdir(os.path.join(mv, 'sections')) if '_effe_' in x))
    package, heard = sounds.contacts(open(effe, 'rb').read(), {**{n: x[1] for x, n in contacts.items()}, **left_behind}, len(bank.entries))
    open(effe, 'wb').write(package)
    json.dump({'slots': [[i, *k] for k, i in sounds.slots.items()], 'lines': [[i, *k] for k, i in sounds.lines.items()],                                       # [012's slot, NT's bank, number, volume, semitones]
               'contacts': [[n, look, [[bank.bank_id, i] for i in heard[n]]] for (look, _), n in contacts.items()], 'shots': {n: [[bank.bank_id, i] for i in heard[n]] for n in left_behind}},
              open(os.path.join(mod, 'nt_contacts.json'), 'w'))   # (for ntmod/move_lights.py and test_nt_sounds_ref.py)
    wj('moves.json', M), wj('motion_map.json', V), wj('actions.json', A), wj('hits.json', H)
    wj('projectiles.json', {'_info': P['_info'], **magi.to_dict()})
    json.dump(shots, open(os.path.join(mod, 'nt_projectiles.json'), 'w'))      # (for ntmod/move_lights.py)
    E = {t: x for t, _, x in co.arc_read(bytes(disc.read('obj/p_%s.objx' % base)))[1] if t == 5}
    vol = next(x for x in os.listdir(os.path.join(mv, 'sections')) if x.endswith('_p_%s_5.bin' % base[:2]))
    open(os.path.join(mv, 'sections', vol), 'wb').write(moves.volumes(E[5], m.volumes, groups, S))
    open(os.path.join(mv, 'sections', snd), 'wb').write(sounds.bank(old, nt))
    print('%d motions, %d actions, %d projectiles, %d hits, sounds %d, lines %d, left out %s' % (len(motion_of), len(new_actions), len(magic_of), len(hits), len(sounds.slots), len(sounds.lines), dict(sounds.unknown)))
    print(' '.join(tokens))
    return {**{v: (k, names[k]) for k, v in motion_of.items()}, **chase, **stands}, m, tokens, sounds


def name_box(path, edge, middle, side):
    """the box the names of his HP attacks stand in (section `wind`, 32x32: 16 columns for each end, the one in the middle is stretched; rows 2..28): a flat plate with a thin bright edge"""
    import numpy as np
    from PIL import Image
    import gim_encode
    x, y = np.meshgrid(np.abs(np.arange(32) - 15.5) / 15.5, np.arange(32))
    a = np.zeros((32, 32, 4))
    a[..., :3] = np.array(middle) + (np.array(side) - middle) * (x ** 2)[..., None]
    a[2:29, :, 3] = 185
    a[2, :], a[2:29, 0] = (*edge, 255), (*edge, 235)          # clearest at the top and on the left
    a[28, :], a[2:29, 31] = (*edge, 130), (*edge, 130)
    with open(path, 'rb') as f:
        was = f.read()
    with open(path, 'wb') as f:
        f.write(gim_encode.encode(was, Image.fromarray(a.round().astype('uint8'), 'RGBA')))


def with_coat(recipe):
    from ntmod.colours import bodies
    return any(bodies(recipe, n)[0][1].get('coat') for n in (1, 2, 3))


def write_models(f, nt, disc, mod, motions, m, tokens):
    """the 012 rigs of the mod's models, the fighter's own with NT's motions behind theirs"""
    from dfx.retarget import with_motions
    from ntmod import coat, g2a, moves, poses, rigs, wings
    from ntmod.body import Character
    code, rig = f['code'], os.path.join(mod, f['recipe']['rig'])
    os.makedirs(os.path.dirname(rig), exist_ok=True)
    body = bytes(disc.read('obj/p_%s_1p.gmo' % code))
    plan = f['recipe'].get('rig_plan')
    ready = lambda data: wings.prepared(nt, disc, f['recipe'], data) if plan else coat.rig(data) if with_coat(f['recipe']) else data
    body = ready(body)
    if plan:                                                   # the springs of the bones that hang elsewhere now
        names, folder = [b.name for b in Character.load(body).bones], os.path.join(mod, 'moveset', 'p_' + code, 'sections')
        path = os.path.join(folder, next(x for x in os.listdir(folder) if x.endswith('_6.bin')))
        with open(path, 'rb') as g:
            was = g.read()
        with open(path, 'wb') as g:
            g.write(rigs.spring_section(was, names, plan))
    open(rig, 'wb').write(body)
    r, clips, ch = poses.retarget(nt, disc, f['recipe'], rig), moves.clips(nt, f), Character.load(body)
    Q = list(ch.motions)
    like = Q[0]
    for i, (k, name, *chase) in sorted(motions.items()):
        if i != len(Q):
            raise ValueError('motion %d would be number %d in the model' % (i, len(Q)))
        clip = clips[name]
        if chase:
            own, hit, blow, *ticks = chase                     # (ticks: the clips of a form, build_moves)
            clip = moves.Timed(clip, hit, blow, ticks and ticks[0] or 2 * int(Q[own].frame_end) + 1)
        q = moves.motion(r, clip, Q[own] if chase else like, moves.lift(m.timelines[k], clips[name], clips['000A']))
        q.name = 'nt_' + 'chase_' * (len(chase) == 3) + name
        if not chase:
            tokens.extend(filter(None, [moves.steer(m.timelines[k], i, clip, r.k)]))
        Q.append(q)
    done, files = with_motions(ch, Q), {}
    for gp in f['recipe']['mod']['models']:                    # every outfit is on 012's 1P rig, in a file of its own if it has a body of its own
        x = os.path.basename(gp)
        one = re.sub(r'_\dp', '_1p', x)
        x = x if re.search(r'_(\dp)', x)[1] in (f['recipe'].get('costumes') or {}) else one
        files[gp] = 'models/' + x
        open(os.path.join(mod, 'models', x), 'wb').write(done if re.search(r'_\dp\.gmo$', x) else ready(bytes(disc.read('obj/' + one))) if x.endswith('_a.gmo') or plan else bytes(disc.read('obj/' + one)))
    return files


def world_springs(path, plan):
    """the world map's file has springs of its own, still those of the 012 fighter he is made after"""
    import charmod_objx as co
    from ntmod import rigs
    from ntmod.armring import put
    from ntmod.body import Character
    read = lambda path: open(path, 'rb').read()
    names = [b.name for b in Character.load(read(path.replace('_w.objx', '_1p_w.gmo'))).bones]
    extra, parts = co.arc_read(read(path))
    put(path, co.arc_write(extra, [(t, tag, rigs.spring_section(x, names, plan) if t == 6 else x) for t, tag, x in parts]))


def more_looks(built, code, looks):
    """Outfits behind 012's three: their rows in the table of models (abilities.add: the first outfit's with the look's number and name, the assist's too), sounds and portraits as the first outfit's"""
    path = os.path.join(built, 'install', 'abilities.add')
    lines = open(path).read().splitlines()
    rows = [x.split() for x in lines if x.startswith('obj add ')]
    last, new = max(int(x[2]) for x in rows), []
    for look in looks:
        for end in ('', '_a'):
            r = next(bytearray.fromhex(x[3]) for x in rows if bytes.fromhex(x[3])[0x24:0x34].rstrip(b'\0').decode().lower() == 'p_%s_1p%s' % (code, end))
            last += 1
            r[:2], r[7] = last.to_bytes(2, 'little'), int(look[0])
            r[0x24:0x34] = ('P_%s_%s%s' % (code, look, end)).upper().encode().ljust(16, b'\0')
            new.append('obj add %d %s' % (last, r.hex()))
        for first in glob.glob(os.path.join(glob.escape(built), 'install', 'obj', 'p_%s_1p*.cosx' % code)) + glob.glob(os.path.join(glob.escape(built), 'install', 'menu', '*', 'battle', 'chara_image', 'p_%s_1p.gim' % code)):
            shutil.copy(first, first.replace('_1p', '_' + look))        # shortcut: the first outfit's portrait (NT has none of this one); a picture of its own if it ever looks wrong
    at = max(i for i, x in enumerate(lines) if x.startswith('obj add ')) + 1
    open(path, 'w').write('\n'.join(lines[:at] + new + lines[at:]) + '\n')


def as_assist(data, old, own=False):
    """the fighter's sound bank `data` with the number of the assist's, `old`. own: a line only the assist's bank has stays (his call as he comes in: the fighter's has no clip there)"""
    import voice_bank as VB
    bank, his = VB.Bank.parse(data), VB.Bank.parse(old)
    bank.bank_id = his.bank_id
    for i, e in enumerate(his.entries[:len(bank.entries)] if own else ()):
        if e['kind'] in ('data', 'alias') and bank.entries[i]['kind'] == 'empty':
            bank.entries[i] = {**e, 'kind': 'data', 'owner': None, 'blob': his.entries[i if e['owner'] is None else e['owner']]['blob']}      # (an alias: NT's clip is in another slot of that bank too)
    return bank.to_bytes()


def assist(built, code):
    """The finished fighter as an assist too: an assist picks its attacks by 012's commands, which are his own moves here (012 makes smaller files for it; the numbers of motions, actions and
    projectiles in the tokens must be the same). Only the ids by which the game tells an assist's sounds, lines and effects from a fighter's stay the assist's"""
    import charmod_objx as co
    from charmod_fep import package_id, rebase
    obj = os.path.join(built, 'install', 'obj', 'p_' + code)
    read = lambda path: open(path, 'rb').read()
    for x in ('1p', '2p', '3p', '4p'):
        for end in ('.gmo', '.cosx', '.face'):
            if os.path.exists('%s_%s%s' % (obj, x, end)):
                shutil.copy('%s_%s%s' % (obj, x, end), '%s_%s_a%s' % (obj, x, end))
    old = read(obj + '_a.objx')
    was = {t: data for t, _, data in co.arc_read(old)[1]}
    extra, parts = co.arc_read(read(obj + '.objx'))
    new = co.arc_write(extra, [(t, tag, as_assist(data, was[t]) if t == 14 else data) for t, tag, data in parts])
    open(obj + '_a.objx', 'wb').write(new if package_id(new) == package_id(old) else rebase(new, package_id(old)))
    for root in ('install', 'voice_jp'):
        path = os.path.join(built, root, 'voice', 'en', 'battle', 'voice_p_%s%s_00.scd')
        line = as_assist(read(path % (code, '')), read(path % (code, '_a')), True)
        open(path % (code, '_a'), 'wb').write(line)


def own_banks(built, code, bank, game=None):
    """Sound banks of his own, `bank` and the three 012 keeps with it (+100 voice, +500 and +600 the assist's), instead of those of the fighter he is like: both can be in one fight then.
    A sound's number is bank * 100 + slot. game: the game the box behind his HP attacks' names is of (`box` in fighters.py). A moveset names the fighter's banks, an assist's too (the game adds 50000 itself); the sounds of an effect package (FXSE) are not shifted"""
    import charmod_fep as FX
    import charmod_objx as co
    import voice_bank as VB
    obj, was = os.path.join(built, 'install', 'obj', 'p_%s%s.objx'), None
    read = lambda path: open(path, 'rb').read()

    def header(data, new):
        b = VB.Bank.parse(data)
        b.bank_id = new
        return b.to_bytes()
    for end, more in ('', 0), ('_a', 500), ('_w', 500):
        extra, parts = co.arc_read(read(obj % (code, end)))
        old = next(VB.Bank.parse(x).bank_id for t, _, x in parts if t == 14) - more
        was = was or old
        if old != was:
            raise ValueError('p_%s%s.objx: bank %d, not %d' % (code, end, old + more, was + more))

        def numbers(data, to, start=0, stop=None):
            data = bytearray(data)
            for at in range(start, len(data) - 3 if stop is None else stop, 4):
                v, = struct.unpack_from('<I', data, at)
                if v // 100 - was in (0, 1, 100, 101):       # (his voices need more than 100 slots: a number is only bank * 100 + slot)
                    struct.pack_into('<I', data, at, v + 100 * (to - was))
            return bytes(data)
        done = []
        for t, tag, x in parts:
            if t == 14:
                x = header(x, bank + more)
            elif t == 8:
                x = numbers(x, bank)
            elif t == 4 and (rows := FX._fep().Mpk.from_bytes(x).get(0x5A)):
                at = x.index(rows)
                x = numbers(x, bank + more, at, at + len(rows))
            done.append((t, tag, x))
        open(obj % (code, end), 'wb').write(co.arc_write(extra, done))
    path = os.path.join(built, 'install', 'abilities.add')      # the character's record: his defeat, EX Mode, comeback and call as an assist (0x7C)
    lines = open(path).read().split('\n')
    for i, ln in enumerate(lines):
        if ln.startswith('chrp '):
            row = bytearray(numbers(bytes.fromhex(ln.split()[1]), bank, 0x7C, 0x8C))
            if game:                                          # (whose name box he has: the runtime has places for the ones from 14 up)
                row[9] = game
            lines[i] = 'chrp ' + row.hex()
    open(path, 'w').write('\n'.join(lines))
    for root in ('install', 'voice_jp'):
        for end, more in ('', 100), ('_a', 600):
            path = os.path.join(built, root, 'voice', 'en', 'battle', 'voice_p_%s%s_00.scd' % (code, end))
            data = header(read(path), bank + more)
            open(path, 'wb').write(data)


def check_bones(obj):
    """stances, cloth and strands are made for a number of bones; the runtime takes none of them for a model with another"""
    from ntmod.body import Character
    for x in sorted(os.listdir(obj)):
        name, kind = os.path.splitext(x)
        if kind in ('.poses', '.cloth', '.strands'):
            with open(os.path.join(obj, x), 'rb') as f:
                made = struct.unpack_from('<I', f.read(12), 8)[0]
            with open(os.path.join(obj, name + '.gmo'), 'rb') as f:
                has = len(Character.load(f.read()).bones)
            if made != has:
                raise ValueError('%s is made for %d bones, %s.gmo has %d' % (x, made, name, has))


def menu_pictures(f, nt, disc, mod, J):
    """his own picture in every menu slot, at 012's size, from NT's menu pictures; sharp ones go over these later (portraits.make on the package).
    Without his own a slot has the picture of the 012 fighter he is like, and a sharp one would show on that fighter too."""
    import charmod_avatars as AV
    import numpy as np
    from ntmod import portraits
    from PIL import Image
    code, av = f['code'], J['avatars']
    T = AV.Templates(disc, *f['like'])

    class Like:
        read = staticmethod(lambda asset: T.pack(os.path.basename(asset)[:-4]) if asset.startswith('menu_add/') else disc.read(asset))

    def put(asset, p):
        for key, e in av.items():
            if asset in e.get('_files', []) or asset.startswith('menu_add/') and os.path.basename(asset)[:-4] in e.get('_menu_ids', []):
                small = Image.fromarray(np.clip(p, 0, 255).astype(np.uint8)).resize([int(x) for x in e['size'].split('x')], Image.LANCZOS)
                save(key, small)

    def save(key, picture):
        av[key]['picture'] = 'avatars/%s.png' % key
        picture.save(os.path.join(mod, av[key]['picture']))
    hud = av.pop('hud')                                      # one picture for the three outfits there, one each here (a sharp one goes by the picture it stands for)
    for x in ('1p', '2p', '3p'):
        av['hud_' + x] = dict(hud, _files=[g for g in hud['_files'] if g.endswith('_%s.gim' % x)])
    av.pop('generated_from', None)                           # made here, not by charmod.py avatars
    portraits.make(portraits.Pictures(nt), Like, code, put)
    for key, picture in AV.draw_names(J, T).items():
        save(key, picture)


def start(f, disc, mod):
    """the mod folder he begins as: the moveset of the 012 fighter he is like, no pictures yet"""
    import charmod_avatars as AV
    import charmod_gmo as G
    import charmod_objx as CO
    like, code = f['like'][0], f['code']
    os.makedirs(os.path.join(mod, 'avatars'))
    CO.unpack(disc.read('obj/p_%s.objx' % like), os.path.join(mod, 'moveset', 'p_' + code), None, G.Model(disc.read('obj/p_%s_1p.gmo' % like)).bone_names())
    json.dump({'character': {**f['character'], 'code': code, 'based_on': like, 'based_on_id': f['like'][1]}, 'avatars': AV.skeleton(code, AV.Templates(disc, *f['like']))},
              open(os.path.join(mod, 'mod.json'), 'w'), indent=1)


def first_pictures(name, nt, disc, mod, J):
    """menu_pictures in a process of its own -> what mod.json says of them"""
    from ntmod import fighters, voices
    f = fighters.FIGHTERS[name]
    voices.NT_CODE[f['code']] = f['nt']                      # (main's, a new process has not got it)
    menu_pictures(f, nt, disc, mod, J)
    return J['avatars']


def sharp_pictures(name, nt, disc, built, J):
    """the menu pictures of the package, his own, and his name and the logo, sharp"""
    import charmod_avatars as AV
    import new_character
    import texpack_id
    from ntmod import fighters, portraits, voices
    f = fighters.FIGHTERS[name]
    code, like = f['code'], f['like']
    voices.NT_CODE[code] = f['nt']                           # (as above)

    class Built:
        read = staticmethod(lambda asset: open(os.path.join(built, 'install', asset), 'rb').read())
    for tid, picture in portraits.make(portraits.Pictures(nt), Built, code, retail=disc).items():
        picture.save(os.path.join(built, 'install', 'textures', tid + '.png'))
    for key, picture in AV.draw_names(J, AV.Templates(disc, *like), sharp=4).items():
        e = J['avatars'][key]
        for asset in e.get('_files') or ['menu_add/%s/%s.gim' % (code, x) for x in e['_menu_ids']]:
            if asset.endswith('/logo.gim') and new_character.retail_logo(f['character'].get('series')) is not None:
                continue                                     # (012 has the logo of his game: none of his own was written)
            picture.save(os.path.join(built, 'install', 'textures', '%016x.png' % texpack_id.gim_id(Built.read(asset))[0]))


def main(argv=None, progress=lambda percent: None, jobs=3):
    """jobs: outfits made side by side, each with the memory of a build"""
    from concurrent.futures import ProcessPoolExecutor
    from contextlib import nullcontext
    from ntmod import same
    same.install()                                           # (its __init__ may have run before NTMOD_SAME was set: nt_mod.py)
    with ProcessPoolExecutor(jobs) if jobs > 1 else nullcontext() as pool:          # (its processes start when there is work for them)
        _main(argv, progress, jobs, pool)


def _main(argv, progress, jobs, pool):
    a = argparse.ArgumentParser(description=__doc__.split('\n')[1])
    a.add_argument('name')
    for x in ('--nt', '--disc', '--out'):
        a.add_argument(x, required=True)
    a.add_argument('--source')
    a.add_argument('--moves-only', action='store_true')
    a = a.parse_args(argv)
    import charmod
    from ntmod import armring, build as B, burst, cloth, coat, colours, companion, crystal, fighters, move_lights, poses, side, simple, strands, voices, wings
    from ntmod.archive import NTArchive
    f = fighters.FIGHTERS[a.name]
    recipe, code = f['recipe'], f['code']
    out = os.path.abspath(a.out)
    mod = os.path.join(out, 'src', a.name)
    shutil.rmtree(mod, ignore_errors=True)
    nt, disc = NTArchive(a.nt), charmod.Disc(a.disc)
    if a.source:
        shutil.copytree(a.source, mod)
    else:
        start(f, disc, mod)
    charmod.Disc.like = {code: f['like'][0]}                 # the disc has none of his files: the 012 fighter he is like answers
    motions, m, tokens, sounds = build_moves(f, nt, disc, mod)
    progress(2)
    files = write_models(f, nt, disc, mod, motions, m, tokens)
    J = json.load(open(os.path.join(mod, 'mod.json')))
    J['files'] = {'_auto': True, 'obj/p_%s.objx' % code: 'moveset/p_' + code, **files}
    voices.NT_CODE[code] = f['nt']                           # portraits' table too
    plans = {}
    said = voices.make(nt, disc, code, plans, f['like'][0])[0]
    J['runtime_hooks'] = tokens + sounds.says(plans.get('', {}), f.get('calls', {})) + [burst.TOKEN if f.get('ring') else 'noburst=1']
    J['style'] = {'en': f['style']}
    J['ex_mode'] = {'en': f['ex_mode']}
    J['body'] = {'skin': 'as_is', 'models': list(files)}
    J['move_names'] = {key: {'cmd': '0x%02X' % cmd, 'name': name, 'help': '\n'.join([y for x in help_.split('\n') for y in textwrap.wrap(x, 35)] + m.extra[cmd]), 'bonus': None, **(more[0] if more else {})} for cmd, (key, name, help_, _, *more) in f['moves'].items() if key}
    path = os.path.join(mod, 'mod.json')
    json.dump(J, open(path, 'w'), indent=1)
    avatars = side.start(pool, first_pictures, a.name, nt, disc, mod, J)
    for where, data in said.items():                         # the lines of his attacks go behind the ones the game itself calls
        attack = where.endswith('voice_p_%s_00.scd' % code) and sounds.lines
        said[where] = side.start(pool, sounds.bank, data, nt, '_e' if '/en/' in where and 'voice_jp/' not in where else '') if attack else lambda data=data: data
    if not a.moves_only:
        progress(7)
        B.build(a.nt, mod, recipe, jobs=jobs)
    J['avatars'] = avatars()
    json.dump({**json.load(open(path)), 'avatars': J['avatars']}, open(path, 'w'), indent=1)       # (the build has written in it too)
    if a.moves_only:
        import subprocess
        shutil.rmtree(os.path.join(out, a.name), ignore_errors=True)
        subprocess.run([sys.executable, os.path.join(HERE, 'charmod.py'), '--disc', a.disc, 'package', a.name, out], env=dict(os.environ, CHARMOD_SRC=os.path.dirname(mod)), check=True)
    else:
        progress(34)
        B.package(a.nt, mod, recipe, a.disc, out, jobs)
        progress(54)
    built = os.path.join(out, a.name)
    more_looks(built, code, f.get('looks', fighters.LOOKS)[3:])
    for path, data in said.items():
        path = os.path.join(built, path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, 'wb').write(data())
    if not a.moves_only:
        sharp = side.start(pool, sharp_pictures, a.name, nt, disc, built, J)
        colours.write(nt, recipe, built, os.path.join(built, 'install'), jobs=jobs)
    # shortcut: `ring`, the arms round Noctis and his burst made of them, is his alone; the next fighter needs a list of beats of its own in ntmod/burst.py
    if not a.moves_only:                                     # (they need his own body)
        obj = os.path.join(built, 'install', 'obj')
        for x in sorted(os.listdir(obj)):
            if x.endswith('.gmo') and (with_coat(recipe) or recipe.get('rig_plan')):       # (the scenes' motions have them as Bartz's)
                data = coat.still(open(os.path.join(obj, x), 'rb').read(), recipe['rig_plan']['bones'] if recipe.get('rig_plan') else coat.BONES)
                armring.put(os.path.join(obj, x), data)
        if recipe.get('rig_plan'):
            world_springs(os.path.join(obj, 'p_%s_w.objx' % code), recipe['rig_plan'])
            if recipe['rig_plan'].get('wings'):
                wings.write(nt, recipe, built)
        if f.get('ring'):
            armring.write(nt, f, built)
        for part in (poses, cloth, strands):                 # last: they are made for the bones the finished model has. (Not nt_mod's glow and effects: they paint over pictures the 012 fighter he is like uses too)
            part.write(nt, disc, recipe, built, jobs=jobs)
        if f.get('ring'):
            crystal.write(f, built, jobs)
        begun = simple.begin(pool, built, disc, code, True)  # (the longest of all, and what follows adds only motions to the models)
        progress(72)
        move_lights.write(nt, disc, f, mod, built)           # (the burst packs the moveset)
        if f.get('ring'):
            burst.write(nt, disc, f, mod, built)
        progress(96)
    if f.get('companion'):
        companion.write(nt, disc, built, {'companion': {**f['companion'], 'first': companion.Calls(m, disc).first, 'hits': companion.records(mod, code),
                                                              'scene_size': companion.scene_size(nt, recipe, open(os.path.join(built, 'install', 'obj', 'p_%s_1p.gmo' % code), 'rb').read())}})
    assist(built, code)
    own_banks(built, code, f['bank'], f.get('box', (None,))[0])
    B.check_faces(os.path.join(built, 'install', 'obj'))
    check_bones(os.path.join(built, 'install', 'obj'))
    if not a.moves_only:
        sharp()
        simple.stand_ins(built, begun, code)                 # (last: they know the finished model by its vertices)


if __name__ == '__main__':
    main()
