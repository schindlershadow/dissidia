#!/bin/sh
# Host unit test for stone_corners.cpp (corner stones and rounded edges) under AddressSanitizer.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/stone_corners_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I"$here/../../../runtime/include" -I"$here/../../../runtime/src" -o "$tmp/t" \
    "$here/test_stone_corners.cpp" "$here/../runtime/stone_corners.cpp" "$here/../runtime/relief_materials.cpp" "$here/../../../runtime/src/psp_relief_height.cpp"
"$tmp/t"
