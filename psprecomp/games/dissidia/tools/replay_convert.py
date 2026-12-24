#!/usr/bin/env python3
"""Turn Battle Replay saves (real PSP, PPSSPP or this build) into spectator recordings.

  python3 -I replay_convert.py --work WORKDIR SAVE_FOLDER [SAVE_FOLDER ...] [--out DIR] [--jobs N] [--upload SITE_URL]

Each SAVE_FOLDER is a replay save (PARAM.SFO + REPLAY.BIN, e.g. PSP/SAVEDATA/ULUS10566Replay00). The game plays it back with no
window, no sound, at the lowest CPU priority and as fast as it runs, and writes OUT/<folder>-<id>.dspcrec
(docs/SPECTATOR_PROTOCOL.md "Recording files"). The saves and the work folder's memory stick are only read: the game runs on copies.
--upload sends each exact conversion to a spectator server (e.g. http://127.0.0.1:8890/watch), signed with this install's spectator
identity (WORKDIR/spectate.key, made when the game first publishes); nothing is sent without it.
Exit code: 0 all converted, 1 some failed or did not play back as recorded. See docs/battle-replay.md."""
import argparse, concurrent.futures, json, os, re, shutil, signal, subprocess, sys, tempfile, time, urllib.error, urllib.request

FAIL = re.compile(r'\[(?:REPLAY|SPECSITE)\] (?:.*)FAILED.*')


def game_env(tmp, work, ms0, save, rec, ff):
    env = {k: v for k, v in os.environ.items() if not k.startswith('PSPRECOMP_') and k not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    ini = os.path.join(tmp, 'settings.ini')
    with open(ini, 'w') as f:
        f.write('display=window\nfps=30\nrender_scale=1\nwidescreen=0\ncheck_updates=0\nhd_textures=0\n')
    mods = os.path.join(tmp, 'mods'); os.mkdir(mods)                       # empty: a replay is of the retail game
    env.update(SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='dummy',
               PSPRECOMP_SETTINGS=ini, PSPRECOMP_DISC0=os.path.join(work, 'disc0'), PSPRECOMP_MS0=ms0, PSPRECOMP_WINDOW='480x272',
               PSPRECOMP_RENDERER='gl', PSPRECOMP_FPS='30', PSPRECOMP_NO_RASTER='2', PSPRECOMP_MODS=mods, PSPRECOMP_ANALOG_WALK_BATTLE='0', PSPRECOMP_RUMBLE='0',
               PSPRECOMP_NO_DEVICE_RUMBLE='1', PSPRECOMP_NO_PADS='1', PSPRECOMP_NO_SAVE='1', PSPRECOMP_CLOUD='0', PSPRECOMP_ADHOC='0', PSPRECOMP_SAVEDATA_AUTO='0', PSPRECOMP_DISCORD='0',
               PSPRECOMP_TEST_FAST_BOOT='1', PSPRECOMP_REPLAY_PLAY=save, PSPRECOMP_REPLAY_QUIT='1', PSPRECOMP_REPLAY_FF=str(ff),
               PSPRECOMP_SPECTATE_RECORD=rec)
    return env


def convert(save, a):
    save = os.path.abspath(save); name = os.path.basename(save)
    if not (os.path.isfile(os.path.join(save, 'REPLAY.BIN')) and os.path.isfile(os.path.join(save, 'PARAM.SFO'))):
        return save, None, 'not a replay save (needs PARAM.SFO and REPLAY.BIN)'
    work = os.path.abspath(a.work); src = os.path.abspath(a.ms0 or os.path.join(work, 'ms0'))
    with tempfile.TemporaryDirectory(prefix='replay_convert.') as tmp:
        ms0 = os.path.join(tmp, 'ms0')
        shutil.copytree(src, ms0, ignore=shutil.ignore_patterns('cloud', 'cloud.ini', 'cloud*.json', '*Replay[0-9][0-9]'))
        rec, log = os.path.join(tmp, 'out.dspcrec'), os.path.join(tmp, 'run.log')
        t0 = time.time()
        with open(log, 'wb') as lf:
            p = subprocess.Popen(['nice', '-n', '19', a.exe or os.path.join(work, 'build', 'psprecomp_runtime')], cwd=work, stdout=lf, stderr=lf,
                                 env=game_env(tmp, work, ms0, save, rec, a.ff), start_new_session=True)
            try:
                rc = p.wait(a.timeout)
            except subprocess.TimeoutExpired:
                os.killpg(p.pid, signal.SIGKILL); p.wait(); rc = 'timeout'
        text = open(log, errors='replace').read()
        if a.keep_log:
            shutil.copy(log, os.path.join(a.out, name + '.log'))
        m = re.search(r"\[REPLAY\] playing .*? id ([0-9a-f]{16}), (\d+) frames", text)
        done = re.search(r'\[SPECSITE\] recording complete: (\d+) ticks', text)
        over = re.search(r'\[REPLAY\] over at frame (\d+) of (\d+), recorded pads (used up|left over)', text)
        if not (m and done and os.path.exists(rec)):
            bad = FAIL.search(text)
            if m and not bad and '[REPLAY] recorded pads used up' in text:
                return save, None, 'the fight goes on after the recorded pads: it did not play back as recorded, or it was saved before it ended'
            return save, None, bad.group(0) if bad else 'the replay did not finish (exit %s, %.0f s)' % (rc, time.time() - t0)
        out = os.path.join(a.out, '%s-%s.dspcrec' % (name, m.group(1)))
        shutil.move(rec, out)
        note = '%s ticks in %.0f s' % (done.group(1), time.time() - t0)
        if over and over.group(3) != 'used up':
            return save, out, note + '; WARNING: the fight ended before the recorded pads did (frame %s of %s): it did not play back as recorded' % over.group(1, 2)
        return save, out, note


def upload(site, keyfile, rec):
    """-> (ok, text). The server keeps one match per replay: a second upload of the same save returns the first one's page."""
    try:
        k = json.load(open(keyfile)); hdr = {'X-Spectate-Publisher': k['id'], 'X-Spectate-Token': k['token'], 'Content-Type': 'application/octet-stream'}
    except (OSError, ValueError, KeyError):
        return False, 'no spectator identity in %s (--key)' % keyfile
    try:
        with open(rec, 'rb') as f:
            req = urllib.request.Request(site.rstrip('/') + '/api/replays', f.read(), hdr, method='POST')
        with urllib.request.urlopen(req, timeout=60) as r: d = json.load(r)
    except urllib.error.HTTPError as e:
        return False, 'refused: %d %s' % (e.code, e.read(300).decode('utf-8', 'replace'))
    except (OSError, ValueError) as e:
        return False, 'failed: %s' % e
    return True, '%s/#/match/%s%s' % (site.rstrip('/'), d['id'], ' (already there)' if d.get('duplicate') else '')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('saves', nargs='+')
    ap.add_argument('--work', required=True, help='work folder (disc0, ms0 with a game save, build/)')
    ap.add_argument('--exe', help='game binary (default WORK/build/psprecomp_runtime)')
    ap.add_argument('--ms0', help='memory stick with a game save (default WORK/ms0)')
    ap.add_argument('--out', default='.')
    ap.add_argument('--ff', type=int, default=0, help='speed limit, times real time (default 0: none)')
    ap.add_argument('--jobs', type=int, default=1)
    ap.add_argument('--timeout', type=float, default=900)
    ap.add_argument('--upload', metavar='SITE_URL')
    ap.add_argument('--key', help='spectator identity file (default WORK/spectate.key)')
    ap.add_argument('--keep-log', action='store_true')
    a = ap.parse_args(); a.out = os.path.abspath(a.out); os.makedirs(a.out, exist_ok=True)
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(max(1, a.jobs)) as ex:
        for save, out, note in ex.map(lambda s: convert(s, a), a.saves):
            bad += out is None or 'WARNING' in note
            print('%s -> %s (%s)' % (save, out or 'FAILED', note), flush=True)
            if a.upload and out:
                if 'WARNING' in note: print('  not uploaded: it is not the fight that was recorded', flush=True); continue
                ok, text = upload(a.upload, a.key or os.path.join(a.work, 'spectate.key'), out)
                bad += not ok; print('  upload: ' + text, flush=True)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
