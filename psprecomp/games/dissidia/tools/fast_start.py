#!/usr/bin/env python3
"""fast_start.py - one command: boot the game headless straight INTO a fight of the chosen mode, saving disabled.

  fast_start.py MODE [--work DIR] [--out DIR] [--player CHAR] [--cpu CHAR] [--partner CHAR] [--enemy2 CHAR] [--script FILE | --seconds N]
                [--fps N] [--save-dir MS0] [--env K=V ...] [--shots 2,6] [--keep-open]
  MODE: 1v1 | 2v2 | 3v3 | ffa3 | ffa4 | pve | plain (1v1 with the tag team off)
  CHAR: a name (squall lightning bartz kain terra jecht) or a charId number.

No screenshots, no menu presses: the runtime replays the recorded pad walk by poll number (direct_battle.cpp), the match-up is
forced through the test env aids (docs/testing.md "Fast start"), and PSPRECOMP_NO_SAVE=1 blocks every save write / delete / cloud sync.
Prints the run log path; the log has the usual [TEST] / [TAGTEAM] lines. Exit 0 = the fight started and the script ended."""
import argparse
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import battle_test as bt  # noqa: E402

WALK = os.path.join(HERE, '..', 'tests', 'replays', 'quick_battle_walk.txt')   # Squall (15) vs Lightning (31), stage 12


def cid(v):
    return bt.CHAR_ID[v.lower()] if v.lower() in bt.CHAR_ID else int(v)


def build_env(a):
    env = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_FIGHTER_LOG': '1', 'PSPRECOMP_TAGTEAM_LOG': '1'}
    swap = []
    player = cid(a.player)
    if player != 15:
        swap.append('15=%d' % player)
    if a.cpu:
        c = cid(a.cpu)
        if c != 31:
            swap.append('31=%d' % c)
    if swap:
        env['PSPRECOMP_TEST_CHAR_SWAP'] = ','.join(swap)
    env['PSPRECOMP_TEST_PLAYER_CHAR'] = str(player)
    if a.mode != '1v1' and a.mode != 'plain':
        env['PSPRECOMP_TAGTEAM'] = '1'
        env['PSPRECOMP_TAGTEAM_CLONES'] = '1'   # no party in the quick battle: the extras are copies unless --partner / --enemy2 say otherwise
        if a.mode == '3v3':
            env['PSPRECOMP_TAGTEAM_3V3'] = '1'
        if a.mode in ('ffa3', 'ffa4'):
            env['PSPRECOMP_TAGTEAM_FFA'] = a.mode[-1]
            env['PSPRECOMP_TAGTEAM_TEST_FFACUSTOM'] = '1'
        if a.partner:
            env['PSPRECOMP_TAGTEAM_PARTNER_CHAR'] = str(cid(a.partner))
        if a.enemy2:
            env['PSPRECOMP_TAGTEAM_ENEMY2_CHAR'] = str(cid(a.enemy2))
    for kv in a.env:
        k, v = kv.split('=', 1)
        env[k] = v
    return env


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('mode', choices=['1v1', 'plain', '2v2', '3v3', 'ffa3', 'ffa4', 'pve'])
    p.add_argument('--work', default=os.path.expanduser('~/dissidia/work_faststart'))
    p.add_argument('--out')
    p.add_argument('--player', default='squall')
    p.add_argument('--cpu')
    p.add_argument('--partner')
    p.add_argument('--enemy2')
    p.add_argument('--fps', type=int, default=30)
    p.add_argument('--seconds', type=int, default=20)
    p.add_argument('--script')
    p.add_argument('--save-dir', help='a memory stick folder (holds PSP/SAVEDATA) instead of <work>/ms0; copied, never written')
    p.add_argument('--shots')
    p.add_argument('--no-freeze', action='store_true', default=True)
    p.add_argument('--env', action='append', default=[], metavar='K=V')
    a = p.parse_args()
    if a.mode == 'pve':
        a.mode = '2v2'   # PvE here = the human plus the CPU partner vs the CPU party (the lobby's Add CPU needs 2+ humans: see docs/testing.md)
    out = os.path.abspath(a.out or tempfile.mkdtemp(prefix='fast_start_'))
    os.makedirs(out, exist_ok=True)
    script = a.script
    if not script:
        script = os.path.join(out, 'script.txt')
        with open(script, 'w') as f:
            f.write('%d quit\n' % ((a.seconds + 6) * 1000))
    if a.save_dir:
        os.environ['BT_MS0'] = os.path.abspath(a.save_dir)
    for root, dirs, files in os.walk(os.path.abspath(a.work) + '/ms0'):
        if 'cloud.ini' in files or 'cloud' in dirs:
            sys.exit('fast_start: the save dir holds cloud.ini / cloud/ (never in a test dir)')
    os.environ['BT_NO_FREEZE'] = '1'
    ns = argparse.Namespace(work=os.path.abspath(a.work), script=script, fps=a.fps, out=out, char=a.player, timeout=600, ff=True, ff_menus=4,
                            direct=os.path.abspath(WALK), env=build_env(a), stage=12, record=None, watch=None, shots=a.shots)
    log = bt.run(ns)
    print('log:', log)
    bad = [l for l in open(log, errors='replace') if 'Google Drive sync on' in l]
    if bad:
        sys.exit('fast_start: CLOUD SYNC WAS ON: ' + bad[0])
    n = sum(1 for l in open(log, errors='replace') if '[NOSAVE]' in l)
    print('save writes blocked: %d' % n)


if __name__ == '__main__':
    main()
