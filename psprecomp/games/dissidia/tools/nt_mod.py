#!/usr/bin/env python3
"""Install a Dissidia NT character model as a 012 mod, from the player's own Dissidia NT install (the free edition on Steam is
enough). Nothing of NT ships with the game: the model is built on the player's machine, into <work>/mods/<folder>/.

    nt_mod.py find                                   # where the NT install is (exit 1: none)
    nt_mod.py install --work WORK [--nt DIR] [--recipe lightning] [--if-outdated]

install: finds NT (--nt, $DISSIDIA_NT, or the Steam libraries), copies the retail models the recipe changes from the
install's disc into a source folder (<work>/mods/.ntsrc/<folder>/), builds the NT model onto them (ntmod.build) and packages
the result as an installable mod folder (<work>/mods/<folder>/, a Settings > Mods row), recording MOD_VERSION in its
mod.json. --if-outdated: only when that folder is there and was built by an older MOD_VERSION (app updates). Prints
"PROGRESS n" lines for the installers. numpy and Pillow come from tools/pydeps.py (downloaded the first time).
Desktop only: the build needs about 2 GB of memory and a few minutes.
"""
import argparse
import json
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

MOD_VERSION = 13          # bump when a change to ntmod gives a different model: --if-outdated rebuilds installs of older versions
NT_DIRS = ('DISSIDIA FINAL FANTASY NT Free Edition', 'DISSIDIA FINAL FANTASY NT')
INDEX_PREFIX = 'dafb4dd6'
RECIPE_FOLDERS = {'lightning': 'lightning-nt', 'cloud': 'cloud-nt', 'squall': 'squall-nt'}   # ntmod.build RECIPES[...]['mod']['folder'] (read without numpy)   # ntmod/archive.py: the index file in COMMON/
try:   # the rest of the cast (ntmod/cast.py is data only)
    from ntmod.cast import CAST as _CAST
    RECIPE_FOLDERS.update({_r['mod']['folder'][:-3]: _r['mod']['folder'] for _r in _CAST.values()})
except ImportError:
    pass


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


def installed_version(folder):
    try:
        return json.load(open(os.path.join(folder, 'mod.json'))).get('installed_version')
    except (OSError, ValueError):
        return None


def cmd_find(a):
    d = find_nt(a.nt)
    if not d:
        print('no Dissidia NT install found')
        return 1
    print(d)
    return 0


def cmd_install(a):
    from ntmod import build as B
    import discdir
    recipe = dict(B.RECIPES[a.recipe])
    mod = recipe['mod']
    mods = os.path.join(os.path.abspath(a.work), 'mods')
    dest = os.path.join(mods, mod['folder'])
    nt = find_nt(a.nt)
    if not nt:
        print('ERROR: Dissidia NT was not found. Install DISSIDIA FINAL FANTASY NT Free Edition from Steam (free), then run this '
              'again%s.' % ('' if a.nt else ', or give its folder with --nt'), flush=True)
        return 2
    print('Dissidia NT: %s' % nt, flush=True)
    disc = discdir.disc_dir(a.work)
    progress(3)
    t0 = time.time()
    import charmod
    src = os.path.join(mods, '.ntsrc', mod['folder'])
    shutil.rmtree(src, ignore_errors=True)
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
    gj = os.path.join(dest, 'grip.json')                # the Studio's grip editor: kept across rebuilds, turned on in the fit
    grip_adj = json.load(open(gj)) if os.path.isfile(gj) else None
    progress(8)
    B.build(nt, src, {**recipe, 'grip_adjust': grip_adj} if grip_adj else recipe)
    progress(85)
    stage = os.path.join(mods, '.ntsrc', 'out')
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage)
    B.package(nt, src, recipe, disc, stage)
    progress(95)
    built = os.path.join(stage, mod['folder'])
    mj_p = os.path.join(built, 'mod.json')
    mj = json.load(open(mj_p))
    mj.update({'installed_version': MOD_VERSION, 'source': 'Dissidia NT install (%s)' % nt,
               'about': '%s\'s model from Dissidia Final Fantasy NT, built from your own NT install. For your own use only: do not share '
                        'this folder. Settings > Mods > HD Models: Player Only keeps the opponents on the retail model (phones).'
                        % recipe['name']})
    with open(mj_p, 'w') as f:
        json.dump(mj, f, indent=1)
    shutil.rmtree(dest, ignore_errors=True)
    shutil.move(built, dest)
    if os.path.isfile(os.path.join(src, 'grip_rig.json')):   # the fitted hands' joints (the Studio's grip editor previews on them)
        shutil.copy(os.path.join(src, 'grip_rig.json'), dest)
    if grip_adj:
        with open(gj, 'w') as f:
            json.dump(grip_adj, f, indent=1)
    shutil.rmtree(dest + '-looks', ignore_errors=True)    # the new looks: a DLC folder of their own (build.dlc_looks)
    if os.path.isdir(built + '-looks'):
        shutil.move(built + '-looks', dest + '-looks')
    merge_fx(mods, mod['folder'])
    # the runtime reads lit draws only from <mods>/fx_shaders; the mod's own copy, an install/ file like any other, was
    # listed as a second version of every shared file ("conflict" on every NT mod in Settings > Mods)
    shutil.rmtree(os.path.join(dest, 'install', 'fx_shaders'), ignore_errors=True)
    shutil.rmtree(os.path.join(mods, '.ntsrc'), ignore_errors=True)
    progress(100)
    print('%s: installed into %s (%.0f s)' % (mod['display'], dest, time.time() - t0), flush=True)
    return 0


def merge_fx(mods, folder):
    """the mod's live-lighting draws (install/fx_shaders: manifest + shader) into <mods>/fx_shaders, the one folder the
    runtime reads FX shaders from (a mod folder's own copy is never loaded). Its earlier draws (lit/<folder>/...) are
    replaced, so a rebuild or a lighting-off build leaves no stale ones; a draw only matches the mod's own texture ids,
    so a disabled mod's draws do nothing."""
    src = os.path.join(mods, folder, 'install', 'fx_shaders')
    dst = os.path.join(mods, 'fx_shaders')
    mp = os.path.join(dst, 'manifest.json')
    man = json.load(open(mp)) if os.path.isfile(mp) else {'version': 1, 'textures': {}, 'draws': []}
    mine = 'lit/%s/' % folder
    draws = [d for d in man.get('draws', []) if not d.get('name', '').startswith(mine)]
    changed = len(draws) != len(man.get('draws', []))
    sp = os.path.join(src, 'manifest.json')
    if os.path.isfile(sp):
        new = json.load(open(sp))
        draws += [d for d in new.get('draws', []) if d.get('name', '').startswith(mine)]
        man.setdefault('textures', {}).update(new.get('textures', {}))
        for dp, _, fs in os.walk(src):
            for f in fs:
                if f != 'manifest.json':
                    rel = os.path.relpath(os.path.join(dp, f), src)
                    os.makedirs(os.path.dirname(os.path.join(dst, rel)), exist_ok=True)
                    shutil.copyfile(os.path.join(dp, f), os.path.join(dst, rel))
        changed = True
    if changed:
        for d in draws:                                     # the draws share one program: one without the glow would keep a Trance's
            if d.get('frag') == 'lit/character.frag':
                d.setdefault('uniforms', {}).setdefault('u_glow', 0.0)
        man['draws'] = draws
        os.makedirs(dst, exist_ok=True)
        with open(mp, 'w') as f:
            json.dump(man, f, indent=2)
        print('live lighting: %d draw(s) of %s in %s' % (sum(d.get('name', '').startswith(mine) for d in draws), folder, mp), flush=True)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    f = sub.add_parser('find', help='print the Dissidia NT install folder')
    f.add_argument('--nt')
    i = sub.add_parser('install', help='build and install the mod')
    i.add_argument('--work', required=True, help='the installed game folder (disc0/, mods/)')
    i.add_argument('--nt', help='the Dissidia NT install (default: found in the Steam libraries)')
    i.add_argument('--recipe', default='lightning')
    i.add_argument('--if-outdated', action='store_true', help='only rebuild an install of an older MOD_VERSION')
    a = ap.parse_args(argv)
    if a.cmd == 'find':
        return cmd_find(a)
    if a.if_outdated:   # before pydeps: an update with nothing to rebuild sets nothing up
        folder = os.path.join(os.path.abspath(a.work), 'mods', RECIPE_FOLDERS.get(a.recipe, ''))
        v = installed_version(folder)
        if v is None or v >= MOD_VERSION:
            print('%s: %s' % (os.path.basename(folder), 'not installed' if v is None else 'current'))
            return 0
    if not find_nt(a.nt):   # before pydeps: no download when there is nothing to build from
        print('ERROR: Dissidia NT was not found. Install DISSIDIA FINAL FANTASY NT Free Edition from Steam (free), then run this '
              'again%s.' % ('' if a.nt else ', or give its folder with --nt'), flush=True)
        return 2
    import pydeps
    pydeps.require()
    return cmd_install(a)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
