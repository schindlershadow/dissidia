"""nt_fighter.own_banks: a built fighter and his assist play from banks of their own. Needs NT_FIGHTER_OBJX=<package>/install/obj/p_<code>.objx"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import charmod_fep as FX  # noqa: E402
import charmod_objx as co  # noqa: E402
import voice_bank as VB  # noqa: E402
from ntmod import fighters  # noqa: E402

objx = os.environ.get('NT_FIGHTER_OBJX')
if not objx:
    sys.exit(print('skipped: NT_FIGHTER_OBJX is not set') or 0)
read = lambda path: open(path, 'rb').read()
code = re.search(r'p_(\w+)\.objx$', objx)[1]
f = next(f for f in fighters.FIGHTERS.values() if f['code'] == code)
voice = os.path.join(os.path.dirname(objx), '..', 'voice', 'en', 'battle', 'voice_p_%s%s_00.scd')
words = lambda data, step: [v for v, in struct.iter_unpack('<I', data[:len(data) // 4 * 4])][::step]
for end, more in ('', 0), ('_a', 500):
    parts = {t: x for t, _, x in co.arc_read(read(objx.replace('.objx', end + '.objx')))[1]}
    assert VB.Bank.parse(parts[14]).bank_id == f['bank'] + more, end
    assert VB.Bank.parse(read(voice % (code, end))).bank_id == f['bank'] + 100 + more, end
    named = {v // 100 for v in words(parts[8], 1) if 1000000 <= v < 22000000 and {v // 100 % 1000, v // 100 - f['bank']} & {0, 100, 500, 600} and v != 2410003}      # (that one is in 012's own Yuna: a slip of her 21410003)
    assert named == {f['bank'], f['bank'] + 100}, (end, named)            # (the game adds 50000 to an assist's)
    rows = words(FX._fep().Mpk.from_bytes(parts[4]).get(0x5A)[16:], 4)
    assert {v for v in rows if v >= 1000000} == {(f['bank'] + more) * 100}, end
print('ok')
