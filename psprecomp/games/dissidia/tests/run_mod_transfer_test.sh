#!/bin/sh
# Host test for sharing mods between two devices (runtime/mod_transfer.cpp). Uses UDP 1900 and the local network; no game data.
# Needs mbedTLS 3.6+ (MBEDTLS_PREFIX=<install prefix>, default /usr).
set -e
here=$(cd "$(dirname "$0")" && pwd)
core="$here/../../../runtime"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/mod_transfer.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DPSPRECOMP_HAVE_MBEDTLS -I"${MBEDTLS_PREFIX:-/usr}/include" -DMODTRANSFER_HOST_TEST -DMODZIP_HOST_TEST -I"$core/include" -I"$core/src" -o "$tmp/t" \
    "$here/test_mod_transfer.cpp" "$here/../runtime/mod_transfer.cpp" "$here/../runtime/modzip_import.cpp" "$here/../runtime/package_mods.cpp" \
    "$core/src/hle/psp_savearchive.cpp" -L"${MBEDTLS_PREFIX:-/usr}/lib" -lmbedcrypto -lz -lpthread
"$tmp/t" "$tmp"
