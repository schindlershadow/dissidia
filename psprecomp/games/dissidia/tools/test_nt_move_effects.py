#!/usr/bin/env python3
"""ntmod/move_effects.py NT_FOLDER DISC: the fighters' moves get new pieces, 012's that stay are as before, and every effect keeps its length and end. Needs the game files."""
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import charmod  # noqa: E402
from ntmod import effect_maker, move_effects, shapes  # noqa: E402
from ntmod.archive import NTArchive  # noqa: E402
from dfx import fep, objx  # noqa: E402

LEFT, BEARS = 6, 255                                                            # kinds of a piece: stays where it was born; bears others
LOOPS = 2                                                                       # node flag: its window plays until the effect is stopped


def look(n):
    """what a piece draws and how: all but its number and the places of its blocks in the file"""
    head = bytearray(n.block.data[:28]) if hasattr(n, 'block') else b''
    head[6:8] = b'\0\0'
    return bytes(head), n.duration, [t.chan for t in n.tracks], n.n_segments


def bodies(data):
    return {e.name.replace('_LEAF_0', ''): e.body for e in fep.EffectPackage.from_bytes(data).fep.effects()}


def fighter(nt, disc, code):
    nt, disc, moves = NTArchive(nt), charmod.Disc(disc), move_effects.MOVES[code]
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
            assert all(n.flags & LOOPS and n.h12 < n.h14 <= n.duration for n in mine if n.block.data[11] not in (LEFT, BEARS)), name
    return '%s %d effects' % (code, len(named))


def main(nt, disc):
    with ProcessPoolExecutor(4) as pool:                                        # (one after the other takes minutes)
        for line in pool.map(fighter, *zip(*((nt, disc, code) for code in move_effects.MOVES))):
            print(line)
    nt, disc = NTArchive(nt), charmod.Disc(disc)
    m = effect_maker.Maker(objx.Arc.from_bytes(bytes(disc.read('obj/p_two200.objx'))).get('effe').data)
    name, = [e.name for e in m.fep.effects() if e.name.startswith('P0022_FLARE_EXP')]
    try:
        m.effect(name, [effect_maker.Piece(0, 0, 8, hold=(2, 4))], instead=True)
    except ValueError as x:
        assert 'nothing stops' in str(x), x
    else:
        raise AssertionError('a piece that never stops went into an effect that nothing stops')
    # the frame smoothing knows a card by its picture's place and its corner count: two sizes of one mask need counts of their own, or they swap for a tick
    book, card, seen = move_effects.Book(m, nt, 'eht200'), m.card, []
    m.card = lambda *a, more=0, **k: seen.append(more) or card(*a, more=more, **k)
    move_effects.shine(book, 2., move_effects.VIOLET, move_effects.lives(30))
    assert len(seen) == 3 == len(set(seen)), seen
    # the frames between two ticks take a third equal step of a film for a scroll
    film = move_effects.FILM
    assert film[0] == (0, 0) and len(set(film)) == 16
    for way in zip(*film):
        step = [(b - a) % 4 for a, b in zip(way, way[1:])]
        assert not any(a and a == b == c for a, b, c in zip(step, step[1:], step[2:])), step
    m = effect_maker.Maker(objx.Arc.from_bytes(bytes(disc.read('obj/p_six100.objx'))).get('effe').data)
    # what flies leaves pieces behind (a spawner that counts, its child frozen where it was born) and draws a band
    flies, = [e for e in m.fep.effects() if e.name == 'P0061_HOLLY_BODY_LEAF_0']
    m.effect(flies.name, [effect_maker.Piece(0, 0, 20, shed=(8, None)), effect_maker.Band((1, 1, 1, 1), (1, 0, 0, 0), .3, picture=m.picture(np.ones((8, 8, 4))))], instead=True)
    kinds = [(n.block.data[11], {t.chan for t in n.tracks}) for n in bodies(m.to_bytes())['P0061_HOLLY_BODY'].nodes if n]
    assert sum(k == LEFT and 3 in c for k, c in kinds) == 1 and sum(18 in c for _, c in kinds) == 1 and sum({105, 106} <= c for _, c in kinds) == 1, kinds
    # Meltdown: the ball in flight, its blast and the burst on the body stand in one spot and share pictures: a corner count that two of them use must be one size
    m, sizes = effect_maker.Maker(objx.Arc.from_bytes(bytes(disc.read('obj/p_six100.objx'))).get('effe').data), {}
    card = m.card
    m.card = lambda q, w=1., h=1., *a, more=0, **k: sizes.setdefault((q, more + m.apart), {}).setdefault(name, set()).add(round(w, 4)) or card(q, w, h, *a, more=more, **k)
    for name, draw, _ in move_effects.MOVES['six100']:
        if '_MELTON_' in name and 'EISYO' not in name:
            m.apart = move_effects.APART.get(name, 0)
            draw(m, nt, 60)
    assert len(sizes) > 9 and all(len(who) == 1 for who in sizes.values()), sizes
    ramp = np.ones((16, 16, 4))
    ramp[..., 3] = np.arange(256).reshape(16, 16) / 255
    file = shapes.tex(ramp, 1, mask=True)
    assert sorted(file[-1024:][3::4]) == list(range(256)), 'a mask lost steps of its alpha'
    ramp[..., 0] = ramp[..., 3]
    assert list(shapes.tex(ramp, 1, mask=True)[-1024:][::4]) == list(range(256)), 'a mask lost its colours'


if __name__ == '__main__':
    main(*sys.argv[1:])
    print('test_nt_move_effects: ok')
