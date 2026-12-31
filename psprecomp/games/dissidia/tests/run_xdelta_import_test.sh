#!/bin/sh
# Host test for Settings > Mods > Install ISO Patch (xdelta_import.cpp): a patch whose disc names a file outside its
# folders is refused and writes nothing; an ordinary one is installed. No game files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
rt="$here/../runtime"
core="$here/../../../runtime"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/xdelta_import_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
python3 -I - "$tmp" <<'PY'
import os, struct, sys
def vi(n):
    o = [n & 127]; n >>= 7
    while n: o.insert(0, (n & 127) | 128); n >>= 7
    return bytes(o)
def rec(name, ext, size, d=False):
    l = 33 + len(name) + (len(name) + 1) % 2
    r = bytearray(l); r[0] = l; r[2:6] = struct.pack('<I', ext); r[10:14] = struct.pack('<I', size)
    r[25] = 2 if d else 0; r[32] = len(name); r[33:33 + len(name)] = name
    return bytes(r)
def patch(name, data=b'marker\n'):            # one file in the root directory, whose name may hold separators
    root = rec(b'\0', 17, 2048, True) + rec(name.encode(), 18, len(data))
    b = bytearray(2048 * 19); p = 16 * 2048
    b[p] = 1; b[p + 1:p + 6] = b'CD001'; b[p + 156:p + 190] = rec(b'\0', 17, 2048, True)
    b[17 * 2048:17 * 2048 + len(root)] = root; b[18 * 2048:18 * 2048 + len(data)] = data
    inst = b'\x01' + vi(len(b))
    body = vi(len(b)) + b'\0' + vi(len(b)) + vi(len(inst)) + vi(0) + bytes(b) + inst
    return b'\xd6\xc3\xc4\0\0' + b'\0' + vi(len(body)) + body
for k, n in enumerate(('PSP_GAME/USRDIR/../../../PWNED.TXT', 'PSP_GAME/USRDIR/C:/PWNED.TXT', 'PSP_GAME/USRDIR/..\\PWNED.TXT',
                       'PSP_GAME/USRDIR/.. /PWNED.TXT')):
    open('%s/evil%d.xdelta' % (sys.argv[1], k), 'wb').write(patch(n))
open(sys.argv[1] + '/good.xdelta', 'wb').write(patch('PSP_GAME/USRDIR/DATA/A..B.BIN'))
def loop():                                   # a disc whose folders are their own parents
    root = rec(b'\0', 17, 2048, True) + b''.join(rec(n, 17, 2048, True) for n in (b'A', b'B', b'C', b'D', b'E', b'F'))
    b = bytearray(2048 * 19); p = 16 * 2048
    b[p] = 1; b[p + 1:p + 6] = b'CD001'; b[p + 156:p + 190] = rec(b'\0', 17, 2048, True)
    b[17 * 2048:17 * 2048 + len(root)] = root
    inst = b'\x01' + vi(len(b))
    body = vi(len(b)) + b'\0' + vi(len(b)) + vi(len(inst)) + vi(0) + bytes(b) + inst
    return b'\xd6\xc3\xc4\0\0' + b'\0' + vi(len(body)) + body
open(sys.argv[1] + '/loop.xdelta', 'wb').write(loop())
n = 2000 << 20                                # 2 GB of one repeated byte out of 20 bytes of patch
inst = b'\0' + vi(n); body = vi(n) + b'\0' + vi(1) + vi(len(inst)) + vi(0) + b'x' + inst
open(sys.argv[1] + '/bomb.xdelta', 'wb').write(b'\xd6\xc3\xc4\0\0' + b'\0' + vi(len(body)) + body)
PY
for c in xz_crc32 xz_crc64 xz_dec_lzma2 xz_dec_stream; do gcc -O1 -c "$core/third_party/xz-embedded/$c.c" -o "$tmp/$c.o"; done
g++ -std=c++17 -O1 -I"$core/include" -I"$core/src" -I"$rt" -o "$tmp/import" "$here/stubs_xdelta_import.cpp" \
    "$rt/xdelta_import.cpp" "$core/src/psp_vcdiff.cpp" "$tmp"/xz_*.o -lpthread
mkdir -p "$tmp/game/disc0" "$tmp/game/mods" "$tmp/game/ms0"
cd "$tmp/game"
fail=0
for p in "$tmp"/evil*.xdelta; do
    if PSPRECOMP_XMOD_IMPORT="$p" "$tmp/import" 2>"$tmp/log"; then echo "FAIL: $(basename "$p") was installed"; fail=1; fi
    grep -q 'outside' "$tmp/log" || { echo "FAIL: $(basename "$p"): $(tail -2 "$tmp/log")"; fail=1; }
done
found=$(find "$tmp" \( -iname '*pwned*' -o -path '*mods/evil*' \))
[ -z "$found" ] || { echo "FAIL: written: $found"; fail=1; }
PSPRECOMP_XMOD_IMPORT="$tmp/good.xdelta" "$tmp/import" 2>"$tmp/log" || { cat "$tmp/log"; fail=1; }
[ -f "$tmp/game/mods/good/usrdir/DATA/A..B.BIN" ] || { echo "FAIL: the ordinary patch was not installed"; fail=1; }
# a folder of the patch's name that is something else stays as it is
mkdir -p "$tmp/game/mods/mine"; echo mine > "$tmp/game/mods/mine/work.png"; cp "$tmp/good.xdelta" "$tmp/mine.xdelta"
if PSPRECOMP_XMOD_IMPORT="$tmp/mine.xdelta" "$tmp/import" 2>"$tmp/log"; then echo "FAIL: installed over another folder"; fail=1; fi
[ -f "$tmp/game/mods/mine/work.png" ] || { echo "FAIL: another mod's folder was deleted"; fail=1; }
PSPRECOMP_XMOD_IMPORT="$tmp/good.xdelta" "$tmp/import" 2>"$tmp/log" || { echo "FAIL: the same patch again: $(tail -2 "$tmp/log")"; fail=1; }
rc=0; PSPRECOMP_XMOD_IMPORT="$tmp/loop.xdelta" timeout 10 "$tmp/import" 2>"$tmp/log" || rc=$?   # (it holds no files: only that it ends)
[ $rc -lt 124 ] || { echo "FAIL: looping folders: the installer hangs"; fail=1; }
if (ulimit -v 1500000; PSPRECOMP_XMOD_IMPORT="$tmp/bomb.xdelta" timeout 20 "$tmp/import" 2>"$tmp/log"); then echo "FAIL: bomb was installed"; fail=1; fi
grep -q 'window too large' "$tmp/log" || { echo "FAIL: bomb: $(tail -2 "$tmp/log")"; fail=1; }
[ $fail = 0 ] && echo "test_xdelta_import: ok"
exit $fail
