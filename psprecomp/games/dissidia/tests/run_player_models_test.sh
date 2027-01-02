#!/bin/sh
# Host test of the names player_models.cpp gives for a side's models.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -r "$out"' EXIT
g++ -std=c++17 -O1 -Wall -Wextra -I"$here/../../../runtime/include" -I"$here/../runtime" -o "$out/t" "$here/test_player_models.cpp"
"$out/t"
