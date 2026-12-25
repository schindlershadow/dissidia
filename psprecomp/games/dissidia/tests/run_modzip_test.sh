#!/bin/sh
# Host unit test for Settings > Mods > Install Mod (modzip_import.cpp): the three shapes, a refused one, zip-slip.
set -e
here=$(cd "$(dirname "$0")" && pwd)
rt="$here/../runtime"
core="$here/../../../runtime"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/modzip_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
python3 -I - "$tmp" <<'PY'
import os, struct, sys, zipfile
d = sys.argv[1]
def mk(name, files):
    with zipfile.ZipFile(os.path.join(d, name), 'w', zipfile.ZIP_DEFLATED) as z:
        for n, b in files.items(): z.writestr(n, b)
mj = '{"name": "Folder mod", "enabled": true}\n'
mk('folder_mod.zip', {'folder_mod/mod.json': mj, 'folder_mod/install/obj/p_x.gmo': b'GMO' * 100})
os.makedirs(d + '/folder_src/install/obj'); open(d + '/folder_src/mod.json', 'w').write(mj); open(d + '/folder_src/install/obj/p_x.gmo', 'wb').write(b'GMO')
os.makedirs(d + '/tree_src/obj'); os.makedirs(d + '/tree_src/textures')
open(d + '/tree_src/obj/p_y.gmo', 'wb').write(b'Y'); open(d + '/tree_src/textures/a.png', 'wb').write(b'P')
mk('_Crc__Pack-Test.zip', {'9a5fad56.edat': b'AAAA', '0278a0ef.edat': b'BBBB', '11111111.edat': b'CC', 'readme.txt': b'hi'})
mk('other_version.zip', {'22222222.edat': b'x'})
mk('script_mod.zip', {'m/mod.json': mj, 'm/install/obj/a.gmo': b'x', 'm/install.py': b'import os'})
mk('charsrc.zip', {'c/mod.json': mj, 'c/moveset/a.json': b'{}'})
mk('junk.zip', {'readme.txt': b'nothing'})
mk('skins.zip', {'My Pack/ULUS10566/5f2d7716.edat': b'S', 'My Pack/ULUS10566/A4529C4C.EDAT': b'S', 'My Pack/ULUS10566/PARAM.PBP': b'p'})
mk('skins_flat.zip', {'5f2d7716.edat': b'S'})
mk('mod_with_dlc.zip', {'m/mod.json': mj, 'm/install/dlc/5f2d7716.edat': b'S'})
mk('tree_with_dlc.zip', {'obj/a.gmo': b'x', 'more/5f2d7716.edat': b'S'})
os.makedirs(d + '/skins_dir/ULUS10566'); open(d + '/skins_dir/ULUS10566/5f2d7716.edat', 'wb').write(b'S')
mk('slip.zip', {'../evil.txt': b'x', 'obj/a.gmo': b'y'})
open(d + '/not_an_archive.txt', 'w').write('text')
# PACKAGE_INFO.BIN: 16-byte header + 12-byte {crc, sector, size} entries sorted by crc
ents = sorted([(0x0278a0ef, 0, 10), (0x9a5fad56, 1, 10)])
open(d + '/PACKAGE_INFO.BIN', 'wb').write(struct.pack('<4I', 0x20090218, 0, len(ents), 0) + b''.join(struct.pack('<3I', *e) for e in ents))
PY
g++ -std=c++17 -O1 -Wall -Wextra -DMODZIP_HOST_TEST -I"$core/include" -I"$core/src" \
    -o "$tmp/test_modzip" "$here/test_modzip.cpp" "$rt/modzip_import.cpp" "$rt/package_mods.cpp" \
    "$core/src/hle/psp_savearchive.cpp" -lz -lpthread
"$tmp/test_modzip" "$tmp"
