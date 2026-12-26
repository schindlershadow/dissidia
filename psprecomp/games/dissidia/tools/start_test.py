#!/usr/bin/env python3
"""Does the program survive its first second? Starts it again and again under its own X server; fails if one start dies.
  start_test.py --work WORK [--n 40]
The driver is loaded on a thread of its own (vkgl::preload) while the window is made. With PSPRECOMP_VK_PRELOAD_OLD=1 (no wait) about half of the starts crash
in the Vulkan loader (NVIDIA, Linux); the check fails then.
"""
import argparse, os, subprocess, sys, tempfile, time

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True); ap.add_argument('--n', type=int, default=40)
    a = ap.parse_args()
    a.work = os.path.abspath(a.work); r, w = os.pipe()
    x = subprocess.Popen(['Xvfb', '-displayfd', str(w), '-screen', '0', '1280x720x24'], pass_fds=[w], stderr=subprocess.DEVNULL)
    os.close(w)
    try:
        env = dict(os.environ, DISPLAY=':' + os.fdopen(r).readline().strip(), SDL_VIDEODRIVER='x11', SDL_AUDIODRIVER='dummy', PSPRECOMP_NO_PADS='1',
                   PSPRECOMP_CLOUD='0', PSPRECOMP_ADHOC_SERVER='127.0.0.1:9')
        env.pop('WAYLAND_DISPLAY', None)
        died = up = 0
        with tempfile.TemporaryDirectory() as d:
            env['PSPRECOMP_SETTINGS'] = os.path.join(d, 'settings.ini')
            for k in range(0, a.n, 4):   # four at a time: a loaded machine shifts the threads against each other
                ps = []
                for i in range(min(4, a.n - k)):
                    log = open(os.path.join(d, f'{k + i}.log'), 'w+')
                    ps.append((subprocess.Popen([os.path.join(a.work, 'build', 'psprecomp_runtime')], cwd=a.work, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log), log))
                time.sleep(1.5)
                for p, log in ps:
                    if p.poll() is not None and p.returncode: died += 1
                    p.kill(); p.wait(); log.seek(0); up += 'Vulkan device up' in log.read(); log.close()
    finally:
        x.kill(); x.wait()
    ok = died == 0 and up > 0
    print(f'{"PASS" if ok else "FAIL"}  {a.n} starts: {died} died, {up} had Vulkan up in time')
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
