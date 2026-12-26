#!/bin/sh
# Host unit test for skin_net.cpp (skins sent to the other players) under AddressSanitizer.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/skin_net_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
rt="$here/../../../runtime"
g++ -std=c++17 -O1 -g -Wall -Wextra -DPSP_REPORT_STANDALONE -fsanitize=address,undefined -fno-sanitize-recover=all -I"$rt/include" -I"$rt/src" -I"$rt/src/hle" -o "$tmp/t" \
    "$here/test_skin_net.cpp" "$here/../runtime/skin_net.cpp" "$here/../runtime/skin_model.cpp" "$here/../runtime/gim_decode.cpp" -lz
"$tmp/t"
