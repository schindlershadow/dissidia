#!/usr/bin/env python3
"""Offline Tag Team through the real menus (title > save > Battle Mode > Tag Team Battle > Mode Select > players screen), one copy, no GPU.
  sps_menus.py OUT --mode 1v1|2v2|3v3|ffa [--ev 'tt.char main 15;tt.done;...'] [--pick main|tag|3] [--fight S] [--forfeit] [--pauses N] [--circle] [--env K=V ...] [--shots]
--ev: players screen actions over the debug socket (tagteam_menu.cpp ffao_events), in order. --pick: that field's real Player Select, Cross on the fighter under the
cursor, YES; --squares N: first Square N times (the next costume), a shot of each. --fight: Done, then S seconds of battle. --forfeit: then the pause menu's forfeit and back to the players screen. --circle: Circle on the players screen.
Prints one line per step; the log is OUT/run_30.log (tagteam_test.py sp_shared_* read it)."""
import argparse, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import battle_test as bt
import menu_shots

ROWS = {'1v1': 0, '2v2': 1, '3v3': 2, 'ffa': 3}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('out'); ap.add_argument('--work', required=True); ap.add_argument('--mode', choices=ROWS, default='2v2')
    ap.add_argument('--ev', default=''); ap.add_argument('--pick', default=''); ap.add_argument('--squares', type=int, default=0); ap.add_argument('--fight', type=float, default=0)
    ap.add_argument('--forfeit', action='store_true'); ap.add_argument('--pauses', type=int, default=0); ap.add_argument('--circle', action='store_true'); ap.add_argument('--shots', action='store_true')
    ap.add_argument('--env', nargs='*', default=[])
    a = ap.parse_args()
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
    try:
        g.wait_log(r'Debug socket listening', 90)
        end = time.time() + 120
        while time.time() < end and not re.search(r'list dialog opened|complete: mode=4', open(g.log, errors='replace').read()):
            g.press('cross'); time.sleep(0.5)
        time.sleep(0.4); g.press('cross')
        wait(r'sceUtilitySavedata complete: mode=4 result=0x0+\b', 60)
        time.sleep(2.0); g.settle(20)
        g.step('down', wait=0.6); g.step('cross', wait=0.8); time.sleep(1.5); g.settle(10)
        for _ in range(4):
            g.step('down', wait=0.5)
        g.step('cross', wait=0.8); wait(r'\[MODESEL\] open')
        for _ in range(ROWS[a.mode]):
            g.step('down', wait=0.4)
        shot('modesel'); g.step('cross', wait=0.5)
        if not wait(r'\[SPSHARED\] players screen up', 15):
            shot('no_screen'); return 1
        if a.mode != 'ffa':
            shot('lobby_first'); time.sleep(0.5); g.press('cross'); wait(r'\[SPSHARED\] the first Battle Lobby is closed', 10)
        time.sleep(1.0); shot('players')
        for c in filter(None, (x.strip() for x in a.ev.split(';'))):
            ev(c); time.sleep(0.4)
        if a.pick:
            ev('tt.pick ' + a.pick); time.sleep(6.0); g.settle(10); shot('select')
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
                wait(r'\[SPSHARED\] Done: the Battle Lobby', 5); time.sleep(1.0); shot('lobby'); g.press('cross')
            if not wait(r'\[TAGTEAM\] setup bs=', 90):
                shot('no_battle'); return 1
            say('the battle is set up')
            end = time.time() + 90   # the VS page (NEXT), the intro
            while time.time() < end and not re.search(r'\[FIGHTER\]', open(g.log, errors='replace').read()):
                g.press('cross'); time.sleep(1.5)
            say('fighting' if time.time() < end else 'NOT SEEN: a fighter line')
            for _ in range(a.pauses):   # 3 s paused, 6 s of fight
                g.press('start'); time.sleep(3.0); g.press('start'); time.sleep(6.0)
            time.sleep(a.fight); shot('battle')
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
