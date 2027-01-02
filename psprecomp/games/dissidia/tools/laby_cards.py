#!/usr/bin/env python3
"""laby_cards.py OUT MODS WHO party|assist|none [--lead up,right,...] [--fight SECONDS]: walks into the Labyrinth (~1 min), where the first party card is the added fighter WHO
(PSPRECOMP_TEST_LABY_CARD), takes him in (none: does not) and plays the first battle card. A picture of each step in OUT. MENU_WORK = the work folder, LABY_ENV = "K=V K=V" for the game."""
import os, re, sys, time
import battle_test as bt
import menu_shots

def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default

def main():
    out, mods, who, how = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3], sys.argv[4]
    env = dict(kv.split('=', 1) for kv in os.environ.get('LABY_ENV', '').split())
    xv, g = menu_shots.boot(out, {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_MODS': mods, 'PSPRECOMP_TEST_LABY_CARD': who, 'PSPRECOMP_LABY_LOG': '1', **env})
    n = [0]
    def step(*keys, wait=0.9):   # (the menus move all the time: no waiting for a still picture)
        for k in keys:
            g.press(k); time.sleep(wait)
        menu_shots.save_shot(g, '%s/%02d_%s.png' % (out, n[0], keys[-1]), True); n[0] += 1
    def text():
        return open(g.log, errors='replace').read()
    def until(pattern, seconds, key=None):
        end = time.time() + seconds
        while time.time() < end and not re.search(pattern, text()):
            if key: g.press(key)
            time.sleep(0.6)
        if not re.search(pattern, text()): raise RuntimeError('never came: ' + pattern)
    try:
        g.wait_log(r'Debug socket listening', 90)
        until(r'list dialog opened|complete: mode=4', 120, 'cross')
        until(r'complete: mode=4 result=0x0+\b', 60, 'cross')
        time.sleep(3.0)
        step('down', 'cross', wait=1.2)                     # Battle Mode's list
        step('down', 'down', 'down', 'cross', wait=1.2)     # Labyrinth -> Character Select
        time.sleep(1.0)
        if '--lead' in sys.argv: step(*arg('--lead', '').split(','), wait=0.5)
        step('cross', 'cross', wait=1.5)                    # him, Yes
        step('cross', wait=1.5)                             # the start point
        until(r'\[LABY\].*CURSOR sel=1 ', 30, 'cross')      # Enter the Labyrinth
        def to_card(want, what):                            # the cursor to a card of that type (1 battle; 2 treasure, with flag 0x1000 a party card)
            for _ in range(4):
                cur = re.findall(r'CURSOR sel=(\d+) type=(\d+) flags=([0-9A-F]+)', text())
                if cur and want(int(cur[-1][1]), int(cur[-1][2], 16)): return True
                was = len(cur); step('right', wait=1.0)
                end = time.time() + 8
                while time.time() < end and len(re.findall(r'CURSOR sel=\d+ type', text())) == was: time.sleep(0.2)   # (the log comes late on a busy machine)
            print('no %s card in this hand' % what); return False
        time.sleep(2.5)
        if how != 'none':
            if not to_card(lambda t, f: t == 2 and f & 0x1000, 'party'): raise RuntimeError('no party card')
            def row():                                      # the dialog's lit row: 0 Add to party, 1 Set as Assist; -1 it is not open
                im = g.shot().resize((480, 272))
                lit = [px[2] > 110 and px[0] < 90 for px in (im.getpixel((160, y)) for y in (141, 161))]
                return lit.index(True) if True in lit else -1
            def row_is(want, key):
                end = time.time() + 20
                while time.time() < end:
                    if row() == want: return
                    g.press(key); time.sleep(1.5)
                raise RuntimeError('the dialog never got to row %d' % want)
            row_is(0, 'cross')
            if how == 'assist': row_is(1, 'down')
            step('cross', wait=0.8)
            until(r'PARTY [0-9 ]*\b%s\b' % who, 15) if how == 'party' else time.sleep(2.0)
            time.sleep(1.5); step('cross', wait=1.0); time.sleep(2.5)
        if not to_card(lambda t, f: t == 1, 'battle'): return   # (the cards are random)
        secs = float(arg('--fight', '15'))
        for _ in range(4): step('cross', wait=1.5)
        end = time.time() + secs + 25
        while time.time() < end and g.alive(): time.sleep(5.0); g.press('cross'); menu_shots.save_shot(g, '%s/%02d_fight.png' % (out, n[0]), True); n[0] += 1
        print('alive' if g.alive() else 'the game stopped')
    finally:
        g.stop(); xv.terminate()

main()
