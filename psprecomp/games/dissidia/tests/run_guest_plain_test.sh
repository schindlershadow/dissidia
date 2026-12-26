#!/bin/sh
# Host test for guest_plain.h (a loop of the game's copies as one host loop). No runtime build, no game run.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${TMPDIR:-/tmp}/test_guest_plain
g++ -std=c++17 -O2 -Wall -Wextra -I "$here/../runtime" -I "$here/../../../runtime/include" -o "$out" "$here/test_guest_plain.cpp"
"$out"
