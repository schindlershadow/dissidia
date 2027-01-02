#!/usr/bin/env python3
"""Self-test: what a shared mod or an ISO patch names can't leave the mods folder or put code into the build (no game files).
Run: python3 -I test_safe_path.py"""
import json
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SRC = tempfile.TemporaryDirectory()
os.environ['CHARMOD_SRC'] = SRC.name
import charmod as C  # noqa: E402
import new_character as nc  # noqa: E402
import xdelta_code as XC  # noqa: E402

OUTSIDE = ('../build/run', 'obj/../../x', '/etc/x', '..\\x', 'C:/x', './C:/x', 'C:x', 'obj/.. /x', 'obj/.../x', '', 'obj//x', 'a\nb')
INSIDE = ('obj/p_tst100.objx', 'menu/en/menu_lpk_label_gim_0.bin', 'by_crc/0278a0ef.bin', 'textures/00ff.png', 'a..b/c.bin')


def refused(f, *a):
    try:
        f(*a)
    except SystemExit as e:
        return str(e.code)
    raise AssertionError('not refused: %r' % (a,))


def mod(name, **over):
    m = {'character': {'code': 'tst100', 'name': 'T', 'based_on': 'for100'}, 'files': {}, 'avatars': {}}
    m.update(over)
    d = os.path.join(SRC.name, name)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, 'mod.json'), 'w') as f:
        json.dump(m, f)
    return name


def test_files_keys():
    for p in OUTSIDE:
        for kind in ({}, {'kind': 'retail'}):
            msg = refused(C.load_mod, mod('m', files={p: 'files/a.bin'}, **kind))
            assert 'mods/m/mod.json' in msg, msg
    m = C.load_mod(mod('m', files=dict({p: 'files/a.bin' for p in INSIDE}, _info='help text: ../ is fine here', _auto=True)))
    assert len(m['files']) == len(INSIDE) + 2


def test_move_names_keys():
    for bad in ({'zz': {'cmd': '0xA2'}}, {'': {}}, {'-1': {}}, {'100': {}}, {'0A': 'text'}, []):
        msg = refused(C.load_mod, mod('m', move_names=bad))
        assert 'mods/m/mod.json' in msg and 'move_names' in msg, msg
    C.load_mod(mod('m', move_names={'_note': 'x', '0A': {'cmd': '0xA2'}, '0x1f': {}}))
    C.load_mod(mod('m', move_names=None))


def test_a_bad_key_left_in_extra_abilities():
    import roster_mainbin as RM
    with tempfile.TemporaryDirectory() as t:
        p = os.path.join(t, 'extra_abilities.json')
        with open(p, 'w') as f:
            json.dump({'abc': {'zz': {'cmd': '0xA2'}, '0A': {'cmd': '0xA2'}}}, f)
        assert RM.load_ability_names(p) == {'abc': {10: {'cmd': '0xA2'}}}


def test_code_and_pictures():
    for code in ('../../x', 'a/b', 'toolong1', '', 'A b', 5):
        refused(C.load_mod, mod('m', character={'code': code, 'name': 'T', 'based_on': 'for100'}))
    refused(C.load_mod, mod('m', avatars={'hud': {'picture': '../../x.png'}}))
    refused(C.load_mod, mod('m', avatars={'hud': {'_files': ['menu/ok.bin', '../../x.bin']}}))
    C.load_mod(mod('m', avatars={'_info': 'x', 'hud': {'picture': 'avatars/hud.png'}, 'logo': {'picture': None}}))


def test_new_character_out():
    with tempfile.TemporaryDirectory() as d:
        out = nc.Out(os.path.join(d, 'mods'), False)
        out.write('obj/a.bin', b'x')
        assert os.path.isfile(os.path.join(d, 'mods', 'obj', 'a.bin'))
        refused(out.write, '../a.bin', b'x')
        with open(os.path.join(d, 'keep'), 'w'):
            pass
        refused(out.remove, '../keep')
        assert sorted(os.listdir(d)) == ['keep', 'mods']


def test_install_files():
    """Whatever part of the build made a name, nothing is written when one is outside."""
    with tempfile.TemporaryDirectory() as d:
        mods = os.path.join(d, 'mods')
        refused(C.install_files, mods, {'a.bin': b'a', '../b.bin': b'b'})
        assert os.listdir(d) == []
        assert C.install_files(mods, {'a.bin': b'a', 'obj/b.bin': b'b'}) == ['a.bin', 'obj/b.bin']
        assert C.install_files(mods, {'a.bin': b'a', 'obj/b.bin': b'c'}) == ['obj/b.bin']


def test_old_record_of_an_outside_file():
    """An install record an older version wrote: the file outside is not deleted and the build is not stopped."""
    with tempfile.TemporaryDirectory() as d:
        mods = os.path.join(d, 'mods')
        os.makedirs(os.path.join(mods, 'obj'))
        for p in (os.path.join(d, 'keep'), os.path.join(mods, 'obj', 'a.bin')):
            with open(p, 'w'):
                pass
        state = {'../keep': 'x', 'obj/a.bin': 'x', 'obj/b.bin': 'x'}
        C.remove_files(mods, ['../keep', 'obj/a.bin'], state)
        assert os.path.exists(os.path.join(d, 'keep')) and not os.path.exists(os.path.join(mods, 'obj', 'a.bin'))
        assert state == {'obj/b.bin': 'x'}, state


def test_avatar_options():
    """generated_from.options holds picture options, never where the build writes."""
    got = C.avatar_options({'options': {'mods': '/x', 'code': '../x', 'model': '/etc/x', 'tile_cutout': True, 'hud_from': 'slidein'}})
    assert got == {'tile_cutout': True, 'hud_from': 'slidein'}, got
    assert C.avatar_options({}) == {}


def test_code_stamp_is_no_code():
    """A mod.json's code_stamp reaches the generated C++ only as the hash it should be."""
    bad = 'x", 0, 0, 0, 0, 0, 0}}; int evil = system("id"); //'
    fn = [(0x089E0000, 'xm0_m')]
    with tempfile.TemporaryDirectory() as d:
        try:
            XC.write_set(d, [{'folder': 'm', 'stamp': bad, 'module': 2, 'fns': fn, 'blob': (0, 0, 0)}], {}, [], [])
        except ValueError:
            pass
        p = os.path.join(d, 'dispatch.cpp')
        assert not os.path.exists(p) or 'evil' not in open(p).read()
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, 'code'))
        with open(os.path.join(d, 'code', 'EBOOT.BIN'), 'wb') as f:
            f.write(b'\x7fELF')
        real = XC.X.code_stamp(d)
        assert re.fullmatch('[0-9a-f]{16}', real)
        assert XC.stamp_of(d, {'code_stamp': bad}) == real                      # not a hash: the folder's own
        assert XC.stamp_of(d, {}) == real
        assert XC.stamp_of(d, {'code_stamp': '0123456789abcdef'}) == '0123456789abcdef'   # what the game compares with


if __name__ == '__main__':
    bad = 0
    for k, f in sorted(globals().items()):
        if k.startswith('test_') and callable(f):
            try:
                f()
                print('ok', k)
            except Exception as e:
                bad += 1
                print('FAIL', k, type(e).__name__, e)
    SRC.cleanup()
    sys.exit(1 if bad else 0)
