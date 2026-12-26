#!/bin/sh
# Issue #261: the build script under a Japanese Windows (code page 932), with the Python a Windows release ships. Needs wine.
#   run_winutf8_test.sh DIR    DIR = python-3.12.8-embed-amd64.zip (toolchain/versions.json) unpacked
# Passes when a UTF-8 line gets through with the restart (tools/winutf8.py) and ends the script without it.
set -e
py=${1:?the unpacked embeddable Python}/python.exe
here=$(cd "$(dirname "$0")" && pwd)
t=$(mktemp -d "${TMPDIR:-/tmp}/winutf8.XXXXXX"); trap 'rm -rf "$t"' EXIT
cat > "$t/child.py" <<'P'
import sys
sys.stdout.buffer.write("path \u5c71 \ufffd\n".encode())
P
cat > "$t/drv.py" <<P
import sys; sys.path.insert(0, r"Z:$here/../tools")
import psp_build, winutf8
if sys.argv[1] == "new": winutf8.restart()
psp_build.run([sys.executable, r"Z:$t/child.py"])
sys.exit(7 if sys.argv[2:] == ['a "b" c'] else 1)
P
export WINEPREFIX="${WINEPREFIX:-$t/prefix}" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" LC_ALL=ja_JP.UTF-8
run() { rc=0; out=$(wine "$py" "$t/drv.py" "$1" 'a "b" c' 2>&1) || rc=$?; }
run old; case "$out" in *"'cp932' codec can't encode"*) ;; *) echo "SKIP: this wine does not use code page 932"; exit 77 ;; esac
run new; case "$rc $out" in "7 "*"path 山 �"*) echo "winutf8: ok" ;; *) echo "FAIL (exit $rc): $out"; exit 1 ;; esac
