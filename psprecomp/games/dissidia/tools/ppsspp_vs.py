#!/usr/bin/env python3
"""ppsspp_vs.py - this game (side A, pro mode, Extras OFF, pad link off = retail exchange) against a real PPSSPP in a Group Battle 1v1.

Needs a running PPSSPP (tools/ppsspp_run.sh) sitting on the Group Battle main screen of Communications Mode (use `nav` once from the autosave notice),
with its built-in pro adhoc server (127.0.0.1:27312) on; this host's other loopback address 127.0.0.2 is ours (PPSSPP maps datagram source IPs to players).
  ppsspp_vs.py nav [--port-file F]                     PPSSPP: autosave notice -> load the save -> Communications Mode -> Group Battle (fixed delays)
  ppsspp_vs.py run --work W --out DIR [--secs 30] [--trace] [--env K=V ...]
        ours: fast boot to the Group Battle screen, creates the room; PPSSPP searches + requests entry; ours starts the group and picks Party A,
        PPSSPP Party B; both pick the first fighter and Enter Battle; then `--secs` of inputs on both (stick / buttons).  --trace: PSPRECOMP_RETAIL_TRACE=1
        on ours (compare with `ppsspp_trace.py trace` run beside it).  Leaves ours running; stop it with `stop`.
  ppsspp_vs.py look [btn ...]                          PPSSPP: tap buttons / wait (wSEC), save /tmp/look.png (both VRAM buffers)
  ppsspp_vs.py stop --out DIR                          stop ours (the pids in DIR/pids)
"""
import argparse, os, re, signal, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
BTN = {'select': 0x1, 'start': 0x8, 'up': 0x10, 'right': 0x20, 'down': 0x40, 'left': 0x80, 'l': 0x100, 'r': 0x200, 'triangle': 0x1000, 'circle': 0x2000, 'cross': 0x4000, 'square': 0x8000}
DEF_PORT_FILE = os.path.expanduser('~/dissidia/proadhoc_out/vs/port.txt')


def pp(port_file):
    from ppsspp_ws import PP
    return PP(int(open(port_file).read()))


def tap(p, *names, gap=0.5, wait=0.0):
    from ppsspp_ws import tap as t
    for n in names:
        t(p, n, 4)
        time.sleep(gap)
    time.sleep(wait)


def nav(a):
    p = pp(a.port_file)
    tap(p, 'cross', wait=24)                 # autosave notice (the title menu comes ~20 s later; an early Cross opens Extras)
    tap(p, 'cross', wait=6)                  # LOAD GAME
    tap(p, 'cross', wait=10)                 # the slot -> load completed
    tap(p, 'circle', wait=6)                 # start menu
    tap(p, 'down', 'down', 'cross', wait=4)  # Communications Mode
    tap(p, 'down', 'cross', wait=8)          # Group Battle
    print('nav done (check with: look)')


def look(a):
    from ppsspp_ws import fb2
    from PIL import Image
    p = pp(a.port_file)
    for b in a.buttons:
        if b.startswith('w'):
            time.sleep(float(b[1:]))
        else:
            tap(p, b)
    fb2(p, '/tmp/lk')
    x, y = Image.open('/tmp/lk_a.png'), Image.open('/tmp/lk_b.png')
    c = Image.new('RGB', (960, 272)); c.paste(x, (0, 0)); c.paste(y, (480, 0)); c.save('/tmp/look.png')
    print('/tmp/look.png')


def run(a):
    import mp_test as m
    out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
    m.configure_fast(None)
    env = m.pro_env(0, out, server=a.server)
    env.pop('PSPRECOMP_PRO_EXT', None)
    env.update({'PSPRECOMP_PRO_EXT': '0', 'PSPRECOMP_NET_LINK': '0'})
    if a.trace:
        env['PSPRECOMP_RETAIL_TRACE'] = '1'
    env.update(dict(x.split('=', 1) for x in a.env))
    A = m.Copy('A', os.path.abspath(a.work), out, env)
    A.start()
    open(os.path.join(out, 'pids'), 'w').write(str(A.proc.pid))
    p = pp(a.port_file)

    def waitlog(pat, t, what):
        end = time.time() + t * a.scale
        while time.time() < end:
            if re.search(pat, A.text()):
                return
            time.sleep(0.3)
        raise SystemExit('timeout: ' + what)
    waitlog('Communications launch', 400, 'launch'); time.sleep(3)
    A.cmd('B 4000 120'); waitlog(r'matching \d+ started', 40, 'room'); print('room')
    tap(p, 'down', 'down', 'cross'); time.sleep(6 * a.scale)
    tap(p, 'cross'); waitlog(r'match \d+ event 2 ', 40, 'entry request'); print('entry request'); time.sleep(1.5)
    A.cmd('B 10 120'); time.sleep(0.4); A.cmd('B 4000 120'); time.sleep(2); A.cmd('B 4000 120')
    waitlog(r'PARTYSEL\] up', 60, 'party select'); print('party select'); time.sleep(1.5)
    A.cmd('B 4000 120'); time.sleep(1.5); tap(p, 'right', 'cross'); waitlog(r'party A 1, party B 1', 30, 'parties'); print('parties set')
    time.sleep(16 * a.scale); A.cmd('B 4000 120'); time.sleep(12 * a.scale)      # the battle format (Tournament)
    for g in (3.0, 3.0, 4.0):                                                        # first slot -> Player Select -> fighter -> YES, both sides
        A.cmd('B 4000 120'); tap(p, 'cross'); time.sleep(g * a.scale)
    time.sleep(1.5)
    for _ in range(5):
        A.cmd('B 40 120'); tap(p, 'down')
    A.cmd('B 4000 120'); tap(p, 'cross'); print('enter battle')
    for _ in range(60):
        time.sleep(2)
        if 'GE_3D_STATS' in A.text():
            break
        A.cmd('B 4000 120'); tap(p, 'cross')
    print('in battle (our 3D)'); time.sleep(8 * a.scale)
    om = ['A 255 128 900', 'B 8000 150', 'A 128 0 700', 'B 2000 150', 'B 0 128 600', 'B 4000 150', 'B 1000 150', 'A 128 255 800', 'B 8000 150', 'B 2000 150', 'A 255 255 500', 'B 2000 150']
    pm = [('a', 1.0, 0.0), ('b', 'square'), ('a', 0.0, -1.0), ('b', 'cross'), ('a', -1.0, 0.0), ('b', 'triangle'), ('b', 'circle'), ('a', 0.0, 1.0), ('b', 'square'), ('a', 1.0, 1.0), ('b', 'cross'), ('b', 'square')]
    end, i = time.time() + a.secs, 0
    while time.time() < end:
        A.cmd(om[i % len(om)]); mv = pm[(i + 3) % len(pm)]
        if mv[0] == 'a':
            p.send(dict(event='input.analog.send', x=mv[1], y=mv[2], stick='left'))
        else:
            p.send(dict(event='input.buttons.press', button=mv[1], duration=5))
        time.sleep(0.7); i += 1
    p.send(dict(event='input.analog.send', x=0.0, y=0.0, stick='left'))
    print('exercised %d input steps; run `look` to see whether PPSSPP shows "Network sync failed"' % i)


def stop(a):
    try:
        os.killpg(int(open(os.path.join(a.out, 'pids')).read()), signal.SIGTERM)
    except (OSError, ValueError):
        pass


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    for n in ('nav', 'look', 'run', 'stop'):
        s = sub.add_parser(n)
        s.add_argument('--port-file', default=DEF_PORT_FILE)
        if n == 'look':
            s.add_argument('buttons', nargs='*')
        if n in ('run', 'stop'):
            s.add_argument('--out', required=True)
        if n == 'run':
            s.add_argument('--work', required=True)
            s.add_argument('--secs', type=float, default=30)
            s.add_argument('--server', default='127.0.0.1:27312')
            s.add_argument('--scale', type=float, default=1.0, help='multiply the open-loop waits (a slow PPSSPP: interpreter core)')
            s.add_argument('--trace', action='store_true')
            s.add_argument('--env', nargs='*', default=[])
    a = ap.parse_args()
    {'nav': nav, 'look': look, 'run': run, 'stop': stop}[a.cmd](a)
