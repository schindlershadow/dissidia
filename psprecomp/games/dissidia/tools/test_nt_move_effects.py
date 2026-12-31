#!/usr/bin/env python3
"""ntmod/move_effects.py NT_FOLDER DISC: the fighters' moves get new pieces, 012's that stay are as before, and every effect keeps its length and end. Needs the game files."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import charmod  # noqa: E402
from ntmod import effect_maker, move_effects  # noqa: E402
from ntmod.archive import NTArchive  # noqa: E402
from dfx import fep, objx  # noqa: E402

LOOPS = 2                                                                       # node flag: its window plays until the effect is stopped


def look(n):
    """what a piece draws and how: all but its number and the places of its blocks in the file"""
    head = bytearray(n.block.data[:28]) if hasattr(n, 'block') else b''
    head[6:8] = b'\0\0'
    return bytes(head), n.duration, [t.chan for t in n.tracks], n.n_segments


def bodies(data):
    return {e.name.replace('_LEAF_0', ''): e.body for e in fep.EffectPackage.from_bytes(data).fep.effects()}


def main(nt, disc):
    nt, disc = NTArchive(nt), charmod.Disc(disc)
    for code, moves in move_effects.MOVES.items():
        raw = objx.Arc.from_bytes(bytes(disc.read('obj/p_%s.objx' % code))).get('effe').data
        old, new = bodies(raw), bodies(move_effects.pack(raw, code, nt))
        named = {name: stay for name, _, stay in moves}
        assert list(old) == list(new)
        for name, a in old.items():
            b = new[name]
            assert (a.a, a.duration, a.c, a.d) == (b.a, b.duration, b.c, b.d), name
            mine = [n for n in b.nodes if n]
            if name not in named:
                assert [look(n) for n in a.nodes if n] == [look(n) for n in mine], name
                continue
            assert all(look(a.nodes[i]) in [look(n) for n in mine] for i in named[name]), name
            assert len(mine) > len(named[name]), name
            if a.a & LOOPS:                                                     # a projectile: its pieces must last until it hits
                assert all(n.flags & LOOPS and n.h12 < n.h14 <= n.duration for n in mine), name
        print(code, len(named), 'effects')
    m = effect_maker.Maker(raw)
    name, = [e.name for e in m.fep.effects() if e.name.startswith('P0022_FLARE_EXP')]
    try:
        m.effect(name, [effect_maker.Piece(0, 0, 8, hold=(2, 4))], instead=True)
    except ValueError as x:
        assert 'nothing stops' in str(x), x
    else:
        raise AssertionError('a piece that never stops went into an effect that nothing stops')


main(*sys.argv[1:])
print('test_nt_move_effects: ok')
