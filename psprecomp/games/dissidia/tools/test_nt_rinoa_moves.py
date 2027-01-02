"""python3 tools/test_nt_rinoa_moves.py - Rinoa's moves (fighters.py), the ones that make no sense and the ones the converter has to add to. The second half reads the user's own NT: DISSIDIA_NT=<NT install>"""
import collections
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import charmod_magi as cm
import nt_fighter
from ntmod import fighters as F, moves as M

f = F.FIGHTERS['rinoa']
more = lambda x: x[4] if len(x) > 4 else {}
assert f['recipe'] is F.RINOA and F.RINOA['rig'] == 'models/p_rin200_1p.gmo' and F.RINOA['mod']['code'] == 'rin200'
assert [x[13:-4] for x in F.RINOA['mod']['models']] == ['1p', '2p', '3p', '1p_a', '2p_a', '3p_a', '1p_w'] and len(F.FIGHTERS['noctis']['recipe']['mod']['models']) == 9

YUNA = {0x2A5: 1, 0x2A7: 27, 0x2AD: 1, 0x2AE: 12, 0x2B0: 1, 0x2B2: 1, 0x2B8: 8, 0x2B9: 1, 0x2BA: 1, 0x2BB: 19, 0x2BC: 36}           # 012's commands of Yuna that stand by themselves, the level each comes at
moves = f['moves']
assert set(YUNA) <= set(moves) and all(more(x).get('copy') in [y[0] for y in moves.values()] for c, x in moves.items() if c not in YUNA)
assert len({x[0] for x in moves.values()}) == len(moves)
levels = collections.Counter(more(x).get('learn', YUNA.get(c)) for c, x in moves.items())
assert None not in levels and all(n <= 3 for level, n in levels.items() if level > 1), levels
for _, name, help_, *_ in moves.values():
    lines = help_.split('\n')
    assert len(lines) <= 2 and all(len(x) <= 35 for x in lines) and lines[0].split(']')[0] in ('[Close', '[Mid', '[Long'), help_
assert set(f['weights']) == set(moves) - set(YUNA) and set(f['weights'].values()) <= set(YUNA)          # the computer knows every attack
assert all(x in F.GEAR for x in f['gear']) and len(set(f['gear'])) == len(f['gear'])
assert set(f['chase']) == set(M.CHASE) and {8414, 8436} <= set(f['without'])
form = f['form']
mask = {c: more(x)['forms'] for c, x in moves.items()}
assert form['key'] in ('ex', 'always') and len(form['names']) == 2 and len(form['motions']) <= 4 and set(form['shown']) | set(form['hidden']) | set(form['glow']) <= {'wep0', 'wep1', 'wep2', 'wep3'} and set(form['glow']).isdisjoint(form['shown'])
for bit in (1, 2):                                                                                      # either form has four bravery and four HP attacks for the floor and the air
    assert sum(mask[c] & bit != 0 for c in moves) == 16
for name, _ in f['ex_mode']:
    assert len(name) <= 24
assert all(len(x) <= 32 for _, text in f['ex_mode'] for x in text.split('\n')) and all(text.count('\n') < 6 for _, text in f['ex_mode'])

nt_dir = os.environ.get('DISSIDIA_NT')
# what stands on the floor since it is `raise`d down there has its picture there already
from ntmod import move_lights
assert f['raise'][8450] == -5 and 8450 not in move_lights.OF['eht110']['down']
if not nt_dir:
    sys.exit(print('ok; NT skipped: DISSIDIA_NT is not set') or 0)
from ntmod.archive import NTArchive
nt = NTArchive(nt_dir)
m = M.Moves.of(nt, f['nt'])
table = lambda t: M.ecb(bytes(nt.read('ecb/%s.ecb' % t)))
link = lambda r, o: struct.unpack_from('<h', r, o)[0]
acts = {a.id: a for a in map(nt_fighter.Action, table('playerattack_p_eht110'))}
combos = {r[0]: [acts[x] for x in r[3:] if x != nt_fighter.NONE] for r in (struct.unpack('<11H', x) for x in table('combo_p_eht110'))}
charge = M.charges(table('chargeparam'))
for c, x in moves.items():
    first, hp, second = combos[x[3]][0], 0x2B5 <= c <= 0x2C4, mask[c] == 2
    assert {a.id for a in combos[x[3]]} & {8262, 8263} <= set(f['not_steps'])                  # (Angelo's rush ends three strings and needs the waiting dog)
    assert first.hp == hp and all((F.RINOA_FORM[0] <= a.id <= F.RINOA_FORM[1]) == (second and x[1] != 'Wishing Star') for a in combos[x[3]] if a.id not in (8262, 8263)), x        # (Wishing Star: Combine's steps, her wait has a clip of its own)
    if 'type' in more(x):
        assert (more(x)['type'], more(x)['phase']) == ('hp' if hp else 'brave', 'midair' if first.air else 'ground'), x
held = {a.charge for x in moves.values() for a in combos[x[3]] if a.charge != nt_fighter.NONE and a.hp}
assert [M.reached_levels(charge[k]) for k in sorted(held)] == [[10085], [10087], [10094], [10100], [10085], [10087]]                 # (Wishing Star's two once more in Angel Wing: eight, all the runtime takes)
clip_of = {s: k for s, k, _ in m.scripts}
assert [M.second(s, clip_of) - s for s in (1, 101, 10050, 10061, 10085, 10092, 10093, 10094, 10103, nt_fighter.NONE)] == [0, 0, 20000, 20000, 20000, 20000, 0, 0, 0, 0]
names = list(M.clips(nt, f))
assert {n for n in (*form['ends'], *(n for _, n in form['motions'].values()))} <= set(names)

# NT's shots that leave a child at birth and another at the end: both come, whichever way
nt_rows = {link(r, 0): r for r in table('magc_p_eht110')}
both = [n for n, r in nt_rows.items() if link(r, M.BORN) != -1 and link(r, M.END) != -1]
assert sorted(both) == [8407, 8409, 8420, 8422, 8470, 8481], sorted(both)


def family(rows, fired, also=None):
    """every projectile a throw can bring about -> {number: how often}, as NT (both children) or as 012 (one)"""
    seen, todo = collections.Counter(), [x for n in fired for x in (n, *(also or {}).get(n, ()))]
    while todo:
        n = todo.pop()
        seen[n] += 1
        assert also is None or -1 in (link(rows[n], M.BORN), link(rows[n], M.END)), n
        todo += {c for o in M.LEAVES if (c := link(rows[n], o)) != -1}                     # (it ends on a wall or by itself: the same one comes)
    return seen


rows = M.without(nt_rows, {}, (8414, 8436))
for shot, throw in ((8407, 8407), (8409, 8407), (8420, 8419), (8422, 8419), (8470, 8468), (8481, 8479)):
    new, also, clones = M.one_child(rows, [throw])
    want, got = family(rows, [throw]), family(new, [throw], also)
    got = collections.Counter({x: got[x] + sum(got[c] for c, like in clones.items() if like == x) for x in want})
    assert shot in want and got == want, (shot, want, got, also, clones)
    hit = lambda fam, table_: collections.Counter({n: k for n, k in fam.items() if link(table_[n], 21) != -1})
    assert hit(family(rows, [throw]), rows) == hit(family(new, [throw], also), new)                            # nothing strikes twice
    todo, all_ = [throw, *also.get(throw, ())], []
    while todo:
        n = todo.pop()
        if n not in all_:
            all_.append(n)
            todo += [c for o in M.LEAVES if (c := link(new[n], o)) != -1]
    magic = {n: 4000 + i for i, n in enumerate(all_)}
    hits = {link(new[n], 21): (0x7000, False) for n in magic}
    magi = cm.Magi(pool_bits=[0])
    M.projectiles(magi, list(new.values()), magic, hits, {1: 1})
    assert len(magi.records) == len(magic)

# her volumes have a place in 012, and the attacks' are the two that are used
groups = {v[0]: 100 + i for i, v in enumerate(m.volumes) if v[3] in M.BONES and v[0] not in (10, 12)}
names = ['root', 'chest', 'l_tibia', 'r_tibia', 'r_foot', 'hip', 'head', 'l_hand', 'r_hand', 'l_wep', 'r_wep']
M.volumes(struct.pack('<4I', 1, 2, 0, 0), m.volumes, {g: 100 + i for i, g in enumerate(dict.fromkeys(groups))}, names)
used = {e['args'][1] for t in m.timelines.values() for e in t['ranged'] if e['op'] in ('0x0221', '0x0823')}
assert used == {20, 21} and {v[3] for v in m.volumes if v[0] in used} == {1, 59}
print('ok')
