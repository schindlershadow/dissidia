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


def test_companion():
    import charmod
    import charmod_objx as co
    from ntmod import companion
    from ntmod.archive import NTArchive
    from ntmod.body import Character
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR', '/var/tmp')) as out:
        os.makedirs(out + '/install')
        open(out + '/install/abilities.add', 'w').write('abilities.add 1\nbuilt-charid 41\nobj add 3000 %s\n' % ('00' * 0x44))
        rows = companion.write(NTArchive(NT), charmod.Disc(DISC), out, {})
        gmo, objx = (open(out + '/install/obj/w_rin201' + x, 'rb').read() for x in ('.gmo', '.objx'))
        ch = Character.load(gmo)
        assert len(ch.bones) <= 128 and len(gmo) < 19.92e6, (len(ch.bones), len(gmo))
        names = [m.name.strip('_') for m in ch.motions]
        assert len(set(names)) == 34 and names[2] == '620C', names
        draws = [tuple(map(tuple, sorted(map(sorted, g['positions'][g['tris']].round(4).reshape(-1, 9).tolist())))) for i in range(len(ch.parts[0].meshes)) for g in ch.mesh_geometry(0, i)]
        assert len(set(draws)) == len(draws), 'a part is there twice'
        lines = [x.split() for x in open(out + '/install/abilities.add').read().splitlines()]
        new = {int(x[2]): bytes.fromhex(x[3]) for x in lines if x[:2] == ['obj', 'add']}
        mine = {v[8]: k for k, v in new.items() if v[0x34:].split(b'\0')[0] == b'w_rin201'}
        assert mine == {0: 3001, 1: 3002, 8: 3003, 9: 3004}      # the game loads with an owner the W_ records with the same manikin (1) and assist (8) bits ...
        assert all(struct.unpack_from('<2H', new[k]) == (k, 3001) and new[k][0x24:0x2B] == b'W_RIN20' for k in mine.values())      # ... and the same five letters as his P_RIN200
        added = [(int(x[1]), bytes.fromhex(x[2])) for x in lines if x[0] == 'wpnp']
        assert [i for i, _ in added] == list(range(84, 84 + 34)) == rows
        scripts = {struct.unpack_from('<H', r, 0x1C)[0] for _, r in added}
        for i, r in added:
            assert struct.unpack_from('<I', r)[0] == i and r[4] == 41 and [struct.unpack_from('<H', r, a)[0] for a in (8, 0x2A, 0x2C, 0x2E)] == [mine[0], mine[1], mine[8], mine[9]] and len(r) == 0x3C
            assert struct.unpack_from('<H', r, 6)[0] == 0x120 and i + struct.unpack_from('<h', r, 0xC)[0] in rows
        parts = {t: d for t, _, d in co.arc_read(objx)[1]}
        assert set(parts) == {7, 8, 5} and {struct.unpack_from('<H', parts[7], 8 + 8 * i)[0] for i in range(34)} == scripts
        for m in ch.motions:                                     # only her waits go on for ever: everything else has to end
            assert (struct.unpack('<I', next(x.payload for x in m.extra if x.type == 0x80B4))[0] == 1) == (m.name.strip('_') in ('620C', '650F')), m.name
        assert companion.write.__code__ and os.listdir(out + '/install/textures')


def test_runtime():
    game = os.path.join(HERE, '..')
    gen = os.environ.get('PSPRECOMP_OUTPUT_DIR', os.path.join(game, '..', '..', 'work', 'output'))
    with tempfile.TemporaryDirectory() as out:
        subprocess.run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Wno-unused-parameter', '-I' + game + '/../../runtime/include', '-I' + gen + '/include',
                        '-I' + game + '/runtime', '-o', out + '/t', game + '/tests/test_nt_companion.cpp'], check=True)
        subprocess.run([out + '/t'], check=True)


if __name__ == '__main__':
    test_runtime()
    if os.path.isdir(NT) and os.path.isdir(DISC):
        test_companion()
    else:
        print('no NT / disc folder: her model is not checked')
    print('ok')
