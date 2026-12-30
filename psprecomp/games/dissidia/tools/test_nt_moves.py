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
assert got == {'motion': 45, 'ranged': [rng(0, 65535, '0x0015'), rng(14, 18, '0x0200', 0x7001, 100)], 'keyed': [{'frame': 10, 'op': '0x0925', 'args': dash[:9]}]}
assert left == {(True, 0x013A): 1, (True, 0x0221): 1, (False, 0x082F): 1}

# hits: held, blown away, HP
h = dict(id=1, power=10.4, hold_forward=6.5, hold_up=-1.0, hold_ticks=31.0, follow=4.0, blow_forward=0.0, blow_up=0.0, level=2)
x = M.hit(h, 0x7001, 'NT_1')
assert (x['reaction'], x['power'], x['kb_forward'], x['kb_up'], x['stun'], x['class']) == (13, 10, 6.5, -1.0, 31.0, 0)
x = M.hit({**h, 'hold_ticks': 0.0, 'blow_forward': 4.0, 'blow_up': 1.75, 'level': M.HP_LEVEL}, 2, 'NT_2')
assert (x['reaction'], x['power'], x['kb_forward'], x['kb_up'], x['class'], x['flags']) == (4, 0, 4.0, 1.75, 2, '0x00000012')

# volumes: cm to m, NT's bone to 012's, 012's own stay as they are
own = struct.pack('<4I', 1, 2, 1, 0) + struct.pack('<IBBH6f', 48, 4, 3, 1, *[0.5] * 6)
blade = (55, 4, 0, 22, 75.0, 0, 0, 0, 0, 0, 0, 80.0, 80.0, 0)
new = M.volumes(own, [blade, (56, *blade[1:])], {55: 100}, ['root', 'r_wep'])
assert new[16:48] == own[16:48] and struct.unpack_from('<I', new, 8)[0] == 2 and len(new) == 80
v = struct.unpack_from('<IBBH6f', new, 48)
assert v[:4] == (100, 4, 3, 1) and [round(a, 4) for a in v[4:]] == [0.75, 0, 0, 0, 0.8, 0.8]
assert raises(M.volumes, own, [blade], {55: 48}, ['root', 'r_wep'])                               # a group 012 has
assert raises(M.volumes, own, [(55, 4, 1, *blade[3:])], {55: 100}, ['root', 'r_wep'])             # a shape without a counterpart
print('PASS')
