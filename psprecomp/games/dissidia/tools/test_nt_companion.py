#!/usr/bin/env python3
"""python3 test_nt_companion.py: Angelo (ntmod/companion.py, runtime/nt_companion.cpp). The model needs the user's NT and disc folders
(NT_DIR, DISC_DIR; default ~/dissidia/ntbuild): without them only the runtime's host test runs."""
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
NT, DISC = (os.path.expanduser(os.environ.get(k, '~/dissidia/ntbuild/' + d)) for k, d in (('NT_DIR', 'nt'), ('DISC_DIR', 'disc0')))


HITS = {8306: 300, 8311: 301, 8312: 302, 8313: 303}


def atkp(d):
    """the hits of an attack part"""
    from charmod_objx import hit_decode
    return [hit_decode(d[8 + 68 * i:76 + 68 * i]) for i in range(struct.unpack_from('<I', d, 4)[0])]


def charmod_hit(disc):
    """any hit of 012's"""
    import charmod
    import charmod_objx as co
    from ntmod.companion import LIKE
    return atkp(next(d for t, tag, d in co.arc_read(bytes(charmod.Disc(disc).read('obj/%s.objx' % LIKE)))[1] if t == 1))[0]


def test_attacks():
    """the constants of her flight and blows are NT's, and Rinoa's moves call her when NT's throw her"""
    import charmod
    import nt_fighter
    from ntmod import companion as C, fighters, moves
    from ntmod.archive import NTArchive
    nt, f = NTArchive(NT), fighters.FIGHTERS['rinoa']
    table = lambda t: moves.ecb(bytes(nt.read('ecb/%s_p_eht110.ecb' % t)))
    rows = {struct.unpack_from('<h', r)[0]: r for r in table('magc')}
    val = lambda n, k: struct.unpack_from('<f', rows[n], moves.MAGC[k])[0]
    hit = lambda n: struct.unpack_from('<h', rows[n], 21)[0]
    near = lambda a, b: abs(a - b) < 1e-4
    for clip, n, start in ('620E', 8411, 0), ('650B', 8419, C.START), ('750B', 8427, C.START), ('751B', 8427, C.START):
        speeds, turn, _, stop, _ = C.FLIES[clip]
        (a, b, h, r, _), = C.STRIKES[clip]
        assert C.LIFE[clip] == start + val(n, 'lifetime') == b and a == speeds[0][0] == start and h == hit(n) and r == val(n, 'size'), clip
        assert near(turn / 100, val(n, 'turn_rate')) and near(stop / 10, val(n, 'homing_stop')) and near(speeds[-1][1], val(n, 'speed_max')), clip
        assert n == 8411 or all(near(x, y) for x, y in zip(C.PLACE[clip], (0, val(n, 'off_y'), val(n, 'off_z')))), clip
    ends = [x for x, _ in C.FLIES['620E'][0][1:]] + [C.LIFE['620E']]
    far = sum(min(val(8411, 'speed') + val(8411, 'accel') * t, val(8411, 'speed_max')) for t in range(C.LIFE['620E']))
    assert abs(sum(v * (b - a) for (a, v), b in zip(C.FLIES['620E'][0], ends)) - far) < 1.      # four steps for NT's acceleration: as far in the end
    (a, b, h, _, y), (c, d, last, *_) = C.STRIKES['750C']
    assert (h, last, b - a, y, c) == (hit(8428), hit(8429), val(8428, 'lifetime'), val(8428, 'off_y'), b) and d - c <= val(8429, 'lifetime')

    m, disc = moves.Moves.of(nt, f['nt']), charmod.Disc(DISC)
    dog, clip = C.Calls(m, disc), {s: k for s, k, _ in m.scripts}
    assert dog.first == 84 and dog.token((4026, 4027)) == 'companion=86,20,4026'
    acts = {a.id: a for a in map(nt_fighter.Action, table('playerattack'))}
    combos = {r[0]: [acts[x] for x in r[3:] if x != nt_fighter.NONE and x not in f['not_steps']] for r in (struct.unpack('<11H', x) for x in table('combo'))}
    charge = moves.charges(moves.ecb(bytes(nt.read('ecb/chargeparam.ecb'))))
    scripts = lambda a: [a.script] if a.script != nt_fighter.NONE else moves.reached_levels(charge[a.charge])
    of = lambda acts_: [x for a in acts_ for s in scripts(a) for x in dog.of[clip[s]]]
    called = {x[0]: of(combos[x[3]]) for x in f['moves'].values()}
    flat = [x for v in called.values() for x in v]
    for want in (25, '620A'), (30, '650B'), (40, '750B'):
        assert want in flat, (want, called)
    for x in f['companion']['rush']:
        assert of([acts[x]]) == [(0, '620E')] and dog.hits([clip[s] for s in scripts(acts[x])]) == [8306]
    for name, tick, start, who in ('620A', 25, 26, 0x4000), ('650B', 30, 30, 0x4000), ('650A', 0, 0, C.FLOOR), ('730E', 0, 0, C.ROOT), (C.INTRO, 0, 0, C.FLOOR), (C.GO, 0, 0, 0x4000):
        e = C.summon(dog.rows, name, tick)                       # on Rinoa herself, never on her foe (argument 9), and on an even tick: the game steps by two and misses the others
        assert (e['start'], e['args'][0], e['args'][9]) == (start, who, 0), e
    strike = next(k for k, v in dog.of.items() if (40, '750B') in v)
    assert set(dog.hits([strike])) == {8312, 8313}
    cannon = next(k for k, v in dog.of.items() if (30, '650B') in v)
    star = next(k for k, v in dog.of.items() if (0, '730B') in v)
    for k, row, end in (cannon, '650A', 30), (star, '730B', 66), (next(k for k, v in dog.of.items() if (0, '730A') in v), '730A', 65535):      # held until she is thrown, or NT takes her from Rinoa (tick 65), or to the end
        t = {'ranged': [], 'keyed': []}
        dog.add(t, k, HITS, {})
        assert [e['end'] for e in t['ranged'] if e['op'] == '0x0C65' and e['args'][1] == dog.rows[C.NUMBER.index(row)]] == [end], row
    t = {'ranged': [], 'keyed': []}
    dog.add(t, strike, HITS, {HITS[8313]})
    assert [e['args'][1] for e in t['ranged'] if e['op'] == '0x0C65' and e['start'] == 40] == [84 + C.NUMBER.index('750B')]


def intro_matches(ch, size):
    """Angelo in Rinoa's intro is where NT has him, in the scene's own size, for as long as Rinoa's scene, and no frame lies between two shots"""
    import numpy as np
    from ntmod import companion as C, fighters, motion, scenes
    from ntmod.archive import NTArchive
    assert tuple(x[0] for x in fighters.RINOA['scene_events'][scenes.INTRO]) == C.SCENE
    nt = NTArchive(NT)
    sk, shots, m = C.item(nt)[0].skeleton, C.intro(nt), ch.motions[-1]
    assert [s.frames for s in shots] == [54, 21, 85, 25] and m.frame_end == 184
    want = np.concatenate([scenes.nt_worlds(sk, s, s.frames) for s in shots])[:, :, :3, 3] * size
    at = [i for i, b in enumerate(ch.bones) if b.name == 'root' or b.name.startswith('angelo_')]
    got = motion.poses(ch, m, np.arange(185.0))[:, at][..., :3, 3]
    assert np.abs(got - want).max() < 2e-3, np.abs(got - want).max()
    for cut in 54, 75, 160:                                      # what a high frame rate shows just before the cut is still the shot before
        late = motion.poses(ch, m, np.array([cut - .1]))[0][at][:, :3, 3]
        assert np.abs(late - want[cut - 1]).max() < 2e-3, cut


def test_companion():
    import charmod
    import charmod_objx as co
    from ntmod import companion
    from ntmod.archive import NTArchive
    from ntmod.body import Character
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR', '/var/tmp')) as out:
        os.makedirs(out + '/install')
        open(out + '/install/abilities.add', 'w').write('abilities.add 1\nbuilt-charid 41\nobj add 3000 %s\n' % ('00' * 0x44))
        like = charmod_hit(DISC)
        records = {n: {**like, 'name': 'NT_%d' % n, 'id': '0x%04X' % i} for n, i in HITS.items()}
        size = companion.SIZE * 1.05
        rows = companion.write(NTArchive(NT), charmod.Disc(DISC), out, {'companion': {'first': 84, 'hits': records, 'scene_size': size}})
        gmo, objx = (open(out + '/install/obj/w_rin201' + x, 'rb').read() for x in ('.gmo', '.objx'))
        ch = Character.load(gmo)
        assert len(ch.bones) <= 128 and len(gmo) < 19.92e6, (len(ch.bones), len(gmo))
        names = [m.name.strip('_') for m in ch.motions]
        assert len(set(names)) == 35 and names[2] == '620C' and names[-1] == companion.INTRO, names
        intro_matches(ch, size)
        draws = [tuple(map(tuple, sorted(map(sorted, g['positions'][g['tris']].round(4).reshape(-1, 9).tolist())))) for i in range(len(ch.parts[0].meshes)) for g in ch.mesh_geometry(0, i)]
        assert len(set(draws)) == len(draws), 'a part is there twice'
        lines = [x.split() for x in open(out + '/install/abilities.add').read().splitlines()]
        new = {int(x[2]): bytes.fromhex(x[3]) for x in lines if x[:2] == ['obj', 'add']}
        mine = {v[8]: k for k, v in new.items() if v[0x34:].split(b'\0')[0] == b'w_rin201'}
        assert mine == {0: 3001, 1: 3002, 8: 3003, 9: 3004}      # the game loads with an owner the W_ records with the same manikin (1) and assist (8) bits ...
        assert all(struct.unpack_from('<2H', new[k]) == (k, 3001) and new[k][0x24:0x2B] == b'W_RIN20' for k in mine.values())      # ... and the same five letters as his P_RIN200
        added = [(int(x[1]), bytes.fromhex(x[2])) for x in lines if x[0] == 'wpnp']
        assert [i for i, _ in added] == list(range(84, 84 + 36)) == rows
        scripts = [struct.unpack_from('<H', r, 0x1C)[0] for _, r in added]
        assert scripts.pop() == 0 and struct.unpack_from('<h', added[-1][1], 0x10)[0] == 16      # the row that only sends her away
        for i, r in added:
            assert struct.unpack_from('<I', r)[0] == i and r[4] == 41 and [struct.unpack_from('<H', r, a)[0] for a in (8, 0x2A, 0x2C, 0x2E)] == [mine[0], mine[1], mine[8], mine[9]] and len(r) == 0x3C
            assert struct.unpack_from('<H', r, 6)[0] == (0x100 if struct.unpack_from('<h', r, 0x10)[0] & 8 else 0x120) and i + struct.unpack_from('<h', r, 0xC)[0] in rows
        parts = {t: d for t, _, d in co.arc_read(objx)[1]}
        assert set(parts) == {7, 8, 5, 1} and [struct.unpack_from('<H', parts[7], 8 + 8 * i)[0] for i in range(35)] == scripts
        assert {int(h['id'], 16) for h in atkp(parts[1])} == set(HITS.values())
        balls = {struct.unpack_from('<I', parts[5], 16 + 32 * i)[0] for i in range(struct.unpack_from('<I', parts[5], 8)[0])}
        assert {parts[5][16 + 32 * i + 4] for i in range(len(balls))} == {4}      # the kind that strikes; 0 to 3 are bodies that get hit
        for i, name in enumerate(companion.NUMBER):              # she strikes in these clips, each window with a volume that is there
            at, end = (*struct.unpack_from('<35I', parts[8], 8), len(parts[8]))[i:i + 2]
            t = co.ev_decode(parts[8][at:end])
            windows = [(e['start'], e['end'], *e['args']) for e in t['ranged'] if e['op'] == '0x0200']
            assert t['motion'] == i and [(a, b, h) for a, b, h, _ in windows] == [(a, b, HITS[h]) for a, b, h, *_ in companion.STRIKES.get(name, ())] and {x[3] for x in windows} <= balls, name
            assert (sum(e['op'] == '0x0548' for e in t['ranged']) > 0) == (name in companion.FLIES), name
        try:
            companion.write(NTArchive(NT), charmod.Disc(DISC), out, {'companion': {'first': 84}}, log=lambda x: None)
        except ValueError as e:
            assert '120' in str(e)                               # her rows are there already: her moves would call others
        else:
            raise AssertionError('wrong rows were written')
        for m in ch.motions:                                     # only her waits go on for ever: everything else has to end
            assert (struct.unpack('<I', next(x.payload for x in m.extra if x.type == 0x80B4))[0] == 1) == (m.name.strip('_') in ('620C', '650F')), m.name
        assert companion.write.__code__ and os.listdir(out + '/install/textures')
        simple_dog(out, ch)


def simple_dog(package, full):
    """her far stand-in, which is also what another player is sent: a shape and a picture of its own on her bones, with her clips"""
    import json
    import model_lod
    import netpack
    import numpy as np
    from dfx import gim
    from ntmod import simple
    from ntmod.body import Character
    obj = package + '/install/obj/w_rin201'
    simple.stand_ins(package, {}, 'rin200')
    sent = {f['path']: f for f in json.load(open(package + '/share/list.json'))['files']}
    assert set(sent) == {'install/obj/w_rin201.gmo', 'install/obj/w_rin201.objx'}, sent
    got = {p: netpack.decode(open(package + '/share/%s.dlt' % f['sha256'], 'rb').read(), b'') for p, f in sent.items()}
    assert got['install/obj/w_rin201.objx'] == open(obj + '.objx', 'rb').read()
    far = Character.load(got['install/obj/w_rin201.gmo'])
    assert [b.name for b in far.bones] == [b.name for b in full.bones] and [m.name for m in far.motions] == [m.name for m in full.motions]
    geometry = lambda ch: [g for i in range(len(ch.parts[0].meshes)) for g in ch.mesh_geometry(0, i)]
    points = lambda ch: np.concatenate([g['positions'] for g in geometry(ch)])
    count = sum(len(np.asarray(g['tris']).reshape(-1, 3)) for g in geometry(far))
    assert 700 < count <= 900, count
    assert np.allclose(points(far).min(0), points(full).min(0), atol=.03) and np.allclose(points(far).max(0), points(full).max(0), atol=.03)
    theirs = {p for p in map(tuple, points(full).round(4).tolist())}
    assert sum(tuple(p) in theirs for p in points(far).round(4).tolist()) < .02 * len(points(far)), 'points of the full model'
    assert len(far.textures) == 1 and gim.decode(far.textures[0].gim).shape[:2] == (256, 256)
    assert open(obj + '.lod', 'rb').read() == model_lod.build(obj + '.gmo', got['install/obj/w_rin201.gmo'])[0]


def test_runtime():
    game = os.path.join(HERE, '..')
    gen = os.environ.get('PSPRECOMP_OUTPUT_DIR', os.path.join(game, '..', '..', 'work', 'output'))
    with tempfile.TemporaryDirectory() as out:
        subprocess.run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Wno-unused-parameter', '-I' + game + '/../../runtime/include', '-I' + gen + '/include',
                        '-I' + game + '/runtime', '-o', out + '/t', game + '/tests/test_nt_companion.cpp'], check=True)
        subprocess.run([out + '/t'], check=True)


if __name__ == '__main__':
    parts = [test_runtime] + ([test_attacks, test_companion] if os.path.isdir(NT) and os.path.isdir(DISC) else [])
    if len(parts) == 1:
        print('no NT / disc folder: her model is not checked')
    for part in parts:                                           # test_nt_companion.py NAME..: only these
        if part.__name__ in (sys.argv[1:] or [part.__name__]):
            part()
    print('ok')
