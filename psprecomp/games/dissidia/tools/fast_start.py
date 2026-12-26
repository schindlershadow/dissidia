#!/usr/bin/env python3
"""fast_start.py - one command: boot the game headless straight INTO a fight of the chosen mode, saving disabled.

  fast_start.py MODE [--work DIR] [--out DIR] [--player CHAR] [--cpu CHAR] [--partner CHAR] [--enemy2 CHAR]
                [--stage ID | --stage-index N] [--rules N] [--judge N] [--strength 1-9] [--script FILE | --seconds N]
                [--fps N] [--save-dir MS0] [--env K=V ...] [--shots 2,6] [--boot direct|replay]
  MODE: 1v1 | 2v2 | 3v3 | ffa3 | ffa4 | pve | plain (1v1 with the tag team off)
  CHAR: a name (squall lightning bartz kain terra jecht) or a charId number.

--boot direct (default): no menu at all. The runtime (PSPRECOMP_TEST_FAST_BOOT=1, docs/testing.md "Fast start") skips the copyright
pages and the title intro, has the title load the save itself, and in place of the start menu pushes the Quick Battle (Party) app, which
is driven by its state (party records = the fighters, round blocks = stage / rules / judgement / CPU strength) into the battle; the
VS page gets CROSS until the intro runs. ~7 s from start to "[TEST] battle started".
--boot replay: the old recorded pad walk (tests/replays/quick_battle_walk.txt, ~30 s; the fighters through PSPRECOMP_TEST_CHAR_SWAP).
PSPRECOMP_NO_SAVE=1 blocks every save write / delete / cloud sync in both. Prints the run log path; exit 0 = the fight started and the script ended."""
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
    env = {'PSPRECOMP_NO_SAVE': '1', 'PSPRECOMP_SPECTATE_DEBUG': '1', 'PSPRECOMP_CLOUD': '0', 'PSPRECOMP_FIGHTER_LOG': '1', 'PSPRECOMP_TAGTEAM_LOG': '1'}
    player = cid(a.player)
    cpu = cid(a.cpu) if a.cpu else 31
    env['PSPRECOMP_TEST_PLAYER_CHAR'] = str(player)
    if a.boot == 'direct':
        env.update(bt.fast_boot_env(cpu=cpu, stage=a.stage, rules=a.rules, judge=a.judge, strength=a.strength, stage_index=a.stage_index, party_save=a.party_save))
    else:
        swap = []
        if player != 15:
            swap.append('15=%d' % player)
        if cpu != 31:
            swap.append('31=%d' % cpu)
        if swap:
            env['PSPRECOMP_TEST_CHAR_SWAP'] = ','.join(swap)
        if a.stage not in (None, 12) or a.stage_index is not None or a.rules is not None or a.judge is not None or a.strength is not None:
            sys.exit('fast_start: --stage / --rules / --judge / --strength need --boot direct (the recorded walk is stage 12, default rules)')
    if a.mode != '1v1' and a.mode != 'plain':
        env['PSPRECOMP_TAGTEAM'] = '1'
        env['PSPRECOMP_TAGTEAM_CLONES'] = '1'   # no party: the extras are copies unless --partner / --enemy2 say otherwise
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
    p.add_argument('--boot', choices=['direct', 'replay'], default=os.environ.get('BT_BOOT', 'direct'),
                   help='direct (default): no menus; replay: the old recorded pad walk (env BT_BOOT=replay)')
    p.add_argument('--party-save', action='store_true', help="Party A = the save's own Party A (up to five members) instead of --player alone")
    p.add_argument('--player', default='squall')
    p.add_argument('--cpu')
    p.add_argument('--partner')
    p.add_argument('--enemy2')
    p.add_argument('--stage', type=int, help='stage id as [STAGESEL] "loaded stage id" prints (default 12; -1 random); ids in bt.STAGE_INDEX')
    p.add_argument('--stage-index', type=int, help='the round dialog list index instead (0 Random, 1 Old Chaos Shrine, ... 19+ Omega)')
    p.add_argument('--rules', type=int, help='rules index of the round dialog (default: as the screen builds it)')
    p.add_argument('--judge', type=int, help='judgement index: 0 None, 1 Cosmos, 2 Chaos, 3 Double, 4 Random')
    p.add_argument('--strength', type=int, help='CPU strength 1-9 (default: as the screen builds it)')
    p.add_argument('--fps', type=int, default=30)
    p.add_argument('--seconds', type=int, default=20)
    p.add_argument('--script')
    p.add_argument('--save-dir', help='a memory stick folder (holds PSP/SAVEDATA) instead of <work>/ms0; copied, never written')
    p.add_argument('--shots')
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
    for root, dirs, files in os.walk(os.path.abspath(a.save_dir or (a.work + '/ms0'))):
        if 'cloud.ini' in files or 'cloud' in dirs:
            sys.exit('fast_start: the save dir holds cloud.ini / cloud/ (never in a test dir)')
    os.environ['BT_NO_FREEZE'] = '1'
    os.environ['BT_BOOT'] = a.boot   # battle_test.Game: direct = no menus (it only adds the fast boot to the default walk)
    ns = argparse.Namespace(work=os.path.abspath(a.work), script=script, fps=a.fps, out=out, char=a.player, timeout=600, ff=os.environ.get('BT_FF') != '0', ff_menus=4,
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
