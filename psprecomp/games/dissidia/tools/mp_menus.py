#!/usr/bin/env python3
"""Online tag-team menu walk (menus under test): two copies from the Group Battle screen to the battle, screenshots of every screen.

  mp_menus.py --work W --mode team2|team3|ffa|tagduel [--out DIR] [--secs N] [--old]

Flow under test (docs/tag-team.md "Online menu flow"): A: Create Room, then the Mode Select (the host's choice); B: Search for a Room (room list with the game type column),
joins, never sees a mode menu. Event-driven presses over the debug socket (no sleeps for the logic). --old: the pre-5-Dec flow (PSPRECOMP_TAGTEAM_ONLINEFLOW_OLD=1).
"""
import argparse, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mp_test as m
import mp_fast as f

MODES = {'team2': 1, 'team3': 2, 'tagduel': 3, 'ffa': 4}   # row index in kLobbyModes (0 = 1 vs 1 Duel)   # row of the Mode Select (Team 2 vs 2, Team 3 vs 3, Tag Duel, Free-for-all): see tagteam_menu.cpp kLobbyModes


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--work', required=True)
    ap.add_argument('--mode', choices=sorted(MODES), default='team2')
    ap.add_argument('--out', required=True)
    ap.add_argument('--secs', type=float, default=15)
    ap.add_argument('--slot', type=int, default=4)
    ap.add_argument('--env', default='')
    ap.add_argument('--ff', type=int, default=4)
    ap.add_argument('--stop-at', default='', help='stop after this shot name (room, list, modesel, ...)')
    a = ap.parse_args(argv)
    out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
    work = os.path.abspath(os.path.expanduser(a.work))
    kv = lambda s: dict(x.split('=', 1) for x in s.split() if '=' in x)
    m.configure_fast('plain')   # no preset lobby: the host chooses in the menu
    udp = 49600 + 64 * a.slot
    ports = [udp, udp + 8]
    cs = []
    for k, s in enumerate('AB'):
        m.PORT[s] = 9760 + 8 * a.slot + k
        e = {'PSPRECOMP_ADHOC_SPAN': '4', 'PSPRECOMP_ADHOC_PORT': str(ports[k]), 'PSPRECOMP_ADHOC_PEERS': '127.0.0.1:%d' % ports[1 - k],
             'PSPRECOMP_TEST_FAST_COMM_TAG': '1', 'PSPRECOMP_TTMENUS_TEST': '1', **kv(a.env)}
        cs.append(m.Copy(s, work, out, e))
    A, B = cs
    S = f.Steps(m, cs, a.ff, out)
    m.SCALE = m.load_scale()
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
        S.shot('0_groupbattle')
        S.wait(lambda: f.has(A, r'matching \d+ started'), 20, 'room creation (A)', lambda: S.press(A, 'cross'), 2.5)
        f.log('A: room created')
        time.sleep(1.5)
        m.shot(A, out, '1_A_after_create')
        # the host's Mode Select (new flow): wait for it, pick the mode with Down presses counted from the top row
        if not os.environ.get('NOMS'):
            if f.has(A, r'\[ONLINEMS\] mode select open') or a.env.find('ONLINEFLOW_OLD') < 0:
                try:
                    S.wait(lambda: f.has(A, r'\[ONLINEMS\] mode select open'), 15, 'the host Mode Select')
                    m.shot(A, out, '2_A_modesel')
                    for _ in range(7):   # Down until the logged row is the wanted one (the start row is the saved lobby's)
                        S.press(A, 'down', gap=0.5)
                        sel = re.findall(r'\[ONLINEMS\] sel (\d)', A.text())
                        if sel and int(sel[-1]) == MODES[a.mode]:
                            break
                    time.sleep(0.5); m.shot(A, out, '3_A_modesel_pick')
                    S.press(A, 'cross')
                    S.wait(lambda: f.has(A, r'\[ONLINEMS\] chosen'), 10, 'mode chosen')
                except RuntimeError as ex:
                    f.log('no Mode Select: %s' % ex)
        time.sleep(1.5); m.shot(A, out, '4_A_room')
        S.press(B, 'down', 'down', 'cross')
        S.wait(lambda: f.has(B, r'match \d+ event 1 '), 25, 'B: the room is listed')
        time.sleep(1.0); m.shot(B, out, '5_B_room_list')
        if a.stop_at == 'list':
            return 0
        S.wait(lambda: f.has(A, r'match \d+ event 2 '), 20, 'A: entry request', lambda: S.press(B, 'cross'), 2.5)
        time.sleep(1.0); m.shot(A, out, '6_A_request'); m.shot(B, out, '6_B_waiting')
        S.press(A, 'up', 'cross'); time.sleep(0.8)
        bg = r'joined group "\d+"'
        S.wait(lambda: f.has(A, bg) and f.has(B, bg), 20, 'battle group', lambda: S.press(A, 'cross'), 2.0)
        f.log('battle group formed')
        time.sleep(2); m.shot(A, out, '7_A_after_start'); m.shot(B, out, '7_B_after_start')
        time.sleep(a.secs)
        m.shot(A, out, '8_A'); m.shot(B, out, '8_B')
        return 0
    finally:
        for c in cs:
            c.stop()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
