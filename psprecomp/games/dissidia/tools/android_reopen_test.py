#!/usr/bin/env python3
"""Android: swipe the game out of the recent apps and open it again at once. The new start must survive, in a fresh process, with no crash file.

  android_reopen_test.py --serial <adb serial> [--delays 6,6,6]

Needs the game installed with its files. Removes the crash files it causes. Fails on a build without the second-start guard (watch_own_task, runtime/src/psp_android.cpp):
Android then starts the new activity in the old process, whose game still runs: a black screen, or a crash."""
import argparse
import subprocess
import sys
import time

PKG = 'org.psprecomp.game'
GAME = '/storage/emulated/0/Android/media/%s/game' % PKG


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--serial', required=True)
    ap.add_argument('--delays', default='6,6,6', help='seconds between the swipe and the reopen, one round each (the old activity is destroyed some seconds late: both sides of that matter)')
    a = ap.parse_args()

    def sh(cmd):
        return subprocess.run(['adb', '-s', a.serial, 'shell', cmd], capture_output=True, text=True, timeout=120).stdout.strip()

    def crashes():
        return {x for x in sh('ls %s' % GAME).split() if x.startswith('crash-')}

    def launch():
        sh('monkey -p %s -c android.intent.category.LAUNCHER 1' % PKG)

    ok = True
    before = crashes()
    sh('input keyevent KEYCODE_WAKEUP; wm dismiss-keyguard; am force-stop %s' % PKG)
    launch()
    time.sleep(18)
    for n, delay in enumerate([float(x) for x in a.delays.split(',')], 1):
        first = sh('pidof ' + PKG)
        sh('input keyevent KEYCODE_APP_SWITCH')
        time.sleep(3)
        task = sh("am stack list | grep -m1 'taskId=.*%s/' | sed 's/.*taskId=\\([0-9]*\\).*/\\1/'" % PKG)
        if not first or not task.isdigit():
            print('FAIL round %d: the game was not running to begin with (pid %r, task %r)' % (n, first, task))
            ok = False
            break
        sh('am stack remove ' + task)
        time.sleep(delay)   # (the recent-apps screen stays open: leaving it makes Android destroy the old activity at once, and there is nothing to test)
        alive = sh('pidof ' + PKG)
        launch()
        time.sleep(20)
        second = sh('pidof ' + PKG)
        new = crashes() - before
        top = PKG in sh("dumpsys activity activities | grep -m1 -E 'topResumedActivity|mResumedActivity'")
        good = bool(second) and second != first and top and not new
        ok &= good
        print('%s round %d (reopen after %gs): old process alive: %s; pid %s -> %s; in front: %s; new crash files: %s'
              % ('PASS' if good else 'FAIL', n, delay, 'yes' if alive else 'no', first, second or 'none', top, sorted(new) or 'none'))
        if not good:
            break
    new = crashes() - before
    sh('am force-stop %s' % PKG)
    if new:
        sh('cd %s && rm -f %s running.marker' % (GAME, ' '.join(sorted(new))))
    sh('input keyevent KEYCODE_HOME; input keyevent KEYCODE_SLEEP')
    print('RESULT: %s' % ('PASS' if ok else 'FAIL'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
