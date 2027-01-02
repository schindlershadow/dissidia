#!/bin/sh
# Host test of the charIds extras_merge.cpp gives the added fighters.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -r "$out"' EXIT
g++ -std=c++17 -O1 -Wall -Wextra -Wno-unused-result -I"$here/../../../runtime/include" -o "$out/t" "$here/test_extras_slots.cpp" "$here/../runtime/extras_merge.cpp" "$here/../runtime/ability_merge.cpp" "$here/../runtime/package_mods.cpp"
"$out/t"
