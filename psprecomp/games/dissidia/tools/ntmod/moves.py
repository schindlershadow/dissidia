"""NT's own moves (player/obj/p_<code>.objx, ecb/*_p_<code>.ecb) read, and put into 012's layout. docs/nt-moves.md has the formats and what is proven.
python3 -m ntmod.moves NT_FOLDER fit100 [..]        a list of a fighter's attacks: script, clip, hit windows, power

NT kept 012's engine data: the timelines have the same bytes (charmod_objx.ev_decode reads all of them), the same 60 ticks a second and the same
script -> motion map; the event numbers, the units of the hit volumes (cm) and the tables (ecb) are NT's."""
import re
import struct
import sys

import charmod_objx as co

# NT's hit table atkp (235 bytes a row): where the fields 012 has too are
ATKP = {'id': (0, 'H'), 'rehit': (2, 'B'), 'power': (5, 'f'), 'hold_forward': (85, 'f'), 'hold_up': (89, 'f'), 'hold_ticks': (93, 'f'), 'follow': (97, 'f'),
        'reaction': (21, 'B'), 'blow_height': (101, 'f'), 'blow_speed': (109, 'f'), 'level': (161, 'B'),
        'wall': (168, 'H')}                          # the damage of a wall he is blown into: 30 (brave), 100 (HP), 0: none
BLOW_SPEED = 0.25                                    # NT's sideways speed of a blow-away -> 012's: the middle value of eleven NT fighters is 1.75, of 012's about 0.4
HP_LEVEL = 6                                         # `level` of the HP hits (Noctis's six; 1 light, 2 middle, 3 the last of a combo, 4 a big one)
BONES = {0x4000: 0x4000, 2: 'chest', 5: 'l_tibia', 6: 'r_tibia', 8: 'r_foot', 9: 'hip', 10: 'chest', 11: 'head', 12: 'head', 19: 'l_hand', 20: 'r_hand', 21: 'l_wep', 22: 'r_wep', 0: 'root', 1: 0x4000,
         59: 0x4000}                                 # 59: where NT hangs things up; in Wishing Star it stays at the foe while her hips fly round it
HIPS = {1: 95, 59: 95}                               # bone 1 is the hips, upright: other fighters' volumes go 100 cm down from it. 012: his place (0x4000) and this much up, cm


def _short(a):
    """a ground dash to the foe himself (distance 0) ends just inside its arrive radius: 012 moves every 2 ticks, up to 2.3 m, and only then looks whether he is there. He stood in the foe,
    and the game pushed the two apart to the wrong sides"""
    radius = a[4]['f'] if isinstance(a[4], dict) else a[4]
    return a if (a[3]['f'] if isinstance(a[3], dict) else a[3]) or radius <= 0 else [*a[:3], {'f': round(radius - .1, 3)}, *a[4:]]


def _same(a, n):
    return (list(a) + [0] * n)[:n]


# NT event -> (012's, its values from NT's). Seen side by side in the scripts both games have (100 jump, 101 fall, 300 air dodge) and in Cloud's
# attacks; ops that are not here have no known counterpart and are left out (`left` of timeline())
RANGED = {0x0000: (0x0005, lambda a: []),                         # may act
          0x0005: (0x0015, lambda a: []),                         # feet on the floor
          0x0004: (0x000A, lambda a: []),                         # in the air
          0x0001: (0x000A, lambda a: []),                         # the same in every air attack
          0x0003: (0x002D, lambda a: []),                         # lands
          0x0532: (0x0006, lambda a: []),                         # cannot be hit
          0x0221: (0x0200, lambda a: a),                          # {hit, volume group}
          0x092B: (0x0402, lambda a: [_whole(a[0]), 0, a[2], 0]),  # turns to the target, degrees a tick
          0x0742: (0x046D, lambda a: a[:4]),
          0x040C: (0x041E, lambda a: _same([], 4)),               # may act at once
          0x0115: (0x0028, lambda a: []),                         # may dodge
          0x0507: (0x0548, lambda a: a[:5]),                      # flies where he faces, pitched {degrees, .., speed, only without a foe, after a homing dash}: the plunges (-90)
          0x0409: (0x0518, lambda a: _same(a, 5)),                # the stick steers him {turn, speed, .., he faces that way, ..}: Warp Assault goes where it points
          0x0024: (0x0101, lambda a: [0]),                        # the next press of the combo
          0x080D: (lambda a: 0x041E if a[0] else 0x0028 if a[2] else None, lambda a: _same([], 4) if a[0] else []),   # {all, .., dodge, ..}: may act, may dodge
          0x033D: (lambda a: None if _whole(a[0]) else 0x0340, lambda a: [0, 0, 0]),    # {opacity, ..}: gone (a warp), back at once
          0x0823: (0x0743, lambda a: [*a[:3], 0, 0, 0, 0])}       # {hit, volume group, projectile fired when it hits}
KEYED = {0x0001: (0x0000, lambda a: []),
         0x020F: (0x0204, lambda a: [a[0], 0]),                   # fires a projectile
         0x1305: (0x0D10, lambda a: a[:13]),                      # air dash {speed, ticks, height, angle, distance, arrive radius, longest, up/down speed, stop flags ..}
         0x0A09: (0x0840, lambda a: a[:8]),                       # warp to his own marker, the same values (runtime/nt_engine.cpp)
         0x0B06: (0x0925, lambda a: _short(_same(a, 9)))}               # ground dash {speed, ticks, angle, distance, arrive radius, longest, also at a foe who is hit, ..}; NT has two more


def _window(start, end):
    """012 looks every 2 ticks: its own hit windows are even and 4 or longer (all 1125 of 23 fighters); half of NT's are 1-3 and would miss"""
    start -= start % 2
    return {'start': start, 'end': end if end >= 65535 else max(end + end % 2, start + 4)}


def _whole(v):
    return int(v['f'] if isinstance(v, dict) else v)


def arc(data):
    """NT's ARC (20 bytes an entry, 012 has 16) -> {type: bytes}: 7 script -> motion, 8 timelines, 5 hit volumes"""
    if data[:4] != b'ARC\x01':
        raise ValueError('not an objx')
    out = {}
    for i in range(struct.unpack_from('<I', data, 4)[0]):
        kind, _, at, _, size = struct.unpack_from('<I4sIII', data, 16 + 20 * i)
        out[kind] = data[at:at + size]
    return out


def ecb(data):
    """a table -> its rows as bytes. "ecb", u32 columns, u32 rows, u32 bytes a row, u32 text at, u32 end, 8 zero bytes; the rows are packed"""
    if data[:4] != b'ecb\0':
        raise ValueError('not an ecb table')
    _, rows, width = struct.unpack_from('<3I', data, 4)
    if 32 + rows * width > len(data):
        raise ValueError('an ecb table that ends too early')
    return [data[32 + width * i:32 + width * (i + 1)] for i in range(rows)]


class Moves:
    """one fighter: scripts [(script, motion, phase)], timelines {motion: timeline}, volumes, hits {id: fields}"""

    def __init__(self, objx, atkp):
        E = arc(objx)
        n, = struct.unpack_from('<I', E[7], 4)
        self.scripts = [struct.unpack_from('<HHI', E[7], 8 + 8 * i) for i in range(n)]
        n, = struct.unpack_from('<I', E[8], 4)
        self.timelines = {}
        for at in struct.unpack_from('<%dI' % n, E[8], 8):
            t = co.ev_decode(E[8][at:at + struct.unpack_from('<H', E[8], at + 6)[0]])
            if t is None:
                raise ValueError('a timeline that does not read')
            self.timelines.setdefault(t['motion'], t)
        # the names of the effects his timelines show, numbered from 1, behind the last timeline
        self.effects = [None] + [x.decode() for x in re.findall(rb'e_[a-z]{3}\d{3}_[A-Za-z0-9_]+(?=\0|$)', E[8])]
        n, = struct.unpack_from('<I', E[5], 8)
        self.volumes = [struct.unpack_from('<IBBH10f', E[5], 16 + 48 * i) for i in range(n)]
        self.hits, text = {}, struct.unpack_from('<I', atkp, 16)[0]
        for r in ecb(atkp):
            h = {k: struct.unpack_from('<' + f, r, o)[0] for k, (o, f) in ATKP.items()}
            at = text + 8 + struct.unpack_from('<I', r, 26)[0]
            h['look'] = atkp[at:at + 64].split(b'\0')[0].decode('latin1') if at < len(atkp) else ''      # the effect on the one it hits
            own, extra, _guarded, more = struct.unpack_from('<4i', r, 64)       # bank * 128 + number; the third is heard instead of the others when the hit is guarded
            h['sounds'] = tuple(x for x in (own, extra, more) if x != -1)       # play together when it hits
            self.hits[h['id']] = h

    @classmethod
    def of(cls, nt, code, own=()):
        """own: moves NT has not (fighters.py), {script, clip, volumes, keyed, ranged} in NT's own events, `hits` {number: (NT's hit it is like, what differs)}, `mute`: sounds (bank, number)
        of the spliced clips that are left out (012's bank has few free places)"""
        m = cls(bytes(nt.read('player/obj/p_%s.objx' % code)), bytes(nt.read('ecb/atkp_p_%s.ecb' % code)))
        for x in own:
            m.scripts.append((x['script'], x['clip'], 0))
            m.hits.update({n: {**m.hits[like], 'id': n, **new} for n, (like, new) in x.get('hits', {}).items()})
            held = None
            for at, (k, a, b) in cuts(x['splice']):                                # what the pieces show and sound like comes with them, not the dust of steps he no longer takes, nor what they say, hit or do
                x['keyed'] = x['keyed'] + [{**e, 'frame': e['frame'] - a + at} for e in m.timelines[k]['keyed'] if a <= e['frame'] < b
                                           and (e['op'] == '0x0231' or e['op'] == '0x102C' and '_dust_' not in str(m.effects[e['args'][15]]) or e['op'] == '0x082F' and e['args'][0] != 695 and (e['args'][0], e['args'][2] & 0xFFFF) not in x.get('mute', ()))]
                w = next((e['args'][0] for e in m.timelines[k]['keyed'] if e['op'] == '0x022A' and e['frame'] < b), None)       # (one weapon a piece)
                if w != held:
                    x['keyed'] += [{'frame': at, 'op': '0x012B', 'args': [held]}] * (held is not None) + [{'frame': at, 'op': '0x022A', 'args': [w, 22]}] * (w is not None)
                    held = w
            x['keyed'] += [{'frame': at + b - a, 'op': '0x012B', 'args': [held]}] * (held is not None)
            m.timelines[x['clip']] = {'motion': x['clip'], 'keyed': x['keyed'], 'ranged': x['ranged']}
            m.volumes += x['volumes']
        return m


def free_script(number, taken):
    """NT's script number, or one 10000 up where the 012 fighter he is like has an attack of his own under it (20000 up is NT's second form). taken: the scripts of that fighter"""
    if number < 10000 or number not in taken:
        return number
    if number + 10000 in taken:
        raise ValueError('no free number for script %d' % number)
    return number + 10000


CHAIN_AFTER = 30                              # ticks after a move's last blow in which 012 still takes the next press (the median of its own fighters; NT: 11 to 17)


def timeline(t, motion, hits=None, groups=None, phase=1, magic=None, sets=False, sounds=None, weapons=None, aimed=None, faces=None):
    """an NT timeline as 012's for its motion `motion` -> (timeline, {(ranged?, NT op): events left out}). hits, groups, magic: {NT's number: 012's}.
    phase: which of the moves that share the clip, None: all of them, as numbered (motion_map has them). sets: phases 1 and 2 are his two sets of moves (Armiger's is the second): 012's normal and EX Mode.
    sounds: a move_sounds.Sounds, which takes his steps, sounds and lines. weapons: {NT's weapon: 012's bone of it}, shown from where he takes it (0x022A) to where he puts it away (0x012B).
    aimed: {NT's projectile: 012's number of its copy that flies where he faces} for throws the player aims with the stick (NT's data does not mark them)
    faces: {NT's expression: 012's (eye pattern, mouth pattern) of his rig}"""
    numbers = {0x0200: (hits, groups), 0x0743: (hits, groups, magic), 0x0204: (magic,)}
    left, out = {}, {'motion': motion, 'ranged': [], 'keyed': []}
    for kind, table, mark in (('ranged', RANGED, 'pad'), ('keyed', KEYED, 'x')):
        for e in t[kind]:
            op = int(e['op'], 16)
            only = e.get(mark, 0) & 0xFF
            if only not in ((0, 1, 2) if sets else (0, 1, 2, 3) if phase is None else (0, phase)):   # (0x10: switched off, no move has it)
                continue
            args = list(e['args'])
            new, values = table.get(op, (None, None))
            new = new(args) if callable(new) else new
            args = values(args) if new is not None else []
            if op == 0x022A and e['args'][0] in (weapons or {}):
                away = [x['frame'] for x in t['keyed'] if x['op'] == '0x012B' and x['args'][0] == e['args'][0] and x['frame'] > e['frame']]
                mark_ = {'pad': only << 8 if sets else only} if only and (sets or phase is None) else {}
                out['ranged'].append({'start': e['frame'], 'end': min(away, default=65535), **mark_, 'op': '0x011B', 'args': [weapons[e['args'][0]]]})
                continue
            if sounds and op == 0x020F and kind == 'keyed':
                out[kind] += [{'frame': e['frame'], **({mark: only << 8 if sets else only} if only and (sets or phase is None) else {}), 'op': '0x%04X' % new_, 'args': a}
                              for new_, a in sounds.throw(e['args'][0])]
            if sounds and kind == 'keyed' and (heard := sounds.event(op, e)):
                new, args = heard
            known = numbers.get(new, ())
            if new is None or any(k is not None and v not in k for k, v in zip(known, args)):
                left[kind == 'ranged', op] = left.get((kind == 'ranged', op), 0) + 1
                continue
            args = [(k or {}).get(v, v) for k, v in zip(known, args)] + args[len(known):]
            if new == 0x0204 and e['args'][0] in (aimed or {}):
                new, args = 0x0241, [args[0], aimed[e['args'][0]]]                # (runtime/nt_engine.cpp)
            when = {k: e[k] for k in ('start', 'end', 'frame') if k in e}
            if new in (0x0200, 0x0743, 0x0340):
                when = _window(**when)
            if only and (sets or phase is None):
                when[mark] = only << 8 if sets else only
            out[kind].append({**when, 'op': '0x%04X' % new, 'args': args})
    # {expression, ticks it takes to get there}: 0 none, 1 attack, 2 damage, 3 guard, 4 dead, 5 summon. NT blends, 012 switches: half way
    looks = sorted((e['frame'] + e['args'][1] // 2, e['args'][0]) for e in t['keyed'] if e['op'] == '0x0231')
    for (start, look), end in zip(looks, [s for s, _ in looks[1:]] + [65535]):
        if look in (faces or {}) and start < end:
            eyes, lips = faces[look]
            out['ranged'] += [{'start': start, 'end': end, 'op': '0x0214', 'args': a} for a in ([0, eyes], [1, eyes], [2, lips])]
            left.pop((False, 0x0231), None)
    blow = max((e['end'] for e in out['ranged'] if e['op'] in ('0x0200', '0x0743')), default=None)
    for e in out['ranged']:
        if e['op'] == '0x0101' and blow is not None:
            e['end'] = max(e['end'], blow + CHAIN_AFTER)
    return out, left


def shoots(t):
    """a step of a string, our timeline t, that only shoots: a press starts the next step once the shot has left (012 would cut it off: it starts the step at the press, NT keeps the press for later).
    -> is it one? The next step must not ask for a hit then, as 012's do: it may be a second away"""
    shot = max((e['frame'] for e in t['keyed'] if e['op'] in ('0x0204', '0x0241')), default=None)
    if shot is None or any(e['op'] in ('0x0200', '0x0743') for e in t['ranged']):
        return False
    for e in t['ranged']:
        if e['op'] == '0x0101':
            e['start'], e['end'] = max(e['start'], shot + 1), max(e['end'], shot + CHAIN_AFTER)
    return True


def shown(t, names):
    """the effects of an NT timeline -> [{frame, only (the phase, 0: always), name, bone, at (mm), size (%), turn (x, y, z, w)}], and the ones it ends: {frame, only, name, begun: the motion that showed it}"""
    out = []
    for e in t['keyed']:
        a, when = e['args'], {'frame': e['frame'], 'only': e.get('x', 0) & 0xFF}
        if e['op'] == '0x102C':                               # {bone, .., .., .., kind, x y mm, z, size x y %, z, turn x y, z w (10000 = 1), .., .., .., copy, effect}
            x, y, z, _, sx, sy, sz, _, *turn = struct.unpack('<4h4h4h', struct.pack('<6I', *a[5:11]))
            out.append({**when, 'name': names[a[15]], 'bone': a[0], 'at': (x, y, z), 'size': (sx, sy, sz), 'turn': tuple(v / 10000 for v in turn)})
        elif e['op'] == '0x032E':
            out.append({**when, 'name': names[a[2]], 'begun': a[0]})
    return out


CHASE_HEIGHT = 7.0                            # m: NT's brave blow-aways go 3 to 5 m up, these high ones 7 and more
CHASE_AFTER, CHASE_TICKS = 18, 40             # 012's own: from 16 to 24 ticks after the blow, for about 40


def chased(h):
    """a hit that starts 012's chase. NT has none, and 012 gives an attack a wall rush (a straight flight) or a chase (a launch), never both: the brave blows that throw the foe high up have the chase"""
    return h['reaction'] == 24 and h['hold_ticks'] <= 0 and h['blow_height'] >= CHASE_HEIGHT


def walled(h):
    """a hit with 012's wall rush: it is for a straight flight (reaction 8: the way he strikes) only, never for a launch (4)"""
    return h['reaction'] in (24, 26) and h['hold_ticks'] <= 0 and h['blow_height'] >= 0 and h['wall'] > 0 and not chased(h)


def retuned(hits, flight):
    """012 gives about four of ten attacks a wall rush and as many a chase; NT nearly all a wall rush. flight {hit: None, no wall rush: a plain launch; or the hit whose launch, and chase, it gets; or that launch itself: (height, speed); or 'flinch', he stays where he is}"""
    for a, like in flight.items():
        if like == 'flinch':
            hits[a] = {**hits[a], 'wall': 0, 'reaction': 23}
            continue
        launch = like if isinstance(like, tuple) else [hits[like][k] for k in ('blow_height', 'blow_speed')] if like else ()
        hits[a] = {**hits[a], 'wall': 0, **dict(zip(('blow_height', 'blow_speed'), launch))}


def extra(h):
    """the additional effect 012 names in the help text of an attack with this hit"""
    return ['chase'] if chased(h) else ['wall rush'] if walled(h) else []


def chase(t, blows, shots=()):
    """our timeline t lets a press start the chase after each of these hits (012's numbers), of a blow or of a projectile that hits at any time after the throw: shots {projectile: [hits]}"""
    windows = {(e['start'] + CHASE_AFTER, e['start'] + CHASE_AFTER + CHASE_TICKS, e['args'][0]) for e in t['ranged'] if e['op'] in ('0x0200', '0x0743') and e['args'][0] in blows}
    windows |= {(e['frame'] + CHASE_AFTER, 65535, x) for e in t['keyed'] if e['op'] in ('0x0204', '0x0241') for n in e['args'] for x in dict(shots).get(n, ()) if x in blows}
    t['ranged'] += [{'start': a, 'end': b, 'op': '0x0120', 'args': [x]} for a, b, x in sorted(windows)]


CHASE = {810: ('CHASE_ATTACK', 5), 811: ('SE_ATTACK_UPPER', 6), 812: ('SE_ATTACK_LOWER', 7), 813: ('_ABILITY_FINISH', 5)}        # 012's chase scripts: the hit all its fighters name so, its reaction
CHASE_HITS = 0x70F0                           # the first number of these hits for a fighter of 012 that has none
SUMMONS = 'weapon_volume', 'hold_prop', 'bone_effect', 'summon_object'


def own_chase(t, script, group):
    """a chase of a fighter of 012 whose summon strikes for him (Yuna) -> (the timeline with a blow of his own on the same ticks and no summon, the hit's record)"""
    name, reaction = CHASE[script]
    number = next((e['hit'] for e in t['ranged'] if e['op'] == 'chase_window'), '0x%04X' % (CHASE_HITS + reaction))
    blow = next(e for e in t['ranged'] if e['op'] == 'weapon_volume')
    last = script == 813
    t = {**t, 'ranged': [e for e in t['ranged'] if e['op'] not in SUMMONS] + [{'start': blow['start'], 'end': blow['end'], 'op': 'hit_window', 'hit': name, 'group': group}]}
    return t, {'id': number, 'name': name, 'unk_02': 0, 'class': int(last), 'reaction': reaction, 'unk_06': 255, 'unk_07': 0, 'flags': '0x00000012' if last else '0x00000000', 'hit_effect_bit': 0, 'hitstop': 20,
               'unk_0e': 0, 'unk_0f': 180, 'power': 0 if last else 30, 'rehit': 0, 'shake': '00000000', 'kb_yaw': 40.0 if last else 15.0, 'kb_forward': 0.0, 'kb_up': 1.0 if last else 0.5, 'stun': 0.0,
               'follow': 0.0, 'kb_bone': 0, 'unk_2e': 0, 'unk_30': '0xFFFFFFFF'}


def with_arms(t, caller):
    """each plain blow of a timeline of 012's calls projectile `caller` in the second set of moves (EX Mode); in the first it stays as it is"""
    for e in [e for e in t['ranged'] if e['op'] == 'hit_window']:
        t['ranged'].append({**e, 'op': 'hit_window_fire', 'projectile': caller, 'args': [0, 0, 0, 0], 'pad': 0x200})
        e['pad'] = 0x100


PINNED = '0x01000000'                         # a hit flag of our own: it strikes a foe a wall rush has pinned (runtime/nt_engine.cpp, hit_test_hook)
HELD_AT, HELD_TICKS = 2.0, 40.0               # metres, ticks (012's strings: 1.3 to 2.5 m)


def hit(h, number, name, contact=0, air=False):
    """an NT hit as 012's record (charmod_objx.hit_encode). contact: the number of its contact effect (spark and sound). Held in front of him for some ticks, blown away, a flinch, or nothing.
    air: a blow of a move in the air. NT carries a held foe 4 to 7 m off and he goes after; 012 lets go of him there and he falls before the next blow. So as 012's own strings have it: held within
    reach (HELD_AT), level with him, and going along with him for all of HELD_TICKS. A blow that takes the foe down with a dive (far below him) keeps NT's place and ticks"""
    # NT's reactions: 0 none, 23 flinch, 24 and 26 (HP) blow-away, 30 / 43 / 51 / 52 / 54 held. The few others go by their values
    up, speed = h['blow_height'], h['blow_speed'] * BLOW_SPEED
    held = h['hold_ticks'] > 0
    down = not held and up < 0                                                   # slammed: 012's launch takes the root of the height, its 7 flies straight down
    wall = walled(h)
    react = 13 if held else 0 if h['reaction'] == 0 else 7 if down else 8 if wall else 4 if h['reaction'] in (24, 26) else 1
    kind = {'class': 2, 'flags': '0x00000012', 'power': 0} if h['level'] == HP_LEVEL else {'class': 0, 'flags': '0x00000000', 'power': max(1, round(h['power']))}
    if h['reaction'] == 0 and kind['power'] and not held:
        kind['flags'] = PINNED                                                   # Armiger's arms after the blow
    # 012's three numbers: yaw, forward, up when held; (none), height, speed when launched; distance, (none), speed for 7 and 8 (20 and 15 m, 1.0: most of 012's own)
    dive = held and h['hold_up'] < -2
    forward, ticks = (h['hold_forward'], h['hold_ticks']) if dive else (min(h['hold_forward'], h.get('held_at', HELD_AT)), max(h['hold_ticks'], HELD_TICKS))
    way = (0.0, forward, 0.1 if air and not dive else 0.01) if held else (-up, 0.0, 1.0) if down else (20.0 if h['level'] == HP_LEVEL else 15.0, 0.0, 1.0) if wall else (0.0, up, speed)
    return {'id': '0x%04X' % number, 'name': name[:15], 'unk_02': 0, 'reaction': react, 'unk_06': 255, 'unk_07': 0, 'hit_effect_bit': contact,
            'hitstop': 5, 'unk_0e': 0, 'unk_0f': 180, 'rehit': h.get('rehit', 0), 'shake': '080a0f0f' if held else ('0a146464' if h['level'] == HP_LEVEL else '0a143232') if wall else '00141e1e' if react in (4, 7) else '00000000',
            **dict(zip(('kb_yaw', 'kb_forward', 'kb_up'), way)),
            'stun': ticks if held else 0.0, 'follow': (h['follow'] if dive else ticks) if held else 0.0, 'kb_bone': -1 if held else 0, 'unk_2e': 0, 'unk_30': '0xFFFFFFFF', **kind}


def charges(rows):
    """NT's chargeparam (hold to charge) -> {number, as playerattack names it: (script that waits, most ticks, [(ticks held, script), ..], least ticks)}"""
    out = {}
    for r in rows:
        number, wait, most, least = struct.unpack_from('<4H', r)
        steps = [struct.unpack_from('<2H', r, at)[::-1] for at in range(28, len(r) - 17, 18)]
        out[number] = wait, most, [x for x in steps if x[1] != 0xFFFF], least
    return out


def reached_levels(charge):
    """the scripts of a charge's levels; those behind its longest wait (Wishing Star's second and third) cannot be reached"""
    return [s for t, s in charge[2] if t <= charge[1]]


def charge_token(motion, charge, actions, longest=None):
    """roster.txt's charge= of the clip that waits; actions: one a level. One level only: the wait before it lets go is NT's least, and up to `longest` when he holds the button
    shortcut: an attack with levels lets go at once as Noctis' do, NT waits its least (Steel Pirouette 38 ticks); `least` is here when that is wanted"""
    _, most, levels, least = charge
    most = longest or most
    ticks = [t for t, _ in levels[1:len(actions)]] + [most] * 2
    return 'charge=%d,%d,%d,%d,%d,%d,%d,%d' % (motion, least if len(actions) == 1 else 0, *ticks[:2], most, *(actions + actions[-1:] * 2)[:3])


def forms(actions, scripts, charge, second=(0, -1)):
    """a fighter with two forms (Rinoa). actions: ecb('playerattack'), scripts: Moves.scripts, charge: charges(), second: first and last action of the second form; NT has no column for it, it
    adds 20000 to the script of a fighter in it. -> {action: (form 0 / 1, [(script, motion), ..])}, a charged one: the pose it waits in, then its levels"""
    motion, out = {s: k for s, k, _ in scripts}, {}
    for r in actions:
        number, script, held = struct.unpack_from('<3H', r)
        form = int(second[0] <= number <= second[1])
        names = [script] if script != 0xFFFF else [charge[held][0], *(x for _, x in charge[held][2])]
        names = [s + 20000 if form and s + 20000 in motion else s for s in names]
        if not set(names) <= set(motion):
            raise ValueError('action %d: no script %s' % (number, sorted(set(names) - set(motion))))
        out[number] = form, [(s, motion[s]) for s in names]
    return out


def second(script, motion):
    """NT's script of an attack in the second form: 20000 up, where that has a clip of its own. motion: {script: clip}"""
    up = script + 20000
    return up if script >= 10000 and motion.get(up, motion.get(script)) != motion.get(script) else script


# NT's projectile table magc (912 bytes a row): every value 012 has (charmod_magi.PARAMS) as lowest, highest, step. Found by the kinds of values over
# all 38 fighters. NT gives no value of 012's pull field a place
MAGC = {'emit_count': 63, 'emit_delay': 75, 'emit_interval': 87, 'lifetime': 109, 'hit_delay': 121, 'hit_time': 133, 'fwd_dist': 165, 'fwd_yaw': 177,
        'off_x': 189, 'off_y': 201, 'off_z': 213, 'shots': 227, 'first_delay': 239, 'interval': 251, 'launch_pitch': 263, 'launch_yaw': 275,
        'aim_dist': 295, 'aim_yaw': 307, 'aim_height': 319, 'tgt_dist_min': 331, 'tgt_dist_max': 343, 'tgt_height_min': 355, 'tgt_height_max': 367,
        'move_time': 385, 'speed': 397, 'speed_max': 409, 'speed_min': 421, 'accel': 433, 'accel_start': 445, 'turn_rate': 467, 'homing_start': 479,
        'homing_time': 491, 'homing_stop': 503, 'gravity': 521, 'gravity_start': 533, 'size': 545, 'size_min': 557, 'size_max': 569, 'size_rate': 581,
        'size_start': 593}
BORN, WALL, HIT, END = 43, 47, 51, 99                # the projectiles it leaves: at birth, on a wall, on a hit, at its end
ORIGIN = {**{i: i for i in range(14)}, 17: 12}       # 17: at the one it hit; 012's 12 is the foe
DIRECTION = {**{i: i for i in range(5)}, 9: 3}        # 9: of the projectile it came from too
MOTION = {0: 0, 1: 1, 2: 2, 3: 3, 4: 1, 5: 1}        # straight, homing, stands, stays at its origin; 4: homing on a point; 5: waits, then homing (homing_start says when)
SOUNDS = 713, 719                    # what it sounds like from its first tick (i32, bank * 128 + number): a burst or a mark, one that flies
PARENT = 12                                          # target: the point of the projectile it came from. 012 has none: at the foe


def thrown_sounds(rows):
    """-> {projectile: [NT's cue, ..]} heard as it leaves his hand, those of the one it leaves at its birth too. rows: ecb('magc')"""
    by = {struct.unpack_from('<h', r)[0]: r for r in rows}
    own = {n: [x for o in SOUNDS if (x := struct.unpack_from('<i', r, o)[0]) != -1] for n, r in by.items()}
    return {n: own[n] + own.get(struct.unpack_from('<h', r, BORN)[0], []) for n, r in by.items()}


LEAVES = BORN, WALL, HIT, END
COPY = 30000                                         # the first number for rows of our own, above all of NT's


def _put(r, shorts):
    b = bytearray(r)
    for o, v in shorts.items():
        struct.pack_into('<h', b, o, v)
    return bytes(b)


def marker(number):
    """a row of magc for a projectile nobody sees and that strikes nobody, there for one tick: a sign for the runtime (hitact=)"""
    r = bytearray(912)
    struct.pack_into('<3f', r, MAGC['shots'], 1, 1, 0)
    struct.pack_into('<3f', r, MAGC['lifetime'], 1, 1, 0)
    return _put(r, {0: number, 21: -1, 157: 0, 159: -1, 291: 5, 379: 2, 687: 1, 689: 1, **dict.fromkeys(LEAVES, -1)})


def goes_on(t, mark):
    """the NT timeline t whose blows throw `mark` when they hit"""
    return {**t, 'ranged': [{**e, 'op': '0x0823', 'args': [*e['args'][:2], mark]} if e['op'] == '0x0221' else e for e in t['ranged']]}


def raised_by(r, metres):
    """a row of magc whose projectile begins so much higher"""
    b = bytearray(r)
    low, high, step = struct.unpack_from('<3f', b, MAGC['off_y'])
    struct.pack_into('<3f', b, MAGC['off_y'], low + metres, high + metres, step)
    return bytes(b)


def without(rows, timelines, numbers):
    """{number: row of magc} without these projectiles and the links to them; no timeline throws them either"""
    for t in timelines.values():
        t['keyed'] = [e for e in t['keyed'] if e['op'] != '0x020F' or e['args'][0] not in numbers]
    return {n: _put(r, {o: -1 for o in LEAVES if struct.unpack_from('<h', r, o)[0] in numbers}) for n, r in rows.items() if n not in numbers}


def one_child(rows, fired):
    """NT's projectiles may leave one at their birth and another at their end, 012's have one link for both (DEATH_EMIT says when). So the one of the birth comes another way. Where it only marks the
    place, it goes first and leaves the other: whoever left X leaves the mark, and that leaves X in the same place on the same tick. Everywhere else the same event throws an unseen copy of X too (with
    what leads to X), which strikes nobody and leaves the child at its birth.
    rows: {number: row of magc}, fired: the ones the events throw -> (rows with those of ours, {fired: [copies thrown with it]}, {clone of a mark: the NT one it is})
    shortcut: a copy draws random values (launch_yaw, aim ..) of its own; no such shot of NT's has any, give the two a common seed when one does"""
    rows, also, clones = dict(rows), {}, {}
    link = lambda n, o: struct.unpack_from('<h', rows[n], o)[0]
    drawn = lambda n, k: struct.unpack_from('<3f', rows[n], MAGC[k])
    number = iter(range(COPY, 0x7FFF))

    def marks(n):
        """stands at the place of the one it came from, looking its way, from the first tick"""
        return (link(n, 157), DIRECTION.get(link(n, 163)), link(n, BORN), link(n, END), link(n, 21)) == (5, 3, -1, -1, -1) and drawn(n, 'shots')[:2] == (1, 1) \
            and not any(any(drawn(n, k)) for k in ('first_delay', 'off_x', 'off_y', 'off_z', 'fwd_dist', 'launch_pitch', 'launch_yaw', 'speed'))

    def ways(n, seen=()):
        """every way from a thrown one to n: [(projectile, the link that leads on), ..]"""
        out = [()] if n in fired else []
        for m in rows:
            if m not in seen and m != n:
                out += [(*w, (m, o)) for o in LEAVES if link(m, o) == n for w in ways(m, (*seen, n))]
        return out

    found, todo = [], list(fired)
    while todo:
        n = todo.pop(0)
        if n in rows and n not in found:
            found.append(n)
            todo += [x for o in LEAVES if (x := link(n, o)) != -1]
    for n in found:
        child = link(n, BORN)
        if child == -1 or link(n, END) == -1:
            continue
        if child not in rows:
            raise ValueError('projectile %d leaves %d, which is not in the table' % (n, child))
        if n not in fired and marks(child):
            first = next(number)
            for m in [m for m in rows if m != n]:
                if n in [link(m, o) for o in LEAVES]:
                    rows[m] = _put(rows[m], {o: first for o in LEAVES if link(m, o) == n})
            rows[first], clones[first] = _put(rows[child], {0: first, BORN: n}), child
        else:
            for way in ways(n):
                if any(o in (WALL, HIT) or o == END and link(m, 21) != -1 and not link(m, 689) for m, o in way):
                    raise ValueError('projectile %d leaves one at its birth and one at its end, and when it is born depends on a hit' % n)
                then = child
                for m, o in reversed([*way, (n, BORN)]):
                    copy = next(number)
                    rows[copy] = _put(rows[m], {0: copy, 21: -1, 689: 1, **dict.fromkeys(LEAVES, -1), o: then})
                    then = copy
                also.setdefault(way[0][0] if way else n, []).append(then)
        rows[n] = _put(rows[n], {BORN: -1})
    return rows, also, clones


def thrown_with(t, also):
    """the NT timeline t whose throws throw these too: also {projectile: [projectiles]} (one_child)"""
    if any(e['op'] == '0x0823' and e['args'][2] in also for e in t['ranged']):
        raise ValueError('a blow throws a projectile that leaves two')
    return {**t, 'keyed': [x for e in t['keyed'] for x in (e, *({**e, 'args': [c, *e['args'][1:]]} for c in (also.get(e['args'][0], ()) if e['op'] == '0x020F' else ())))]}


def projectiles(magi, rows, magic, hits, bones, aimed=None, at_foe=None):
    """NT's projectiles `magic` {NT's number: 012's} into 012's table magi (charmod_magi.Magi). rows: ecb('magc'); hits: {NT's: (012's, HP hit?)};
    bones: {NT's origin bone or weapon: 012's bone number}; aimed: as for timeline(). A weapon thrown from his hand flies at the foe (NT's
    goes where he faces, level: it passes over a lower foe). A throw at a point of its own (its child's target is that point) is replaced by the child there. at_foe: his straight shots go up and down at the foe as well, and so do these {NT's number: metres above the foe's middle} (None: none does). -> {012's number: the NT one it was made of}"""
    import charmod_magi as cm
    by = {struct.unpack_from('<H', r)[0]: r for r in rows}
    pitched = lambda r: any(struct.unpack_from('<2f', r, MAGC['launch_pitch']))
    left = {c for r in by.values() if pitched(r) for k in (BORN, WALL, HIT, END) for c in struct.unpack_from('<h', r, k)}        # by a shot that is pitched
    thrown = {}
    for number, new in (aimed or {}).items():
        child, = struct.unpack_from('<h', by[number], BORN)
        thrown[new] = child if child != -1 and struct.unpack_from('<h', by[child], 291)[0] == PARENT else number
    for number, new in [*magic.items(), *((n, new) for new, n in thrown.items())]:
        r = by[number]
        h = lambda o: struct.unpack_from('<h', r, o)[0]
        origin, motion_, target, hit_ = h(157), h(379), h(291), h(21)
        links = {k: h(k) for k in (BORN, WALL, HIT, END) if h(k) != -1}
        if origin not in ORIGIN or motion_ not in MOTION or h(163) not in DIRECTION or BORN in links and END in links or not set(links.values()) <= set(magic):
            raise ValueError('projectile %d: origin %d, motion %d, leaves %s: no known counterpart' % (number, origin, motion_, links))
        pierce = h(689) and HIT not in links              # 012 would leave the one on a hit again at every look while it touches him: it ends there instead
        if links.get(HIT, -1) == links.get(END, -2):
            del links[HIT]                                # (its end leaves the same one)
        hit_, hp = hits[hit_] if hit_ != -1 else (0xFFFF, True)
        x = cm.Record(bytes(cm.REC_SIZE))
        x.id, x.kind, x.effect, x.common_effect, x.atkp, x.atkp_reflected = new, int(hp), 0xFFFF, 0xFFFF, hit_, hit_
        for k in cm.LINKS:
            setattr(x, k, -1)
        x.link_emit, x.link_terrain, x.link_hit = (magic.get(links.get(k), -1) for k in (END if END in links else BORN, WALL, HIT))
        x.origin, x.origin_arg = ORIGIN[origin], bones[h(159)] if origin in (1, 2) else 0
        zero = lambda name: not any(struct.unpack_from('<2f', r, MAGC[name]))
        aims = at_foe is not None and origin == 0 and (h(163) == 2 or number in at_foe) and hit_ != 0xFFFF and not zero('speed') and zero('launch_pitch') and zero('launch_yaw')
        x.direction, x.orient, x.motion = 1 if new in thrown else 4 if target == PARENT and not motion_ or aims or (origin, h(163)) == (1, 2) else 2 if h(163) == 0 and number in left and pitched(r) else DIRECTION[h(163)], h(225), MOTION[motion_]
        x.hit_radius, x.hit_length, x.bounce_speed, x.ai_tags = *struct.unpack_from('<2f', r, 31), 1.0, b'\xff' * 4
        x.flags = cm.FLAG['NO_VISUALS'] | cm.FLAG['NO_TERRAIN'] * (h(687) and WALL not in links) | cm.FLAG['PIERCE'] * bool(pierce) | cm.FLAG['DEATH_EMIT'] * (END in links)
        for name in cm.PARAMS:
            at = MAGC.get(name)
            low, high, step = struct.unpack_from('<3f', r, at) if at else (0.0, 0.0, 0.0)
            if aims and name == 'off_z':                      # from where he stands, not from in front of him: he would shoot back at a foe nearer than that
                low = high = 0.0
            elif aims and name == 'lifetime':
                low, high = (v + round(struct.unpack_from('<f', r, MAGC['off_z'])[0] / struct.unpack_from('<f', r, MAGC['speed'])[0]) for v in (low, high))
            elif aims and name == 'aim_height':
                low = high = at_foe.get(number, 0.0)
            magi.set_param(x, name, lo=low, hi=high, step=step)
        magi.insert(x)
    return {**{new: number for number, new in magic.items()}, **thrown}


def box(*sides):
    """spheres (centres, cm, and their radius) for a box: everything in it is within 10 cm of one, and none reaches out further than 10
    shortcut: NT's three numbers are read as whole sides and the box as standing like him; no attack of Rinoa's uses hers, look at a film when one of another fighter's does"""
    inset = min(25.0, min(sides) / 2)
    rows = [[0.0] if (way := s / 2 - inset) <= 0 else [way * (2 * i / n - 1) for i in range(n + 1)] for s in sides for n in [max(1, -int(-(s - 2 * inset) // (2 * inset)))]]
    return [(x, y, z) for x in rows[0] for y in rows[1] for z in rows[2]], inset + 10


def volumes(own, nt, groups, bones):
    """012's hit volumes (section 5) with NT's of `groups` {NT's: 012's new number} behind them. bones: 012's bone names"""
    n, = struct.unpack_from('<I', own, 8)
    taken = {struct.unpack_from('<I', own, 16 + 32 * i)[0] for i in range(n)}
    if taken & set(groups.values()):
        raise ValueError('volume groups 012 has already: %s' % sorted(taken & set(groups.values())))
    new = b''
    for group, kind, shape, bone, x, y, z, *_, r1, r2, r3 in nt:
        if group not in groups:
            continue
        if shape not in (0, 1, 2) or bone not in BONES:
            raise ValueError('volume group %d: shape %d on NT bone %d has no known counterpart' % (group, shape, bone))
        b, y = BONES[bone], y + HIPS.get(bone, 0)
        at = [(0.0, 0.0, 0.0)]
        if shape == 2:                                    # a box
            at, r1 = box(r1, r2, r3)
            r2 = r1
        elif shape:                                         # an upright column, radius r1 and r2 high; 012 has spheres only: a stack of them
            n_ = max(2, -(-(r2 - 2 * r1) // r1) + 1)
            at, r2 = [(0.0, (r2 / 2 - r1) * (2 * i / (n_ - 1) - 1), 0.0) for i in range(int(n_))], r1
        for dx, dy, dz in at:
            new += struct.pack('<IBBH6f', groups[group], kind, 3, b if isinstance(b, int) else bones.index(b), (x + dx) / 100, (y + dy) / 100, (z + dz) / 100, 0, r1 / 100, r2 / 100)
    return own[:8] + struct.pack('<2I', n + len(new) // 32, *struct.unpack_from('<I', own, 12)) + own[16:16 + 32 * n] + new


def lift(t, clip, stand):
    """how far (cm) a clip has to go up for 012: NT's clips for the air have the hips at the origin, 012's always the feet. t: the clip's timeline, stand: the clip he stands in"""
    height = lambda c: float(c._value(*c.bones[1]['pos'], 0)[1])
    floor = any(e['op'] == '0x0005' and e['start'] == 0 for e in t['ranged'])
    return height(stand) if not floor and height(clip) < 0.3 * height(stand) else 0.0       # (checked on twelve fighters; the lower ones with a floor crouch or lie)


BACK = -50                                                # cm: a clip that ends further behind its start takes him along (Noctis springs 2 m back after Shooting Star)


SOLE, RISE = 0.02, 0.06                                   # m: how high the lowest of `BODY` stands over the floor; how fast (a frame) he is raised before a pose that goes under it
BODY = 'l_foot', 'r_foot', 'l_toe', 'r_toe', 'l_tibia', 'r_tibia', 'hip', 'head', 'l_hand', 'r_hand'


def raised(low):
    """how far (m) each frame has to go up so that nothing of him is under the floor. low: the lowest point of each. NT's clips for the air swing below the height he starts at (Warp-strike's blow 66 cm);
    012's stay over the fighter's place, which is the floor when his foe stands on it"""
    import numpy as np
    need = np.where(np.asarray(low) < -0.03, SOLE - np.asarray(low), 0.0)
    f = np.arange(len(need))
    return np.maximum(0.0, (need[None] - RISE * np.abs(f[:, None] - f[None])).max(1))


def aim(t, start, end, rate):
    """the fighter of the timeline `t` turns to the foe in these ticks too, `rate` degrees a tick"""
    t['ranged'].append({'start': start, 'end': end, 'op': '0x0402', 'args': [rate, 0, 1, 0]})


def keep_down(t):
    """our timeline t of a move that never leaves the floor in 012: it stays a move on the floor to the end. (In the air at its end he goes into the game's fall, and never lands: he stands on the floor already)"""
    t['ranged'] = [{'start': 0, 'end': 65535, 'op': '0x0015', 'args': []}] + [e for e in t['ranged'] if e['op'] not in ('0x0015', '0x000A')]


class Walked:
    """an NT clip (60 frames a second) as one of 30 for scenes.Retarget, without its way over the ground. walk: that way, cm, a row a frame; up: cm (lift)"""

    def __init__(self, clip, up=0.0):
        import numpy as np
        self.clip, self.rate = clip, 30.0
        self.frames, self.bones = (clip.frames + 1) // 2, clip.bones
        self.hips = clip.bones[1]['pos']
        at = np.array([self._raw(*self.hips, f) for f in range(self.frames)])
        self.walk = np.zeros((self.frames, 3))
        end = at[-1, 2]                                                                       # (the sway stays in the body)
        self.walk[:, 2] = np.clip(np.minimum.accumulate(at[:, 2]), end, 0) if end < BACK else np.clip(np.maximum.accumulate(at[:, 2]), 0, max(end, 0))
        self.up = np.tile([0.0, up, 0.0], (self.frames, 1))

    def _raw(self, keys, coef, f):
        return self.clip._value(keys, coef, f * self.clip.rate / 30)

    def _value(self, keys, coef, f):
        v = self._raw(keys, coef, f)
        return v - self.walk[min(int(f), self.frames - 1)] + self.up[min(int(f), self.frames - 1)] if coef is self.hips[1] else v


def cuts(pieces):
    """[(clip, from, to)] -> [(the tick it begins at, piece)]"""
    at, out = 0, []
    for p in pieces:
        out.append((at, p))
        at += p[2] - p[1]
    return out


def clips(nt, f):
    """a fighter's NT clips {name: clip} in NT's order, behind them the ones spliced for his `own` moves (fighters.py)"""
    from . import g2a, poses
    pack = nt.read('character/p_%s/p_%s_mot_00.gapk' % (f['nt'], f['nt']))
    all_ = [a for _, a in g2a.gapk(pack)]
    out = dict(zip(poses.clip_names(pack), all_))
    for x in f.get('own', ()):
        if x['clip'] != len(out) or x['name'] in out:
            raise ValueError('own clip %s must be number %d' % (x['name'], len(out)))
        out[x['name']] = Spliced(all_, x['splice'])
    return out


class Spliced:
    """pieces [(clip, from, to)] of NT clips one after the other as one clip on the spot (a piece's way over the ground is left out: the move itself carries him), each blending in from the one before"""
    BLEND = 8

    def __init__(self, clips, pieces):
        import numpy as np
        self.rate, self.cuts = 60.0, [(at, clips[k], a) for at, (k, a, _) in cuts(pieces)]
        self.frames = sum(b - a for _, a, b in pieces)
        self.bones = {b: {kind: ((b, kind),) * 2 for kind in ch} for b, ch in self.cuts[0][1].bones.items()}
        self.way = {}
        for _, c, _ in self.cuts:
            z = np.array([c._value(*c.bones[1]['pos'], t)[2] for t in range(c.frames)])
            self.way[id(c)] = np.minimum.accumulate(z) if z[-1] < BACK else np.maximum.accumulate(z)

    def _piece(self, i, bone, kind, f):
        import numpy as np
        at, c, a = self.cuts[i]
        t = min(max(f - at + a, 0), c.frames - 1)
        v = np.array(c._value(*c.bones[bone][kind], t))
        return v - (0, 0, self.way[id(c)][int(t)]) if (bone, kind) == (1, 'pos') else v

    def _value(self, key, _, f):
        from scipy.spatial.transform import Rotation as R
        i = max(k for k, c in enumerate(self.cuts) if c[0] <= f or not k)
        new, w = self._piece(i, *key, f), (f - self.cuts[i][0] + 1) / (self.BLEND + 1)
        if not i or w >= 1:
            return new
        old = self._piece(i - 1, *key, f)
        if key[1] != 'rot':
            return old + (new - old) * w
        old = R.from_rotvec(old)
        return (old * R.from_rotvec((old.inv() * R.from_rotvec(new)).as_rotvec() * w)).as_rotvec()


class Timed:
    """an NT clip whose blow lands at tick `to` instead of `hit`, `ticks` long: for a 012 motion that keeps its events, which also move him (motion leaves the clip's way out)"""

    def __init__(self, clip, hit, to, ticks):
        self.clip, self.hit, self.to = clip, hit, to
        self.frames, self.rate, self.bones = ticks, 60.0, clip.bones

    def when(self, tick):
        """a tick of the clip -> here"""
        return round(tick * self.to / self.hit) if tick < self.hit else tick - self.hit + self.to

    def _value(self, keys, coef, f):
        return self.clip._value(keys, coef, min(f * self.hit / self.to if f < self.to else f - self.to + self.hit, self.clip.frames - 1))


def steer(t, motion, clip, k):
    """the way of a clip that NT turns to the foe and ends short of him (`1007` in the air, `0C08` on the floor: {longest, .., stop ..}) -> roster.txt's warp= token (with a warpreach= if he
    strikes on the way: he is there when the blow falls, not at the clip's end), or None (also if his last blow is over by then). k: metres a cm"""
    blows = sorted(e['start'] // 2 for e in t['ranged'] if e['op'] in ('0x0221', '0x0823'))
    for e in t['keyed']:
        air = e['op'] == '0x1007'
        if air or e['op'] == '0x0C08':
            stop, walk = e['args'][4 if air else 3], Walked(clip).walk[:, 2] * k
            at = lambda f: walk[min(f, len(walk) - 1)]
            first = e['frame'] // 2
            way = at(len(walk)) - at(first)
            if way > 0.1 and (not blows or blows[-1] > first):
                there = at(next((f for f in blows if f > first), len(walk))) - at(first)
                there = there if 0.1 < there < way else way
                return 'warp=%d,%.3f,%g,%d,%d' % (motion, there, stop['f'] if isinstance(stop, dict) else stop, -2 if air else -1, e['frame']) + (' warpreach=%d,%.3f' % (motion, way) if there < way else '')


def last_blow(t):
    """the tick at which the last blow of an NT timeline is over, or its last throw is on its way; 0: neither"""
    ends = [_window(e['start'], e['end'])['end'] for e in t['ranged'] if e['op'] in ('0x0221', '0x0823') and e['end'] < 1000]
    return max(ends or [e['frame'] + 10 for e in t['keyed'] if e['op'] == '0x020F'] or [0])


def motion(r, clip, like, up=0.0):
    """NT's clip on r's body (scenes.Retarget) in the place of 012's motion `like`, its way over the ground in `trans_include` as 012 has it"""
    import numpy as np
    from dfx.motion_encode import build_motion
    from . import motion as motion_, scenes
    c = Walked(clip, up)
    r._cape = r._braid = r._dress = lambda *a, **k: None                   # the cloth stays the game's
    build = lambda: r.body(like.name, [c], [c.frames], 0, like, float(c.frames - 1))
    m = build()
    W = motion_.poses(r.ch, m, np.arange(c.frames, dtype=float))
    if (up := raised(W[:, [r.names[x] for x in BODY if x in r.names], 1, 3].min(1))).any():
        c.up[:, 1] += up / r.k
        m = build()
    if isinstance(clip, Timed):                                           # (the step stays `like`'s)
        return scenes.fine(m) or m
    step = r.names['trans_include']
    way = build_motion('w', np.arange(c.frames), {step: (c.walk * r.k, np.tile([0, 0, 0, 1.0], (c.frames, 1)), np.ones((c.frames, 3)))}, tol_t=1e-3)
    m.bindings = [b for b in m.bindings if b.bone != step]
    for b in way.bindings:
        m.fcurves.append(way.fcurves[b.fcurve])
        m.fcurves[-1].name = 'fcurve-%d' % (len(m.fcurves) - 1)
        m.bindings.append(type(b)(step, b.command, b.index, len(m.fcurves) - 1))
    m.bindings.sort(key=lambda b: b.bone)
    return scenes.fine(m) or m


def main(nt_dir, codes):
    from .archive import NTArchive
    from .poses import clip_names
    nt = NTArchive(nt_dir)
    for code in codes:
        m = Moves.of(nt, code)
        names = clip_names(nt.read('character/p_%s/p_%s_mot_00.gapk' % (code, code)))
        by = {}
        for s, k, _ in m.scripts:
            by.setdefault(k, []).append(s)
        lost, all_ = {}, 0
        for k, t in sorted(m.timelines.items()):
            if not any(10000 <= x < 20000 for x in by.get(k, ())):          # 20000 and up: a second form (Rinoa's)
                continue
            _, left = timeline(t, k)
            all_ += len(t['ranged']) + len(t['keyed'])
            for op, n in left.items():
                lost[op] = lost.get(op, 0) + n
            hits = [(e['start'], e['end'], e['args']) for e in t['ranged'] if e['op'] == '0x0221']
            print('%s %-6s scripts %s: %s' % (code, names[k] if k < len(names) else k, by[k], '; '.join(
                '%d-%s hit %d (power %g) group %d' % (a, b if b < 65535 else 'end', x[0], m.hits.get(x[0], {'power': 0})['power'], x[1]) for a, b, x in hits) or 'no hit of its own'))
        print('%s: %d hits, %d events in attacks, %d without a counterpart: %s' % (code, len(m.hits), all_, sum(lost.values()), ' '.join(
            '%s%04X:%d' % ('' if r else 'k', op, n) for (r, op), n in sorted(lost.items(), key=lambda x: -x[1])[:12])))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
