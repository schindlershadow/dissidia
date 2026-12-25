#!/bin/sh
# Host test for ram_copy.h (the tag team's copy of the game's memory and the searches in it). No runtime build, no game run.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${TMPDIR:-/tmp}/test_ram_copy
g++ -std=c++17 -O2 -Wall -Wextra -o "$out" "$here/test_ram_copy.cpp"
"$out"
