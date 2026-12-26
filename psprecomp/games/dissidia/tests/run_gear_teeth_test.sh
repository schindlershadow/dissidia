#!/bin/sh
# Host unit test for gear_teeth.cpp (the teeth of the castle's gears) under AddressSanitizer.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/gear_teeth_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I"$here/../../../runtime/include" -o "$tmp/t" \
    "$here/test_gear_teeth.cpp" "$here/../runtime/gear_teeth.cpp"
"$tmp/t"
