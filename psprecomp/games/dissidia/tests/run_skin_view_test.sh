#!/bin/sh
# Host unit test for skin_view.cpp (the picture of a skin in the settings) under AddressSanitizer. <model.gmo> <out.ppm> [yaw]: draws a model (without it).
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/skin_view_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
san="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
[ $# -gt 0 ] && san="-O2"
g++ -std=c++17 -Wall -Wextra $san -o "$tmp/t" \
    "$here/test_skin_view.cpp" "$here/../runtime/skin_view.cpp" "$here/../runtime/skin_model.cpp" "$here/../runtime/gim_decode.cpp"
"$tmp/t" "$@"
