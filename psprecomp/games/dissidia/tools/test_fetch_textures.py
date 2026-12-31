#!/usr/bin/env python3
"""Offline checks of the HD texture download (fetch_textures.py --pack ai): only our own pack, schindlershadow/dissidia-hd-textures.

The three installers (fetch_textures.py for desktop installs and unpacking on Android, setup/extras.cpp for the Android app's download,
games/dissidia/runtime/texpack_download.cpp for the game's own Download row) must download nothing else. Also checks that an install
from a local archive unpacks the <id>.png files flat, and that a bad archive leaves the installed pack alone. No network.
"""
import contextlib
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
TOOL = os.path.join(HERE, "fetch_textures.py")

fails = []


def check(ok, what):
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


# every GitHub download of the three installers is our own repository
for rel in ("games/dissidia/tools/fetch_textures.py", "setup/extras.cpp", "games/dissidia/runtime/texpack_download.cpp"):
    repos = set(re.findall(r"(?:codeload\.github|raw\.githubusercontent|api\.github)\.com/(?:repos/)?([\w.%-]+/[\w.%-]+)", read(rel)))
    repos -= {"%s/zip", "%s/commits"}   # fetch_textures.py builds those URLs from IDS_REPO
    check(repos <= {"schindlershadow/dissidia-hd-textures"}, rel + " downloads only schindlershadow/dissidia-hd-textures %s" % sorted(repos))

tmp = tempfile.mkdtemp(prefix="ft_test_")


def make_zip(name, files):
    p = os.path.join(tmp, name)
    with zipfile.ZipFile(p, "w") as z:
        for n, data in files.items():
            z.writestr(n, data)
    return p


def run(*args):
    return subprocess.run([sys.executable, "-I", TOOL] + list(args), capture_output=True, text=True)


work = os.path.join(tmp, "work")
os.makedirs(os.path.join(work, "disc0", "PSP_GAME"))
dest = os.path.join(work, "mods", "texpacks", "recomp-hd")

good = make_zip("good.zip", {"dissidia-hd-textures-x/textures/0123456789abcdef.png": b"png", "dissidia-hd-textures-x/README.md": b"r"})
r = run(work, "--ids-zip", good)
check(r.returncode == 0, "an install from a local archive works (%s)" % r.stdout.strip()[-200:])
check(sorted(f for f in os.listdir(dest) if not f.startswith(".")) == ["0123456789abcdef.png", "PACK_CREDITS.txt"], "only the <id>.png files, flat, plus the credits")
check(os.path.exists(good), "an archive given with --ids-zip is not deleted without --consume-zips")

# names that leave the folder on some system are left out, the rest is installed
sys.path.insert(0, HERE)
import fetch_textures as FT
out = os.path.join(tmp, "own", "x"); os.makedirs(out)
n, _ = FT.unpack_own_pack(make_zip("own.zip", {"P/textures.ini": b"[hashes]", "P/a.png": b"1", "P/C:evil.png": b"2", "P/.. /evil.png": b"3", "P/s/C:/evil.png": b"4"}), out, "ULES01505")
got = sorted(os.path.relpath(os.path.join(dp, f), out) for dp, _, fs in os.walk(os.path.dirname(out)) for f in fs)
check(got == ["a.png", "textures.ini"] and n == 2, "a pack's names stay in its folder on Windows too %s" % got)

# a pack that unpacks to more than the disk has room for is refused before anything is written
def own(src, free):
    """what unpack_own_pack says with `free` bytes left on the disk, and the files it left"""
    d = tempfile.mkdtemp(dir=tmp); t = os.path.join(d, "x"); os.makedirs(t)
    real, FT.shutil.disk_usage = FT.shutil.disk_usage, lambda p: real(p)._replace(free=free)
    said = io.StringIO()
    try:
        with contextlib.redirect_stdout(said), contextlib.redirect_stderr(said):
            FT.unpack_own_pack(src, t, "ULES01505")
        ok = True
    except SystemExit as e:
        ok = False; said.write(str(e))
    finally:
        FT.shutil.disk_usage = real
    return ok, said.getvalue(), sorted(f for _, _, fs in os.walk(d) for f in fs)


big = {"P/textures.ini": b"[hashes]", "P/a.png": b"1" * 5000}
packs = [make_zip("room.zip", big)]
if shutil.which("7z"):
    d = os.path.join(tmp, "seven", "P"); os.makedirs(d)
    for k, v in big.items():
        with open(os.path.join(tmp, "seven", k), "wb") as f: f.write(v)
    packs.append(os.path.join(tmp, "room.7z"))
    subprocess.run(["7z", "a", "-bd", packs[-1], "P"], cwd=os.path.dirname(d), stdout=subprocess.DEVNULL, check=True)
for src in packs:
    ok, said, left = own(src, (256 << 20) + 5000)
    check(not ok and "free space" in said and not left, "%s: too big for the disk (%s, %s)" % (os.path.basename(src), said.strip()[-120:], left))
    ok, said, left = own(src, (256 << 20) + 6000)
    check(ok and left == ["a.png", "textures.ini"], "%s: just fits (%s, %s)" % (os.path.basename(src), said.strip()[-120:], left))

lb = getattr(FT, "listed_bytes", lambda *a: "missing")
folder = "Path = p\r\nSize = \r\nFolder = +\r\n\r\n"
check(lb(folder + "Path = p/a\r\nSize = 7\r\n\r\nPath = p/b\r\nSize = 5\r\n", True) == 12, "7-Zip's list adds up")
check(lb(folder + "Path = p/a\nSize = \nAttributes = A\n", True) is None and lb("", True) is None, "7-Zip's list without a size")
check(lb("drwxr-xr-x  0 0 0       0 Dec 31 10:59 p/\n-rw-r--r--  0 0 0    5000 Dec 31 10:59 p/a.png\n", False) == 5000, "bsdtar's list adds up")
check(lb("-rw-r--r--  0 0 0 ? Dec 31 10:59 p/a.png\n", False) is None, "bsdtar's list without a size")

for name, files in (("empty.zip", {"x/README.md": b"r"}), ("broken.zip", None)):
    if files is None:
        bad = os.path.join(tmp, name)
        with open(bad, "wb") as f:
            f.write(b"PK not a zip")
    else:
        bad = make_zip(name, files)
    r = run(work, "--ids-zip", bad)
    check(r.returncode != 0, "%s is refused" % name)
    check(os.path.isfile(os.path.join(dest, "0123456789abcdef.png")), "the installed pack is left as it was after %s" % name)

print("ALL PASSED" if not fails else "%d FAILED" % len(fails))
sys.exit(1 if fails else 0)
