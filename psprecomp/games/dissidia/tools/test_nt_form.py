#!/usr/bin/env python3
"""A second form for added fighters in roster_mainbin.py (docs/roster.md "Forms"), on a synthetic main.bin: the game's ten jobp records stay as they are, the new
ones are numbers 10 and up, the chrp rows point at them with the mask of their key. What the runtime does with the same token: tests/run_roster_hooks_test.sh.
Run: python3 -I test_nt_form.py"""
import os
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import charmod  # noqa: E402
import roster_mainbin as R  # noqa: E402
import test_roster_mainbin as T  # noqa: E402

JOBS = struct.pack("<II", 4, 10) + b"".join(bytes([i]) + bytes((31 * i + k) & 0xFF for k in range(1, 0x70)) for i in range(10))
RECORD = {k: R.form_record(k, [{"effect": 55, "remap": [(1, 11), (2, 12)]}, {"variant": 1, "stats": 22, "boost": (0, 2), "effect": 54}]) for k in ("ex", "always")}


def main_bin():
    _, ents = R.mpk_unpack(T.main_bin())
    head, aents = R.arc_unpack(ents[2][2])
    ents[2][2] = R.arc_pack(head, aents + [["jobp", 1, JOBS]])
    return R.mpk_pack(b"MPK \x06\x06\x07\x20", ents)


def row(data, char):
    c = T.tables(data)["chrp"]
    return next(c[8 + 0x90 * i:8 + 0x90 * (i + 1)] for i in range(struct.unpack_from("<I", c, 4)[0]) if c[8 + 0x90 * i] == char)


def test_record():
    for key, r in RECORD.items():
        assert len(r) == 0x70 and r[2] == 2 and r[3] == 0 and r[6] == (key == "always"), r.hex()
        f0, f1 = r[0x10:0x30], r[0x30:0x50]
        assert struct.unpack_from("<Bb6h", f0) == (0xFF, 0, -1, 0, 0, -1, 55, 0) and struct.unpack_from("<9h", f0, 0xE) == (-1, 1, 11, 2, 12, -1, -1, -1, -1), f0.hex()
        assert struct.unpack_from("<Bb6h", f1) == (1, key == "ex", 22, 0, 2, -1, 54, 0) and f1[0x10:] == b"\xff" * 16, f1.hex()


def test_form_record():
    base, chars = main_bin(), [(35, "rin200", 9), (36, "abc100", 21)]
    plain = R.build(base, chars, log=lambda *_: None)
    assert T.tables(plain)["jobp"] == JOBS and row(plain, 35)[8] == 0                    # no form asked for: the table as it was
    out = R.build(base, chars, log=lambda *_: None, forms={35: ("ex", RECORD["ex"]), 36: ("always", RECORD["always"])})
    job = T.tables(out)["jobp"]
    assert job[:4] == JOBS[:4] and struct.unpack_from("<I", job, 4)[0] == 12 and job[8:8 + 0x460] == JOBS[8:] and len(job) == 8 + 12 * 0x70
    a, b = job[0x468:0x4D8], job[0x4D8:]
    assert a[0] == 10 and a[1:] == RECORD["ex"][1:] and b[0] == 11 and b[1:] == RECORD["always"][1:]
    assert row(out, 35)[8] == 10 and row(out, 36)[8] == 11
    mask = [struct.unpack_from("<I", row(out, c), 12)[0] for c in (35, 36)]
    assert mask == [0xA, 0] and a[6] != 1 and b[6] == 1
    for c in (1, 9, 21, 34):
        assert row(out, c) == row(base, c), c



def test_package_check():
    """charmod package compares its additions with the build: the runtime makes the jobp record, so that one may differ and nothing else"""
    base, quiet = main_bin(), lambda *_: None
    plain = R.build(base, [(35, "rin200", 9)], log=quiet)
    formed = R.build(base, [(35, "rin200", 9)], log=quiet, forms={35: ("ex", RECORD["ex"])})
    back = charmod.with_jobp_of(formed, base)
    assert formed != plain and T.tables(back)["jobp"] == JOBS and charmod.with_jobp_of(plain, base) == plain
    assert [k for k, v in T.tables(back).items() if v != T.tables(formed)[k]] == ["jobp"] and back != plain      # (his chrp row still counts)

def test_token():
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "roster.txt")
        open(p, "w").write("35 rin200 28 nm=Rinoa %s\n* x 9\n" % R.form_token("ex", RECORD["ex"], ("Combine", "Angel Wing")))
        assert open(p).read().split()[4].endswith(",Combine:Angel_Wing")
        assert R.read_roster_forms(p) == {35: ("ex", RECORD["ex"])}


if __name__ == "__main__":
    for t in (test_record, test_form_record, test_package_check, test_token):
        t()
        print("ok", t.__name__)
