#!/bin/sh
# Host test for sharing mods between two devices (runtime/mod_transfer.cpp). Uses UDP 1900 and the local network; no game data.
# Needs mbedTLS 3.6+ (MBEDTLS_PREFIX=<install prefix>, default /usr).
set -e
here=$(cd "$(dirname "$0")" && pwd)
core="$here/../../../runtime"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/mod_transfer.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
ls "$core"/third_party/astcenc/astcenc_*.cpp | xargs -P 8 -I{} sh -c 'g++ -std=c++20 -O2 -w -DNDEBUG -msse4.1 -mpopcnt -c "$1" -o "$2/$(basename "$1").o"' _ {} "$tmp"
for f in decode identify quirc version_db; do gcc -O1 -g -fsanitize=address,undefined -w -c "$core/third_party/quirc/$f.c" -o "$tmp/quirc_$f.o"; done
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DPSPRECOMP_HAVE_MBEDTLS -I"${MBEDTLS_PREFIX:-/usr}/include" -DMODTRANSFER_HOST_TEST -DMODZIP_HOST_TEST -I"$core/include" -I"$core/src" -o "$tmp/t" \
    "$here/test_mod_transfer.cpp" "$here/../runtime/mod_transfer.cpp" "$here/../runtime/modzip_import.cpp" "$here/../runtime/package_mods.cpp" \
    "$core/src/hle/psp_savearchive.cpp" "$core/src/psp_tex_pack.cpp" "$core/src/psp_astc.cpp" "$core/src/psp_mem_report.cpp" "$core/src/psp_qr_scan.cpp" "$core/src/hle/psp_qr.cpp" "$core/third_party/qrcodegen/qrcodegen.cpp" "$tmp"/*.o -L"${MBEDTLS_PREFIX:-/usr}/lib" -lmbedcrypto -lz -lpthread
"$tmp/t" "$tmp"
