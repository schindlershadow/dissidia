#!/usr/bin/env python3
"""ffa_then_2v2.py - ONE game process plays a single player Free-for-all and then a Tag Team 2v2; fails when the human's fighter of the 2v2 is wrong or never starts.

  ffa_then_2v2.py --work DIR [--out DIR] [--party 11,24,20,22,15] [--cpu 31] [--expect-human CHAR] [--env K=V ...]

Regression check `sp_ffa_then_2v2` of tools/tagteam_test.py (release set, `--extended`). The bug it guards (RP6, 4 Dec): a 2v2 started right after a Free-for-all put the wrong character
in the human's slot and that fighter never started (invisible, no input, script -1); a 2v2 from a fresh start was fine, so Free-for-all state had carried over.

How: the runtime's test fast-boot (PSPRECOMP_TEST_FAST_BOOT, docs/testing.md "Fast start") with PSPRECOMP_TEST_FB_THEN=ffa2v2 (tagteam_menu.cpp, `fb_then`): the Quick Battle (Party) app is driven
to a real Free-for-all (the lobby's mode 3, P1 = Kain / Terra picks, the CPU slots random) through the same party records the menus write; this script forfeits that battle through the pause menu
(Start, Down, Down, Cross, Left, Cross) and clicks the result screens away; once the app is back in its setup screen the runtime switches the lobby to Team 2 vs 2, writes Party A (--party, the
first member is the human's) and the CPU party (--cpu) and calls the screen's Enter Battle again: no menu is shown, the Free-for-all's statics are exactly as the first battle left them.
Checks on the second battle (its `[TAGTEAM] setup bs=` line is the second one after `[FB2V2] second battle`):
  - the human's slot character (the first `chars` number) is the party's first member (--expect-human, default the first --party id), the other slot is --cpu;
  - the human's slot fighter starts and answers the pad: its `[STATE] ... [slotH <actor> c<char> ... scr <word>]` lines (every 5 s of the fight, pad pressed for ~35 s) keep the character, never show script -1 and
    show a new position or script word;
  - no `[CLOUD] Google Drive sync on` line (the work folder must not hold a cloud.ini).
Exit 0 = PASS, 1 = FAIL, 2 = could not run (the first battle never ended). PSPRECOMP_TAGTEAM_FFASTATE_OLD=1 in --env runs the old behaviour."""
import argparse
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import battle_test as bt  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', default=None)
    ap.add_argument('--party', default='11,24,20,22,15')
    ap.add_argument('--cpu', type=int, default=31)
    ap.add_argument('--expect-human', type=int, default=0)
    ap.add_argument('--env', action='append', default=[], metavar='K=V')
    a = ap.parse_args()
    out = os.path.abspath(a.out or os.path.join('/tmp', 'ffa_then_2v2_%d' % os.getpid()))
    os.makedirs(out, exist_ok=True)
    work = os.path.abspath(a.work)
    for root, dirs, files in os.walk(os.path.join(work, 'ms0') if os.path.isdir(os.path.join(work, 'ms0')) else work):
        if 'cloud.ini' in files or 'cloud' in dirs:
            print('FAIL  the save dir holds cloud.ini / cloud/ (never in a test dir)')
            return 1
        break
    party = [int(x) for x in a.party.split(',')]
    expect = a.expect_human or party[0]
    env = bt.fast_boot_env(cpu=a.cpu, stage=12)
    env.update({'PSPRECOMP_TAGTEAM': '1', 'PSPRECOMP_TAGTEAM_LOG': '1', 'PSPRECOMP_TEST_FB_THEN': 'ffa2v2', 'PSPRECOMP_TEST_PLAYER_CHAR': '24',
                'PSPRECOMP_TEST_FB_2V2': a.party, 'PSPRECOMP_TEST_FB_2V2_CPU': str(a.cpu), 'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_SPECTATE_DEBUG': '1', 'PSPRECOMP_CLOUD': '0'})
    for kv in a.env:
        k, v = kv.split('=', 1)
        env[k] = v
    os.environ['BT_NO_FREEZE'] = '1'
    xp, disp = bt.start_xvfb()
    g = bt.Game(work, 30, out, disp, bt.free_port(), script=None, extra_env=env)
    lines = []
    ok = True
    keep, state = [], {'pos': 0}
    KEYS = ('FB2V2', 'setup bs=', '[STATE]', '[TAGTEAM] t=', 'CLOUD')

    def pump():
        """new log lines (own offset; only the interesting ones are kept: the log is large)"""
        try:
            with open(g.log, 'rb') as f:
                f.seek(state['pos'])
                data = f.read()
        except OSError:
            return
        cut = data.rfind(b'\n') + 1
        state['pos'] += cut
        keep.extend(l for l in data[:cut].decode(errors='replace').splitlines() if any(k in l for k in KEYS))

    def wait(rx, timeout, start=0):
        """index in `keep` of the first line from `start` that matches, polling the log"""
        end = time.time() + timeout
        r = re.compile(rx)
        while time.time() < end:
            pump()
            for i in range(start, len(keep)):
                if r.search(keep[i]):
                    return i
            if not g.alive():
                break
            time.sleep(0.5)
        raise RuntimeError('timeout waiting for /%s/' % rx)

    def check(cond, msg):
        nonlocal ok
        lines.append(('PASS  ' if cond else 'FAIL  ') + msg)
        ok = ok and cond
    try:
        g.start()
        g.wait_log(r'Debug socket listening', 60)
        g.cmd('FF 120000 4')
        wait(r'\[FB2V2\] first battle', 120)
        wait(r'setup bs=', 120)
        time.sleep(10)                                   # the intro; the fight runs
        g.cmd('FF 0')
        time.sleep(8)
        for names in (['start'], ['down'], ['down'], ['cross'], ['left'], ['cross']):   # pause > Forfeit > YES
            g.press(*names)
            time.sleep(1.5)
        back = -1
        t0 = time.time()
        while time.time() - t0 < 240 and back < 0:       # the result screens: Cross until the app is back in its setup screen and the 2v2 is handed over
            time.sleep(4)
            if not g.alive():
                break
            pump()
            back = next((i for i, l in enumerate(keep) if '[FB2V2] back in the app' in l), -1)
            if back < 0:
                g.press('cross')
        if back < 0:
            print('could not run: the Free-for-all never ended')
            return 2
        g.cmd('FF 120000 4')
        wait(r'setup bs=', 200, back)                    # the second battle's setup
        for _ in range(80):                              # the VS page needs Cross; stop when the fight's clock runs
            pump()
            if any(re.search(r'\[TAGTEAM\] t=[1-9]\.[0-9]+s', l) for l in keep[back:]):
                break
            g.press('cross')
            time.sleep(1.5)
        g.cmd('FF 0')
        for i in range(24):                              # the human attacks and walks for ~35 s: the [STATE] lines (every 5 s) show his slot fighter's script word and position
            g.press('cross', ms=200)
            time.sleep(0.8)
            g.press('right' if i % 2 else 'left', ms=700)
            time.sleep(0.8)
        time.sleep(3)
        pump()
    except Exception as e:  # noqa: BLE001
        lines.append('FAIL  the run broke: %s' % e)
        ok = False
    finally:
        g.stop()
        xp.terminate()
    text = keep
    if any('[CLOUD] Google Drive sync on' in l for l in text):
        lines.append('FAIL  CLOUD SYNC WAS ON')
        ok = False
    cut = next((i for i, l in enumerate(text) if '[FB2V2] second battle' in l), None)
    second = [l for l in text[cut:] if '[TAGTEAM] setup bs=' in l] if cut is not None else []
    if not second:
        lines.append('FAIL  the 2v2 never started (no second setup line)')
        print('\n'.join(lines))
        print('RESULT: FAIL  (logs in %s)' % out)
        return 1
    m = re.search(r'slots ([0-9A-F]{8}) ([0-9A-F]{8}) human slot (\d+) \(chars (-?\d+) (-?\d+);', second[0])
    a0, hc, ec = m[1], int(m[4]), int(m[5])
    lines.append('second battle: ' + second[0].split('] ', 1)[1][:150])
    check(hc == expect, "the human's slot character is %d (the party's first member), found %d" % (expect, hc))
    check(ec == a.cpu, "the other slot is the CPU party's %d, found %d" % (a.cpu, ec))
    st = []   # the human slot fighter's [STATE] entries of the second battle: (char, position, script word)
    for l in text[cut:]:
        mm = re.search(r'\[STATE\] .*?\[slotH ' + a0 + r' c(-?\d+) s0 \(([-0-9.]+),([-0-9.]+),([-0-9.]+)\) .*? scr (-?\d+)', l)
        if mm:
            st.append((int(mm[1]), (mm[2], mm[3], mm[4]), int(mm[5])))
    lines.append('human slot fighter %s: %d state lines, chars %s, script words %s' % (a0, len(st), sorted({x[0] for x in st}), sorted({x[2] for x in st})))
    check(len(st) >= 3, 'the human slot fighter is in the state lines (%d of >= 3)' % len(st))
    check(st and all(x[0] == expect for x in st), 'his character stays %d in every state line' % expect)
    check(st and all(x[2] != -1 for x in st), 'his script word is never -1 (the fighter started)')
    check(len({x[1] for x in st}) >= 2 or len({x[2] for x in st}) >= 2, 'he moved / changed script while the pad was pressed (%d positions, %d script words)' % (len({x[1] for x in st}), len({x[2] for x in st})))
    print('\n'.join(lines))
    print('RESULT: ' + ('PASS' if ok else 'FAIL') + '  (logs in %s)' % out)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
