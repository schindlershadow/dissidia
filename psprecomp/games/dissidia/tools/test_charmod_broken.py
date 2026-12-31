#!/usr/bin/env python3
"""A character folder whose mod.json can't be read (a slip in an editor) keeps what an earlier build installed.
Run: python3 -I test_charmod_broken.py   (no game files needed)"""
import contextlib
import io
import json
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SRC = tempfile.mkdtemp()
os.environ['CHARMOD_SRC'] = SRC
import charmod as C  # noqa: E402
import new_character as nc  # noqa: E402


def put(name, text):
    os.makedirs(os.path.join(SRC, name), exist_ok=True)
    with open(os.path.join(SRC, name, 'mod.json'), 'w', encoding='utf-8') as f:
        f.write(text if isinstance(text, str) else json.dumps(text))


def dropped():
    """the codes a build of all folders takes out of the game, of four that are in it"""
    out = []
    C.added_slots = lambda mods: {40: 'aaa', 41: 'bbb', 42: 'ccc', 43: 'gone'}
    nc.load_manifest = lambda mods: {}
    nc.remove_slot = lambda slot, *a: out.append(slot)
    disc = type('D', (), {'pkg': None})
    text = io.StringIO()
    with contextlib.redirect_stdout(text):
        C.drop_gone_characters(SRC, C.mod_dirs(None), disc)
    return out, text.getvalue()


def main():
    for n, code in (('one', 'aaa'), ('two', 'bbb'), ('three', 'ccc')):
        put(n, {'character': {'code': code}, 'files': {}, 'body': {}})
    assert dropped()[0] == [43]                                # only the character whose folder is gone
    put('two', '{"character": {"code": "bbb",}, "files": {}}')
    got, text = dropped()
    assert got == [43], got
    assert 'mods/two/mod.json' in text and 'stays' in text, text
    put('two', '{"character": {"co')                           # whose it is can't be told: nobody is taken out
    assert dropped()[0] == []
    put('two', '[1]')
    assert dropped()[0] == []
    put('two', {'enabled': False, 'character': {'code': 'bbb'}, 'files': {}, 'body': {}})
    assert dropped()[0] == [41, 43]                            # switched off on purpose
    print('ok test_charmod_broken')


if __name__ == '__main__':
    main()
