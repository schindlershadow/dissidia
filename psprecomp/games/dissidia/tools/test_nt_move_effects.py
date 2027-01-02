#!/usr/bin/env python3
"""ntmod/move_effects.py NT_FOLDER DISC: the fighters' moves get new pieces, 012's that stay are as before, and every effect keeps its length and end. Needs the game files."""
import ast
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


# NT's heart: closed, as wide and high as its curves say, and more and more in rags
heart = [move_effects.heart_line(t) for t in (0, 40, 80)]
assert np.linalg.norm(np.diff(heart[0], axis=0, append=heart[0][:1]), axis=1).max() < .06 and np.allclose(np.ptp(heart[0], axis=0), (.97, .78, 0), atol=.03)
assert 0 < np.abs(heart[1] - heart[0]).max() < np.abs(heart[2] - heart[0]).max() < .6


def look(n):
    """what a piece draws and how: all but its number and the places of its blocks in the file"""
    head = bytearray(n.block.data[:28]) if hasattr(n, 'block') else b''
    head[6:8] = b'\0\0'
    return bytes(head), n.duration, [t.chan for t in n.tracks], n.n_segments


def bodies(data):
    return {e.name.replace('_LEAF_0', ''): e.body for e in fep.EffectPackage.from_bytes(data).fep.effects()}


def steady(effect):
    """a piece's window goes on from the values at its end: a place, size or colour that does not end as it began goes further each turn"""
    def check(self, name, pieces, *a, **k):
        for x in pieces:
            for keys in (x.p, x.s, x.c) if x.hold else ():
                at = np.array([np.atleast_1d(v) for _, v in keys], float)
                first, last = ([np.interp(t, [t for t, _ in keys], row) for row in at.T] for t in x.hold)
                assert np.allclose(first, last, atol=.02), (name, x.hold, keys)
        return effect(self, name, pieces, *a, **k)
    return check


def fighter(nt, disc, code):
    effect_maker.Maker.effect = steady(effect_maker.Maker.effect)
    nt, disc, moves = NTArchive(nt), charmod.Disc(disc), move_effects.MOVES[code]
    raw = objx.Arc.from_bytes(bytes(disc.read('obj/p_%s.objx' % code))).get('effe').data
    made = move_effects.pack(raw, code, nt, disc)
    assert len(made) < 5 << 20, (code, len(made))                               # six fighters share the game's effect memory (docs/tag-team.md, hh_bridge)
    old, new = bodies(raw), bodies(made)
    named = {name: stay for name, _, stay in moves}
    assert list(new) == list(old) + [a[0] for a in move_effects.ADDED.get(code, ())]
    places = fep.EffectPackage.from_bytes(made).fepa
    for i, (_, _, _, bone, _, *motion) in enumerate(reversed(move_effects.ADDED.get(code, ())), 1):
        x = places.info(len(places.records) - i)
        assert x['bone'] == bone and motion in ([], [x['motion']]), (code, x)
    for name, a in old.items():
        b = new[name]
        assert (a.a, a.duration, a.c, a.d) == (b.a, b.duration, b.c, b.d), name
        mine = [n for n in b.nodes if n]
        if name not in named:
            assert [look(n) for n in a.nodes if n] == [look(n) for n in mine], name
            continue
        whole, gone = 'all' in named[name], named[name][1:] if named[name] != 'all' and 'all' in named[name] else ()       # ('all', 3): all but 3
        assert all(a.nodes[i] for i in gone), name
        kept = [a.nodes[i] and i not in gone and look(a.nodes[i]) or None for i in (range(len(a.nodes)) if whole else named[name])]      # (012's own: some of them play once)
        assert all(k in [look(n) for n in mine] for k in kept if k), name
        if whole:                                                           # each at its own number, started when it was
            assert [n and look(n) for n in b.nodes[:len(kept)]] == kept and [(t, [i for i in who if i < len(kept)]) for t, who in b.spawns() if min(who) < len(kept)] == [(t, [i for i in who if i not in gone]) for t, who in a.spawns() if set(who) - set(gone)], name
        assert len(mine) > len(kept), name
        trails = [sum(106 in [t.chan for t in n.tracks] for n in q) for q in (a.nodes, mine) for q in [[n for n in q if n]]]
        if name in move_effects.BANDS.get(code, ()):
            assert trails == [1, 2], (name, trails)                         # 012's trail, across and upright
        if a.a & LOOPS:                                                     # a projectile: its pieces must last until it hits
            assert all(n.flags & LOOPS and n.h12 < n.h14 <= n.duration for n in mine if n.block.data[11] not in (LEFT, BEARS) and look(n) not in kept), name
    return '%s %d effects' % (code, len(named))


def main(nt, disc):
    source = ast.parse(open(move_effects.__file__).read())                      # (Python keeps only the last of two rows or functions with one name)
    functions = [x.name for x in source.body if isinstance(x, ast.FunctionDef)]
    assert len(functions) == len(set(functions)), ('two functions have one name', sorted(functions))
    for table in (x for x in ast.walk(source) if isinstance(x, ast.Dict)):
        names = [k.value for k in table.keys if isinstance(k, ast.Constant)]
        assert len(names) == len(set(names)), ('a fighter has two rows', table.lineno, names)
    with ProcessPoolExecutor(min(8, os.cpu_count())) as pool:                    # (one after the other takes minutes)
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
    # what falls into the middle: goes on from how it was, is a point there in the end, and does not turn if it stood still
    still, turning = (effect_maker.Piece(0, 0, 20, p=[(0, (1, 0, 0))], r=r, s=[(0, .5)], hold=(14, 16)) for r in ([(0, (0, 0, 50)), (12, (0, 0, 0)), (20, (0, 0, 0))], [(0, (0, 0, 0)), (20, (0, 0, 40))]))
    for x, end in ((still, 0), (turning, 32 + 2 * 2.75 * 30)):
        move_effects.falls_in(x, 30)
        assert x.life == 46 and dict(x.s)[16] == .5 and x.s[-1] == (46, 0) and not any(x.p[-1][1]) and x.c[-1][1][3] == 0 and abs(x.r[-1][1][2] - end) < 1e-6, x
    # an afterimage's pictures are found in the order of its triangles, and it stands where the fighter was: further along the dash each time
    lightning = effect_maker.Maker(objx.Arc.from_bytes(bytes(disc.read('obj/p_gst130.objx'))).get('effe').data)
    lightning.code, lightning.disc = 'gst130', disc
    ch, _, T, *_ = move_effects.figure.load(bytes(disc.read('obj/p_gst130_1p.gmo')))
    which, places = move_effects.worn(ch)
    assert len(which) == len(places) == len(T) and which.max() < len(ch.textures)
    copies = move_effects.afterimages(lightning, '_730A', (24, 27), ('wep4', 'wep5'), (255, 205, 220), 52, 40)
    assert sorted({x.start for x in copies}) == [8, 14] and all(x.shed == (200, 3) for x in copies)
    # the frame smoothing knows a mesh by its picture's place and its corner count: two sizes of one mask need counts of their own, or they swap for a tick. What is the same is there once
    book, soft = move_effects.Book(m, nt, 'eht200'), move_effects.lives(30)
    move_effects.shine(book, 2., move_effects.VIOLET, soft)
    haze = move_effects.mask(book, 'haze')
    assert haze == move_effects.mask(move_effects.Book(m, nt, 'eht200'), 'haze') and len(m.counts[haze]) == 3, m.counts
    made, mesh = [], m.mesh
    m.mesh = lambda P, T, uv, *a, **k: made.append((len(T), uv)) or mesh(P, T, uv, *a, **k)
    for x in (0., .25):
        book.mesh(103, 34, (255, 255, 255), axes=move_effects.UP, facing=x, cell=(1, 2))
    del m.mesh
    assert 0 < made[1][0] < made[0][0] and made[0][1][..., 0].min() >= .5, made    # no rays seen from their edge; one of the picture's two, or none comes from the middle
    for kind in (*move_effects.NT_MASKS, 'rays', 0, 1, 2):                      # NT's own pictures: not so much light that they hide a fighter, and nothing at the card's edge
        v = move_effects.nt_mask(book, kind)
        assert v.shape == (256, 256) and v.max() <= 1 and .01 < v.mean() < .18 and max(v[0].max(), v[-1].max(), v[:, 0].max(), v[:, -1].max()) < .05, (kind, v.mean())
    for kind in ('ring', 'crescent'):                                           # its rim is where one() takes it to be
        side = move_effects.nt_mask(book, kind)[128, 128:]
        assert abs(side.argmax() / 128 - move_effects.RIM) < .03, (kind, side.argmax() / 128)
    flare = move_effects.nt_mask(book, 'flare')
    assert (flare.max(1) > .3).mean() < .12 < .3 < (flare.max(0) > .1).mean()       # a thin line, not a lens
    move_effects.shine(move_effects.Book(m, nt, 'eht200'), 2., move_effects.CYAN, soft)
    assert len(m.counts[haze]) == 3, m.counts
    # the frames between two ticks take a third equal step of a film for a scroll
    film = move_effects.FILM
    assert film[0] == (0, 0) and len(set(film)) == 16
    for way in zip(*film):
        step = [(b - a) % 4 for a, b in zip(way, way[1:])]
        assert not any(a and a == b == c for a, b, c in zip(step, step[1:], step[2:])), step
    m = effect_maker.Maker(objx.Arc.from_bytes(bytes(disc.read('obj/p_six100.objx'))).get('effe').data)
    # what flies leaves pieces behind (a spawner that counts, its child frozen where it was born)
    flies, = [e for e in m.fep.effects() if e.name == 'P0061_HOLLY_BODY_LEAF_0']
    m.effect(flies.name, [effect_maker.Piece(0, 0, 20, shed=(8, None))], instead=True)
    kinds = [(n.block.data[11], {t.chan for t in n.tracks}) for n in bodies(m.to_bytes())['P0061_HOLLY_BODY'].nodes if n]
    assert sum(k == LEFT and 3 in c for k, c in kinds) == 1 and sum(18 in c for _, c in kinds) == 1, kinds
    # one that covers never does so wholly (its square would hide what is drawn after it), one that adds light keeps its strength
    for blend, most in ((effect_maker.ALPHA, .98), (effect_maker.ADD, 1.2)):
        m.effect(flies.name, [effect_maker.Piece(m.card(0, blend=blend), 0, 9, c=((0, (1, 1, 1, 1.2)),))], instead=True)
        node, = [n for n in bodies(m.to_bytes())['P0061_HOLLY_BODY'].nodes if n]
        seen = [struct.unpack_from('<f', blk.data, rel + 12)[0] for ps in node.param_sets() for _, ch, _, _, (blk, rel, _) in ps.entries() if ch == 16]
        assert seen and all(abs(a - most * 128) < .01 for a in seen), (blend, seen)
    ramp = np.ones((16, 16, 4))
    ramp[..., 3] = np.arange(256).reshape(16, 16) / 255
    file = shapes.tex(ramp, 1, mask=True)
    assert sorted(file[-1024:][3::4]) == list(range(256)), 'a mask lost steps of its alpha'
    ramp[..., 0] = ramp[..., 3]
    assert list(shapes.tex(ramp, 1, mask=True)[-1024:][::4]) == list(range(256)), 'a mask lost its colours'


if __name__ == '__main__':
    main(*sys.argv[1:])
    print('test_nt_move_effects: ok')
