#!/usr/bin/env python3
"""Offline Tag Team through the real menus (title > save > Battle Mode > Tag Team Battle > Mode Select > players screen), one copy, no GPU.
  sps_menus.py OUT --mode 1v1|2v2|3v3|ffa|custom [--ev 'tt.char main 15;tt.done;...'] [--pick main|tag|3] [--fight S] [--forfeit] [--pauses N] [--circle] [--env K=V ...] [--shots]
--ev: players screen actions over the debug socket (tagteam_menu.cpp ffao_events), in order; also 'shot NAME' and 'sleep S'. --pick: that field's real Player Select, Cross on the fighter under the
cursor, YES; --nav 'down,right': to another fighter first; --squares N: first Square N times (the next costume), a shot of each. --fight: Done, then S seconds of battle. --forfeit: then the pause menu's forfeit and back to the players screen. --circle: Circle on the players screen.
--tag: from battle second 11 SELECT + Triangle (the tag-in menu's first bench place) until the tag-in is through; the network sockets opened since the Mode Select are
listed (the debug socket left out; the game itself opens its ad-hoc socket after the save load). --lobby 'down,left': presses in the Battle Lobby before it is closed; 'J 1 1 0 0 200' = a debug socket command, 'shot NAME' = a picture.
--choose N: the split choosing screen: N virtual controllers (PSPRECOMP_TEST_VPADS) take a main and a tag-in fighter each, all with their own buttons.
--calendar: Square in the main menu (the calendar), a picture of each page, back out of it; nothing else runs.
--museum: Collection > Museum > Character Files > Vaan > View Character, two pictures of it a second apart; nothing else runs.
--until S: the fight runs to battle second S or its end (game time, so a slow host changes nothing).
Prints one line per step; the log is OUT/run_30.log (tagteam_test.py sp_shared_* read it)."""
import argparse, os, re, socket, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import battle_test as bt
import menu_shots

ROWS = {'1v1': 0, '2v2': 1, '3v3': 2, 'ffa': 3, 'custom': 4}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('out'); ap.add_argument('--work', required=True); ap.add_argument('--mode', choices=ROWS, default='2v2')
    ap.add_argument('--ev', default=''); ap.add_argument('--pick', default=''); ap.add_argument('--squares', type=int, default=0); ap.add_argument('--nav', default=''); ap.add_argument('--fight', type=float, default=0)
    ap.add_argument('--tag', action='store_true'); ap.add_argument('--tags', type=int, default=0, help='--tag: ask for a tag-in this many times more'); ap.add_argument('--tag-after', default='', help='--tag: only once this line (regular expression) is in the log'); ap.add_argument('--lobby', default=''); ap.add_argument('--until', type=float, default=0); ap.add_argument('--forfeit', action='store_true'); ap.add_argument('--pauses', type=int, default=0); ap.add_argument('--circle', action='store_true'); ap.add_argument('--shots', action='store_true')
    ap.add_argument('--choose', type=int, default=0); ap.add_argument('--calendar', action='store_true'); ap.add_argument('--museum', action='store_true'); ap.add_argument('--touch', type=int, default=0, help='--choose: this player uses the on-screen buttons')
    ap.add_argument('--env', nargs='*', default=[]); ap.add_argument('--setting', default='', help='saved settings, K=V;K=V')
    a = ap.parse_args()
    if a.setting: os.environ['BT_SETTINGS_EXTRA'] = a.setting
    menu_shots.WORK = os.path.abspath(a.work); out = os.path.abspath(a.out)
    env = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_TAGTEAM_LOG': '1'}
    env.update(kv.split('=', 1) for kv in a.env)
    xv, g = menu_shots.boot(out, env)
    t0 = time.time()

    def say(s):
        print('%6.1f %s' % (time.time() - t0, s), flush=True)

    def shot(name):
        if a.shots:
            menu_shots.save_shot(g, os.path.join(out, name + '.png'), True)

    def ev(c):
        r = g.cmd('G ' + c); say('%s -> %s' % (c, r[:400])); return r

    def wait(rx, t=30):   # the whole log, so a line that came before the wait counts
        end = time.time() + t
        while time.time() < end and g.alive():
            if re.search(rx, open(g.log, errors='replace').read()):
                return True
            time.sleep(0.3)
        say('NOT SEEN: ' + rx); return False
    def clock():
        with socket.create_connection(('127.0.0.1', g.port), timeout=15) as c:   # "OK <bytes>", then the seconds
            c.sendall(b'G tt.clock\n'); fh = c.makefile('rb'); h = fh.readline().split()
            return float(fh.read(int(h[1]))) if h[:1] == [b'OK'] else 0.0

    def until(sec, cap):   # battle seconds (game time), cap in wall seconds; the end of the battle ends it
        end = time.time() + cap; last = -1.0; zero = 0
        while time.time() < end and g.alive():
            t = clock()
            zero = zero + 1 if t <= 0 < last else 0   # (a KO or summon can restart the clock for a moment: over = it stays 0)
            if t >= sec or zero >= 12 or re.search(r'\[FFA\].*results|\[TAGTEAM\].*DECIDED', open(g.log, errors='replace').read()):
                say('battle second %.1f' % t); return
            last = max(t, last); time.sleep(0.5)
        say('NOT SEEN: battle second %s' % sec)

    seen = [False]

    def sockets():   # the TCP / UDP sockets of run.sh and the game (one process group)
        inodes = set(); net = []
        for q in filter(str.isdigit, os.listdir('/proc')):
            try:
                if os.getpgid(int(q)) != g.proc.pid:
                    continue
                links = [os.readlink('/proc/%s/fd/%s' % (q, fd)) for fd in os.listdir('/proc/%s/fd' % q)]
            except OSError:
                continue
            inodes.update(m.group(1) for m in (re.match(r'socket:\[(\d+)\]', x) for x in links) if m)
        for proto in ('tcp', 'tcp6', 'udp', 'udp6'):
            for l in open('/proc/%d/net/%s' % (g.proc.pid, proto)).read().splitlines()[1:]:
                f = l.split()
                if f[9] in inodes:
                    if int(f[1].rsplit(':', 1)[1], 16) == g.port:
                        seen[0] = True
                    else:
                        net.append(proto + ' ' + f[1] + ' ' + f[2])
        return net

    LOADED = r'sceUtilitySavedata complete: mode=4 result=0x0+\b'

    def loaded():
        return re.search(LOADED, open(g.log, errors='replace').read())

    def small():
        return g.shot().resize((60, 34)).tobytes()

    def lobby():
        for b in filter(None, a.lobby.split(',')):
            if b.startswith('shot '): shot(b[5:])
            elif ' ' in b: say('%s -> %s' % (b, g.cmd(b)[:60])); time.sleep(0.8)   # a debug socket command, such as J 1 1 0 0 200 (a virtual controller)
            else: g.press(b); time.sleep(0.5)
        if a.lobby:
            shot('lobby_set')
    def tap(p, bits, touch):
        if p != a.touch:
            g.cmd('J %d %s 0 0 150' % (p, bits)); time.sleep(0.4); return
        g.cmd('K down touch_' + touch); time.sleep(0.15); g.cmd('K up touch_' + touch); time.sleep(0.25)
    def choose():
        for k in range(12):   # a round: everybody presses Cross; a fighter that is taken: one to the right
            log = open(g.log, errors='replace').read()
            left = [p for p in range(1, a.choose + 1) if not re.search(r'\[SPLITPICK\] player %d ready' % p, log)]
            if not left:
                break
            for p in left:
                last = re.findall(r'\[SPLITPICK\] player %d (\w+)' % p, log)
                if last and last[-1] == 'refused':
                    tap(p, '4000', 'dpright')
                tap(p, '1', 'a')
            shot('choose%d' % k)
        wait(r'\[SPLITPICK\] everybody is ready', 5); time.sleep(1.0); shot('chosen')
    try:
        g.wait_log(r'Debug socket listening', 90)
        end = time.time() + 120
        while time.time() < end and not re.search(r'list dialog opened|complete: mode=4', open(g.log, errors='replace').read()):
            g.press('cross'); time.sleep(0.5)
        for _ in range(12):   # (a press is lost on a slow host)
            time.sleep(0.4); g.press('cross'); end = time.time() + 5
            while time.time() < end and not loaded():
                time.sleep(0.2)
            if loaded():
                break
        wait(LOADED, 5)
        time.sleep(2.0); end = time.time() + 30
        while time.time() < end and not max(small()) > 120:   # (a black fade stands still too: a press in it is lost)
            time.sleep(0.5)
        g.settle(20)
        def changed(old):   # (moving background up to 13000, a cursor move 88000+, the submenu 41000+)
            return sum(abs(x - y) for x, y in zip(small(), old)) > 25000
        first = small()
        if a.calendar:
            for _ in range(4):   # (a press is lost on a slow host)
                g.press('square'); time.sleep(3.0); g.settle(10)
                if changed(first): break
            say('the calendar is open' if changed(first) else 'NOT SEEN: the calendar'); shot('calendar0')
            for k in range(1, 21):   # two letters, the reply, three gifts, then out: 9 or 10 presses, and a slow host loses some
                g.press('cross' if k < 7 and k % 2 else 'circle'); time.sleep(2.5); g.settle(10); shot('calendar%d' % k)
                if not changed(first): break
            say('NOT SEEN: the main menu again' if changed(first) else 'back in the main menu'); return 0
        if a.museum:
            for k in 'down down down down cross down cross down down cross cross r square'.split():
                g.press(k); time.sleep(3.0 if k in ('cross', 'r') else 1.0)   # (the page behind always moves: no settle)
                if k == 'r': shot('file')
            time.sleep(5.0); shot('view0'); time.sleep(1.0); shot('view1'); say('the viewer answers'); return 0
        for _ in range(5):
            g.step('down', wait=0.6)
            if changed(first):
                break
        main_menu = small()
        for _ in range(5):   # the main menu's second row, until another page is up
            g.step('cross', wait=0.8); time.sleep(1.5); g.settle(10)
            if changed(main_menu):
                break
        for _ in range(4):
            g.step('down', wait=0.5)
        g.step('cross', wait=0.8); wait(r'\[MODESEL\] open')
        for _ in range(12):   # (a press is lost on a slow host: the cursor's row counts)
            m = re.findall(r'\[MODESEL\] sel (\d+)', open(g.log, errors='replace').read())
            if (int(m[-1]) if m else 0) == ROWS[a.mode]:
                break
            g.step('down', wait=0.4)
        shot('modesel'); net0 = sockets(); g.step('cross', wait=0.5)
        if not wait(r'\[SPSHARED\] players screen up', 15):
            shot('no_screen'); return 1
        if a.mode != 'ffa':
            shot('lobby_first'); time.sleep(0.5); lobby(); g.press('cross'); wait(r'\[SPSHARED\] the first Battle Lobby is closed', 10)
        time.sleep(1.0); shot('players')
        if a.choose and a.mode != 'ffa':
            choose()
        for c in filter(None, (x.strip() for x in a.ev.split(';'))):
            if c.startswith('shot '): shot(c[5:])
            elif c.startswith('sleep '): time.sleep(float(c[6:]))
            else: ev(c); time.sleep(0.4)
        if a.pick:
            ev('tt.pick ' + a.pick); time.sleep(6.0); g.settle(10); shot('select')
            for b in filter(None, a.nav.split(',')):   # to another fighter on the grid
                g.press(b); time.sleep(0.6)
            for k in range(a.squares):   # the next costume
                g.press('square'); time.sleep(2.0); shot('costume%d' % (k + 1))
            for _ in range(8):   # the fighter under the cursor, then YES
                if re.search(r'\[SPSHARED\] back from Player Select', open(g.log, errors='replace').read()):
                    break
                g.press('cross'); time.sleep(1.5)
            wait(r'\[SPSHARED\] back from Player Select', 20); time.sleep(2.0); shot('picked'); ev('tt.state')
        if a.circle:
            g.press('circle'); wait(r'\[SPSHARED\] Circle', 5); time.sleep(3.0); shot('circle')
        if a.fight:
            ev('tt.state'); shot('ready'); ev('tt.done')
            if a.mode == 'ffa':
                wait(r'\[SPSHARED\] Done: the Battle Lobby', 5); time.sleep(1.0); shot('lobby'); lobby()
                if a.choose:   # (the players joined in this lobby: they choose, then Done and the lobby again)
                    wait(r'\[SPLITPICK\] up', 10); choose(); ev('tt.done'); time.sleep(2.0); shot('lobby2')
                g.press('cross')
            if not wait(r'\[TAGTEAM\] setup bs=', 90):
                shot('no_battle'); return 1
            say('the battle is set up')
            end = time.time() + 90   # the VS page (NEXT), the intro
            while time.time() < end and not re.search(r'\[FIGHTER\]', open(g.log, errors='replace').read()):
                g.press('cross'); time.sleep(1.5)
            say('fighting' if time.time() < end else 'NOT SEEN: a fighter line')
            for _ in range(a.pauses):   # 3 s paused, 6 s of fight
                g.press('start'); time.sleep(3.0); g.press('start'); time.sleep(6.0)
            if a.tag:
                until(11, 180)
                if a.tag_after:
                    say('%s %s' % ('seen:' if wait(a.tag_after, 60) else 'NOT SEEN:', a.tag_after))
                for k in range(8):   # (hit or attacking the whole time: the tag-in is refused after 4 s, ask again)
                    g.cmd('B %X 2500' % bt.BTN['select']); time.sleep(0.8)
                    if k == 0:
                        shot('tagmenu')
                    g.cmd('B %X 600' % (bt.BTN['select'] | bt.BTN['triangle']))
                    if wait(r'\[TAGMENU\] t=[\d.]+s stream 0 .*his own .* tags in', 12):
                        time.sleep(1.0); shot('tagged'); break
                for _ in range(a.tags):
                    g.cmd('B %X 900' % bt.BTN['select']); time.sleep(0.4)
                    g.cmd('B %X 300' % (bt.BTN['select'] | bt.BTN['triangle'])); time.sleep(1.9)
                new = sorted(set(sockets()) - set(net0)); say('NEW SOCKETS %d (debug socket seen: %s) %s' % (len(new), seen[0], new))
            if a.tag:                                        # a bravery attack by the one who came in
                time.sleep(4)
                for _ in range(4): g.press('circle'); time.sleep(.8)
            time.sleep(a.fight); shot('battle')
            if a.until:
                until(a.until, 420); shot('end'); time.sleep(6.0); shot('end2')
            if a.forfeit:
                for k in range(4):   # pause > Forfeit > YES; a lost press: again
                    for b in ('start', 'down', 'down', 'cross', 'left', 'cross'):
                        g.press(b); time.sleep(1.2)
                    end = time.time() + 40
                    while time.time() < end and not re.search(r'\[SPSHARED\] back from the battle', open(g.log, errors='replace').read()):
                        g.press('cross'); time.sleep(2.0)
                    if time.time() < end:
                        break
                time.sleep(4.0); shot('back'); ev('tt.state')
        say('done'); return 0
    finally:
        g.stop(); xv.terminate()


if __name__ == '__main__':
    sys.exit(main())
