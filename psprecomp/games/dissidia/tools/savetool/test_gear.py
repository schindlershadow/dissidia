#!/usr/bin/env python3
"""Check of savetool's gear commands on two copies of your own saves (an older BACKUP and a SAVE with a changed set).
Usage: SAVETOOL_KEY=.. test_gear.py BUILD/savetool BACKUP SAVE   (writes only to a temporary folder)"""
import re, subprocess, sys, tempfile
tool, old, new = sys.argv[1:4]
REC, SET0, SETN = 0x778, 0x10, 0xC6
run = lambda *a: subprocess.run([tool, *a], capture_output=True, text=True)
def records(d, t):
    r = run("records", d, t + "/r.bin"); assert r.returncode == 0, r.stderr
    return open(t + "/r.bin", "rb").read()
changed = lambda a, b: re.findall(r"\((\d+)([A-E])\)", run("history", a, b).stdout)
with tempfile.TemporaryDirectory() as t:
    assert changed(new, new) == [], "a save differs from itself"
    sets = changed(old, new); assert sets, "the two saves hold the same sets: nothing to test"
    before = records(new, t); done = 0
    for n, (c, k) in enumerate(sets):
        out = f"{t}/out{n}"
        r = run("restore-gear", "--from", old, "--to", new, "--sets", c + k, "--out", out)
        if "learned abilities" in r.stderr: continue            # refused, as it should be
        assert r.returncode == 0, r.stderr
        assert run("verify", out).returncode == 0
        after = records(out, t); i = next(i for i in range(0, len(before), REC) if before[i] == int(c)); a = i + SET0 + SETN * (ord(k) - 65)
        assert before[:a] == after[:a] and before[a + SETN:] == after[a + SETN:], f"{c}{k}: bytes outside the set changed"
        if "left empty" not in r.stdout: assert (c, k) not in changed(old, out), f"{c}{k}: not put back"
        done += 1
    assert done, "every restore was refused"
    assert run("restore-gear", "--from", old, "--to", new, "--sets", "11C", "--out", new).returncode != 0, "wrote over its input"
    assert records(new, t) == before
print(f"PASS ({done} of {len(sets)} sets put back one by one)")
