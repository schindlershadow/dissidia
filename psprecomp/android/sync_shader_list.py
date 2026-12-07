#!/usr/bin/env python3
"""Update android/shaders/ from every test device: the game records each shader source it compiles in <cache>/src/ (runtime/src/vk/psp_vk_glsl.h,
PSPRECOMP_VK_RECORD=0 turns it off); this copies the ones the list does not have yet. Read-only on the devices. Run before every Android build so
the shader pack keeps up with what the game really uses (the build scripts call it; a device that is off or unreachable is skipped).

  sync_shader_list.py [--serial SERIAL] [--from-dir DIR ...] [--prune] [--quiet]

Sources: this machine (~/.cache/dissidia-vk, ~/dissidia/*/vk_cache), the desktop and the Steam Deck over ssh (the same folders), the Windows
laptop over ssh (%LOCALAPPDATA%\\dissidia-vk, else %USERPROFILE%\\.cache\\dissidia-vk), and every adb device with the game (--serial: only
that one). SHADER_SYNC_HOSTS / SHADER_SYNC_WINDOWS override the ssh names (space separated, empty = none).

--from-dir DIR (repeatable) merges only these folders of recorded .glsl files (DIR, or DIR/src) and asks no device.

--prune also deletes list entries no source recorded (clear the vk_cache/src folders first, play through the scenes you care about on every
device, then prune: it drops shaders of code that no longer exists). Refused when a source was not reached.
"""
import argparse, glob, io, os, re, subprocess, sys, tarfile, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pack_shaders import broken

PKG = "org.psprecomp.game"
PHONE_DIRS = ["/sdcard/Android/media/%s/game/vk_cache/src" % PKG,   # newer installs: media/
              "/sdcard/Android/data/%s/files/game/vk_cache/src" % PKG]
NOT_PHONES = ("192.168.2.37",)   # the Shield TV: not a test device
HOSTS = os.environ.get("SHADER_SYNC_HOSTS", "192.168.2.131 deck").split()
WINDOWS = os.environ.get("SHADER_SYNC_WINDOWS", "schindler@192.168.2.34").split()
NAME = re.compile(r"[0-9a-f]{16}\.(vert|frag|comp)\.glsl")
SSH = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=6"]
# one archive of every recording (several archives in one stream would be read only up to the first)
UNIX_CMD = ("cd && find .cache/dissidia-vk/src dissidia/*/vk_cache/src dissidia/*/*/vk_cache/src -maxdepth 1 -name '*.glsl' "
            "2>/dev/null | tar -cf - -T -")
WIN_CMD = ('cd "%LOCALAPPDATA%\\dissidia-vk\\src" 2>nul && tar -cf - . || (cd "%USERPROFILE%\\.cache\\dissidia-vk\\src" && tar -cf - .)')


def run(cmd, timeout):
    try:
        return subprocess.run(cmd, capture_output=True, timeout=timeout)
    except (OSError, subprocess.TimeoutExpired):
        return None


def from_dirs(dirs):
    got = {}
    for d in dirs:
        for n in os.listdir(d) if os.path.isdir(d) else []:
            if NAME.fullmatch(n) and n not in got:
                with open(os.path.join(d, n), "rb") as f:
                    got[n] = f.read()
    return got


def from_tar(data):
    """Recorded sources of a tar stream. Only members named like a recording are read; nothing is extracted by path."""
    got = {}
    try:
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as t:
            for m in t:
                n = m.name.replace("\\", "/").rsplit("/", 1)[-1]
                if m.isfile() and NAME.fullmatch(n) and m.size < (1 << 20):
                    got.setdefault(n, t.extractfile(m).read())
    except tarfile.TarError:
        pass
    return got


def from_ssh(host, cmd):
    """None: the host did not answer."""
    r = run(SSH + [host, cmd], 90)
    if r is None or r.returncode == 255:
        return None
    return from_tar(r.stdout)


def phones(serial):
    if serial:
        return [serial]
    r = run(["adb", "devices"], 20)
    found = []
    for line in r.stdout.decode(errors="replace").splitlines()[1:] if r else []:
        f = line.split()
        if len(f) == 2 and f[1] == "device" and not f[0].startswith(NOT_PHONES):
            p = run(["adb", "-s", f[0], "shell", "pm list packages %s" % PKG], 20)
            if p and PKG.encode() in p.stdout:
                found.append(f[0])
    return found


def from_phone(serial):
    with tempfile.TemporaryDirectory() as tmp:
        for src in PHONE_DIRS:
            r = run(["adb", "-s", serial, "pull", src + "/.", tmp], 120)
            if r is None:
                return None
            if r.returncode == 0 and os.listdir(tmp):
                break
        return from_dirs([tmp])


def sources(a):
    """(label, {name: text} or None when not reached) for every place that records shaders."""
    if a.from_dir:
        for d in a.from_dir:
            d = os.path.join(d, "src") if os.path.isdir(os.path.join(d, "src")) else d
            yield d, from_dirs([d]) if os.path.isdir(d) else None
        return
    home = os.path.expanduser("~")
    yield "this machine", from_dirs([os.path.join(home, ".cache/dissidia-vk/src")] + glob.glob(os.path.join(home, "dissidia/*/vk_cache/src")))
    for h in HOSTS:
        yield h, from_ssh(h, UNIX_CMD)
    for h in WINDOWS:
        yield h, from_ssh(h, WIN_CMD)
    serials = phones(a.serial)
    if not serials:
        yield "phone (adb)", None
    for s in serials:
        yield s, from_phone(s)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--serial")
    ap.add_argument("--from-dir", action="append", default=[])
    ap.add_argument("--prune", action="store_true")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()
    say = (lambda *x: None) if a.quiet else print
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "shaders")
    os.makedirs(out, exist_ok=True)
    have = {n for n in os.listdir(out) if n.endswith(".glsl")}
    seen, new, missed = set(), 0, []
    for label, got in sources(a):
        if got is None:
            missed.append(label)
            say("sync_shader_list: %s: not reached" % label)
            continue
        usable = {n: t for n, t in got.items() if not broken(t)}
        n_new = 0
        for n, text in usable.items():
            if n not in have:
                with open(os.path.join(out, n), "wb") as f:
                    f.write(text)
                have.add(n)
                n_new += 1
        seen.update(usable)
        new += n_new
        say("sync_shader_list: %s: %d recorded, %d new" % (label, len(usable), n_new))
    pruned = 0
    if a.prune and (missed or not seen):
        print("sync_shader_list: not pruning, not reached: %s" % (", ".join(missed) or "nothing recorded"))
    elif a.prune:
        for n in sorted(have - seen):
            os.remove(os.path.join(out, n))
            have.discard(n)
            pruned += 1
    say("sync_shader_list: %d new%s; the list has %d" % (new, ", %d pruned" % pruned if a.prune else "", len(have)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
