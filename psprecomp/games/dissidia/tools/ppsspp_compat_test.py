#!/usr/bin/env python3
"""ppsspp_compat_test.py - regression: this game (PPSSPP compatible mode, Extras off) plays a Group Battle 1v1 against a REAL PPSSPP and stays in sync.

  ppsspp_compat_test.py --work W [--out DIR] [--secs 60] [--tries 2] [--iso FILE] [--env K=V ...]

Does the whole thing by itself (~6 min): a headless mutter + PPSSPP on a fresh copy of the scratch config (ppsspp_run.sh), `ppsspp_vs.py nav` and `run`,
then checks our log and PPSSPP's memory, and stops everything it started. PASS needs: the battle starts on our side, our pad link is never offered, the
game's own exchange runs at least MIN_FRAMES net frames on both sides, and its check word never differs ([RETAILSYNC]). A failed fight is
played again (--tries): PPSSPP's JIT leaves a rare 1-2 ulp difference (docs/multiplayer.md); a real regression fails every try.
Seeing it fail: --env PSPRECOMP_PRO_VDOT=accurate (our PSP-exact arithmetic instead of PPSSPP's).

Exit status: 0 pass, 1 fail, 77 skipped (no flatpak PPSSPP / mutter / US ISO / scratch config on this machine, or a PPSSPP is already running).
The scratch config (PP_TEMPLATE, default ~/dissidia/proadhoc_out/ppsspp/config) holds the ini described in ppsspp_run.sh and a ULUS10566 save."""
import argparse, base64, os, re, shutil, signal, socket, struct, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
TEMPLATE = os.path.expanduser(os.environ.get('PP_TEMPLATE', '~/dissidia/proadhoc_out/ppsspp/config'))
ISO = '/mnt/14TBHDD2/Games/ROMs/PSP/Dissidia 012 - Duodecim Final Fantasy (USA) (En,Fr,De,Es,It).iso'
MIN_FRAMES = 600          # 20 s of battle at the game's 30 Hz
SKIP = 77


def skip(why):
    print('SKIP: ' + why)
    sys.exit(SKIP)


def listening(port):
    with socket.socket() as s:
        s.settimeout(1)
        return s.connect_ex(('127.0.0.1', port)) == 0


def debugger_port():
    """the web debugger: the TCP port PPSSPPSDL listens on that is not its adhoc server (27312)"""
    out = subprocess.run(['ss', '-ltnpH'], capture_output=True, text=True).stdout
    for l in out.splitlines():
        if 'PPSSPP' in l:
            port = int(l.split()[3].rsplit(':', 1)[1])
            if port != 27312 and not 10000 <= port < 11000:
                return port
    return None


def kill_group(pid):
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(pid, sig)
        except OSError:
            return
        time.sleep(3)


def pp_frame(port):
    from ppsspp_ws import PP
    p = PP(port)
    u = lambda a: struct.unpack('<I', base64.b64decode(p.call('memory.read', address=a, size=4, timeout=20)['base64']))[0]
    ses = u(0x089D8364)
    return u(ses + 0x10D8 + 0x48) if 0x08000000 <= ses < 0x0C000000 else 0


def one_try(a, out):
    """-> list of problems (empty = pass)"""
    scratch = os.path.join(out, 'ppsspp')
    shutil.rmtree(scratch, ignore_errors=True)
    shutil.copytree(TEMPLATE, os.path.join(scratch, 'config'))
    env = dict(os.environ, PP_SCRATCH=scratch, PSPRECOMP_CLOUD='0', PSPRECOMP_SPECTATE_DEBUG='1')
    mutter = pp = tracer = None
    vs = os.path.join(HERE, 'ppsspp_vs.py')
    port_file = os.path.join(out, 'port.txt')
    ours = os.path.join(out, 'ours')
    shutil.rmtree(ours, ignore_errors=True)
    try:
        sock = '/run/user/%d/wayland-pp' % os.getuid()
        if os.path.exists(sock) and subprocess.run(['pgrep', '-f', 'wayland-display=wayland-pp'], stdout=subprocess.DEVNULL).returncode:
            os.unlink(sock)     # left by a compositor that was killed
        mutter = int(subprocess.run(['bash', os.path.join(HERE, 'ppsspp_run.sh'), 'mutter'], env=env, capture_output=True, text=True, check=True).stdout.split()[-1])
        for _ in range(30):     # flatpak binds the socket at launch: it must be there first (3 s was too short on a busy host)
            time.sleep(1)
            if os.path.exists(sock):
                break
        else:
            return ['the compositor (mutter) did not start (see ppsspp/mutter.log)']
        with open(os.path.join(out, 'ppsspp.log'), 'w') as log:
            pp = subprocess.Popen(['bash', os.path.join(HERE, 'ppsspp_run.sh'), 'ppsspp', a.iso], env=env, stdout=log, stderr=log, start_new_session=True)
        port = None
        for _ in range(90):
            time.sleep(1)
            port = debugger_port()
            if port or pp.poll() is not None:
                break
        if not port:
            return ['PPSSPP did not start (see ppsspp.log)']
        open(port_file, 'w').write(str(port))
        time.sleep(20)          # boot to the autosave notice
        subprocess.run([sys.executable, vs, 'nav', '--port-file', port_file], env=env, check=True, timeout=300)
        cmd = [sys.executable, vs, 'run', '--port-file', port_file, '--work', a.work, '--out', ours, '--secs', str(a.secs), '--trace', '--link-default']
        if a.env:
            cmd += ['--env'] + a.env
        pptrace = os.path.join(out, 'pp_trace.txt')
        if a.pp_trace:          # PPSSPP's own per-frame state beside the fight (diagnosis: where the two first differ)
            tracer = subprocess.Popen([sys.executable, os.path.join(HERE, 'ppsspp_trace.py'), 'trace', pptrace, '--port-file', port_file], env=env, start_new_session=True,
                                      stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        with open(os.path.join(out, 'vs.log'), 'w') as log:
            rc = subprocess.run(cmd, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=900).returncode
        time.sleep(3)
        try:
            text = open(os.path.join(ours, 'run_A.log'), errors='replace').read()
        except OSError:
            return ['our copy did not start (see vs.log)']
        try:
            theirs = pp_frame(port)
        except Exception as e:
            theirs = 'unreadable (%s)' % repr(e)[:60]
        frames = max([int(x) for x in re.findall(r'\[RTRACE\] f=(\d+)', text)] or [0])
        print('  net frames: ours %d, PPSSPP %s' % (frames, theirs))
        bad = []
        if rc != 0:
            bad.append('the flow to the battle failed (see vs.log)')
        if '[RETAILBATTLE] first battle frame' not in text:
            bad.append('no battle on our side')
        if re.search(r'\[NETLINK\] battle starts: .*announcing', text):
            bad.append('our pad link was offered to PPSSPP')
        if frames < MIN_FRAMES:
            bad.append('only %d net frames (need %d)' % (frames, MIN_FRAMES))
        if not isinstance(theirs, int) or theirs < MIN_FRAMES:
            bad.append('PPSSPP is not in the battle any more (net frame %s)' % theirs)
        sync = re.search(r'\[RETAILSYNC\].*', text)
        if tracer and os.path.exists(pptrace):
            subprocess.run([sys.executable, os.path.join(HERE, 'ppsspp_trace.py'), 'cmp', os.path.join(ours, 'run_A.log'), pptrace])
        if sync:
            bad.append('out of sync: ' + sync.group(0)[:160])
        return bad
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as e:
        return ['rig step failed: %s' % str(e)[:160]]
    finally:
        subprocess.run([sys.executable, vs, 'stop', '--out', ours], env=env, capture_output=True)
        if tracer:
            kill_group(tracer.pid)
        if pp:
            kill_group(pp.pid)
        if mutter:
            try:
                os.kill(mutter, signal.SIGTERM)
            except OSError:
                pass
        time.sleep(3)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', default=os.path.expanduser('~/dissidia/ppsspp_compat'))
    ap.add_argument('--secs', type=float, default=60)
    ap.add_argument('--tries', type=int, default=2)
    ap.add_argument('--iso', default=ISO)
    ap.add_argument('--env', nargs='*', default=[], help='extra environment of our copy')
    ap.add_argument('--pp-trace', action='store_true', help="also trace PPSSPP's side and print the first differing frame (diagnosis)")
    a = ap.parse_args()
    a.work = os.path.abspath(a.work)
    if not shutil.which('mutter') or not shutil.which('flatpak'):
        skip('mutter / flatpak not installed')
    if subprocess.run(['flatpak', 'info', 'org.ppsspp.PPSSPP'], capture_output=True).returncode:
        skip('the PPSSPP flatpak is not installed')
    if not os.path.isfile(a.iso):
        skip('no US ISO at %s' % a.iso)
    if not os.path.isdir(os.path.join(TEMPLATE, 'ppsspp', 'PSP', 'SAVEDATA')):
        skip('no scratch PPSSPP config at %s' % TEMPLATE)
    if listening(27312) or debugger_port():
        skip('a PPSSPP / pro adhoc server is already running (port 27312)')
    out = os.path.abspath(a.out)
    for n in range(1, a.tries + 1):
        d = os.path.join(out, 'try%d' % n)
        os.makedirs(d, exist_ok=True)
        print('try %d -> %s' % (n, d), flush=True)
        bad = one_try(a, d)
        if not bad:
            print('PASS ppsspp_compat')
            return 0
        for b in bad:
            print('  ' + b)
    print('FAIL ppsspp_compat')
    return 1


if __name__ == '__main__':
    sys.exit(main())
