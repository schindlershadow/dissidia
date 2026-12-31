#!/usr/bin/env python3
"""Self-test for android_install.py with a stand-in adb whose "device" is a folder: the saves already on the device stay.
Run: python3 -I test_android_install.py (needs a POSIX shell)"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ADB = '''#!%s -I
import os, subprocess, sys
root, a = os.environ["FAKE_DEVICE"], sys.argv[1:]
if a[0] == "devices":
    print("List of devices attached\\nABC\\tdevice")
elif a[0] == "install":
    print("Success")
elif a[0] in ("shell", "exec-in"):
    cmd = " ".join(a[1:])
    if "ls " in cmd and os.environ.get("FAKE_LS_FAILS"):
        sys.exit(1)
    sys.exit(subprocess.call(["sh", "-c", cmd.replace("/sdcard", root + "/sdcard")]))
''' % sys.executable
GAME = 'sdcard/Android/data/org.psprecomp.game/files/game'


def put(p, text):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w') as f:
        f.write(text)


def install(d, *args, **env):
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'android_install.py'), d + '/work', '--adb', d + '/adb'] + list(args),
                       env=dict(os.environ, FAKE_DEVICE=d + '/dev', **env), capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    return r.stdout


def main():
    if os.name == 'nt':
        print('skipped: needs a POSIX shell')
        return 0
    with tempfile.TemporaryDirectory() as d:
        put(d + '/adb', ADB)
        os.chmod(d + '/adb', 0o755)
        put(d + '/work/android/dissidia.apk', 'apk')
        put(d + '/work/disc0/a.bin', 'disc')
        save = '/ms0/PSP/SAVEDATA/ULES01505GameData00/DISSIDIA.BIN'
        put(d + '/work' + save, 'pc')
        phone = d + '/dev/' + GAME
        read = lambda p: open(p).read()

        install(d)                                             # a first install brings the saves along
        assert read(phone + save) == 'pc' and read(phone + '/disc0/a.bin') == 'disc'

        put(phone + save, 'phone')                             # played on the phone, then installed again
        put(d + '/work/disc0/a.bin', 'disc2')
        out = install(d)
        assert read(phone + save) == 'phone', 'the saves on the phone were replaced'
        assert read(phone + '/disc0/a.bin') == 'disc2'         # the rest is updated
        assert '--replace-saves' in out, out
        install(d, '--only', 'disc0,ms0')                      # the same for the VR guide's command
        assert read(phone + save) == 'phone'

        out = install(d, FAKE_LS_FAILS='1')                    # can't tell what is there: keep it
        assert read(phone + save) == 'phone' and '--replace-saves' in out

        install(d, '--replace-saves')
        assert read(phone + save) == 'pc'
    print('ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
