#!/bin/sh
# Host test for the mod transfer between two devices (runtime/mod_transfer.cpp). Uses UDP 1900 and the local network; no game data.
set -e
here=$(cd "$(dirname "$0")" && pwd)
core="$here/../../../runtime"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/mod_transfer.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DMODTRANSFER_HOST_TEST -DMODZIP_HOST_TEST -I"$core/include" -I"$core/src" -o "$tmp/t" \
    "$here/test_mod_transfer.cpp" "$here/../runtime/mod_transfer.cpp" "$here/../runtime/modzip_import.cpp" "$here/../runtime/package_mods.cpp" \
    "$core/src/hle/psp_savearchive.cpp" -lz -lpthread
"$tmp/t" "$tmp"
