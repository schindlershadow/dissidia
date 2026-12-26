#!/bin/sh
# Host test for guest_copy.h (the game's memcpy as one host copy). No runtime build, no game run.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${TMPDIR:-/tmp}/test_guest_copy
g++ -std=c++17 -O2 -Wall -Wextra -I "$here/../runtime" -I "$here/../../../runtime/include" -o "$out" "$here/test_guest_copy.cpp"
"$out"
