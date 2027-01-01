"""NT's music in 012's music list, from the player's own NT install.

    python3 -m ntmod.music NT_FOLDER OUT_FOLDER [--jobs N] [--only 131,133]     # OUT_FOLDER = <mods>/nt-music

Writes a mod folder: mod.json, install/ (empty: what makes it a mod folder), bgm/NT<number>.AT3 and bgm/music.add, "<id> <file> <volume %> <battle
category>:<random pool> <name>" per track (runtime/hooks_io.cpp merge_music, music_picker.cpp; docs/audio.md "NT music"). About 300 MB. Tracks that are there already are kept.

sound/bgm/bgm<number>.g1l: "KOVS", u32 size, u32 loop start in 48 kHz samples (0: none), Ogg Vorbis from +32 with its first 256 bytes XORed with their index.
A track loops to its end. ATRAC3 LP2 is what 012's added tracks use; needs ffmpeg and atracdenc (github.com/dcherednik/atracdenc): a release has both
(toolchain/music_tools.py), else $ATRACDENC or PATH.
"""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor

import numpy as np

RATE, OFFSET, FRAME = 44100, 1093, 384       # OFFSET: the encoder's delay less the 69 samples sceAtrac skips itself
LOUDNESS = -14.3                             # LUFS of 012's own battle tracks as they play
FIRST_ID = 255                               # ids go down from here: the same id for a track on every player's machine, clear of bgm.txt's (131 up)

BUNDLED = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'toolchain', 'bin'))   # <release>/game/tools/ntmod

# NT's number: 012's list name (titles: string/mes_bgm_eng.bin with ecb/bgm_title.ecb). The order is the list's; ids follow from the place, so ADD AT THE END only.
TRACKS = [(n, '%s - %s (NT)' % (game, title)) for game, rows in (
    ('FFI', {101: 'Battle', 103: 'Chaos Shrine', 104: 'Opening Theme', 105: 'Main Theme', 361: "Matoya's Cave", 512: 'Mt. Gulg'}),
    ('FFII', {106: 'Battle Theme 1', 107: 'Battle Theme 2', 108: 'Castle Pandemonium', 109: 'The Rebel Army', 110: 'Main Theme'}),
    ('FFIII', {111: 'Battle 1', 112: 'Battle 2', 113: 'This Is the Last Battle', 114: 'Eternal Wind', 115: 'The Crystal Tower', 513: 'The Dark Crystals'}),
    ('FFIV', {116: 'Battle 1', 117: 'Battle 2', 118: 'Battle With the Four Fiends', 119: 'The Final Battle', 120: 'Within the Giant', 363: 'Main Theme', 645: 'The Red Wings'}),
    ('FFV', {121: 'Battle 1', 122: 'Battle at the Big Bridge', 123: 'The Final Battle', 124: 'Battle 2', 125: 'The Decisive Battle', 380: 'Main Theme',
             515: 'In Search of Light'}),
    ('FFVI', {126: 'Battle', 127: 'The Decisive Battle', 128: 'Battle to the Death', 129: 'Dancing Mad', 130: 'Protect the Espers!', 381: "Terra's Theme",
              646: "Locke's Theme"}),
    ('FFVII', {131: 'Fight On!', 132: 'J-E-N-O-V-A', 133: 'One-Winged Angel', 134: 'Let the Battles Begin!', 135: 'Opening - Bombing Mission', 364: 'Jenova Complete',
               517: 'Birth of a God'}),
    ('FFVIII', {136: "Don't Be Afraid", 137: 'Force Your Way', 138: 'The Man with the Machine Gun', 139: 'The Extreme', 140: "Maybe I'm a Lion", 519: 'Premonition'}),
    ('FFIX', {141: 'Battle 1', 142: 'The Final Battle', 143: 'Swords of Fury', 144: 'The Darkness of Eternity', 145: 'Something to Protect', 365: 'Battle 2',
              647: 'Festival of the Hunt'}),
    ('FFX', {147: 'A Contest of Aeons', 148: 'Battle Theme', 149: 'Fight With Seymour', 150: 'Final Battle', 383: 'Assault', 648: 'Blitz Off!'}),
    ('FFXI', {151: 'A Realm of Emptiness', 152: 'Awakening', 153: 'Fighters of the Crystal', 154: 'Belief', 155: 'Ragnarok', 366: 'Goddess Divine', 521: 'Shinryu'}),
    ('FFXII', {156: 'Battle with an Esper', 157: 'Flash of Steel', 158: 'Life and Death', 159: 'Struggle for Freedom', 160: 'Boss Battle',
               384: 'Discord (Imperial Version)', 649: 'Sky Fortress Bahamut'}),
    ('FFXIII', {161: 'Blinded By Light', 162: "Saber's Edge", 163: 'Eidolons', 164: 'Fighting Fate', 165: 'Eden Under Siege'}),
    ('FFXIII-2', {367: "Etro's Champion"}),
    ('LRFFXIII', {650: 'Savior of Souls'}),
    ('FFXIV', {166: 'Torn from the Heavens', 167: 'Nemesis', 168: 'Ultima', 169: 'Ominous Prognisticks', 170: 'Heroes', 368: 'Triumph', 523: "The Worm's Tail"}),
    ('FFXV', {527: 'OMNIS LACRIMA', 829: 'Stand Your Ground', 830: 'Veiled in Black', 831: 'The Fight Is On!', 832: 'Careening Into Danger', 833: 'Apocalypsis Noctis',
              385: 'Invidia'}),
    ('FF Type-0', {172: 'The Beginning of the End', 173: 'War: The White Weapon', 174: 'Servant of the Crystal', 175: 'War: The Quiet Bloodbath',
                   176: 'War: Warrior Worth a Thousand', 510: 'War: Howl of the Dreadnought', 311: 'Vermilion Fire'}),
    ('FFT', {177: 'Trisection', 178: 'Antipyretic', 179: 'Precipitous Combat', 181: "Ultima's Transformation", 651: 'Decisive Battle'}),
    ('WoFF', {312: 'World of Battle', 313: 'Mega World of Battle'}),
    ('DFF', {182: 'Massive Explosion', 198: 'Explosion', 183: 'God in Fire', 350: 'Cantata Mortis', 396: 'Canticum Bellum', 847: 'Dare to Defy'}),
) for n, title in rows.items()]
# The music the game picks itself comes from the pool of a fighter's game or of the stage: a battle track of the disc for each game. Games without a fighter are spread over
# all pools (the game looks at 32 tracks of a pool at most).
POOL = {'FFI': 0, 'FFII': 3, 'FFIII': 6, 'FFIV': 9, 'FFV': 12, 'FFVI': 15, 'FFVII': 18, 'FFVIII': 21, 'FFIX': 24, 'FFX': 27, 'FFXI': 81, 'FFXII': 82, 'FFXIII': 83}
_guests = [n for n, t in TRACKS if t.split(' - ')[0] not in {*POOL, 'FFXIII-2', 'LRFFXIII'}]
POOLS = {n: [*POOL.values()][_guests.index(n) % len(POOL)] if n in _guests else POOL.get(t.split(' - ')[0], POOL['FFXIII']) for n, t in TRACKS}
assert len(TRACKS) <= 120 and len(dict(TRACKS)) == len(TRACKS)   # 125 rows are free in the game's table; five stay for bgm.txt


def ogg(g1l):
    """(Ogg Vorbis file, loop start in 48 kHz samples)"""
    i = g1l.index(b'KOVS')
    size, loop = struct.unpack_from('<II', g1l, i + 4)
    d = bytearray(g1l[i + 32:i + 32 + size])
    for k in range(min(256, len(d))):
        d[k] ^= k
    if d[:4] != b'OggS':
        raise ValueError('not Ogg Vorbis')
    return bytes(d), loop


def at3(g1l, out, encoder, ffmpeg):
    """one track -> `out`; returns the volume in percent that makes it as loud as 012's own"""
    data, loop = ogg(g1l)
    with tempfile.TemporaryDirectory(dir=os.path.dirname(out)) as t:
        src, wav, enc = (os.path.join(t, n) for n in ('a.ogg', 'a.wav', 'a.oma'))
        with open(src, 'wb') as f:
            f.write(data)
        r = subprocess.run([ffmpeg, '-nostats', '-i', src, '-ar', str(RATE), '-f', 's16le', '-ac', '2', '-', '-af', 'ebur128=peak=sample', '-f', 'null', '-'], capture_output=True, check=True)
        loud = float(re.findall(rb'I:\s+(-?[\d.]+) LUFS', r.stderr)[-1])
        gain = max(0.0, min(LOUDNESS - loud, -1 - float(re.findall(rb'Peak:\s+(-?[\d.]+) dBFS', r.stderr)[-1])))   # NT's are up to 4 dB below 012's
        x = np.rint(np.frombuffer(r.stdout, '<i2').reshape(-1, 2) * 10 ** (gain / 20)).astype('<i2')
        n, a = len(x), round(loop * RATE / 48000)
        x = np.concatenate([x, x[a:a + 8192]])                    # the encoder sees the loop go on past the end
        subprocess.run([ffmpeg, '-v', 'error', '-y', '-f', 's16le', '-ar', str(RATE), '-ac', '2', '-i', '-', wav], input=x.tobytes(), check=True)
        subprocess.run([encoder, '-e', 'atrac3', '-i', 'a.wav', '-o', 'a.oma', '--container', 'riff'], check=True, capture_output=True, cwd=t)     # (by name: it may not open a path with letters of another language)
        with open(enc, 'rb') as f:
            o = f.read()
    need = -(-(OFFSET + n) // 1024) * FRAME
    frames = o[o.index(b'data') + 8:][:need]
    if len(frames) != need:
        raise ValueError('the encoder gave %d bytes, not %d' % (len(frames), need))
    fmt = struct.pack('<HHIIHH', 0x270, 2, RATE, FRAME * RATE // 1024, FRAME, 0) + struct.pack('<HHIHHHH', 14, 1, 0x1000, 0, 0, 1, 0)
    smpl = struct.pack('<9I', 0, 0, 10 ** 9 // RATE, 60, 0, 0, 0, 1, 0) + struct.pack('<6I', 0, 0, a + OFFSET, n - 1 + OFFSET, 0, 0)
    body = b''.join(k + struct.pack('<I', len(v)) + v for k, v in ((b'fmt ', fmt), (b'fact', struct.pack('<II', n, OFFSET)), (b'smpl', smpl), (b'data', frames)))
    with open(out + '.part', 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 4 + len(body)) + b'WAVE' + body)
    os.replace(out + '.part', out)
    return max(1, min(100, round(100 * 10 ** ((LOUDNESS - loud - gain) / 20))))


def programs():
    """(ffmpeg, the ATRAC3 encoder, the names of those missing): the release's own first"""
    ffmpeg = shutil.which('ffmpeg', path=BUNDLED) or shutil.which('ffmpeg')
    encoder = shutil.which('atracdenc', path=BUNDLED) or os.environ.get('ATRACDENC') or shutil.which('atracdenc')
    encoder = encoder and os.path.abspath(encoder)           # (it runs in another folder)
    return ffmpeg, encoder, [n for n, there in (('ffmpeg', ffmpeg), ('atracdenc', encoder)) if not there]


def complete(folder):
    """every track is there and listed"""
    try:
        with open(os.path.join(folder, 'bgm', 'music.add'), encoding='utf-8') as f:
            listed = {ln.split()[1] for ln in f if ln[0] != '#' and ln.strip()}
    except OSError:
        return False
    return os.path.isfile(os.path.join(folder, 'mod.json')) and all(
        'NT%03d.AT3' % n in listed and os.path.isfile(os.path.join(folder, 'bgm', 'NT%03d.AT3' % n)) for n, _ in TRACKS)


def write(path, text):
    with open(path + '.part', 'w', encoding='utf-8') as f:
        f.write(text)
    os.replace(path + '.part', path)


def convert(nt, folder, encoder, jobs, only=None, log=print, progress=None, ffmpeg='ffmpeg'):
    bgm = os.path.join(folder, 'bgm')
    for d in (bgm, os.path.join(folder, 'install')):
        os.makedirs(d, exist_ok=True)
    add = os.path.join(bgm, 'music.add')
    volume = {}
    if os.path.exists(add):
        with open(add, encoding='utf-8') as f:
            volume = {p[1]: int(p[2]) for p in (ln.split() for ln in f if ln[0] != '#') if len(p) > 2}
    try:
        with open(os.path.join(folder, 'mod.json'), encoding='utf-8') as f:
            enabled = json.load(f).get('enabled', True)   # switched off in Settings > Mods: it stays off
    except (OSError, ValueError):
        enabled = True
    write(os.path.join(folder, 'mod.json'), json.dumps({       # first: what a stopped run leaves is ours to go on with, or to take out
        'name': os.path.basename(folder), 'display': 'Dissidia NT music', 'enabled': enabled, 'source': 'Dissidia NT install',
        'about': 'Music from Dissidia Final Fantasy NT in the music lists, built from your own copy. For your own use only: do not share this folder.'}, indent=1))
    lock = threading.Lock()

    def listed():
        """the list so far, whole at any time: a run that goes on takes the finished tracks' volumes from it"""
        rows = ['%d NT%03d.AT3 %d 1:%d %s' % (FIRST_ID - i, n, volume['NT%03d.AT3' % n], POOLS[n], name) for i, (n, name) in enumerate(TRACKS)
                if 'NT%03d.AT3' % n in volume and os.path.exists(os.path.join(bgm, 'NT%03d.AT3' % n))]
        write(add, '\n'.join(['# id file volume% category:pool name (ntmod/music.py)'] + rows) + '\n')
        return len(rows)

    def one(track):
        n, name = track
        file = 'NT%03d.AT3' % n
        path = os.path.join(bgm, file)
        if file not in volume or not os.path.exists(path):
            try:
                loud = at3(nt.read('sound/bgm/bgm%03d.g1l' % n), path, encoder, ffmpeg)
            except Exception as e:                       # one odd track does not stop the others
                log('%s %s: left out (%s: %s)' % (file, name, type(e).__name__, e))
                return
            with lock:
                volume[file] = loud
                listed()
            log('%s %s vol %d' % (file, name, loud))
    todo = [t for t in TRACKS if not only or t[0] in only]
    with ThreadPoolExecutor(jobs) as pool:
        for i, _ in enumerate(pool.map(one, todo), 1):
            if progress:
                progress(100 * i // len(todo))
    return listed()


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('nt')
    ap.add_argument('out')
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument('--only', type=lambda s: {int(x) for x in s.split(',')})
    a = ap.parse_args(argv)
    ffmpeg, encoder, missing = programs()
    if missing:
        raise SystemExit('ffmpeg and atracdenc are needed')
    from .archive import NTArchive
    print('%d tracks' % convert(NTArchive(a.nt), os.path.abspath(a.out), encoder, a.jobs, a.only, ffmpeg=ffmpeg))


if __name__ == '__main__':
    main(sys.argv[1:])
