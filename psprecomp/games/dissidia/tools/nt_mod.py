#!/usr/bin/env python3
"""Install the Dissidia NT character models as 012 mods, from the player's own Dissidia NT install (the free edition on Steam is
enough). Nothing of NT ships with the game: the models are built on the player's machine, into <work>/mods/<fighter>-nt/.

    nt_mod.py find                                   # where the NT install is (exit 1: none)
    nt_mod.py install --work WORK [--nt DIR] [--only cloud,tifa | --recipe cloud | --if-outdated] [--animations] [--no-gpu]
    nt_mod.py estimate --work WORK [--animations] [--no-gpu]        # how long that takes on this computer (for the installer; downloads nothing)
    nt_mod.py music --work WORK [--nt DIR] [--if-outdated | --off]   # NT's music as <work>/mods/nt-music (ntmod/music.py)
    nt_mod.py stages --work WORK [--nt DIR] [--if-outdated | --off]   # NT's surfaces and skies on 012's stages: <work>/mods/nt-stages, nt-sky
    nt_mod.py colours --work WORK [--nt DIR] [--if-outdated | --off]   # NT's other colours of the installed fighters' outfits (ntmod/colours.py)
    nt_mod.py remove --work WORK                     # every NT model, its new looks and its lighting, the NT music, stages and skies; no other mod

install: finds NT (--nt, $DISSIDIA_NT, or the Steam libraries) and builds every fighter that is not installed at MOD_VERSION yet,
so a run that was stopped goes on where it was. --only: the fighters the player wants; the others of ours are removed. --recipe: only that one, built again even when it is current. --if-outdated: only
fighters that are installed and older (app updates); it never adds one. --animations: only NT's intro, victory and defeat
animations on the original models (mod.json "animations_only"), no NT models; a fighter installed the other way is built again. One failing fighter does not stop the others: exit 1
and a last line that names it.
Each fighter is built by a process of its own ("build"; as many at a time as memory and cores allow) in mods/.ntsrc/<fighter>/:
the retail models from the install's disc, the NT model fitted onto them (ntmod.build), the packaged mod folder. This process then
moves the finished ones into mods/ one after the other, so nothing shared is written by two. mods/.nt_models says that the player
chose this extra: "all" (every chosen one is current) or "part" (setup/extras.cpp reads it), then the chosen fighters when not all.
The heaviest sums run on the graphics card when there is one (ntmod/gpu.py; its library is downloaded with the others, 6 MB). Prints "PROGRESS n" lines for the
installers, and "NOTE: ..." lines that they show on their last page (what was left out). numpy, Pillow and scipy come from tools/pydeps.py (downloaded the first time). Desktop only.
"""
import argparse
import glob
import importlib
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

MOD_VERSION = 39          # bump when a change to ntmod gives a different model: --if-outdated rebuilds installs of older versions
NT_DIRS = ('DISSIDIA FINAL FANTASY NT Free Edition', 'DISSIDIA FINAL FANTASY NT')
INDEX_PREFIX = 'dafb4dd6'                           # ntmod/archive.py: the index file in COMMON/
MARKER = '.nt_models'                               # <mods>/.nt_models (see above)
SOURCE = 'Dissidia NT install'                      # mod.json "source" of a folder this tool made starts with this
LIT_FRAG = 'lit/character.frag'                     # the shader every lit mod shares
BUILD_BYTES = 3 << 30                               # memory of one build (Bartz, with 14 weapons, peaks at 2.7 GB)
DISK_BYTES = 120 << 20                              # a finished fighter
SCRATCH_BYTES = 400 << 20                           # one build's scratch files
LIGHT_BYTES, LIGHT_DISK = 1 << 29, 10 << 20          # the same for --animations: memory, a finished fighter (its scratch files are no more)
COLOUR_BYTES, COLOUR_DISK = 3 << 29, 70 << 20         # the same for one fighter's other colours
MAX_JOBS = 8
OUTFITS = 5                                         # an added fighter's models made side by side (nt_fighter.py): his four outfits and the world map's
MUSIC = 'nt-music'
SOUNDS, HITS = 'nt-sounds', 'nt-hits'
STAGES = (('nt-stages', 'stages', 'NT stage surfaces', 'pictures', 0, 55), ('nt-sky', 'skies', 'NT skies', 'stages', 55, 100))    # folder, ntmod/<module>.py, words, unit, its part of the progress
STAGES_DISK = {'nt-stages': 600 << 20, 'nt-sky': 100 << 20}
STAGES_BYTES = 3 << 29                              # memory: the largest sky
FOR_ALL = {MUSIC, SOUNDS, HITS, *STAGES_DISK}       # the mods that are not one fighter's
COLOURS = '.nt_colours'                             # <mods>/.nt_colours: the player chose the outfits' other colours
PARTS = {'voices': 'NT voices', 'portraits': 'NT portraits', 'poses': 'NT stances', 'cloth': 'cloth', 'strands': 'tassels and chains',
         'summons': 'summons', 'glow': 'glows', 'effects': 'effect pictures', 'shapes': 'effects of moves',
         'sounds': 'NT footsteps', 'hits': 'NT hit sounds'}      # extras()' names, in the player's words
LEFT_OUT = {}                                       # recipe -> the PARTS its build could not make
RECIPE_FOLDERS = {'lightning': 'lightning-nt', 'cloud': 'cloud-nt', 'squall': 'squall-nt'}   # ntmod.build RECIPES[...]['mod']['folder'] (read without numpy)
try:   # the rest of the cast (ntmod/cast.py is data only)
    from ntmod.cast import CAST as _CAST
    RECIPE_FOLDERS.update({_r['mod']['folder'][:-3]: _r['mod']['folder'] for _r in _CAST.values()})
except ImportError:
    pass
# fighters 012 has not (tools/nt_fighter.py, ntmod/fighters.py) -> their version: bump it when a change to them alone gives a different fighter, and MOD_VERSION's fighters stay as they are.
# They have no animations-only kind, and their other colours are part of the build
ADDED = {'noctis': 1}
RECIPE_FOLDERS.update({r: r for r in ADDED})


# seconds of one build beside others, as many as the desktop these are from takes (Ryzen 5 9600X, Radeon RX 7900 GRE; installs of v14).
# After a change that makes builds much faster or slower: the "ready" lines of a full install
COST = {
    'noctis': 250, 'bartz': 78, 'cecil': 75, 'cloud': 64, 'cloud-of-darkness': 104, 'emperor': 114, 'exdeath': 32, 'firion': 51,
    'gabranth': 63, 'garland': 32, 'golbez': 25, 'jecht': 59, 'kain': 71, 'kefka': 104, 'kuja': 134, 'lightning': 67,
    'onion-knight': 110, 'sephiroth': 105, 'shantotto': 47, 'squall': 58, 'terra': 88, 'tidus': 39, 'tifa': 57,
    'ultimecia': 60, 'vaan': 52, 'warrior-of-light': 56, 'yuna': 104, 'zidane': 108}
DISK = {'noctis': 260 << 20}                         # a finished fighter that is much larger than DISK_BYTES
LIGHT_COST = 32                                     # ... of --animations, every fighter about the same
SPEED = 0.0083                                      # speed_test() there
NO_GPU = 1.12                                       # times this without a graphics card (1.14 there, 1.10 on a laptop with an RTX 3070)
GPU_PAYS = 60                                       # seconds the card has to save: for less, no download and no driver to trust
GPU_GAIN = 20                                       # ntmod.gpu.gain() of a usual card (GTX 1660 Super 26, Intel UHD 630 14)


def progress(n):
    print('PROGRESS %d' % n, flush=True)


def is_nt(d):
    common = os.path.join(d, 'COMMON')
    try:
        return os.path.isdir(common) and any(f.startswith(INDEX_PREFIX) for f in os.listdir(common))
    except OSError:
        return False


def steam_roots():
    home = os.path.expanduser('~')
    out = []
    if sys.platform == 'win32':
        try:
            import winreg
            for hive, key in ((winreg.HKEY_CURRENT_USER, r'Software\Valve\Steam'), (winreg.HKEY_LOCAL_MACHINE, r'SOFTWARE\WOW6432Node\Valve\Steam')):
                try:
                    with winreg.OpenKey(hive, key) as k:
                        for name in ('SteamPath', 'InstallPath'):
                            try:
                                out.append(winreg.QueryValueEx(k, name)[0])
                            except OSError:
                                pass
                except OSError:
                    pass
        except ImportError:
            pass
        out += [os.path.join(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'), 'Steam'), r'C:\Steam']
    elif sys.platform == 'darwin':
        out.append(os.path.join(home, 'Library', 'Application Support', 'Steam'))
    else:
        out += [os.path.join(home, p) for p in ('.steam/steam', '.steam/root', '.steam/debian-installation', '.local/share/Steam',
                                                '.var/app/com.valvesoftware.Steam/.local/share/Steam')]
    return out


def library_folders(root):
    """the Steam library folders a Steam install lists (libraryfolders.vdf "path" lines), itself first"""
    libs = [root]
    vdf = os.path.join(root, 'steamapps', 'libraryfolders.vdf')
    try:
        for line in open(vdf, encoding='utf-8', errors='replace'):
            parts = line.strip().split('"')
            if len(parts) >= 4 and parts[1] == 'path':
                libs.append(parts[3].replace('\\\\', '\\'))
    except OSError:
        pass
    return libs


def find_nt(given=None):
    """the NT install folder, or None"""
    for c in (given, os.environ.get('DISSIDIA_NT')):
        if c:
            return c if is_nt(c) else None
    seen = set()
    for root in steam_roots():
        for lib in library_folders(root):
            for name in NT_DIRS:
                d = os.path.join(lib, 'steamapps', 'common', name)
                key = os.path.realpath(d)
                if key in seen:
                    continue
                seen.add(key)
                if is_nt(d):
                    return d
    return None


def read_json(path):
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def write_json(path, data):
    """whole or not at all: a stopped run must not leave half a manifest"""
    with open(path + '.new', 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=2)
    os.replace(path + '.new', path)


def installed_version(folder):
    return read_json(os.path.join(folder, 'mod.json')).get('installed_version')


def light(folder):
    """only the animations are installed in this fighter's folder"""
    return bool(read_json(os.path.join(folder, 'mod.json')).get('animations_only'))


def version(recipe):
    return ADDED.get(recipe, MOD_VERSION)


def current(mods, recipe, animations):
    """is this fighter there as wanted? (an added one is the same for animations only: whatever is there stays)"""
    folder = os.path.join(mods, RECIPE_FOLDERS[recipe])
    if recipe in ADDED and animations:
        return True
    return (installed_version(folder) or 0) >= version(recipe) and light(folder) == animations


def title(recipe):
    return recipe.replace('-', ' ').title().replace(' Of ', ' of ')


def error(text):
    """the last line of a failed run: what the installers show the player"""
    print('error: ' + ' '.join(str(text).split()), flush=True)


def cmd_find(a):
    d = find_nt(a.nt)
    if not d:
        print('no Dissidia NT install found')
        return 1
    print(d)
    return 0


def cmd_build(a):
    """one fighter into <out>/<folder>/ (and <folder>-looks/), ready to be moved into mods/"""
    import discdir
    if a.recipe in ADDED:
        return build_added(a, discdir.disc_dir(a.work))
    from ntmod import build as B, scenes
    recipe = dict(B.RECIPES[a.recipe])
    mod = recipe['mod']
    disc = discdir.disc_dir(a.work)
    progress(3)
    built = os.path.join(a.out, mod['folder'])
    gj = os.path.join(a.work, 'mods', mod['folder'], 'grip.json')   # the Studio's grip editor: kept across rebuilds, turned on in the fit
    grip_adj = json.load(open(gj)) if os.path.isfile(gj) else None
    mj = {}
    if a.animations:
        if not B.write_scenes(a.nt, recipe, disc, built, models=False):
            raise RuntimeError('no NT scenes for %s' % recipe['name'])
        mj = {'name': mod['folder'], 'display': '%s: Dissidia NT animations' % recipe['name'], 'enabled': True, 'animations_only': True}
        about = 'The intro, victory and defeat animations'
    else:
        build_models(a, B, recipe, disc, grip_adj)
        extras(a.nt, disc, built, recipe)
        with open(os.path.join(built, 'mod.json')) as f:
            mj = json.load(f)
        about = '%s\'s model' % recipe['name']
    if os.path.isfile(os.path.join(built, 'install', 'obj', 'p_%s.shots' % mod['code'])):
        scenes.share(built, mod['code'], disc, MOD_VERSION)
    if grip_adj:
        with open(os.path.join(built, 'grip.json'), 'w') as f:
            json.dump(grip_adj, f, indent=1)
    mj.update({'installed_version': MOD_VERSION, 'source': '%s (%s)' % (SOURCE, a.nt),
               'about': about + ' from Dissidia Final Fantasy NT, built from your own NT install. For your own use only: do not share '
                        'this folder.' + ('' if a.animations else ' Settings > Mods > HD Models: Player Only keeps the opponents on the retail model (phones).')})
    with open(os.path.join(built, 'mod.json'), 'w') as f:
        json.dump(mj, f, indent=1)
    return 0


def build_added(a, disc):
    """a fighter 012 has not, with his own moves. `about` must not hold the words hooks_io.cpp mod_json_is_nt looks for: he stands for no fighter of the
    game, so HD Models: Player Only has no original model to show instead"""
    import nt_fighter
    nt_fighter.main([a.recipe, '--nt', a.nt, '--disc', disc, '--out', a.out], progress, int(os.environ.get('NTMOD_JOBS', 1)))
    path = os.path.join(a.out, a.recipe, 'mod.json')
    mj = read_json(path)
    mj.update({'display': '%s: fighter from Dissidia NT' % mj['name'], 'installed_version': version(a.recipe), 'source': '%s (%s)' % (SOURCE, a.nt),
               'about': 'An added fighter with his own moves, built from your own copy of Dissidia Final Fantasy NT. For your own use only: do not share this folder.'})
    write_json(path, mj)
    return 0


def extras(nt_dir, disc, built, recipe):
    """what else NT has for a built fighter: voices, portraits, ways to stand and move, cloth, summons, effect pictures and shapes. One that fails is left out: the model is good without it"""
    import charmod
    from ntmod import cloth, creature, glow, move_effects, poses, portraits, sparks, strands, voices
    from ntmod.archive import NTArchive
    nt, disc, code = NTArchive(nt_dir), charmod.Disc(disc), recipe['mod']['code']

    def say():
        for path, data in voices.make(nt, disc, code)[0].items():
            p = os.path.join(built, path)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'wb') as f:
                f.write(data)

    def paint():
        folder = os.path.join(built, 'install', 'textures')
        os.makedirs(folder, exist_ok=True)
        for name, picture in portraits.make(portraits.Pictures(nt), disc, code).items():
            picture.save(os.path.join(folder, name + '.png'))
    for name, make in (('voices', say), ('portraits', paint), *((n, lambda m=m: m.write(nt, disc, recipe, built))
                                                                for n, m in (('poses', poses), ('cloth', cloth), ('strands', strands), ('summons', creature), ('glow', glow),
                                                                             ('effects', sparks), ('shapes', move_effects)))):
        try:
            make()
        except Exception as e:
            print('WARNING: %s: %s: %s' % (name, type(e).__name__, e), flush=True)


def build_models(a, B, recipe, disc, grip_adj):
    """the NT models of one fighter, with their scenes, packaged"""
    import charmod
    mod = recipe['mod']
    src = os.path.join(a.out, 'src', mod['folder'])
    os.makedirs(os.path.join(src, 'models'))
    d = charmod.Disc(disc)
    files = {}
    for gp in mod['models']:
        rel = 'models/' + os.path.basename(gp)
        with open(os.path.join(src, rel), 'wb') as f:
            f.write(bytes(d.read(gp)))
        files[gp] = rel
    looks = []
    for look in recipe.get('new_looks') or {}:          # a new look (DLC costume): the 1P models to fit its NT outfit on
        for suf in ('', '_a'):
            gp = 'obj/p_%s_%s%s.gmo' % (mod['code'], look, suf)
            rel = 'models/' + os.path.basename(gp)
            with open(os.path.join(src, rel), 'wb') as f:
                f.write(bytes(d.read('obj/p_%s_1p%s.gmo' % (mod['code'], suf))))
            files[gp] = rel
            looks.append(gp)
    with open(os.path.join(src, 'mod.json'), 'w') as f:
        json.dump({'kind': 'retail', 'display': mod['display'], 'character': {'name': recipe['name'], 'code': mod['code']},
                   'files': files, 'body': {'models': list(mod['models']) + looks}}, f, indent=1)
    progress(8)
    B.build(a.nt, src, {**recipe, 'grip_adjust': grip_adj} if grip_adj else recipe)
    progress(85)
    B.package(a.nt, src, recipe, disc, a.out)
    if os.path.isfile(os.path.join(src, 'grip_rig.json')):   # the fitted hands' joints (the Studio's grip editor previews on them)
        shutil.copy(os.path.join(src, 'grip_rig.json'), os.path.join(a.out, mod['folder']))


def swap_in(new, dest):
    """`new` (a folder, or nothing) in the place of `dest`, by renames: a stopped run never leaves a mix of both"""
    if os.path.lexists(dest):
        old = new + '.old'
        shutil.rmtree(old, ignore_errors=True)
        os.makedirs(os.path.dirname(old), exist_ok=True)
        os.rename(dest, old)
    if os.path.isdir(new):
        os.rename(new, dest)                             # (fails: put_back)


def put_back(mods, out):
    """an installed folder that a failed or killed swap_in left in `out` goes back to mods/: it is the only copy.
    -> False: it could not, so `out` has to stay"""
    ok = True
    for d in glob.glob(os.path.join(glob.escape(out), '*.old')):
        name = os.path.basename(d)[:-4]
        if (name.replace('-looks', '') in RECIPE_FOLDERS.values() or name in FOR_ALL) and not os.path.lexists(os.path.join(mods, name)):
            try:
                os.rename(d, os.path.join(mods, name))
            except OSError as e:
                ok = False
                print('%s waits in %s for the next run (%s)' % (name, out, e), flush=True)
    return ok


def clear_scratch(mods):
    """empties mods/.ntsrc, what a killed run left"""
    for name in (*RECIPE_FOLDERS.values(), *FOR_ALL):    # one that stopped inside held(): the game would load it as a second mod
        folder = os.path.join(mods, name)
        if ours(mods, name + '.moving'):
            try:
                shutil.rmtree(folder + '.moving') if os.path.lexists(folder) else os.rename(folder + '.moving', folder)
            except OSError as e:
                print('%s.moving: %s' % (name, e), flush=True)
    scratch = os.path.join(mods, '.ntsrc')
    if all([put_back(mods, d) for d in [scratch] + glob.glob(os.path.join(glob.escape(scratch), '*'))]):
        shutil.rmtree(scratch, ignore_errors=True)


def put_in_place(mods, folder, out):
    """a finished build from its scratch folder into mods/. The mod folder itself goes last: its version says that all is there."""
    built, dest = os.path.join(out, folder), os.path.join(mods, folder)
    if not os.path.isfile(os.path.join(built, 'mod.json')):
        raise FileNotFoundError('%s is gone' % built)
    for n in (folder, folder + '-looks'):               # switched off in Settings > Mods: it stays off (another kind of install is a new choice)
        if light(built) == light(dest) and os.path.isdir(os.path.join(out, n)) and read_json(os.path.join(mods, n, 'mod.json')).get('enabled') is False:
            mj = os.path.join(out, n, 'mod.json')
            write_json(mj, {**read_json(mj), 'enabled': False})
    read_manifest(mods)                                 # a damaged one, or files a running game holds: known before anything changes
    held(dest)
    swap_in(built + '-looks', dest + '-looks')           # the new looks: a DLC folder of their own (build.dlc_looks)
    fx = os.path.join(built, 'install', 'fx_shaders')
    merge_fx(mods, folder, fx if os.path.isdir(fx) else None)
    # the runtime reads lit draws only from <mods>/fx_shaders; the mod's own copy, an install/ file like any other, was
    # listed as a second version of every shared file ("conflict" on every NT mod in Settings > Mods)
    shutil.rmtree(fx, ignore_errors=True)
    swap_in(built, dest)
    if not os.path.lexists(dest + '-looks'):             # this build has none: the old ones are not a failed run's (put_back)
        shutil.rmtree(built + '-looks.old', ignore_errors=True)


def replace_mod(mods, name, built):
    """`built`, a finished mod for all fighters, in the place of mods/<name>. Switched off in Settings > Mods: it stays off"""
    folder, mj = os.path.join(mods, name), os.path.join(built, 'mod.json')
    if read_json(os.path.join(folder, 'mod.json')).get('enabled') is False:
        write_json(mj, {**read_json(mj), 'enabled': False})
    held(folder)
    swap_in(built, folder)


def held(folder):
    """raises PermissionError when the folder cannot be moved: a running game on Windows"""
    if os.path.lexists(folder):
        os.rename(folder, folder + '.moving')
        for i in range(20):                              # a virus scanner looks at what just moved
            try:
                return os.rename(folder + '.moving', folder)
            except PermissionError:
                time.sleep(.25)
        os.rename(folder + '.moving', folder)


def ours(mods, folder):
    return str(read_json(os.path.join(mods, folder, 'mod.json')).get('source', '')).startswith(SOURCE)


def free_memory():
    """bytes that new programs can use without swapping, or None (unknown)"""
    try:
        if sys.platform == 'win32':
            import ctypes

            class Status(ctypes.Structure):
                _fields_ = [('size', ctypes.c_ulong), ('load', ctypes.c_ulong)] + [(n, ctypes.c_ulonglong) for n in (
                    'total', 'avail', 'total_page', 'avail_page', 'total_virtual', 'avail_virtual', 'avail_ext')]
            st = Status(size=ctypes.sizeof(Status))
            return st.avail if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(st)) else None
        with open('/proc/meminfo') as f:
            return next(int(line.split()[1]) << 10 for line in f if line.startswith('MemAvailable:'))
    except (OSError, StopIteration, ValueError):
        return None


def jobs_for(free, cores, count, each=BUILD_BYTES):
    """how many builds at a time: each has its memory free, one core stays free for the player; at least one"""
    if free is None:
        return 1
    return max(1, min(MAX_JOBS, count, free // each, (cores or 2) - 1))


BAD_MANIFEST = 'mods/fx_shaders/manifest.json is damaged. Repair or delete it (a deleted one loses the lighting of your other mods)'
CRASH = 'the build stopped with an error (details: setup.log)'


def reason(code, tail):
    """why a build failed, in words for the player"""
    text = '\n'.join(tail)
    if 'No space left' in text or 'WinError 112' in text:
        return 'the drive is full'
    if code in (-9, 137) or 'MemoryError' in text or 'Unable to allocate' in text or 'BrokenProcessPool' in text:   # (the last: the system ended one of its helpers)
        return 'not enough memory'
    if tail[-1:] == ['files in use']:
        return 'its files are in use (close the game)'
    if BAD_MANIFEST in text:
        return BAD_MANIFEST
    if 'Dissidia NT file' in text:
        return 'Dissidia NT is not complete (in Steam: Properties > Installed Files > Verify)'
    return CRASH


def build_one(a, nt, recipe, out, on_progress, gpu=True, wide=1):
    """runs `build` for one fighter in a process of its own (wide: outfits side by side, for an added one) -> (exit code, its last lines)"""
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    p = subprocess.Popen([sys.executable, os.path.abspath(__file__), 'build', '--work', a.work, '--nt', nt, '--recipe', recipe, '--out', out]
                         + ['--animations'] * (recipe in a.light),
                         stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8', errors='replace',
                         env=dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUNBUFFERED='1', PYTHONUTF8='1', **({} if gpu and recipe not in ADDED else {'NTMOD_GPU': '0'}),     # (an added one: to the bit what the game's transfer list says, netpack.py guest)
                                  NTMOD_JOBS=str(wide), OPENBLAS_NUM_THREADS='1'))   # small matrices: more threads take 5 times the CPU and longer (Cecil 357 s, not 284)
    tail = []
    LEFT_OUT.pop(recipe, None)
    for line in p.stdout:
        line = line.rstrip()
        if line.startswith('PROGRESS '):
            on_progress(int(line.split()[1]))
        elif line:
            tail = (tail + [line])[-25:]
            if 'WARNING' in line:                          # (a model the game would refuse: it must not go by unseen)
                print('%s: %s' % (recipe, line), flush=True)
                part = re.match(r'WARNING: (\w+):', line)
                if part and part.group(1) in PARTS:
                    LEFT_OUT.setdefault(recipe, []).append(part.group(1))
    return p.wait(), tail


def cmd_install(a, todo, nt, jobs, gpu=False, wide=1):
    mods = os.path.join(a.work, 'mods')
    scratch = os.path.join(mods, '.ntsrc')
    clear_scratch(mods)                                   # what a stopped run left
    os.makedirs(scratch, exist_ok=True)
    want = wanted(a, mods)
    todo = sorted(todo, key=lambda r: -cost(r))            # the longest first: none is left running alone at the end
    print('Dissidia NT: %s' % nt, flush=True)
    t0, lock = time.time(), threading.Lock()
    share, busy, done, failed, said = {}, [], [], {}, [-1]

    def status():
        n = int(sum(share.values()) / len(todo))
        if n > said[0]:
            said[0] = n
            progress(n)
            print('%d of %d ready%s' % (len(done), len(todo), '. Building ' + ', '.join(map(title, busy)) if busy else ''), flush=True)

    def one(recipe, gpu=gpu, wide=wide):
        out = os.path.join(scratch, '%s-%d' % (recipe, os.getpid()))   # (a run whose wizard was killed may still be going)

        def on_progress(n):
            with lock:
                share[recipe] = max(share.get(recipe, 0), min(n, 99))
                status()
        with lock:
            if 'the drive is full' in failed.values():     # nothing else fits either
                failed[recipe] = 'the drive is full'
                return
            busy.append(recipe)
        try:
            t = time.time()
            code, tail = build_one(a, nt, recipe, out, on_progress, gpu, wide)
        except OSError as e:
            code, tail = 1, [str(e)]
        with lock:
            busy.remove(recipe)
            if code == 0:
                try:
                    put_in_place(mods, RECIPE_FOLDERS[recipe], out)
                    done.append(recipe)
                    print('%s: ready (%.0f s)' % (recipe, time.time() - t), flush=True)
                    failed.pop(recipe, None)
                except (OSError, ValueError) as e:         # Windows: a running game holds the old files
                    code, tail = 1, [str(e)]
                    if isinstance(e, PermissionError):
                        tail.append('files in use')
            if code:
                failed[recipe] = reason(code, tail)
                print('\n'.join('%s: %s' % (recipe, x) for x in tail + ['FAILED: ' + failed[recipe]]), flush=True)
            if put_back(mods, out):
                shutil.rmtree(out, ignore_errors=True)
            share[recipe] = 100
            status()

    with ThreadPoolExecutor(jobs) as ex:
        list(ex.map(one, todo))
    for r, why in list(failed.items()):                   # once more, alone; a build that crashed: without the graphics card
        if why == 'not enough memory' and max(jobs, wide) > 1 or why == CRASH and gpu:
            one(r, gpu and why != CRASH, 1)
    clear_scratch(mods)
    if done:
        cmd_sounds(a)
    if want is not None and all(current(mods, r, light(os.path.join(mods, RECIPE_FOLDERS[r])) if a.recipe or a.if_outdated else a.animations) for r in want):
        mark(mods, 'all', want)                           # (last: a run that is cancelled before is offered again)
    progress(100)
    print('%d of %d ready (%.0f s, %d at a time)' % (len(done), len(todo), time.time() - t0, jobs), flush=True)
    note = left_out_note(done)
    if note:
        print(note, flush=True)
    if not failed:
        return 0
    names = [title(r) for r in failed]
    more = ' and %d more' % (len(names) - 3) if len(names) > 3 else ''
    error('%s%s failed: %s%s' % (', '.join(names[:3]), more, next(iter(failed.values())), '. The others are ready' if done else ''))
    return 1


def left_out_note(done):
    """the installers' last page: which fighters that are ready lack a part of NT (a WARNING in the middle of a long log goes unseen)"""
    said = []
    for part, words in PARTS.items():
        names = [title(r) for r in RECIPE_FOLDERS if r in done and part in LEFT_OUT.get(r, ())]
        if names:
            said.append('%s: %s%s' % (words, ', '.join(names[:3]), ' and %d more' % (len(names) - 3) if len(names) > 3 else ''))
    return said and ('NOTE: Some fighters were built without a part of Dissidia NT (%s). The reason is in setup.log. To try again, take them out '
                     'of Fighters under Change extras, then add them again' % '; '.join(said))


def cmd_sounds(a):
    """NT's footsteps as <mods>/nt-sounds and its hit sounds as <mods>/nt-hits, each one mod for all fighters (Settings > Mods switches them)"""
    write_sounds(a, SOUNDS, 'sounds', 'steps')
    write_sounds(a, HITS, 'hits', 'hits')


def write_sounds(a, name, part, module):
    """one of them, by ntmod/<module>.py. It never stops an install: what fails is said"""
    mods = os.path.join(a.work, 'mods')
    folder = os.path.join(mods, name)
    if os.path.isfile(os.path.join(folder, 'mod.json')) and not ours(mods, name):
        print('%s is a mod of your own: left alone' % folder, flush=True)
        return
    try:
        import pydeps
        pydeps.require()
        import charmod
        import discdir
        maker = importlib.import_module('ntmod.' + module)
        from ntmod.archive import NTArchive
        if maker.complete(folder):
            return
        nt = find_nt(a.nt)
        if not nt:
            raise FileNotFoundError('Dissidia NT was not found')
        clear_scratch(mods)
        built = os.path.join(mods, '.ntsrc', name)
        n = maker.write(NTArchive(nt), charmod.Disc(discdir.disc_dir(a.work)), built, '%s (%s)' % (SOURCE, nt))
        replace_mod(mods, name, built)
        print('%s: %d clips' % (PARTS[part], n), flush=True)
    except (Exception, SystemExit) as e:
        if isinstance(e, SystemExit) and not isinstance(e.code, str):     # Windows with a venv: the run in it is over
            raise
        print('NOTE: %s were left out: %s: %s' % (PARTS[part], type(e).__name__, e), flush=True)
    finally:
        clear_scratch(mods)


def cmd_music(a):
    """NT's music as <mods>/nt-music; --off takes it out again. A missing encoder is said, not an error: the fighters are fine without"""
    mods = os.path.join(a.work, 'mods')
    folder = os.path.join(mods, MUSIC)
    if os.path.isfile(os.path.join(folder, 'mod.json')) and not ours(mods, MUSIC):
        print('%s is a mod of your own: left alone' % folder, flush=True)
        return 0
    if a.off:
        if ours(mods, MUSIC):
            try:
                drop(mods, MUSIC)
            except (OSError, ValueError) as e:
                return cannot_drop(MUSIC, e)
        return 0
    if a.if_outdated and chosen(mods) is None:          # an update adds it only where the player chose the NT extra
        return 0
    import pydeps
    try:
        pydeps.require()
    except SystemExit as e:
        if not isinstance(e.code, str):
            raise
        print(e.code, flush=True)
        error(pydeps.for_player(e.code))
        return 2
    from ntmod import music
    from ntmod.archive import NTArchive
    if music.complete(folder):
        print('The Dissidia NT music is up to date', flush=True)
        return 0
    ffmpeg, encoder, missing = music.programs()
    if missing:
        print('NOTE: Dissidia NT music was left out. Not found: %s (the Linux and Windows releases carry these programs in toolchain/bin; a virus '
              'scanner may have removed them). The NT fighters do not need them. To add the music, install this release again or put them on the PATH, '
              'then switch NT music off and on again under Change extras' % ', '.join(missing), flush=True)
        return 0
    nt = find_nt(a.nt)
    if not nt:
        error('Dissidia NT was not found. Install DISSIDIA FINAL FANTASY NT Free Edition from Steam (it is free), then try again')
        return 2
    os.makedirs(mods, exist_ok=True)
    said = [-1]

    def on_progress(n):
        if n > said[0]:
            said[0] = n
            progress(n)
    try:
        n = music.convert(NTArchive(nt), folder, encoder, jobs_for(free_memory(), (os.cpu_count() or 2) // 2 + 1, len(music.TRACKS), 1 << 29), progress=on_progress, ffmpeg=ffmpeg)
    except OSError as e:
        error('the Dissidia NT music could not be written: %s' % e)
        return 2
    print('%d of %d tracks' % (n, len(music.TRACKS)), flush=True)
    if n < len(music.TRACKS):
        print('NOTE: %d of %d Dissidia NT music tracks could not be converted (the reasons are in setup.log)' % (len(music.TRACKS) - n, len(music.TRACKS)), flush=True)
    return 0


def cmd_stages(a):
    """NT's surfaces and skies on 012's stages, two mods (Settings > Mods switches each); --off takes both out again. What fails is said, not an error"""
    mods = os.path.join(a.work, 'mods')
    if a.off:
        for name, *_ in STAGES:
            if ours(mods, name):
                try:
                    drop(mods, name)
                except (OSError, ValueError) as e:
                    return cannot_drop(name, e)
        return 0
    if a.if_outdated and chosen(mods) is None:          # an update adds them only where the player chose the NT extra
        return 0
    base = None
    clear_scratch(mods)
    for name, module, words, unit, start, end in STAGES:
        folder = os.path.join(mods, name)
        if os.path.isfile(os.path.join(folder, 'mod.json')) and not ours(mods, name):
            print('%s is a mod of your own: left alone' % folder, flush=True)
            continue
        try:
            import pydeps
            pydeps.require()
            maker = importlib.import_module('ntmod.' + module)
            if maker.complete(folder):
                print('The %s are up to date' % words, flush=True)
                continue
            nt = find_nt(a.nt)
            if not nt:
                raise FileNotFoundError('Dissidia NT was not found')
            os.makedirs(mods, exist_ok=True)
            if shutil.disk_usage(mods).free < STAGES_DISK[name]:
                raise OSError('not enough free disk space (%d MB)' % (STAGES_DISK[name] >> 20))
            if (free_memory() or STAGES_BYTES) < STAGES_BYTES:
                raise OSError('not enough free memory (%.1f GB)' % (STAGES_BYTES / 2 ** 30))
            import charmod
            import discdir
            from ntmod.archive import NTArchive
            from ntmod.stages import Base
            base = base or Base(a.work, charmod.Disc(discdir.disc_dir(a.work)))
            built, said = os.path.join(mods, '.ntsrc', name), [-1]

            def on_progress(part):
                n = int(start + (end - start) * part)
                if n > said[0]:
                    said[0] = n
                    progress(n)
            n = maker.write(NTArchive(nt), base, built, '%s (%s)' % (SOURCE, nt), on_progress)
            replace_mod(mods, name, built)
            print('%s: %d %s' % (words, n, unit), flush=True)
        except (Exception, SystemExit) as e:
            if isinstance(e, SystemExit) and not isinstance(e.code, str):     # Windows with a venv: the run in it is over
                raise
            print('NOTE: %s were left out: %s' % (words, 'their files are in use (close the game)' if isinstance(e, PermissionError) else e), flush=True)
        finally:
            clear_scratch(mods)
    if base and base.small:
        print('NOTE: %d NT stage pictures were made from the disc\'s small pictures, because the HD ones could not be downloaded. For sharper ones, switch '
              'NT stages and skies off and on again under Change extras' % len(base.small), flush=True)
    return 0


def cmd_colours(a):
    """NT's other colours of every installed NT fighter, into its mod folder; --off takes them out again. A step after the fighters': one that was
    built again has none until this ran. A fighter that fails keeps its first colour"""
    from ntmod import colours
    if a.recipe:                                         # (one fighter, in a process of its own: below)
        import pydeps
        pydeps.require()
        from ntmod import build as B
        from ntmod.archive import NTArchive
        colours.write(NTArchive(a.nt), B.RECIPES[a.recipe], os.path.join(a.work, 'mods', RECIPE_FOLDERS[a.recipe]), a.out)
        return 0
    mods = os.path.join(a.work, 'mods')
    marker, scratch = os.path.join(mods, COLOURS), os.path.join(mods, '.ntsrc')
    there = {r: os.path.join(mods, d) for r, d in RECIPE_FOLDERS.items() if r not in ADDED and ours(mods, d) and not light(os.path.join(mods, d))}
    if a.off:
        try:
            for folder in there.values():
                colours.remove(folder)
        except OSError as e:
            return cannot_drop('The colours', e)
        if os.path.isfile(marker):
            os.remove(marker)
        return 0
    if a.if_outdated and not os.path.isfile(marker):
        return 0
    os.makedirs(mods, exist_ok=True)
    with open(marker, 'w'):
        pass
    todo = sorted((r for r in there if not os.path.isfile(os.path.join(there[r], 'install', colours.LIST))), key=lambda r: -cost(r))
    if not todo:
        print('The Dissidia NT colours are up to date', flush=True)
        return 0
    nt, free = find_nt(a.nt), free_memory()
    if not nt:
        error('Dissidia NT was not found. Install DISSIDIA FINAL FANTASY NT Free Edition from Steam (it is free), then try again')
        return 2
    if free is not None and free < COLOUR_BYTES:
        error('not enough free memory: the colours need %.1f GB, %.1f GB is free. Close other programs, then try again' % (COLOUR_BYTES / 2 ** 30, free / 2 ** 30))
        return 2
    if shutil.disk_usage(mods).free < len(todo) * COLOUR_DISK:
        error('not enough free disk space: the colours of %d fighters need %.1f GB' % (len(todo), len(todo) * COLOUR_DISK / 2 ** 30))
        return 2
    import pydeps
    try:
        pydeps.require()
    except SystemExit as e:
        if not isinstance(e.code, str):
            raise
        print(e.code, flush=True)
        error(pydeps.for_player(e.code))
        return 2
    clear_scratch(mods)
    done, failed, lock = [], {}, threading.Lock()

    def one(recipe):
        out, install = os.path.join(scratch, 'colours-' + recipe), os.path.join(there[recipe], 'install')
        os.makedirs(out)
        p = subprocess.run([sys.executable, os.path.abspath(__file__), 'colours', '--work', a.work, '--nt', nt, '--recipe', recipe, '--out', out],
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8', errors='replace',
                           env=dict(os.environ, PYTHONIOENCODING='utf-8', OPENBLAS_NUM_THREADS='1'))
        tail = [x for x in p.stdout.splitlines() if x.strip()][-25:]
        try:
            if p.returncode == 0:                        # the list last: it says that all of them are there
                os.makedirs(os.path.join(install, 'textures'), exist_ok=True)
                for f in os.listdir(os.path.join(out, 'textures')):
                    os.replace(os.path.join(out, 'textures', f), os.path.join(install, 'textures', f))
                os.replace(os.path.join(out, colours.LIST), os.path.join(install, colours.LIST))
        except OSError as e:
            p.returncode, tail = 1, [str(e), 'files in use'] if isinstance(e, PermissionError) else [str(e)]
        shutil.rmtree(out, ignore_errors=True)
        with lock:
            done.append(recipe)
            if p.returncode:
                failed[recipe] = reason(p.returncode, tail)
                print('\n'.join('%s: %s' % (recipe, x) for x in tail), flush=True)
            progress(100 * len(done) // len(todo))
            print('Colours: %d of %d fighters' % (len(done), len(todo)), flush=True)
    with ThreadPoolExecutor(jobs_for(free, os.cpu_count(), len(todo), COLOUR_BYTES)) as ex:
        list(ex.map(one, todo))
    clear_scratch(mods)
    if not failed:
        return 0
    error('the colours of %s failed: %s' % (', '.join(map(title, failed)), next(iter(failed.values()))))
    return 1


def wanted(a, mods):
    """the fighters the player chose with the installer's extra, or None: they did not choose it"""
    return chosen(mods) if a.recipe or a.if_outdated else only(a.only)


def mark(mods, text, want):
    os.makedirs(mods, exist_ok=True)
    with open(os.path.join(mods, MARKER), 'w') as f:
        f.write(text + ('' if len(want) == len(RECIPE_FOLDERS) else '\n' + ','.join(want)))


def only(text):
    """--only's fighters ("all" or nothing: every one; a name this release does not know is left out)"""
    names = set((text or 'all').split(','))
    return [r for r in RECIPE_FOLDERS if 'all' in names or r in names]


def chosen(mods):
    """the fighters mods/.nt_models says the player chose, or None"""
    try:
        with open(os.path.join(mods, MARKER)) as f:
            return only(''.join(f.read().split('\n')[1:2]))
    except OSError:
        return None


def cost(recipe):
    return COST.get(recipe, sorted(COST.values())[len(COST) // 2])


def speed_test():
    """seconds of a fixed piece of work, the best in one second (a laptop needs that to reach its full clock): one core of this
    computer against the one COST is from"""
    def work():
        t, x = time.perf_counter(), 0
        for i in range(400000):
            x = (x * 31 + i) & 0xffffff
        return time.perf_counter() - t
    end, best = time.perf_counter() + 1, work()
    while time.perf_counter() < end:
        best = min(best, work())
    return best


def gpu_pays(todo, jobs, slow, gain=GPU_GAIN):
    """does the card (`gain` times one core, shared by the builds) save enough on these fighters? slow: this computer against COST's"""
    todo = [r for r in todo if r not in ADDED]           # (never on the card, build_one)
    t = max(max(map(cost, todo), default=0), sum(map(cost, todo)) / jobs) * slow
    return t * (NO_GPU - 1) * (1 - min(1, jobs / max(gain, 1e-9))) >= GPU_PAYS


def card_gain():
    """ntmod.gpu.gain() in a process of its own: a driver that hangs or crashes is no card"""
    try:
        out = subprocess.run([sys.executable, os.path.abspath(__file__), 'gain'], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                             encoding='utf-8', errors='replace', timeout=60, env=dict(os.environ, OPENBLAS_NUM_THREADS='1')).stdout
        return float(re.search(r'^GAIN ([\d.]+)', out, re.M).group(1))
    except (OSError, subprocess.SubprocessError, AttributeError):
        return 0.0


def pick_gpu(todo, jobs):
    """the card or the processor, whichever is worth it on this computer"""
    import pydeps
    slow = speed_test() / SPEED
    if not gpu_pays(todo, jobs, slow):
        print('The processor builds the models: a graphics card would save less than a minute', flush=True)
        return False
    if not pydeps.gpu(download=True):
        return False
    gain = card_gain()
    use = gpu_pays(todo, jobs, slow, gain)
    print('The graphics card helps to build the models' if use else
          'The processor builds the models: the graphics card is %s' % ('too slow to help' if gain else 'not usable'), flush=True)
    return use


def has_gpu():
    """will the builds use a graphics card? A guess while its library is not downloaded yet"""
    import pydeps
    if os.environ.get('NTMOD_GPU') == '0':
        return False
    if sys.platform.startswith('linux') and not any(f.startswith('renderD') for f in (os.listdir('/dev/dri') if os.path.isdir('/dev/dri') else [])):
        return False
    if not pydeps.gpu():
        return True
    code = ("import sys; sys.path[:0] = %r; import wgpu; c = wgpu.gpu.request_adapter_sync(power_preference='high-performance'); "
            "sys.exit(0 if c and c.info['adapter_type'] != 'CPU' else 1)" % [p for p in sys.path if p])
    try:                                                 # in a process of its own: a driver that hangs or crashes is no card
        return subprocess.run([sys.executable, '-c', code], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                              timeout=20).returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def cmd_estimate(a):
    """for the installer: "ESTIMATE jobs=N setup=S gpu=0/1", then "FIGHTER id seconds name" for each (0: it is there and current)"""
    import pydeps
    mods, k, jobs = os.path.join(a.work, 'mods'), speed_test() / SPEED, jobs_for(free_memory(), os.cpu_count(), len(RECIPE_FOLDERS), LIGHT_BYTES if a.animations else BUILD_BYTES)
    there = {r for r, d in RECIPE_FOLDERS.items() if ours(mods, d) and current(mods, r, a.animations)}
    gpu = not a.no_gpu and not a.animations and gpu_pays([r for r in only(a.only) if r not in there], jobs, k) and has_gpu()
    k *= 1 if gpu or a.animations else NO_GPU
    ready = os.path.isdir(pydeps.venv_dir()) or os.path.isdir(pydeps.libs_dir())
    print('ESTIMATE jobs=%d setup=%d gpu=%d' % (jobs, 5 if ready else 60, gpu))
    for r in sorted((r for r in RECIPE_FOLDERS if not (a.animations and r in ADDED)), key=title):
        print('FIGHTER %s %d %s' % (r, 0 if r in there else max(1, round((LIGHT_COST if a.animations else cost(r)) * k)), title(r)))
    return 0


def drop(mods, folder):
    """one fighter of ours out of mods/, with its looks and its lighting"""
    clear_scratch(mods)                                   # (there may be another one's only copy)
    scratch = os.path.join(mods, '.ntsrc')
    print('Removing %s' % folder, flush=True)
    read_manifest(mods)
    held(os.path.join(mods, folder))
    merge_fx(mods, folder, None)
    swap_in(os.path.join(scratch, folder + '-looks'), os.path.join(mods, folder + '-looks'))
    swap_in(os.path.join(scratch, folder), os.path.join(mods, folder))
    for x in (folder, folder + '-looks'):
        shutil.rmtree(os.path.join(scratch, x + '.old'), ignore_errors=True)
    clear_scratch(mods)


def cannot_drop(folder, e):
    error('%s could not be removed: %s' % (folder, 'its files are in use (close the game)' if isinstance(e, PermissionError) else e))
    return 1


def cmd_remove(a):
    mods = os.path.join(a.work, 'mods')
    clear_scratch(mods)
    for folder in sorted(d for d in (os.listdir(mods) if os.path.isdir(mods) else []) if ours(mods, d)):   # not a mod of the player's own
        try:
            drop(mods, folder)
        except (OSError, ValueError) as e:
            return cannot_drop(folder, e)
    for f in (MARKER, COLOURS):
        if os.path.isfile(os.path.join(mods, f)):
            os.remove(os.path.join(mods, f))
    print('The Dissidia NT files are removed', flush=True)
    return 0


def read_manifest(mods):
    """<mods>/fx_shaders/manifest.json, which holds other mods' lighting too: a damaged one stops the run, it is never replaced"""
    try:
        with open(os.path.join(mods, 'fx_shaders', 'manifest.json'), encoding='utf-8-sig') as f:      # (Notepad may put a BOM in front)
            man = json.load(f)
        if not isinstance(man, dict) or not isinstance(man.get('draws', []), list):
            raise ValueError
        return man
    except FileNotFoundError:
        return {'version': 1, 'textures': {}, 'draws': []}
    except ValueError:
        raise ValueError(BAD_MANIFEST) from None


def merge_fx(mods, folder, src):
    """the mod's live-lighting draws (`src`, its install/fx_shaders: manifest + shader; None: the mod goes) into <mods>/fx_shaders,
    the one folder the runtime reads FX shaders from (a mod folder's own copy is never loaded). Its earlier draws (lit/<folder>/...)
    are replaced, so a rebuild or a lighting-off build leaves no stale ones; a draw only matches the mod's own texture ids,
    so a disabled mod's draws do nothing."""
    dst = os.path.join(mods, 'fx_shaders')
    mp = os.path.join(dst, 'manifest.json')
    man = read_manifest(mods)
    mine = 'lit/%s/' % folder
    draws = [d for d in man.get('draws', []) if not d.get('name', '').startswith(mine)]
    changed = len(draws) != len(man.get('draws', []))
    shutil.rmtree(os.path.join(dst, 'lit', folder), ignore_errors=True)
    if src and os.path.isfile(os.path.join(src, 'manifest.json')):
        new = read_json(os.path.join(src, 'manifest.json'))
        draws += [d for d in new.get('draws', []) if d.get('name', '').startswith(mine)]
        man.setdefault('textures', {}).update(new.get('textures', {}))
        for dp, _, fs in os.walk(src):
            for f in fs:
                if f != 'manifest.json':
                    rel = os.path.relpath(os.path.join(dp, f), src)
                    os.makedirs(os.path.dirname(os.path.join(dst, rel)), exist_ok=True)
                    shutil.copyfile(os.path.join(dp, f), os.path.join(dst, rel))
        changed = True
    if not changed:
        return
    for d in draws:                                         # the draws share one program: one without the glow would keep a Trance's
        if d.get('frag') == LIT_FRAG:
            d.setdefault('uniforms', {}).setdefault('u_glow', 0.0)
    man['draws'] = draws
    os.makedirs(dst, exist_ok=True)
    write_json(mp, man)
    if src is None and not any(d.get('frag') == LIT_FRAG for d in draws):   # the last lit model is gone: so is its shader
        if os.path.isfile(os.path.join(dst, LIT_FRAG)):
            os.remove(os.path.join(dst, LIT_FRAG))
        if not draws and not man.get('textures') and set(man) <= {'version', 'textures', 'draws'}:
            os.remove(mp)
        for d in (os.path.join(dst, 'lit'), dst):
            if os.path.isdir(d) and not os.listdir(d):
                os.rmdir(d)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    f = sub.add_parser('find', help='print the Dissidia NT install folder')
    i = sub.add_parser('install', help='build and install the mods')
    r = sub.add_parser('remove', help='take every NT model out again')
    m = sub.add_parser('music', help="NT's music in the music lists")
    s = sub.add_parser('stages', help="NT's surfaces and skies on 012's stages")
    k = sub.add_parser('colours', help="NT's other colours of the installed fighters' outfits")
    b = sub.add_parser('build', help='(used by install) one fighter into a scratch folder')
    e = sub.add_parser('estimate', help='(used by the installer) how long the builds take on this computer')
    sub.add_parser('gain', help='(used by install) how much faster than one processor core the graphics card is')
    for x in (i, r, b, e, m, k, s):
        x.add_argument('--work', required=True, type=os.path.abspath, help='the installed game folder (disc0/, mods/)')
    for x in (f, i, b, m, k, s):
        x.add_argument('--nt', help='the Dissidia NT install (default: found in the Steam libraries)')
    for x in (i, b, k):
        x.add_argument('--recipe', choices=sorted(RECIPE_FOLDERS), help='only this fighter')
    for x in (i, e):
        x.add_argument('--no-gpu', action='store_true', help='build on the processor alone')
    i.add_argument('--only', help='the fighters to have, with commas between (default: all); others this tool built are removed')
    e.add_argument('--only', help='the fighters that will be built (default: all): they decide whether the graphics card is worth it')
    i.add_argument('--if-outdated', action='store_true', help='only rebuild installed fighters of an older version')
    b.add_argument('--out', required=True)
    k.add_argument('--out', help='(used by colours) where the one fighter --recipe names goes')
    k.add_argument('--if-outdated', action='store_true', help='(app updates) only where the colours were chosen')
    k.add_argument('--off', action='store_true', help='take the colours out again')
    m.add_argument('--if-outdated', action='store_true', help='(app updates) only where the NT extra was chosen')
    m.add_argument('--off', action='store_true', help='take the NT music out again')
    s.add_argument('--if-outdated', action='store_true', help='(app updates) only where the NT extra was chosen')
    s.add_argument('--off', action='store_true', help='take the NT surfaces and skies out again')
    for x in (i, b, e):
        x.add_argument('--animations', action='store_true', help='only the intro, victory and defeat animations, on the original models')
    a = ap.parse_args(argv)
    if a.cmd == 'gain':
        import pydeps
        pydeps.require()
        if pydeps.gpu():
            from ntmod import gpu
            print('GAIN %.2f' % gpu.gain(), flush=True)
        return 0
    if a.cmd == 'find':
        return cmd_find(a)
    if a.cmd == 'remove':
        return cmd_remove(a)
    if a.cmd == 'music':
        return cmd_music(a)
    if a.cmd == 'stages':
        return cmd_stages(a)
    if a.cmd == 'colours':
        return cmd_colours(a)
    if a.cmd == 'estimate':
        return cmd_estimate(a)
    if a.cmd == 'build':
        import pydeps
        pydeps.require()
        pydeps.gpu()
        return cmd_build(a)
    mods = os.path.join(a.work, 'mods')
    a.light = set()                                          # the fighters that get only the animations
    todo, want = [], [a.recipe] if a.recipe else RECIPE_FOLDERS if a.if_outdated else only(a.only)
    if not want:
        error('--only names no fighter: ' + a.only)
        return 2
    if not a.recipe and not a.if_outdated:
        for n, d in RECIPE_FOLDERS.items():
            if n not in want and ours(mods, d):
                try:
                    drop(mods, d)
                except (OSError, ValueError) as e:
                    return cannot_drop(d, e)
    for n in want:
        folder = os.path.join(mods, RECIPE_FOLDERS[n])
        v = installed_version(folder)
        kind = light(folder) if a.if_outdated else a.animations
        if os.path.isfile(os.path.join(folder, 'mod.json')) and not ours(mods, RECIPE_FOLDERS[n]):
            print('%s is a mod of your own: left alone' % folder, flush=True)
        elif n in ADDED and kind:
            print('%s has his own moves and no animations-only version: left as it is' % title(n), flush=True)
        elif v is not None and v < version(n) if a.if_outdated else a.recipe or not current(mods, n, a.animations):
            todo.append(n)
            if kind:
                a.light.add(n)
    if not todo:   # before pydeps: nothing to build sets nothing up
        print('Dissidia NT is up to date', flush=True)
        if any(ours(mods, d) for d in RECIPE_FOLDERS.values()):
            cmd_sounds(a)
        if not a.recipe and not a.if_outdated:
            mark(mods, 'all', want)
        return 0
    chose = wanted(a, mods)
    if chose is not None:                                    # before the checks below: what they stop is offered again
        mark(mods, 'part', chose)
    nt = find_nt(a.nt)
    if not nt:
        error('Dissidia NT was not found. Install DISSIDIA FINAL FANTASY NT Free Edition from Steam (it is free), then try again')
        return 2
    free = free_memory()
    models = len(todo) - len(a.light)
    each = BUILD_BYTES if models else LIGHT_BYTES
    if free is not None and free < each:
        error('not enough free memory: a fighter needs %.1f GB, %.1f GB is free. Close other programs, then try again'
              % (each / 2 ** 30, free / 2 ** 30))
        return 2
    jobs = jobs_for(free, os.cpu_count(), len(todo), each)
    disk, scratch = sum(LIGHT_DISK if r in a.light else DISK.get(r, DISK_BYTES) for r in todo), SCRATCH_BYTES if models else 0
    os.makedirs(mods, exist_ok=True)
    room = shutil.disk_usage(mods).free
    while jobs > 1 and room < disk + jobs * scratch:
        jobs -= 1
    need = disk + jobs * scratch
    if room < need:
        error('not enough free disk space: %d fighters need %.1f GB, %.1f GB is free' % (len(todo), need / 2 ** 30, room / 2 ** 30))
        return 2
    import pydeps
    try:
        pydeps.require()
    except SystemExit as e:
        if not isinstance(e.code, str):                       # Windows with a venv: the run in it is over
            raise
        print(e.code, flush=True)
        error(pydeps.for_player(e.code))
        return 2
    wide = 1
    if ADDED.keys() & set(todo):                              # the longest by far: his models side by side, in the place of other fighters
        wide = jobs_for(free, os.cpu_count(), OUTFITS, each)
        jobs = min(jobs, max(1, jobs_for(free, os.cpu_count(), MAX_JOBS, each) - wide + 1))
    return cmd_install(a, todo, nt, jobs, bool(models) and not a.no_gpu and pick_gpu(todo, jobs), wide)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
