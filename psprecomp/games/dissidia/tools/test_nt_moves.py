"""python3 tools/test_nt_moves.py - NT's moves in 012's layout (ntmod/moves.py), on made-up data"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ntmod import moves as M


def raises(f, *a):
    try:
        f(*a)
    except ValueError:
        return True
    return False


f = lambda v: {'f': v}
rng = lambda start, end, op, *args: {'start': start, 'end': end, 'op': op, 'args': list(args)}

# files
body = [b'seven', b'eight..']
at = 16 + 20 * 2
entries = b''.join(struct.pack('<I4sIII', k, b'p_xx', at + (0 if k == 7 else len(body[0])), 0, len(b)) for k, b in zip((7, 8), body))
assert M.arc(b'ARC\x01' + struct.pack('<I8x', 2) + entries + b''.join(body)) == {7: body[0], 8: body[1]}
assert raises(M.arc, b'MAGI' + bytes(40))
table = b'ecb\0' + struct.pack('<5I8x', 2, 3, 4, 0, 0) + b'aaaabbbbcccc'
assert M.ecb(table) == [b'aaaa', b'bbbb', b'cccc'] and raises(M.ecb, table[:-1]) and raises(M.ecb, b'xyz\0' + table[4:])

# 012 looks every 2 ticks: an even window of 4 or more around NT's
assert [tuple(M._window(a, b).values()) for a, b in ((14, 16), (17, 18), (16, 19), (10, 21), (6, 65535))] == [(14, 18), (16, 20), (16, 20), (10, 22), (6, 65535)]

# events: renumbered, the dash's values in their own places, what is unknown is told
dash = [f(0.65), f(5.0), 0, 0, f(1.5), f(5.0), f(10.0), 0, 0, 0, 0]
t = {'motion': 40, 'ranged': [rng(0, 65535, '0x0005'), rng(14, 16, '0x0221', 15001, 55), rng(0, 9, '0x013A', 16), rng(3, 5, '0x0221', 9, 55)],
     'keyed': [{'frame': 10, 'op': '0x0B06', 'args': dash}, {'frame': 2, 'op': '0x082F', 'args': []}]}
got, left = M.timeline(t, 45, {15001: 0x7001}, {55: 100})
assert got == {'motion': 45, 'ranged': [rng(0, 65535, '0x0015'), rng(14, 18, '0x0200', 0x7001, 100)], 'keyed': [{'frame': 10, 'op': '0x0925', 'args': [*dash[:3], f(1.4), *dash[4:9]]}]}      # (ends before the foe, not in him)
assert left == {(True, 0x013A): 1, (True, 0x0221): 1, (False, 0x082F): 1}
chain, _ = M.timeline({'motion': 1, 'ranged': [rng(16, 20, '0x0221', 5, 1), rng(13, 33, '0x0024')], 'keyed': []}, 2, {5: 0x7001}, {1: 100})
assert chain['ranged'][1] == rng(13, 20 + M.CHAIN_AFTER, '0x0101', 0)      # the next press is taken as long as 012 takes it
chain, _ = M.timeline({'motion': 1, 'ranged': [rng(13, 33, '0x0024')], 'keyed': [{'frame': 30, 'op': '0x020F', 'args': [7, 0]}]}, 2, magic={7: 4000})
assert M.shoots(chain) and chain['ranged'] == [rng(31, 30 + M.CHAIN_AFTER, '0x0101', 0)]      # a shot leaves before the next step cuts it off
assert not M.shoots({'ranged': [rng(0, 4, '0x0200', 1, 1)], 'keyed': chain['keyed']}) and not M.shoots({'ranged': [], 'keyed': []})
look, _ = M.timeline({'motion': 1, 'ranged': [], 'keyed': [{'frame': a, 'op': '0x0231', 'args': b} for a, b in ((0, [0, 9]), (9, [3, 11]), (20, [1, 25]), (45, [0, 25]))]}, 2, faces={1: (2, 7), 3: (2, 5)})
assert look['ranged'] == [rng(14, 32, '0x0214', *a) for a in ((0, 2), (1, 2), (2, 5))] + [rng(32, 57, '0x0214', *a) for a in ((0, 2), (1, 2), (2, 7))]      # teeth set, then the shout

# may dodge, then may act; a hit window that fires; a homing dash; the warp; what is switched off
t = {'motion': 40, 'ranged': [rng(41, 65535, '0x080D', 0, 0, 1, 0, 1, 0, 0, 1), rng(81, 65535, '0x080D', 1, 1, 1, 1, 1, 1, 0, 1), rng(5, 9, '0x080D', *[0] * 8),
                              {**rng(16, 19, '0x0221', 15001, 55), 'pad': 1}, {**rng(16, 19, '0x0823', 15001, 55, 15018, 0, 0, 0, 0, 0), 'pad': 2},
                              {**rng(16, 19, '0x0221', 15001, 55), 'pad': 16}, rng(0, 11, '0x0409', 10., .01, 0, 1)],
     'keyed': [{'frame': 0, 'op': '0x1305', 'args': list(range(19))}, {'frame': 3, 'op': '0x0A09', 'args': list(range(11))}, {'frame': 4, 'op': '0x020F', 'args': [15018, 0]},
               {'frame': 5, 'op': '0x020F', 'args': [15019, 0]}]}
got, left = M.timeline(t, 45, {15001: 0x7001}, {55: 100}, magic={15018: 3000}, sets=True)
assert got['ranged'] == [rng(41, 65535, '0x0028'), rng(81, 65535, '0x041E', 0, 0, 0, 0), {**rng(16, 20, '0x0200', 0x7001, 100), 'pad': 0x100},
                         {**rng(16, 20, '0x0743', 0x7001, 100, 3000, 0, 0, 0, 0), 'pad': 0x200}, rng(0, 11, '0x0518', 10., .01, 0, 1, 0)]
assert got['keyed'] == [{'frame': 0, 'op': '0x0D10', 'args': list(range(13))}, {'frame': 3, 'op': '0x0840', 'args': list(range(8))}, {'frame': 4, 'op': '0x0204', 'args': [3000, 0]}]
assert left == {(True, 0x080D): 1, (False, 0x020F): 1}
got, _ = M.timeline(t, 45, {15001: 0x7001}, {55: 100}, magic={15018: 3000}, phase=2)
assert [e['op'] for e in got['ranged']] == ['0x0028', '0x041E', '0x0743', '0x0518'] and not any('pad' in e for e in got['ranged'])
got, _ = M.timeline(t, 45, {15001: 0x7001}, {55: 100}, magic={15018: 3000}, phase=None)
assert [e.get('pad') for e in got['ranged']] == [None, None, 1, 2, None]

# a clip on 012's time: its blow (tick 40) at 012's (24), its own speed after that, still at its end
class Clip:
    frames, bones = 60, {}
    _value = staticmethod(lambda keys, coef, at: at)


c = M.Timed(Clip, 40, 24, 89)
assert [c._value(0, 0, x) for x in (0, 12, 24, 30, 88)] == [0, 20, 40, 46, 59]
assert [c.when(x) for x in (0, 20, 40, 46)] == [0, 12, 24, 30]

# sounds: his own banks are the pair of ids next to each other; a step becomes 012's step, a volume or a pitch a slot
from ntmod import move_sounds as S
F = lambda v: {'f': v}
k = lambda op, frame, *a: {'frame': frame, 'op': op, 'args': list(a)}
t = {'motion': 1, 'ranged': [], 'keyed': [k('0x082F', 0, 694, 0, 100 << 16 | 3, 0, 2, 22, S.STEP, F(0.0)), k('0x082F', 4, 694, 0, 100 << 16 | 3, 0, 2, 22, S.STEP, F(-.25)),
     k('0x082F', 5, S.STEP, 1, 70 << 16 | 23, 0, 0, 8, S.STEP, F(0.0)), k('0x082F', 6, 31, 0, 50 << 16 | 48, 0, 2, 1, S.STEP, F(0.0)),
     k('0x082F', 9, 695, 0, 100 << 16 | 21, 0, 2, 1, S.STEP, F(0.0)),
     k('0x032E', 0, 51, 0, 1), k('0x102C', 7, 16, *[S.STEP] * 3, 1, 0x46FF06, 0xFF38, 0x7D007D, 0x7D, 0, 0x27100000, S.STEP, S.STEP, 0, 0, 2)]}
s = S.Sounds([t], 'fit100', (22000, [70, 71, 72]), (22100, range(60, 100)))
assert (s.effects, s.voices) == (694, 695)
got, left = M.timeline(t, 1, {}, {}, sounds=s)
assert [(e['op'], e['args'][0]) for e in got['keyed']] == [('0x0303', 2200070), ('0x0303', 2200071), ('0x060F', 1), ('0x0303', 2200072), ('0x0315', 2210060)]
assert s.slots == {(694, 3, 100, 0): 70, (694, 3, 100, -3): 71, (31, 48, 50, 0): 72} and left == {(False, 0x032E): 1, (False, 0x102C): 1}
end, show = M.shown(t, [None, 'e_a', 'e_b'])
assert end == {'frame': 0, 'only': 0, 'name': 'e_a', 'begun': 51}
assert (show['name'], show['bone'], show['at'], show['size'], show['turn']) == ('e_b', 16, (-250, 70, -200), (125, 125, 125), (0, 0, 0, 1))

# the bank: a clip of 012's own whose slot goes is kept for the slot that shares it; both pitches of the sound share one clip
import voice_bank as V
import numpy as np
import struct
raw = lambda at, size, rate=18000: bytearray(struct.pack('<IIIHB17x', 0, at, size, rate, 50))
clip = V.encode_vag([int(3000 * np.sin(i / 5)) for i in range(2800)])
retail = V.Bank(b'SSCF' + bytes(28), [{'raw': raw(0, len(clip)), 'kind': 'data', 'owner': None, 'blob': clip}, {'raw': raw(0, len(clip)), 'kind': 'alias', 'owner': 0, 'blob': None}]).to_bytes()
s = S.Sounds([t], 'fit100', (22000, [0, 2, 3]), (22100, range(9)))
M.timeline(t, 1, {}, {}, sounds=s)
S.varies = lambda bank, n: 2 * (n == 48)
S.mixed = lambda bank, n, wait, take=0: 4000 * np.sin(np.arange(9000) / 9)
got = V.Bank.parse(s.bank(retail, type('NT', (), {'read': lambda self, path: b''})()))
assert [e['kind'] for e in got.entries] == ['data', 'data', 'alias', 'data'] and got.entries[1]['blob'] == clip and got.rate(2) == 15136 and got.volume(3) == 50 and [got.entries[i]['raw'][0x19] for i in (0, 2, 3)] == [0, 0, S.VARIES]

# an effect's sound whose slot an attack took moves behind the bank, and keeps its clip
s.moved = {0: 6}
got = V.Bank.parse(s.bank(retail, type('NT', (), {'read': lambda self, path: b''})()))
assert got.entries[0]['blob'] != clip and {got.entries[i]['blob'] for i in (1, 6) if got.entries[i]['kind'] == 'data'} == {clip} and {got.entries[i]['owner'] for i in (1, 6)} <= {None, 1, 6}

# what is thrown is heard as it leaves his hand, with what it leaves at its birth; an effect's sound whose slot went and the hits' own are behind the bank
magc = [bytearray(912) for _ in range(2)]
for i, (r, born, cue) in enumerate(zip(magc, (1, -1), (-1, 694 * 128 + 33))):
    struct.pack_into('<h', r, 0, i), struct.pack_into('<h', r, M.BORN, born), struct.pack_into('<i', r, 713, -1), struct.pack_into('<i', r, 719, cue)
assert M.thrown_sounds(magc) == {0: [694 * 128 + 33], 1: [694 * 128 + 33]}
s = S.Sounds([t], 'fit100', (22000, [0, 2, 3]), (22100, range(9)), {0: [694 * 128 + 33]})
got, _ = M.timeline({'motion': 1, 'ranged': [], 'keyed': [k('0x020F', 12, 0)]}, 1, {}, {}, magic={0: 3000}, sounds=s)
assert [(e['frame'], e['op'], e['args'][0]) for e in got['keyed']] == [(12, '0x0303', 2200000), (12, '0x0204', 3000)]

# a line with three recordings: three slots one behind the other, one event that names the first and how many
S.takes = lambda bank, n: 3
s = S.Sounds([t], 'fit100', (22000, [70]), (22100, range(60, 100)), spoken=b'x')
assert s.event(0x082F, k('0x082F', 9, 695, 0, 100 << 16 | 21, 0, 2, 1, S.STEP, F(0.0))) == (0x0243, [2210060, 3])
assert s.lines == {(695, 21 + i * S.TAKE, 100, 0): 60 + i for i in range(3)}

# a line with few recordings picks from others too, in slots of its own; the lines the game itself calls get all of theirs
s = S.Sounds([t], 'fit100', (22000, [70]), (22100, range(60, 100)), spoken=b'x', mix={21: (21, 22)})
assert s.event(0x082F, k('0x082F', 9, 695, 0, 100 << 16 | 21, 0, 2, 1, S.STEP, F(0.0))) == (0x0243, [2210060, 6])
assert s.says({0: 5, 38: 71, 40: 5}, {38: (44, 35)}) == ['says=0/40,66,3', 'says=38,69,6'] and list(s.lines.values()) == [*range(60, 75)]
S.takes = lambda bank, n: 1
assert s.says({7: 6}, {}) == []

# projectiles: a thrown sword that leaves a marker where it ends, and one aimed at the point of another
def row(number, hit=-1, links={}, params={}, **at):
    r = bytearray(912)
    struct.pack_into('<h', r, 21, hit)
    for k in (M.BORN, M.WALL, M.HIT, M.END):
        struct.pack_into('<h', r, k, links.get(k, -1))
    for k, v in {**{'a0': number}, **at}.items():
        struct.pack_into('<h', r, int(k[1:]), v)
    for k, v in params.items():
        struct.pack_into('<3f', r, M.MAGC[k], v, v, 0)
    struct.pack_into('<2f', r, 31, 0.75, 0.5)
    return bytes(r)


import charmod_magi as cm
rows = [row(1, 7, {M.HIT: 2, M.END: 2}, {'speed': 1.5, 'lifetime': 8}, a157=1, a159=1, a163=2, a225=1, a291=5, a379=1),
        row(2, a157=5, a379=2, a687=1, a689=1), row(3, a157=4, a291=M.PARENT, a163=2), row(4, a157=23)]
m = cm.Magi(pool_bits=[0])
M.projectiles(m, rows, {1: 3001, 2: 3000, 3: 3002}, {7: (0x7001, True)}, {1: 49})
m = cm.Magi.from_bytes(m.to_bytes())
mark, sword, aimed = m.records
assert (mark.id, sword.id, sword.atkp, sword.kind, sword.origin, sword.origin_arg, sword.motion) == (3000, 3001, 0x7001, 1, 1, 49, 1)
assert (sword.link_hit, sword.link_emit, sword.link_terrain) == (-1, 3000, -1) and sword.flag_names() == ['DEATH_EMIT', 'NO_VISUALS']
assert m.param(sword, 'speed') == (1.5, 1.5, 0) and m.param(sword, 'lifetime')[0] == 8 and (sword.hit_radius, sword.hit_length) == (0.75, 0.5)
assert (mark.atkp, mark.motion, mark.origin) == (0xFFFF, 2, 5) and mark.flag_names() == ['PIERCE', 'NO_TERRAIN', 'NO_VISUALS']
m = cm.Magi(pool_bits=[0])
M.projectiles(m, [row(1, links={M.HIT: 2}, a689=1), rows[1]], {1: 3001, 2: 3000}, {}, {})
assert m.records[1].link_hit == 3000 and 'PIERCE' not in m.records[1].flag_names()      # one child for one hit
assert (aimed.direction, aimed.target) == (4, 0)

# thrown where the stick points: the copy flies where he faces; of a throw at a point of its own (5) it is the one thrown (3), without the point
m = cm.Magi(pool_bits=[0])
M.projectiles(m, [*rows[:3], row(5, links={M.BORN: 3}, a157=4, a379=2)], {1: 3001, 2: 3000, 3: 3002, 5: 3003}, {7: (0x7001, True)}, {1: 49}, {1: 3010, 5: 3011})
sword, dagger = m.records[-2:]
assert (sword.id, sword.direction, sword.atkp, sword.link_emit) == (3010, 1, 0x7001, 3000) and (dagger.id, dagger.direction, dagger.motion, dagger.link_emit) == (3011, 1, 0, -1)
got, _ = M.timeline({'motion': 1, 'ranged': [], 'keyed': [k('0x020F', 5, 5, 0), k('0x020F', 9, 2, 0)]}, 1, magic={2: 3000, 5: 3003}, aimed={5: 3011})
assert [(e['op'], e['args']) for e in got['keyed']] == [('0x0241', [3003, 3011]), ('0x0204', [3000, 0])]
assert raises(M.projectiles, cm.Magi(pool_bits=[0]), rows, {4: 3003}, {}, {}) and raises(M.projectiles, cm.Magi(pool_bits=[0]), rows, {1: 3001}, {7: (1, True)}, {1: 49})

# a direction of the one it came from that 012 writes otherwise (Angelo springs off the wall he struck)
m = cm.Magi(pool_bits=[0])
M.projectiles(m, [row(1, a157=5, a163=9)], {1: 3001}, {}, {})
assert m.records[0].direction == 3 and raises(M.projectiles, m, [row(1, a163=8)], {1: 3002}, {}, {})

# left by a shot that itself is pitched, one with a pitch of its own flies at that angle (012 adds the parent's to it: Holy's lights flew level)
m = cm.Magi(pool_bits=[0])
M.projectiles(m, [row(1, links={M.BORN: 2}, params={'launch_pitch': 90}), row(2, links={M.BORN: 3}, params={'launch_pitch': 90}), row(3)], {1: 3001, 2: 3002, 3: 3003}, {}, {})
assert [x.direction for x in m.records] == [0, 2, 0]

# a shot that flies where he looks goes up and down at the foe too (012's way of it is level), from where he stands and as far; one of a fan keeps its own angle, and what only stands there its place
for at_foe, ways, life in (({}, [4, 2, 2, 1], 38), ({4: 1.0}, [4, 2, 2, 4], 38), (None, [2, 2, 2, 1], 36)):
    m = cm.Magi(pool_bits=[0])
    M.projectiles(m, [row(n, 7, params={'lifetime': 36, 'off_z': 1.6, **p}, a163=1 if n == 4 else 2, a379=1) for n, p in ((1, {'speed': .8}), (2, {'speed': .8, 'launch_yaw': -15}), (3, {}), (4, {'speed': .8}))],
                  {1: 3001, 2: 3002, 3: 3003, 4: 3004}, {7: (0x7001, False)}, {}, at_foe=at_foe)
    assert [x.direction for x in m.records] == ways and m.param(m.records[0], 'lifetime')[0] == life and bool(m.param(m.records[0], 'off_z')[0]) == (at_foe is None) and m.param(m.records[3], 'aim_height')[0] == (at_foe or {}).get(4, 0)


def leaves(rows, fired, also):
    """every projectile a throw brings about, as 012 would: one child at birth or at the end, never both -> {NT's number: how often}. A clone counts as the one it stands for"""
    link, seen = lambda n, o: struct.unpack_from('<h', rows[n], o)[0], {}
    todo = [x for f_ in fired for x in (f_, *also.get(f_, ()))]
    while todo:
        n = todo.pop()
        seen[n] = seen.get(n, 0) + 1
        assert -1 in (link(n, M.BORN), link(n, M.END)), n
        todo += [c for o in (M.BORN, M.END) if (c := link(n, o)) != -1]
    return seen


# 012 leaves one projectile, at the birth or at the end; NT both. The birth's is left by an unseen copy thrown on the same tick ..
by = lambda *r: {struct.unpack_from('<h', x)[0]: x for x in r}
rows = by(row(1, 7, {M.BORN: 2, M.END: 3}, a689=1), row(2), row(3))
new, also, stand = M.one_child(rows, [1])
(copy, ), = also.values()
seen = leaves(new, [1], also)
assert list(also) == [1] and not stand and {n: seen[n] for n in (1, 2, 3)} == {1: 1, 2: 1, 3: 1}
at_ = lambda r, o: struct.unpack_from('<h', r, o)[0]
assert [at_(new[1], o) for o in (M.BORN, M.END, 21)] == [-1, 3, 7] and [at_(new[copy], o) for o in (M.BORN, M.END, 21)] == [2, -1, -1]          # (the copy strikes nobody)
assert M.BORN and rows[1] != new[1] and M.one_child(by(row(1, links={M.BORN: 2}), row(2)), [1])[1:] == ({}, {})
# .. of a projectile further down the chain the whole way is copied
new, also, stand = M.one_child(by(row(1, links={M.BORN: 2}), row(2, 7, {M.BORN: 3, M.END: 4}), row(3, 7, {M.END: 4}), row(4)), [1])
seen = leaves(new, [1], also)
assert {n: seen[n] for n in (1, 2, 3, 4)} == {1: 1, 2: 1, 3: 1, 4: 2} and len(also[1]) == 1
# .. and a child that only marks the place goes before the other one: right even when what leaves it ends early
mark = lambda n, **at: row(n, params={'shots': 1}, a157=5, a163=3, a379=2, **at)
new, also, stand = M.one_child(by(row(1, 7, {M.END: 2, M.WALL: 2}), row(2, links={M.BORN: 3, M.END: 4}, a157=5), mark(3), row(4)), [1])
(first, like), = stand.items()
assert not also and like == 3 and at_(new[1], M.END) == at_(new[1], M.WALL) == first and at_(new[first], M.BORN) == 2 and at_(new[2], M.END) == 4
assert raises(M.one_child, by(row(1, 7, {M.HIT: 2}), row(2, links={M.BORN: 3, M.END: 4}), row(3, 7), row(4)), [1])          # when it hits nobody can say beforehand
t = {'motion': 1, 'ranged': [], 'keyed': [k('0x020F', 5, 1, 0), k('0x020F', 9, 2, 0)]}
got = M.thrown_with(t, {1: [30000]})
assert [(e['frame'], e['args'][0]) for e in got['keyed']] == [(5, 1), (5, 30000), (9, 2)] and len(t['keyed']) == 2
assert raises(M.thrown_with, {'ranged': [rng(1, 2, '0x0823', 1, 1, 1)], 'keyed': []}, {1: [30000]})
# left out: nobody throws it, nobody leaves it
rows, t = {**by(row(1, links={M.END: 2}), row(2))}, {7: {'motion': 7, 'ranged': [], 'keyed': [k('0x020F', 0, 2, 0), k('0x020F', 0, 1, 0)]}}
new = M.without(rows, t, (2,))
assert list(new) == [1] and at_(new[1], M.END) == -1 and [e['args'][0] for e in t[7]['keyed']] == [1]
# a blow that starts the next step when it lands
t = M.goes_on({'motion': 1, 'ranged': [rng(12, 18, '0x0221', 7, 20), rng(1, 2, '0x0005')], 'keyed': []}, 31000)
assert [(e['op'], e['args']) for e in t['ranged']] == [('0x0823', [7, 20, 31000]), ('0x0005', [])]
m = cm.Magi(pool_bits=[0])
M.projectiles(m, [M.marker(31000)], {31000: 3000}, {}, {})
assert m.records[0].atkp == 0xFFFF and m.param(m.records[0], 'shots')[0] == 1 and m.records[0].motion == 2
# a script number the 012 fighter has an attack of his own under (Yuna's 10050 to 10076) is not played in its place
assert [M.free_script(s, {1, 10071}) for s in (1, 10071, 10079)] == [1, 20071, 10079] and raises(M.free_script, 10071, {10071, 20071})
# the height a fighter's entry corrects
assert struct.unpack_from('<2f', M.raised_by(row(1, params={'off_y': 2}), -1.8), M.MAGC['off_y']) == tuple(struct.unpack('<2f', struct.pack('<2f', .2, .2)))

# hold to charge
lvl = lambda script, ticks: struct.pack('<HHhHiHi', script, ticks, -1, 4, -1, 10, -1)
c = struct.pack('<3H', 365, 10200, 40).ljust(28, b'\xff') + lvl(10201, 0) + lvl(10202, 20) + lvl(10203, 40) + lvl(0xFFFF, 0) + bytes(12)
c = c[:6] + struct.pack('<H', 15) + c[8:]
assert M.charges([c]) == {365: (10200, 40, [(0, 10201), (20, 10202), (40, 10203)], 15)}
assert M.charge_token(9, M.charges([c])[365], [1, 2, 3]) == 'charge=9,0,20,40,40,1,2,3'
# one level: it waits for NT's least; levels behind the longest wait are never reached; `hold` lets him wait longer than NT
assert M.charge_token(9, (1, 53, [(0, 5)], 53), [4]) == 'charge=9,53,53,53,53,4,4,4' and M.charge_token(9, (1, 53, [(0, 5)], 53), [4], 88) == 'charge=9,53,88,88,88,4,4,4'
assert M.reached_levels((1, 28, [(0, 5), (58, 6), (88, 7)], 28)) == [5] and M.reached_levels((1, 78, [(0, 5), (58, 6), (78, 7)], 38)) == [5, 6, 7]

# hits: held, blown away, HP
h = dict(id=1, power=10.4, hold_forward=6.5, hold_up=-1.0, hold_ticks=31.0, follow=4.0, reaction=30, blow_height=0.0, blow_speed=0.0, level=2, wall=0)
x = M.hit(h, 0x7001, 'NT_1')
assert (x['reaction'], x['power'], x['kb_forward'], x['kb_up'], x['stun'], x['class']) == (13, 10, M.HELD_AT, 0.01, M.HELD_TICKS, 0)
free = {**h, 'hold_ticks': 0.0, 'reaction': 24}
way = lambda x: (x['reaction'], x['kb_yaw'], x['kb_forward'], x['kb_up'])
x = M.hit({**free, 'reaction': 26, 'blow_height': 4.0, 'blow_speed': 2.0, 'level': M.HP_LEVEL}, 2, 'NT_2')
assert way(x) == (4, 0.0, 4.0, 0.5) and (x['power'], x['class'], x['flags']) == (0, 2, '0x00000012')
# blown into a wall (`wall`): 012's straight flight, 15 m, 20 m of an HP hit; not the brave blows that throw high, which start a chase
x = M.hit({**free, 'blow_height': 4.0, 'blow_speed': 2.0, 'wall': 30}, 2, 'NT_2')
assert way(x) == (8, 15.0, 0.0, 1.0) and x['shake'] == '0a143232' and not M.chased({**free, 'blow_height': 4.0})
assert way(M.hit({**free, 'reaction': 26, 'blow_height': 9.0, 'level': M.HP_LEVEL, 'wall': 100}, 2, 'NT_2')) == (8, 20.0, 0.0, 1.0)
assert way(M.hit({**free, 'blow_height': 7.0, 'blow_speed': 2.0, 'wall': 30}, 2, 'NT_2')) == (4, 0.0, 7.0, 0.5) and M.chased({**free, 'blow_height': 7.0})
# which attacks have a wall rush or a chase is ours to say (fighters.py `flight`); a hit that moves nobody strikes a foe pinned to a wall too
H = {1: {**free, 'blow_height': 4.0, 'blow_speed': 2.0, 'wall': 30}, 2: {**free, 'blow_height': 4.0, 'blow_speed': 1.0, 'wall': 30}, 3: {**free, 'blow_height': 7.0, 'blow_speed': 1.75, 'wall': 30}}
M.retuned(H, {1: None, 2: 3})
assert [M.extra(H[i]) for i in (1, 2, 3)] == [[], ['chase'], ['chase']] and way(M.hit(H[1], 2, 'NT_1')) == (4, 0.0, 4.0, 0.5) and H[2]['blow_speed'] == 1.75
M.retuned(H, {3: 'flinch'})
assert H[3]['reaction'] == 23 and H[3]['wall'] == 0 and not M.extra(H[3])      # he stays where he is, for the next hit of the same throw
assert M.hit({**free, 'reaction': 0}, 3, 'NT_3')['flags'] == M.PINNED and M.hit(H[1], 3, 'NT_3')['flags'] == M.hit(h, 3, 'NT_3')['flags'] == '0x00000000'
t = {'ranged': [{'start': 40, 'end': 44, 'op': '0x0200', 'args': [9, v]} for v in (1, 2)] + [{'start': 10, 'end': 14, 'op': '0x0200', 'args': [8, 1]}], 'keyed': [k('0x0204', 6, 3000, 0), k('0x0204', 6, 3001, 0)]}
M.chase(t, {9}, {3000: [9], 3001: [8]})
assert [(e['start'], e['end'], e['args']) for e in t['ranged'] if e['op'] == '0x0120'] == [(24, 65535, [9]), (58, 98, [9])]
assert way(M.hit({**free, 'blow_height': -10.0, 'blow_speed': 2.0}, 3, 'NT_3')) == (7, 10.0, 0.0, 1.0)      # slammed down, never a launch of a height below 0
assert way(M.hit({**free, 'reaction': 23}, 3, 'NT_3')) == (1, 0.0, 0.0, 0.0) and way(M.hit({**free, 'reaction': 0}, 3, 'NT_3'))[0] == 0

# volumes: cm to m, NT's bone to 012's, 012's own stay as they are
own = struct.pack('<4I', 1, 2, 1, 0) + struct.pack('<IBBH6f', 48, 4, 3, 1, *[0.5] * 6)
blade = (55, 4, 0, 22, 75.0, 0, 0, 0, 0, 0, 0, 80.0, 80.0, 0)
new = M.volumes(own, [blade, (56, *blade[1:])], {55: 100}, ['root', 'r_wep'])
assert new[16:48] == own[16:48] and struct.unpack_from('<I', new, 8)[0] == 2 and len(new) == 80
v = struct.unpack_from('<IBBH6f', new, 48)
assert v[:4] == (100, 4, 3, 1) and [round(a, 4) for a in v[4:]] == [0.75, 0, 0, 0, 0.8, 0.8]
assert raises(M.volumes, own, [blade], {55: 48}, ['root', 'r_wep'])                               # a group 012 has
assert raises(M.volumes, own, [(55, 4, 3, *blade[3:])], {55: 100}, ['root', 'r_wep'])             # a shape without a counterpart
# a box of 50 x 250 x 100 cm: spheres that come within 10 cm of its corners and edges, and no further out than that
new = M.volumes(own, [(57, 6, 2, 1, 50.0, 10.0, 90.0, 0, 0, 0, 0, 50.0, 250.0, 100.0)], {57: 102}, ['root'])
v = np.array([struct.unpack_from('<6f', new, 56 + 32 * i) for i in range((len(new) - 48) // 32)])
mid, half = np.array([0.5, 1.05, 0.9]), np.array([.25, 1.25, .5])
grid = np.stack(np.meshgrid(*[np.linspace(-1, 1, 21)] * 3), -1).reshape(-1, 3) * half + mid
assert (np.linalg.norm(grid[:, None] - v[None, :, :3], axis=2) - v[:, 4]).min(1).max() <= 0.1 and (abs(v[:, :3] - mid) + v[:, 4:5] - half).max() <= 0.101 and len(v) <= 12
# NT's places for other fighters' volumes: both feet, hips, neck, and the point of a clip that stays while the hips fly round it
new = M.volumes(own, [(58, 4, 0, b_, 0, 0, 0, 0, 0, 0, 0, 80.0, 80.0, 0) for b_ in (8, 9, 10, 12, 59)], {58: 103}, ['root', 'r_foot', 'hip', 'chest', 'head'])
assert [struct.unpack_from('<H', new, 54 + 32 * i)[0] for i in range(5)] == [1, 2, 3, 4, 0x4000] and round(struct.unpack_from('<f', new, 48 + 32 * 4 + 12)[0], 2) == 0.95
new = M.volumes(own, [(56, 4, 1, 1, 0, 80.0, 230.0, 0, 0, 0, 0, 100.0, 400.0, 0)], {56: 101}, ['root'])    # a column 4 m high, from the hips: three spheres
v = [struct.unpack_from('<IBBH6f', new, 48 + 32 * i) for i in range((len(new) - 48) // 32)]
assert [round(x[5], 2) for x in v] == [0.75, 1.75, 2.75] and all(x[3] == 0x4000 and x[8] == x[9] == 1 for x in v)

# a weapon is in the hand from 11 to 66, the one put away at 0 is not; gone for a warp at 0-3 (4 ticks for 012), not where the opacity is 1
t = {'motion': 1, 'ranged': [{'start': 0, 'end': 3, 'op': '0x033D', 'args': [0, 0, 1]}, {'start': 4, 'end': 5, 'op': '0x033D', 'args': [F(1.0), F(1.0), 1]}],
     'keyed': [k('0x012B', 66, 0), k('0x012B', 0, 1), k('0x022A', 11, 0, 22)]}
got, _ = M.timeline(t, 1, weapons={0: 41, 1: 42})
assert sorted((e['op'], e['start'], e['end'], e['args']) for e in got['ranged']) == [('0x011B', 11, 66, [41]), ('0x0340', 0, 4, [0, 0, 0])]

# a clip for the air goes up by the height he stands at; a crouch on the floor stays
clip = lambda y: type('Clip', (), {'bones': [None, {'pos': ('keys', 'coef')}], '_value': lambda self, *a: (0, y, 0)})()
floor = {'ranged': [{'op': '0x0005', 'start': 0, 'end': 9}]}
assert [M.lift(t, clip(y), clip(100)) for t, y in (({'ranged': []}, 3), (floor, 20), ({'ranged': []}, 60))] == [100, 0, 0]

# nothing of him goes under the floor: what is there already stays, the rest rises by it, a little each frame before and after
up = M.raised([0.02] * 20 + [-0.60] + [-0.01] * 20)
assert abs(up[20] - 0.62) < 1e-9 and up[0] == up[-1] == 0 and abs(up[1:] - up[:-1]).max() < 0.061 and not M.raised([0.0, -0.02]).any()

# the plunge keeps its values; a clip's own way to the foe is a warp= token from its frame on, flat on the floor, none for a clip that stands
plunge = {'motion': 1, 'ranged': [{'start': 0, 'end': 65535, 'op': '0x0507', 'args': [F(-90.0), 0, F(1.0), 0, 0]}], 'keyed': []}
assert M.timeline(plunge, 1)[0]['ranged'] == [{'start': 0, 'end': 65535, 'op': '0x0548', 'args': [F(-90.0), 0, F(1.0), 0, 0]}]
walks = lambda far: type('Clip', (), {'rate': 60.0, 'frames': 41, 'bones': [None, {'pos': ('keys', 'coef')}], '_value': lambda self, a, b, f: (0, 0, far * f / 40)})()
land, up = k('0x0C08', 20, F(30.0), 0, 0, F(1.5)), k('0x1007', 0, F(10.0), 0, 0, 0, F(0.5))
blow = lambda *at: [{'start': x, 'end': x + 2, 'op': '0x0221', 'args': [7, 1]} for x in at]
assert [M.steer({'ranged': [], 'keyed': [e]}, 7, walks(far), 0.01) for e, far in ((land, 400), (up, 400), (up, 0))] == ['warp=7,2.000,1.5,-1,20', 'warp=7,4.000,0.5,-2,0', None]
# a leap back takes him along too, or he jumps back to where he was when the clip ends; a sway of a few cm does not
assert [round(M.Walked(walks(x)).walk[-1, 2], 1) for x in (400, -198, -10)] == [400, -198, 0] and round(M.Walked(walks(-198)).walk[10, 2], 1) == -99
t = {'ranged': [{'start': 0, 'end': 12, 'op': '0x0015', 'args': []}, {'start': 13, 'end': 65535, 'op': '0x000A', 'args': []}, *blow(20)], 'keyed': []}
M.keep_down(t)
assert t['ranged'] == [{'start': 0, 'end': 65535, 'op': '0x0015', 'args': []}, *blow(20)]
# a move NT has not: every blow is a window of its own, and the runtime is told the same ticks
from ntmod import fighters as F  # noqa: E402
own, = F.FIGHTERS['noctis']['own']
t, left = M.timeline(own, 122, {15900: 1, 15030: 2}, {900: 3})
at = [(e['start'], e['end']) for e in t['ranged'] if e['op'] == '0x0200']
assert len(at) == len(own['blows']) and all(a < b < c for (a, c), b in zip(at, own['blows'])) and all(b[0] - a[1] >= 4 for a, b in zip(at, at[1:]))
# hits that hard are hard to land: half a second from his arrival to the first, and they do not reach further than a step to the side
_warp, = [e for e in own['keyed'] if e['op'] == '0x0A09']
assert at[0][0] - _warp['frame'] >= 30 and max(e['end'] for e in own['ranged'] if e['op'] == '0x092B') < at[0][0] - 20 and max(v[13] for v in own['volumes']) <= 150
# his own cuts fall together with the arms: NT's ticks of the blows of 600A-C and 620B in the spliced clip
_blow = {39: 16, 40: 14, 41: 17, 45: 41}
assert [at_ + _blow[c_] - a_ for at_, (c_, a_, _) in M.cuts(own['splice']) if c_ in _blow] == [72, 102, 132, 168] and {72, 102, 132, 168} <= set(own['blows'])
assert sorted(M.MAGC[k_] for k_ in ('emit_count', 'emit_delay', 'emit_interval')) == [63, 75, 87] and M.END == 99      # three floats each, up to the column of END: over all fighters whole numbers
# he is there when the blow falls (half way through the clip), the rest of the way is his reach; no homing after the last blow
assert M.steer({'ranged': blow(20), 'keyed': [up]}, 7, walks(400), 0.01) == 'warp=7,2.000,0.5,-2,0 warpreach=7,4.000' and M.steer({'ranged': blow(6), 'keyed': [land]}, 7, walks(400), 0.01) is None
class _Way:                                               # hips that go z = 2 f, a bone that turns f degrees about y
    frames, bones = 60, {1: {'pos': (0, 0)}, 2: {'rot': (1, 1)}}
    _value = staticmethod(lambda kind, _, f: (0, 100, 2 * f) if not kind else (0, np.radians(f), 0))
_s = M.Spliced([_Way, _Way], [(0, 0, 20), (1, 40, 60)])
assert _s.frames == 40 and M.cuts([(0, 0, 20), (1, 40, 60)])[1] == (20, (1, 40, 60))
assert np.allclose([_s._value(*_s.bones[1]['pos'], f) for f in range(40)], [0, 100, 0])                       # on the spot
_t = np.degrees([_s._value(*_s.bones[2]['rot'], f)[1] for f in range(40)])
assert _t[19] == 19 and abs(_t[39] - 59) < 1e-6 and np.diff(_t).max() < 5 and np.diff(_t).min() > 0          # goes over, no jump (a cut would be 21 degrees)
assert M.last_blow({'ranged': blow(10, 40), 'keyed': []}) == M._window(40, 42)['end'] and M.last_blow({'ranged': [], 'keyed': [k('0x020F', 2, 5)]}) == 12

# an added fighter's files are not on the disc: the fighter he is like answers, and a file neither has is still an error
import charmod
class Like(charmod.Disc):
    like, pkg = {'nct200': 'fiv100'}, type('Pkg', (), {'read': staticmethod({'obj/p_fiv100.objx': b'his'}.__getitem__)})()
d = Like('')
assert d.read('obj/p_nct200.objx') == b'his' and d.try_read('obj/p_nct200_9p.gmo') is None and charmod.Disc.like == {}

# names behind a moveset's own texts, the same number in each language
import mess_text
import nt_fighter
six = [mess_text.build(['one', 'two' + 'x' * i]) for i in range(6)]
head = b'mlng' + struct.pack('<13I', 6, *(56 + sum(map(len, six[:i])) for i in range(6)), *map(len, six))
made, first = nt_fighter.add_texts(head + b''.join(six), ['Warp-strike'])
at, size = struct.unpack_from('<6I', made, 8), struct.unpack_from('<6I', made, 32)
assert first == 2 and [mess_text.records(made[a:a + n]) for a, n in zip(at, size)] == [['one', 'two' + 'x' * i, nt_fighter.glyphs('Warp-strike')] for i in range(6)]
assert nt_fighter.glyphs('Hellfire').encode('utf-16-le').hex() == '1c00677e850185017f82018b017e'          # as the disc has it
assert ord(nt_fighter.glyphs('A-')[1]) == 0xD960
# the computer: a row for a new command, its weights where they were
rows = lambda *r: b'atta' + bytes(12) + struct.pack('<I', len(r)) + b''.join(struct.pack('<I12H', c, *[w, 1] * 6) for c, w in r) + struct.pack('<I', 2) + b'\2\0'
assert nt_fighter.computer_rows(rows((0xA6, 0), (0xA7, 1)), {0xB0: 0xA6, 0xA7: 0xA6}) == rows((0xA6, 0), (0xA7, 0), (0xB0, 0))
assert bytes.fromhex(nt_fighter.raw_action(1, 1, 1, 'x', False, False, thrown=True)['raw'])[14:16] == b'\1\1'
assert [bytes.fromhex(nt_fighter.raw_action(1, 1, 1, 'x', False, False, later=True, unhit=u)['raw'])[25] for u in (False, True)] == [0, 1]
assert bytes.fromhex(nt_fighter.raw_action(1, 1, 1, 'x', True, True, ex=True)['raw'])[5:16:9] == nt_fighter.EX_KIND[:1] * 2 and bytes.fromhex(nt_fighter.raw_action(1, 1, 1, 'x', True, True, ex=True)['raw'])[14:16] == nt_fighter.EX_KIND
assert nt_fighter.glyphs('A+') == 'A+' and nt_fighter.glyphs('Warp-strike')[0] == '\x1c'

# a strap that sticks out forward hangs from its upper end, as long as before
from ntmod import build
import numpy as np
bar = np.c_[np.zeros(20), 1 - np.linspace(0, .1, 20), np.linspace(0, .2, 20)]
hung = build._turn_down(bar, 0)
assert np.ptp(hung[:, 2]) < 1e-9 and abs(np.ptp(hung[:, 1]) - np.hypot(.1, .2)) < 1e-9 and np.linalg.norm(hung[0] - bar[0]) < .03
# Plunge turns to the foe until its dash sets off at tick 48: a warp that ends on top of the foe is pushed aside after NT's own turn has ended (42)
from ntmod import fighters  # noqa: E402
for clip in ('730A', '731A'):
    t = {'ranged': []}
    M.aim(t, *fighters.FIGHTERS['noctis']['aim'][clip])
    e, = t['ranged']
    assert e['op'] == '0x0402' and e['start'] <= 42 and 48 <= e['end'] <= 50 and (e['end'] - e['start']) * e['args'][0] >= 100

print('PASS')
