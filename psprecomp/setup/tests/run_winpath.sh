#!/usr/bin/env bash
# Windows paths outside ASCII with the wizard's own manifest, under Wine: setup/tests/run_winpath.sh <zig> [--without-manifest]
set -euo pipefail
ZIG=$1; HERE=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
res=()
if [ "${2:-}" != --without-manifest ]; then
    printf '1 24 "%s"\n' "$HERE/../app.manifest" > "$T/app.rc"
    "$ZIG" rc /fo "$T/app.res" -- "$T/app.rc"; res=("$T/app.res")
fi
"$ZIG" c++ -target x86_64-windows-gnu -std=c++17 -O1 "$HERE/winpath.cpp" ${res[@]+"${res[@]}"} -o "$T/winpath.exe"
cd "$T" && WINPATH_DIR='winpath_José_测' WINEDEBUG=-all DISPLAY= wine winpath.exe 2>/dev/null
