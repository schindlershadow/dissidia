#!/usr/bin/env python3
"""Online room host must never stay stuck on "Creating room" (9 Dec; docs/tag-team.md "Room host stuck on Creating room").

Two copies in the real Group Battle app (plain lobby, no tag modes): A creates a room, B searches and requests entry.

  room_stuck_test.py --work W --out DIR --scenario accept_lost|leave3|loss25 [--old] [--slot N]

  accept_lost  A starts the room while every packet B receives is dropped (B never gets the accept): the host's start can never complete. Expected: the matching
               layer retransmits the accept, then abandons it (`[ADHOC] matching N accept timeout`), the room watchdog closes the lobby if it is still stuck
               (`[ROOMWATCH]`), and a second Create Room press makes a new matching (`matching N created: mode=1` twice). --old: both opt-outs (the 7 Dec behaviour).
  leave3       B requests entry and cancels three times; then A leaves and hosts again: a second `matching N created: mode=1`.
  loss25       25% of the game packets of both copies are dropped (PSPRECOMP_NET_LOSS): the room still starts (battle group formed on both).

Prints PASS / FAIL and the matching log lines of A. Exit code 0 = pass.
"""
import argparse, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mp_test as m
import mp_fast as f


def lines(c, pat):
    return [l for l in c.text().splitlines() if re.search(pat, l)]


def count(c, pat):
    return len(lines(c, pat))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--scenario', choices=['accept_lost', 'leave3', 'loss25'], default='accept_lost')
    ap.add_argument('--old', action='store_true', help='PSPRECOMP_ADHOC_MATCHREL_OLD=1 PSPRECOMP_ROOM_WATCHDOG_OLD=1 on both copies (the 7 Dec behaviour)')
    ap.add_argument('--slot', type=int, default=6)
    ap.add_argument('--ff', type=int, default=4)
    ap.add_argument('--wait', type=float, default=40, help='seconds to wait for the second room after the stuck start')
    a = ap.parse_args(argv)
    out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
    work = os.path.abspath(os.path.expanduser(a.work))
    m.configure_fast('plain')
    udp = 49600 + 64 * a.slot
    ports = [udp, udp + 8]
    lagB = os.path.join(out, 'lagB.txt')
    cs = []
    for k, s in enumerate('AB'):
        m.PORT[s] = 9760 + 8 * a.slot + k
        e = {'PSPRECOMP_ADHOC_SPAN': '4', 'PSPRECOMP_ADHOC_PORT': str(ports[k]), 'PSPRECOMP_ADHOC_PEERS': '127.0.0.1:%d' % ports[1 - k], 'PSPRECOMP_ADHOC_LOG': '1'}
        if a.old:
            e.update(PSPRECOMP_ADHOC_MATCHREL_OLD='1', PSPRECOMP_ROOM_WATCHDOG_OLD='1')
        if k == 1:
            e['PSPRECOMP_NET_SIMLAG_FILE'] = lagB
        if a.scenario == 'loss25':
            e['PSPRECOMP_NET_LOSS'] = '25'
        cs.append(m.Copy(s, work, out, e))
    A, B = cs
    S = f.Steps(m, cs, a.ff, out)
    m.SCALE = m.load_scale()
    ok = False
    try:
        for c in cs:
            c.start(); time.sleep(0.4)
        f.t0()
        for c in cs:
            m.wait(lambda c=c: 'Debug socket listening' in c.text(), 90, 'debug socket')
            S.wait(lambda c=c: 'Communications launch' in c.text(), 60, 'launch')
        if a.ff:
            for c in cs:
                c.cmd('FF 120000 %d' % a.ff)
        time.sleep(1.0)
        created = lambda: count(A, r'matching \d+ created: mode=1 ')
        S.wait(lambda: created() >= 1 and count(A, r'matching \d+ started') >= 1, 25, 'room creation (A)', lambda: S.press(A, 'cross'), 2.5)
        f.log('A: room created')
        time.sleep(1.5)
        S.press(B, 'down', 'down', 'cross')
        S.wait(lambda: f.has(B, r'match \d+ event 1 '), 30, 'B: the room is listed')
        if a.scenario == 'leave3':
            for i in range(3):
                n0 = count(A, r'matching \d+ request from ')
                S.wait(lambda n0=n0: count(A, r'matching \d+ request from ') > n0, 20, 'A: request %d' % (i + 1), lambda: S.press(B, 'cross'), 2.5)
                time.sleep(1.5)
                n1 = count(A, r'matching \d+ cancel from ')
                S.wait(lambda n1=n1: count(A, r'matching \d+ cancel from ') > n1, 20, 'A: cancel %d' % (i + 1), lambda: S.press(B, 'circle'), 2.5)
                time.sleep(1.0)
                S.wait(lambda: f.has(B, r'match \d+ event 1 '), 10, 'B: listed again')
            f.log('B joined and left 3 times')
            S.press(A, 'circle'); time.sleep(2.0)
        else:
            S.wait(lambda: count(A, r'matching \d+ request from ') >= 1, 25, 'A: entry request', lambda: S.press(B, 'cross'), 2.5)
            time.sleep(1.0)
            if a.scenario == 'accept_lost':
                with open(lagB, 'w') as fh:
                    fh.write('0,0,100')   # B drops everything it receives from now on
                time.sleep(0.6)
            S.press(A, 'up', 'cross'); time.sleep(0.8)
            if a.scenario == 'loss25':
                bg = r'joined group "\d+"'
                S.wait(lambda: f.has(A, bg) and f.has(B, bg), 60, 'battle group formed under 25% loss', lambda: S.press(A, 'cross'), 6.0)
                f.log('battle group formed under 25% loss')
                ok = True
                return 0
            S.wait(lambda: f.has(A, r'accept sent to'), 10, 'A: accept sent', lambda: S.press(A, 'cross'), 2.5)
            f.log('A started the room, the accept never reaches B')
            if not a.old:
                S.wait(lambda: f.has(A, r'accept timeout'), 20, 'the matching layer abandons the accept')
        # the room menu again: OK on the connection-lost screen, Create Room
        end = time.time() + a.wait * m.SCALE
        while time.time() < end and created() < 2:
            S.press(A, 'cross', gap=2.5)
        ok = created() >= 2
        m.shot(A, out, 'final_A')
        f.log('matching created count on A: %d, accept timeout: %s, ROOMWATCH: %s' % (created(), f.has(A, r'accept timeout'), f.has(A, r'\[ROOMWATCH\]')))
        return 0 if ok else 1
    finally:
        print('\n'.join(lines(A, r'\[ADHOC\] matching |ROOMWATCH')[-40:]))
        for c in cs:
            c.stop()
        print('PASS' if ok else 'FAIL')


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
