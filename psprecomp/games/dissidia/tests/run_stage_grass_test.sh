#!/bin/sh
# Host unit test for stage_grass.cpp (where grass blades stand) under AddressSanitizer.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/stage_grass_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -pthread -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I"$here/../../../runtime/include" -I"$here/../../../runtime/src" -o "$tmp/t" \
    "$here/test_stage_grass.cpp" "$here/../runtime/stage_grass.cpp"
"$tmp/t"
