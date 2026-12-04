#!/usr/bin/env python3
"""python3 -I test_ability_add.py: text escaping and parsing of abilities.add (the disc based round trip is tests/run_ability_merge_test.sh)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ability_add as aa  # noqa: E402


def test_escape():
    for s in ['', 'plain', 'a\nb', 'back\\slash', '\x10ŁａAdditional Effect: chase\x1b', 'café']:
        assert aa.unesc(aa.esc(s)) == s, s
        assert all(0x20 <= ord(c) < 0x7F for c in aa.esc(s))


def test_parse():
    ad = aa.Additions('abilities.add 1\nnames-base 5\nhelp-base 7\nablt 00\nname en 0 Hi\\nthere\nhelp en 2 x y z\n', 'f')
    assert ad.names_base == 5 and ad.help_base == 7
    assert ad.names == {'en': {0: 'Hi\nthere'}} and ad.helps == {'en': {2: 'x y z'}}
    assert ad.ops == [['ablt', '00']]


if __name__ == '__main__':
    test_escape()
    test_parse()
    print('ok test_ability_add')
