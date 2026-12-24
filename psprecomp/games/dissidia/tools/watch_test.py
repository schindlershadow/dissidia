#!/usr/bin/env python3
"""Watch mode end to end, event driven (no menu walk, docs/watch-mode.md "Testing"): a local spectator server with one recording, the game's own start menu
opens Communications > Watch by itself (PSPRECOMP_TEST_FAST_WATCH), the match plays, is left, and a normal fight follows in the same run.
Hidden, muted, nice 19; ~40 s. Nothing leaves this machine.

  watch_test.py --work W RECORDING.dspcrec [--out DIR] [--seconds 8]      (a recording: tools/replay_convert.py, or PSPRECOMP_SPECTATE_RECORD)
"""
import argparse, json, os, re, shutil, signal, socket, subprocess, sys, tempfile, time, urllib.request
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', 'tools')]
import replay_convert as RC


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('recording'); ap.add_argument('--work', required=True); ap.add_argument('--out'); ap.add_argument('--seconds', type=float, default=8, help='how long to watch')
    a = ap.parse_args(); work = os.path.abspath(a.work); out = os.path.abspath(a.out or tempfile.mkdtemp(prefix='watch_test_')); os.makedirs(out, exist_ok=True)
    import battle_test as bt, spectate_fake_pub as FP, test_spectate as T
    srv = T.Srv(store_cpu_matches=True); base = 'http://127.0.0.1:%d' % srv.http; tmp = tempfile.mkdtemp(prefix='watch_run_'); p = None; log = os.path.join(out, 'run.log')
    try:
        cr = FP.register(base)
        with open(a.recording, 'rb') as f:
            req = urllib.request.Request(base + '/api/replays', f.read(), {'X-Spectate-Publisher': cr['publisher_id'], 'X-Spectate-Token': cr['token'], 'Content-Type': 'application/octet-stream'}, method='POST')
        print('uploaded:', json.load(urllib.request.urlopen(req, timeout=60)))
        ms0 = os.path.join(tmp, 'ms0'); shutil.copytree(os.path.join(work, 'ms0'), ms0, ignore=shutil.ignore_patterns('cloud', 'cloud.ini', 'cloud*.json'))
        env = RC.game_env(tmp, work, ms0, '', '', 0); port = bt.free_port()
        for k in ('REPLAY_PLAY', 'REPLAY_QUIT', 'REPLAY_FF', 'SPECTATE_RECORD', 'NO_RASTER'): env.pop('PSPRECOMP_' + k)
        env.update(PSPRECOMP_SPECTATE_HTTP=base, PSPRECOMP_SPECTATE_DEBUG='1', PSPRECOMP_TEST_FAST_WATCH='stored,fight', PSPRECOMP_WATCH_LOG='1', PSPRECOMP_DEBUG_PORT=str(port))
        with open(log, 'wb') as lf:
            p = subprocess.Popen(['nice', '-n', '19', os.path.join(work, 'build', 'psprecomp_runtime')], cwd=work, stdout=lf, stderr=lf, env=env, start_new_session=True)
        pos = 0

        def cmd(line):
            with socket.create_connection(('127.0.0.1', port), 5) as s:
                s.sendall(line.encode() + b'\n'); return s.recv(4096)

        def r32(at): return int.from_bytes(cmd('RAW %08x 4' % at)[-4:], 'little')

        def wait(rx, secs):
            nonlocal pos
            end = time.time() + secs
            while time.time() < end:
                with open(log, 'rb') as f: f.seek(pos); m = re.search(rx.encode(), f.read())
                if m: pos += m.end(); print('ok:', m.group(0).decode(errors='replace')); return m
                if p.poll() is not None: break
                time.sleep(0.05)
            raise SystemExit('FAILED: no /%s/ (game %s), log %s' % (rx, 'running' if p.poll() is None else 'exited %s' % p.poll(), log))
        wait(r'\[MENUSET\] Watch chosen', 60); wait(r'\[WATCH\] test: match \S+ chosen', 15); wait(r'\[WATCH\] puppets [^\n]*', 40)
        time.sleep(a.seconds); cmd('S ' + os.path.join(out, 'watch.tga')); cmd('B 2000 600')
        wait(r'\[WATCH\] leaving at tick (\d+)', 15); wait(r'\[WATCH\] save data in memory put back', 15); wait(r'\[WATCH\] back to the start menu', 5)
        end = time.time() + 45                                             # the normal fight: Cross passes its VS page; the scene manager's phase says when it runs
        while time.time() < end:
            m = r32(0x089D6A10)
            if r32(0x089DD4C0) == 1 and 0x08800000 <= m < 0x0A000000 and r32(m + 0x4C) != 9:
                if r32(m + 0x48) == 3: break
                if r32(m + 0x48) < 2: cmd('B 4000 60')
            time.sleep(0.25)
        else: raise SystemExit('FAILED: no normal fight after the watched match, log ' + log)
        cmd('S ' + os.path.join(out, 'fight.tga')); print('ok: a normal fight runs (mode %d)' % r32(r32(0x089D6A10) + 0x4C))
        time.sleep(2)
        if p.poll() is not None: raise SystemExit('FAILED: the game exited (%s) in the normal fight, log %s' % (p.poll(), log))
        print('PASS, pictures and log in ' + out); return 0
    finally:
        if p and p.poll() is None:
            os.killpg(p.pid, signal.SIGTERM)
            try: p.wait(8)
            except subprocess.TimeoutExpired: os.killpg(p.pid, signal.SIGKILL); p.wait()
        srv.stop(); shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
