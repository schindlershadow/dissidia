#!/usr/bin/env python3
"""crash_report_test.py - the "the game closed unexpectedly, send a bug report?" question (runtime/src/psp_crashreport.cpp, psp_settings.cpp).

  crash_report_test.py --build DIR [--out DIR] [--only NAME]      (DIR = a runtime build dir holding psprecomp_runtime; BT_GPU=1 style offscreen EGL)

Makes a private work folder (disc0 linked, ms0 copied without any cloud config, own settings.ini, PSPRECOMP_NO_SAVE=1, PSPRECOMP_REPORT_DRYRUN so
nothing is ever uploaded) and checks, through the run log / marker / dry-run zip:
  clean      normal quit (SIGTERM, what Steam / Deck "exit game" sends)  -> no marker, no question next start
  crash      PSPRECOMP_TEST_CRASH (SIGSEGV)   -> crash-*.txt + marker; next start asks; Not now: gone, asks again after the next crash
  kill       kill -9                           -> next start asks
  never      "Don't ask again"                 -> crash_report_ask=0 in settings.ini, next crash start does not ask
  send       Send                              -> a dry-run zip with prev_run.log and the crash file, no last_run.log; the dialog shows the result
Screenshots of the question (and the result) go to OUT. Exit 0 = all passed."""
import argparse
import glob
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC_WORK = os.path.expanduser('~/dissidia/work_faststart')
NV = os.environ.get('BT_EGL_VENDOR', '/usr/share/glvnd/egl_vendor.d/10_nvidia.json')


class Rig:
    def __init__(self, build, out):
        self.build, self.out = os.path.abspath(build), os.path.abspath(out)
        self.work = os.path.join(self.out, 'work')
        self.port = 19900 + os.getpid() % 90
        self.n = 0

    def fresh(self):
        shutil.rmtree(self.work, ignore_errors=True)
        os.makedirs(os.path.join(self.work, 'build'))
        os.symlink(os.path.join(self.build, 'psprecomp_runtime'), os.path.join(self.work, 'build', 'psprecomp_runtime'))
        if os.path.exists(os.path.join(self.build, 'shaders.pack')):
            os.symlink(os.path.join(self.build, 'shaders.pack'), os.path.join(self.work, 'build', 'shaders.pack'))
        os.symlink(os.path.join(SRC_WORK, 'disc0'), os.path.join(self.work, 'disc0'))
        shutil.copytree(os.path.join(SRC_WORK, 'ms0'), os.path.join(self.work, 'ms0'), ignore=shutil.ignore_patterns('cloud', 'cloud.ini', 'cloud*.json'))
        with open(os.path.join(self.work, 'settings.ini'), 'w') as f:
            f.write('display=window\nfps=30\nrender_scale=1\nwidescreen=0\nvoice=en\ncheck_updates=0\nquality=low\nnet_mode=lan\nhd_textures=0\n')
        for cfg in ('cloud.ini',):
            assert not os.path.exists(os.path.join(self.work, cfg))

    def start(self, env=None, secs=0):
        e = dict(os.environ, SDL_VIDEODRIVER='offscreen', __EGL_VENDOR_LIBRARY_FILENAMES=NV, PSPRECOMP_NO_SAVE='1', PSPRECOMP_SPECTATE_DEBUG='1', PSPRECOMP_CLOUD='0',
                 PSPRECOMP_DEBUG_PORT=str(self.port), PSPRECOMP_REPORT_DRYRUN=os.path.join(self.out, 'dryrun'), PSPRECOMP_CRASHPOPUP='1',
                 PSPRECOMP_SAVEDATA_AUTO='0')
        e.pop('PSPRECOMP_FPS', None)
        e.update(env or {})
        self.log = os.path.join(self.work, 'last_run.log')
        self.proc = subprocess.Popen([os.path.join(HERE, 'run.sh'), self.work, '--window', '960x544', '--log', self.log], env=e,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        return self.proc

    def text(self):
        try:
            return open(self.log, 'rb').read().decode(errors='replace')
        except OSError:
            return ''

    def wait_for(self, needle, timeout):
        """Blocks (tail -f | grep -m1 under timeout) until the log has the text; no poll loop."""
        p = subprocess.Popen(['timeout', str(timeout), 'sh', '-c', 'tail -n +1 -F "$1" 2>/dev/null | grep -q -m1 -F -- "$2"', 'sh', self.log, needle],
                             start_new_session=True)
        rc = p.wait()
        try:
            os.killpg(p.pid, signal.SIGKILL)   # the tail left behind
        except OSError:
            pass
        return rc == 0

    def game_pid(self):
        out = subprocess.run(['pgrep', '-P', str(self.proc.pid), '-x', 'psprecomp_runti'], capture_output=True, text=True).stdout.split()
        return int(out[0]) if out else None

    def shot(self, name):
        p = os.path.join(self.out, name + '.tga')
        try:
            with socket.create_connection(('127.0.0.1', self.port), timeout=15) as s:
                s.sendall(('S ' + p + '\n').encode())
                s.makefile('rb').readline()
            from PIL import Image
            Image.open(p).convert('RGB').save(os.path.join(self.out, name + '.png'))
            os.remove(p)
        except Exception as ex:   # noqa: BLE001
            print('  (no screenshot %s: %s)' % (name, ex))

    def quit_clean(self):
        self.proc.send_signal(signal.SIGTERM)
        try:
            self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.kill9()

    def kill9(self):
        pid = self.game_pid()
        if pid:
            os.kill(pid, signal.SIGKILL)
        try:
            self.proc.wait(timeout=20)
        except subprocess.TimeoutExpired:
            os.killpg(self.proc.pid, signal.SIGKILL)

    def marker(self):
        return os.path.exists(os.path.join(self.work, 'running.marker'))

    def settings(self):
        return open(os.path.join(self.work, 'settings.ini')).read()


def check(ok, what):
    print(('  PASS ' if ok else '  FAIL ') + what)
    return ok


def case_clean(r):
    r.fresh()
    r.start()
    ok = check(r.wait_for('[RT] Calling module_start', 60), 'started')
    ok &= check(r.marker(), 'marker present while running')
    r.quit_clean()
    ok &= check('[RT] Exit 0' in r.text(), 'clean quit logged')
    ok &= check(not r.marker(), 'marker removed after the normal quit')
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    ok &= check(r.wait_for('[CRASHREPORT] no question', 60), 'start finished')
    ok &= check('[CRASHREPORT] asking' not in r.text() and 'previous run:' not in r.text(), 'no question after a normal quit')
    r.quit_clean()
    return ok


def crash_once(r, sig='1'):
    r.start({'PSPRECOMP_TEST_CRASH': sig})
    r.wait_for('PSPRECOMP_TEST_CRASH: crashing now', 90)
    try:
        r.proc.wait(timeout=30)
    except subprocess.TimeoutExpired:
        r.kill9()
    time.sleep(1)


def check_trace(r):
    """The crash file says where it happened (fails with PSPRECOMP_CRASHBT_OLD=1 in the environment): thread, state, the faulting pc and a call stack as module+offset, no paths."""
    txt = ''.join(open(f, errors='replace').read() for f in glob.glob(os.path.join(r.work, 'crash-*.txt')))
    ok = check('thread=' in txt and 'background=0' in txt, 'crash file: thread and foreground / background state')
    ok &= check(re.search(r'^pc psprecomp_runtime\S*\+0x[0-9a-f]+', txt, re.M) is not None, 'crash file: the faulting pc as module+offset')
    ok &= check(re.search(r'^#02 \S+\+0x[0-9a-f]+', txt, re.M) is not None, 'crash file: a call stack of at least three frames')
    ok &= check(not re.search(r'^(pc|lr|#\d\d) /', txt, re.M), 'crash file: module names only, no paths')
    return ok


def case_crash(r):
    r.fresh()
    crash_once(r)
    ok = check(r.marker(), 'marker left by the crash')
    ok &= check(bool(glob.glob(os.path.join(r.work, 'crash-*.txt'))), 'crash-*.txt written by the signal handler')
    ok &= check_trace(r)
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    ok &= check(r.wait_for('[CRASHREPORT] asking', 60), 'question shown at the next start')
    time.sleep(1.5)
    r.shot('question')
    ok &= check(r.wait_for('answer: Not now', 20), 'Not now answered')
    ok &= check('crash (SIGSEGV' in r.text(), 'reason says SIGSEGV')
    ok &= check(r.marker(), 'new run tracked')
    r.quit_clean()
    ok &= check('crash_report_ask' not in r.settings(), 'Not now keeps the setting on')
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    r.wait_for('[CRASHREPORT] no question', 60)
    ok &= check('asking' not in r.text(), 'not asked again after the answered run quit normally')
    r.quit_clean()
    r.fresh()   # a second install of the handler in one process (Android reopening a live process): the report is written once, the handler does not call itself
    r.start({'PSPRECOMP_TEST_CRASH': '1', 'PSPRECOMP_TEST_CRASH_TWICE': '1'})
    r.wait_for('PSPRECOMP_TEST_CRASH: crashing now', 90)
    try:
        r.proc.wait(timeout=30)
    except subprocess.TimeoutExpired:
        r.kill9()
    time.sleep(1)
    frames = [l.split(' ', 1)[1] for f in glob.glob(os.path.join(r.work, 'crash-*.txt')) for l in open(f, errors='replace').read().splitlines() if l.startswith('#')]
    ok &= check(0 < len(frames) < 20 and max(frames.count(x) for x in frames) == 1, 'installed twice: one clean call stack (%d frames)' % len(frames))
    crash_once(r, '1abort')
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    ok &= check(r.wait_for('[CRASHREPORT] asking', 60), 'asks again after another crash (SIGABRT)')
    r.quit_clean()
    return ok


def case_kill(r):
    r.fresh()
    r.start()
    r.wait_for('[RT] Calling module_start', 60)
    r.kill9()
    ok = check(r.marker(), 'marker left by kill -9')
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    ok &= check(r.wait_for('[CRASHREPORT] asking', 60), 'question after kill -9')
    ok &= check('no clean exit' in r.text(), 'reason: no clean exit')
    r.quit_clean()
    return ok


def case_never(r):
    r.fresh()
    crash_once(r)
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'never'})
    ok = check(r.wait_for('answer: Don\'t ask again', 60), "Don't ask again answered")
    ok &= check('crash_report_ask=0' in r.settings(), 'crash_report_ask=0 saved in settings.ini')
    r.quit_clean()
    crash_once(r)
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    r.wait_for('[CRASHREPORT] no question', 60)
    ok &= check('asking' not in r.text(), 'no question after the next crash')
    r.quit_clean()
    return ok


def case_send(r):
    r.fresh()
    shutil.rmtree(os.path.join(r.out, 'dryrun'), ignore_errors=True)
    r.start({'PSPRECOMP_TEST_CRASH': '12'})   # long enough to write a real (>= 64 KB) log that run.sh keeps as prev_run.log
    r.wait_for('crashing now', 90)
    try:
        r.proc.wait(timeout=30)
    except subprocess.TimeoutExpired:
        r.kill9()
    time.sleep(1)
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'send'})
    ok = check(r.wait_for('[CRASHREPORT] asking', 60), 'question shown')
    time.sleep(1.5)
    r.shot('question_send')
    ok &= check(r.wait_for('[CRASHREPORT] sent', 40), 'report built and "sent" (dry run)')
    r.shot('result')
    zs = glob.glob(os.path.join(r.out, 'dryrun', 'report-*.zip'))
    ok &= check(len(zs) == 1, 'one dry-run zip written (nothing uploaded)')
    if zs:
        z = zipfile.ZipFile(zs[0])
        names = z.namelist()
        print('  zip:', names)
        ok &= check('prev_run.log' in names, 'prev_run.log attached')
        ok &= check(any(n.startswith('crash-') for n in names), 'crash-*.txt attached')
        ok &= check('last_run.log' not in names and 'ram.bin' not in names, 'new run log and memory dump left out')
        ok &= check(not any('cloud' in n.lower() for n in names), 'no cloud files')
        rj = z.read('report.json').decode()
        ok &= check('previous_run_end' in rj and 'crash (SIGSEGV' in rj, 'report.json carries the reason')
    r.quit_clean()
    return ok


def case_termkill(r):
    """Steam 'exit game': SIGTERM, then SIGKILL shortly after (before the orderly teardown can finish) -> no question next start."""
    r.fresh()
    r.start()
    ok = check(r.wait_for('[RT] Calling module_start', 60), 'started')
    pid = r.game_pid() or r.proc.pid
    os.kill(pid, signal.SIGTERM)
    time.sleep(0.05)
    os.kill(pid, signal.SIGKILL)
    try:
        r.proc.wait(timeout=20)
    except subprocess.TimeoutExpired:
        os.killpg(r.proc.pid, signal.SIGKILL)
    ok &= check(not r.marker(), 'marker gone after SIGTERM + SIGKILL')
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    ok &= check(r.wait_for('[CRASHREPORT] no question', 60), 'start finished')
    ok &= check('[CRASHREPORT] asking' not in r.text() and 'previous run:' not in r.text(), 'no question after SIGTERM+SIGKILL')
    r.quit_clean()
    return ok


def case_winclose(r):
    """Window close (SDL_QUIT) -> no question next start."""
    r.fresh()
    ev = os.path.join(r.out, 'quit_events.txt')
    open(ev, 'w').write('8000 quit x\n')
    r.start({'PSPRECOMP_TEST_SDL_EVENTS': ev})
    ok = check(r.wait_for('[RT] Calling module_start', 60), 'started')
    ok &= check(r.wait_for('[SHUTDOWN] runtime', 60), 'window close began the shutdown')
    try:
        r.proc.wait(timeout=30)
    except subprocess.TimeoutExpired:
        r.kill9()
    ok &= check(not r.marker(), 'marker gone after the window close')
    r.start({'PSPRECOMP_TEST_CRASHPOPUP_ANSWER': 'notnow'})
    ok &= check(r.wait_for('[CRASHREPORT] no question', 60), 'start finished')
    ok &= check('[CRASHREPORT] asking' not in r.text() and 'previous run:' not in r.text(), 'no question after a window close')
    r.quit_clean()
    return ok


CASES = {'termkill': case_termkill, 'winclose': case_winclose, 'clean': case_clean, 'crash': case_crash, 'kill': case_kill, 'never': case_never, 'send': case_send}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--build', required=True)
    ap.add_argument('--out', default=os.path.expanduser('~/dissidia/crashreport_out'))
    ap.add_argument('--only')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    r = Rig(a.build, a.out)
    allok = True
    for name, fn in CASES.items():
        if a.only and a.only != name:
            continue
        print('== ' + name)
        try:
            ok = fn(r)
        finally:
            if getattr(r, 'proc', None) and r.proc.poll() is None:
                r.kill9()
        allok &= ok
    print('ALL PASSED' if allok else 'FAILURES')
    sys.exit(0 if allok else 1)


if __name__ == '__main__':
    main()
