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
    ap.add_argument('--same-party', action='store_true', help='both copies take Party A (the free-for-all flow: no sides)')
    ap.add_argument('--battle', action='store_true', help='go on to the lock-step battle (Party Select, picks, Enter Battle)')
    ap.add_argument('--menus', action='store_true', help='no fast boot: title > Communications > Tag Team Battle row (the list screens are under test too; ~40 s more)')
    ap.add_argument('--stop-at', default='', help='stop after this shot name (room, list, modesel, ...)')
    a = ap.parse_args(argv)
    out = os.path.abspath(a.out); os.makedirs(out, exist_ok=True)
    work = os.path.abspath(os.path.expanduser(a.work))
    kv = lambda s: dict(x.split('=', 1) for x in s.split() if '=' in x)
    m.configure_fast('plain')   # no preset lobby: the host chooses in the menu
    if a.menus:
        m.FAST = False
    udp = 49600 + 64 * a.slot
    ports = [udp, udp + 8]
    cs = []
    for k, s in enumerate('AB'):
        m.PORT[s] = 9760 + 8 * a.slot + k
        e = {'PSPRECOMP_ADHOC_SPAN': '4', 'PSPRECOMP_ADHOC_PORT': str(ports[k]), 'PSPRECOMP_ADHOC_PEERS': '127.0.0.1:%d' % ports[1 - k],
             **({} if a.menus else {'PSPRECOMP_TEST_FAST_COMM_TAG': '1'}), 'PSPRECOMP_TTMENUS_TEST': '1', 'PSPRECOMP_ADHOC_LOG': '1', **kv(a.env)}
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
            if not a.menus:
                S.wait(lambda c=c: 'Communications launch' in c.text(), 60, 'launch')
        if a.menus:
            for c in cs:   # title: Cross until the save list opens, Cross loads the save (mp_test.walk)
                end = time.time() + 150 * m.SCALE
                while not ('list dialog opened' in c.text() or 'complete: mode=4' in c.text()):
                    if time.time() > end:
                        raise RuntimeError('the save list never opened (%s)' % c.side)
                    c.press('cross', gap=1.0)
                time.sleep(0.6); c.press('cross')
            for c in cs:
                m.wait(lambda c=c: 'complete: mode=4 result=0x00000000' in c.text(), 60, 'save load ' + c.side)
            time.sleep(15)
            for c in cs:
                c.press('down', 'down', 'cross', gap=1.2)   # Communications Mode
            time.sleep(2); m.shot(A, out, '00_comm_list_A')
            for c in cs:
                c.press('up', 'cross', gap=1.2)   # the Tag Team Battle row (the last, Up from the first)
            time.sleep(3); m.shot(A, out, '00_after_tag_row_A'); m.shot(B, out, '00_after_tag_row_B')
            f.log('Tag Team row chosen: mode select log lines: %d' % f.count(A, r'mode select: ') )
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
        if a.battle:
            both = (A, B)
            def counts(c):
                ms = re.findall(r'\[PARTYSEL\] (?:up:|now) party A (\d+), party B (\d+)', c.text())
                return (int(ms[-1][0]), int(ms[-1][1])) if ms else (-1, -1)
            S.wait(lambda: counts(A)[0] >= 0 and counts(B)[0] >= 0, 60, 'Party Select up')
            time.sleep(0.5)
            m.shot(A, out, '9_A_partyselect'); m.shot(B, out, '9_B_partyselect')
            def pick():
                if a.same_party:   # the free-for-all flow: both only press Cross, one after the other (the game puts the hands on balanced columns)
                    for k, c in enumerate(both):
                        if sum(counts(c)) < k + 1:
                            S.press(c, 'cross')
                            S.wait(lambda c=c, k=k: sum(counts(c)) >= k + 1, 6, 'seat ' + c.side)
                else:
                    if counts(A)[0] < 1:
                        S.press(A, 'cross')
                    if counts(B)[1] < 1:
                        S.press(B, 'right', 'cross')
            pick()
            S.wait(lambda: sum(counts(A)) >= 2 and sum(counts(B)) >= 2, 40, 'both chose a party', pick, 3.0)
            f.log('parties chosen %s' % (counts(A),))
            S.wait(lambda: f.has(A, r'\[LOBBY\] host: mode'), 40, 'the setup screen (A)')
            time.sleep(1.0); m.shot(A, out, 'a_A_setup'); m.shot(B, out, 'a_B_setup')
            nrow = {c.side: f.count(c, r"is this player's own") for c in both}
            own = lambda c: f.count(c, r"is this player's own") > nrow[c.side]
            if not a.same_party:   # team modes: mp_fast.walk_fast's three Crosses (Player Select, the first character, YES), a lost one repeats
                for c in both:
                    for gap in (1.6, 1.2, 2.2):
                        S.press(c, 'cross', gap=gap * m.SCALE)
                for c in both:
                    S.wait(lambda c=c: own(c), 40, 'the player row (%s)' % c.side, lambda c=c: S.press(c, 'cross'), 8)
            for i, c in enumerate(both if a.same_party else ()):   # one copy at a time (as mp_fast.walk_fast_n: the second one picks another character, a Right in the picker)
                n0 = own(c) and 0
                for attempt in range(5):
                    cnt = f.count(c, r"is this player's own")
                    S.press(c, 'cross', gap=0.5); time.sleep((2.5 + 2 * attempt) * m.SCALE)
                    if i: S.press(c, 'right', gap=0.4)
                    S.press(c, 'cross', gap=1.5); time.sleep(1.5); S.press(c, 'cross', gap=0.5)
                    try:
                        m.wait(lambda c=c, cnt=cnt: f.count(c, r"is this player's own") > cnt, 10 + 8 * attempt, 'pick ' + c.side)
                        break
                    except RuntimeError:
                        m.shot(c, out, 'pickfail')
                else:
                    raise RuntimeError('copy %s never registered its pick' % c.side)
                time.sleep(1.0)
            time.sleep(1.5); m.shot(A, out, 'b_A_picked'); m.shot(B, out, 'b_B_picked')
            import threading, xdev_test as x
            done = threading.Event()
            def nexter():
                while not done.wait(3.0):
                    for c in both:
                        if f.count(c, r'\[POOLGEN\] match') > 0 and not x.in_battle(c):
                            try:
                                c.cmd('B %X 120' % m.BTN['cross'])
                            except OSError:
                                pass
            threading.Thread(target=nexter, daemon=True).start()
            try:
                x.lobby_enter(list(both), out)
            finally:
                done.set()
            if a.ff:
                for c in both:
                    c.cmd('FF 0')
            f.log('in the lock-step battle')
            time.sleep(a.secs); m.shot(A, out, 'd_A_battle'); m.shot(B, out, 'd_B_battle')
            return 0
        time.sleep(a.secs)
        m.shot(A, out, '8_A'); m.shot(B, out, '8_B')
        return 0
    finally:
        for c in cs:
            c.stop()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
