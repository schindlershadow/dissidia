#!/usr/bin/env python3
"""python3 -I test_ability_add.py: text escaping and parsing of abilities.add (the disc based round trip is tests/run_ability_merge_test.sh)."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ability_add as aa  # noqa: E402
import roster_mainbin as rm  # noqa: E402
import test_roster_mainbin as T  # noqa: E402


def test_escape():
    for s in ['', 'plain', 'a\nb', 'back\\slash', '\x10ŁａAdditional Effect: chase\x1b', 'café']:
        assert aa.unesc(aa.esc(s)) == s, s
        assert all(0x20 <= ord(c) < 0x7F for c in aa.esc(s))


def test_parse():
    ad = aa.Additions('abilities.add 1\nnames-base 5\nhelp-base 7\nablt 00\nname en 0 Hi\\nthere\nhelp en 2 x y z\n', 'f')
    assert ad.names_base == 5 and ad.help_base == 7
    assert ad.names == {'en': {0: 'Hi\nthere'}} and ad.helps == {'en': {2: 'x y z'}}
    assert ad.ops == [['ablt', '00']]


def test_taken_number():
    """two folders with the same charId: the second one's fighter is left out, and so are the abilities the first has none of by that number"""
    head, ents = rm.mpk_unpack(T.main_bin())
    ents[0][2] = T.arc([('wpnp', struct.pack('<II', 1, 0))])
    main, none = rm.mpk_pack(head, ents), lambda p: {}[p]
    row = aa.Main(main).chrp[0]
    folder = lambda name, *low: aa.Additions('abilities.add 1\nnames-base 0\nhelp-base 0\nchrp %s\n' % (bytes([35]) + row[1:]).hex() + ''.join('ablt %s\n' % T.ability(35 << 8 | x, 35).hex() for x in low), name)
    got = aa.Main(aa.apply(main, none, [folder('a', 2, 3), folder('b', 1, 2)], log=lambda *_: None)[0])
    assert [aa.rid(r) for r in got.ablt if r[1] == 35] == [0x2302, 0x2303]
    other = aa.Main(aa.apply(main, none, [folder('b', 1, 2)], log=lambda *_: None)[0])
    assert [aa.rid(r) for r in other.ablt if r[1] == 35] == [0x2301, 0x2302]


if __name__ == '__main__':
    test_escape()
    test_parse()
    test_taken_number()
    print('ok test_ability_add')
